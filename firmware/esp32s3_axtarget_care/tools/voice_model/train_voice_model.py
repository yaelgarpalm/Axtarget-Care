#!/usr/bin/env python3
"""
AxTarget Care - entrenamiento y exportacion del modelo de solicitudes de ayuda.

Genera un clasificador MLP (130 -> H -> 3) con pesos int8 en el formato binario
que consume el firmware (`AXVM`, ver components/axt_voice/include/axt_model.h).

Las 130 caracteristicas se calculan con el MISMO procesamiento que
`components/axt_voice/axt_mfcc.c`; cualquier cambio en uno de los dos lados
invalida el modelo. Las constantes de abajo estan copiadas de axt_mfcc.h.

Clases de salida (orden fijo, igual que axt_voice.c):
    0 = noise   ruido ambiental / conversacion de fondo
    1 = speech  voz sin solicitud de ayuda
    2 = help    solicitud de ayuda ("ayuda", "auxilio", "me siento mal", ...)

Uso
---
    # 1) Entrenar con un conjunto propio (ver docs/esp32s3/06-modelo-voz.md)
    python tools/voice_model/train_voice_model.py \
        --data dataset/ --out tools/voice_model/build/model.bin \
        --emit-c components/axt_voice/voice_model_demo.c

    # 2) Validar el pipeline sin datos reales (audio sintetico, NO mide precision)
    python tools/voice_model/train_voice_model.py --selftest

    # 3) Comprobar un modelo ya exportado
    python tools/voice_model/train_voice_model.py --check model.bin

Requiere numpy. El resto es biblioteca estandar.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import random
import struct
import sys
import tempfile
import wave
from dataclasses import dataclass, field
from typing import Dict, List, Sequence, Tuple

try:
    import numpy as np
except ImportError:  # pragma: no cover
    sys.stderr.write(
        "Falta numpy. Instala la dependencia del entrenamiento:\n"
        "    python -m pip install numpy\n"
    )
    raise SystemExit(2)


# --------------------------------------------------------------------------
# Constantes del extractor (deben coincidir con axt_mfcc.h)
# --------------------------------------------------------------------------
SAMPLE_RATE = 16000
FRAME = 512
HOP = 320
WINDOW = 16384          # 1,024 s de decision
FRAMES = 50             # (16384 - 512) / 320 + 1
N_MEL = 26
N_BINS = FRAME // 2 + 1
N_COEFFS = 13
N_BLOCKS = 10
FRAMES_PER_BLOCK = FRAMES // N_BLOCKS
N_FEATURES = N_BLOCKS * N_COEFFS   # 130
FMIN_HZ = 20.0
FMAX_HZ = 7600.0

# Formato AXVM (axt_model.h)
MODEL_MAGIC = 0x4D565841          # "AXVM"
MODEL_VERSION = 1
HEADER_BYTES = 24

CLASS_NAMES = ("noise", "speech", "help")
HELP_CLASS = 2

# Ventana de entrenamiento: 50 % de solape, igual que en el firmware.
TRAIN_HOP = WINDOW // 2


# --------------------------------------------------------------------------
# MFCC identico al firmware
# --------------------------------------------------------------------------
def _mel_filterbank() -> np.ndarray:
    """Banco triangular (N_MEL, N_BINS) con la misma rejilla que el C."""
    mel_min = 2595.0 * math.log10(1.0 + FMIN_HZ / 700.0)
    mel_max = 2595.0 * math.log10(1.0 + FMAX_HZ / 700.0)
    pts = [mel_min + (mel_max - mel_min) * m / (N_MEL + 1) for m in range(N_MEL + 2)]
    bins = []
    for m in pts:
        hz = 700.0 * (10.0 ** (m / 2595.0) - 1.0)
        b = int(math.floor((FRAME + 1) * hz / SAMPLE_RATE))
        bins.append(max(0, min(N_BINS - 1, b)))

    fb = np.zeros((N_MEL, N_BINS), dtype=np.float64)
    for m in range(1, N_MEL + 1):
        left, center, right = bins[m - 1], bins[m], bins[m + 1]
        for k in range(left, center):
            fb[m - 1, k] = (k - left) / (center - left)
        for k in range(center, min(right, N_BINS - 1) + 1):
            fb[m - 1, k] = (right - k) / (right - center)
    return fb


def _dct_matrix() -> np.ndarray:
    """DCT-II ortonormal (N_COEFFS, N_MEL) como en axt_mfcc.c."""
    dct = np.zeros((N_COEFFS, N_MEL), dtype=np.float64)
    for c in range(N_COEFFS):
        scale = math.sqrt(1.0 / N_MEL) if c == 0 else math.sqrt(2.0 / N_MEL)
        for m in range(N_MEL):
            dct[c, m] = scale * math.cos(math.pi * c * (m + 0.5) / N_MEL)
    return dct


_HANN = 0.5 - 0.5 * np.cos(2.0 * np.pi * np.arange(FRAME) / (FRAME - 1))
_MEL_FB = _mel_filterbank()
_DCT = _dct_matrix()


def mfcc_features(pcm: np.ndarray) -> np.ndarray:
    """130 caracteristicas de una ventana de 16384 muestras int16."""
    pcm = np.asarray(pcm)
    if pcm.shape[0] != WINDOW:
        raise ValueError(f"la ventana debe tener {WINDOW} muestras, tiene {pcm.shape[0]}")

    idx = np.arange(FRAMES)[:, None] * HOP + np.arange(FRAME)[None, :]
    frames = pcm.astype(np.float64)[idx] / 32768.0          # (FRAMES, FRAME)
    dc = frames.mean(axis=1, keepdims=True)                 # el C resta el nivel continuo
    windowed = (frames - dc) * _HANN[None, :]

    spec = np.fft.rfft(windowed, n=FRAME, axis=1)           # (FRAMES, N_BINS)
    power = spec.real ** 2 + spec.imag ** 2

    logmel = np.log(power @ _MEL_FB.T + 1e-10)              # (FRAMES, N_MEL)
    coeffs = logmel @ _DCT.T                                # (FRAMES, N_COEFFS)

    pooled = coeffs.reshape(N_BLOCKS, FRAMES_PER_BLOCK, N_COEFFS).mean(axis=1)
    pooled = pooled - pooled.mean(axis=0, keepdims=True)    # CMN
    return pooled.reshape(N_FEATURES).astype(np.float32)


def features_from_windows(recording: np.ndarray) -> np.ndarray:
    """Todas las ventanas con 50 % de solape de una grabacion completa."""
    if recording.shape[0] < WINDOW:
        pad = WINDOW - recording.shape[0]
        recording = np.concatenate([np.zeros(pad, dtype=recording.dtype), recording])
    out = []
    for start in range(0, recording.shape[0] - WINDOW + 1, TRAIN_HOP):
        out.append(mfcc_features(recording[start:start + WINDOW]))
    return np.asarray(out, dtype=np.float32)


# --------------------------------------------------------------------------
# Lectura de WAV
# --------------------------------------------------------------------------
def read_wav(path: str) -> np.ndarray:
    """WAV PCM 16 bits mono a 16 kHz (rechaza cualquier otra cosa)."""
    with wave.open(path, "rb") as w:
        if w.getnchannels() != 1:
            raise ValueError(f"{path}: se requiere mono, tiene {w.getnchannels()} canales")
        if w.getframerate() != SAMPLE_RATE:
            raise ValueError(f"{path}: se requieren {SAMPLE_RATE} Hz, tiene {w.getframerate()}")
        if w.getsampwidth() != 2:
            raise ValueError(f"{path}: se requieren 16 bits, tiene {8 * w.getsampwidth()}")
        raw = w.readframes(w.getnframes())
    return np.frombuffer(raw, dtype="<i2").copy()


def write_wav(path: str, pcm: np.ndarray) -> None:
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SAMPLE_RATE)
        w.writeframes(np.asarray(pcm, dtype="<i2").tobytes())


# --------------------------------------------------------------------------
# Formato AXVM
# --------------------------------------------------------------------------
def axvm_size(n_in: int, n_hidden: int, n_out: int) -> int:
    return HEADER_BYTES + n_hidden * n_in + n_hidden * 4 + n_out * n_hidden + n_out * 4


def axvm_export(w1: np.ndarray, b1: np.ndarray, w2: np.ndarray, b2: np.ndarray) -> bytes:
    """Serializa el modelo int8 con el layout exacto de axt_model.h."""
    n_in, n_hidden = w1.shape[1], w1.shape[0]
    n_out = w2.shape[0]

    # axt_model_parse() comprueba que b1 y b2 queden alineados a 4 bytes.
    if (HEADER_BYTES + n_hidden * n_in) % 4 != 0:
        raise ValueError(
            "layout desalineado: HEADER+w1 debe ser multiplo de 4 bytes "
            f"({HEADER_BYTES} + {n_hidden}*{n_in})"
        )

    def scale_of(w: np.ndarray) -> float:
        peak = float(np.max(np.abs(w))) if w.size else 0.0
        return peak / 127.0 if peak > 0 else 1.0

    s1, s2 = scale_of(w1), scale_of(w2)
    q1 = np.clip(np.rint(w1 / s1), -127, 127).astype(np.int8)
    q2 = np.clip(np.rint(w2 / s2), -127, 127).astype(np.int8)

    blob = bytearray()
    blob += struct.pack("<IHHHH", MODEL_MAGIC, MODEL_VERSION, n_in, n_hidden, n_out)
    blob += struct.pack("<ff", s1, s2)
    blob += b"\x00" * (HEADER_BYTES - 20)   # 4 bytes reservados hasta el offset 24
    blob += q1.astype("<i1").tobytes(order="C")
    blob += b1.astype("<f4").tobytes(order="C")
    blob += q2.astype("<i1").tobytes(order="C")
    blob += b2.astype("<f4").tobytes(order="C")

    expected = axvm_size(n_in, n_hidden, n_out)
    if len(blob) != expected:
        raise AssertionError(f"tamano exportado {len(blob)} != esperado {expected}")
    return bytes(blob)


@dataclass
class AxvmModel:
    n_in: int
    n_hidden: int
    n_out: int
    w1_scale: float
    w2_scale: float
    w1: np.ndarray
    b1: np.ndarray
    w2: np.ndarray
    b2: np.ndarray
    size: int = 0


def axvm_parse(blob: bytes) -> AxvmModel:
    """Replica axt_model_parse(): mismas validaciones y mismo recorrido."""
    if len(blob) < HEADER_BYTES:
        raise ValueError("blob demasiado corto para la cabecera de 24 bytes")
    magic, version, n_in, n_hidden, n_out = struct.unpack("<IHHHH", blob[:12])
    if magic != MODEL_MAGIC:
        raise ValueError(f"magic invalido: 0x{magic:08X}")
    if version != MODEL_VERSION:
        raise ValueError(f"version no soportada: {version}")
    if not (n_in and n_hidden and n_out):
        raise ValueError("dimensiones nulas")
    if len(blob) < axvm_size(n_in, n_hidden, n_out):
        raise ValueError("blob truncado para las dimensiones declaradas")

    w1_scale, w2_scale = struct.unpack("<ff", blob[12:20])
    off = HEADER_BYTES
    w1 = np.frombuffer(blob, dtype="<i1", count=n_hidden * n_in, offset=off).reshape(n_hidden, n_in)
    off += n_hidden * n_in
    b1 = np.frombuffer(blob, dtype="<f4", count=n_hidden, offset=off).copy()
    off += n_hidden * 4
    w2 = np.frombuffer(blob, dtype="<i1", count=n_out * n_hidden, offset=off).reshape(n_out, n_hidden)
    off += n_out * n_hidden
    b2 = np.frombuffer(blob, dtype="<f4", count=n_out, offset=off).copy()

    return AxvmModel(n_in, n_hidden, n_out, w1_scale, w2_scale, w1, b1, w2, b2, len(blob))


def axvm_forward(model: AxvmModel, x: np.ndarray) -> np.ndarray:
    """Inferencia identica a axt_model_forward(): int8 * escala + sesgo f32."""
    h = x @ (model.w1.astype(np.float32).T * model.w1_scale) + model.b1
    h = np.maximum(h, 0.0)
    logits = h @ (model.w2.astype(np.float32).T * model.w2_scale) + model.b2
    logits = logits - logits.max()
    e = np.exp(logits)
    return e / e.sum()


# --------------------------------------------------------------------------
# Entrenamiento
# --------------------------------------------------------------------------
@dataclass
class Dataset:
    x_train: np.ndarray
    y_train: np.ndarray
    x_val: np.ndarray
    y_val: np.ndarray
    files: Dict[str, int] = field(default_factory=dict)


def load_dataset(root: str, val_fraction: float, seed: int, augment: int) -> Dataset:
    """Carga <root>/<clase>/*.wav y separa por ARCHIVO, no por ventana.

    Separar por ventana filtraria informacion entre train y validacion (las
    ventanas de una misma grabacion se solapan al 50 %) e inflaria la metrica.
    """
    rng = random.Random(seed)
    per_class: List[List[Tuple[str, np.ndarray]]] = [[] for _ in CLASS_NAMES]

    for label, name in enumerate(CLASS_NAMES):
        folder = os.path.join(root, name)
        if not os.path.isdir(folder):
            raise SystemExit(f"falta la carpeta de clase: {folder}")
        wavs = sorted(f for f in os.listdir(folder) if f.lower().endswith(".wav"))
        if not wavs:
            raise SystemExit(f"la clase '{name}' no tiene archivos .wav")
        for fname in wavs:
            path = os.path.join(folder, fname)
            feats = features_from_windows(read_wav(path))
            if feats.shape[0] == 0:
                continue
            per_class[label].append((path, feats))

    # Ruido de fondo tomado de la propia clase noise para aumentar.
    noise_pool = [rec for _, rec in per_class[0]]

    x_train, y_train, x_val, y_val = [], [], [], []
    files: Dict[str, int] = {}

    for label, recordings in enumerate(per_class):
        rng.shuffle(recordings)
        n_val = max(1, int(round(len(recordings) * val_fraction))) if len(recordings) > 1 else 1
        for i, (path, feats) in enumerate(recordings):
            files[os.path.basename(path)] = label
            target = (x_val, y_val) if i < n_val else (x_train, y_train)
            target[0].append(feats)
            target[1].append(np.full(feats.shape[0], label, dtype=np.int64))

            # Aumento solo en entrenamiento: ganancia y ruido de fondo.
            if i >= n_val and augment > 0:
                for _ in range(augment):
                    aug = feats * rng.uniform(0.6, 1.4)
                    if label != 0 and noise_pool:
                        rec = noise_pool[rng.randrange(len(noise_pool))]
                        off = rng.randrange(max(1, rec.shape[0] - feats.shape[0] + 1))
                        aug = aug + rec[off:off + feats.shape[0]] * rng.uniform(0.05, 0.30)
                    target[0].append(aug.astype(np.float32))
                    target[1].append(np.full(feats.shape[0], label, dtype=np.int64))

    def stack(parts, labels):
        if not parts:
            raise SystemExit("conjunto vacio: revisa las carpetas de datos")
        return np.concatenate(parts, axis=0), np.concatenate(labels)

    xtr, ytr = stack(x_train, y_train)
    xva, yva = stack(x_val, y_val)
    return Dataset(xtr, ytr, xva, yva, files)


def train_mlp(ds: Dataset, hidden: int, epochs: int, lr: float, seed: int,
              batch: int = 64) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, dict]:
    """MLP 130->H->3 con ReLU y softmax, Adam y balanceo de clases."""
    rng = np.random.default_rng(seed)
    n_in, n_out = N_FEATURES, len(CLASS_NAMES)

    counts = np.bincount(ds.y_train, minlength=n_out).astype(np.float64)
    weights = np.zeros(n_out, dtype=np.float64)
    for c in range(n_out):
        if counts[c] > 0:
            weights[c] = len(ds.y_train) / (n_out * counts[c])

    w1 = rng.normal(0.0, math.sqrt(2.0 / n_in), size=(hidden, n_in)).astype(np.float32)
    b1 = np.zeros(hidden, dtype=np.float32)
    w2 = rng.normal(0.0, math.sqrt(2.0 / hidden), size=(n_out, hidden)).astype(np.float32)
    b2 = np.zeros(n_out, dtype=np.float32)

    params = [w1, b1, w2, b2]
    m = [np.zeros_like(p) for p in params]
    v = [np.zeros_like(p) for p in params]
    beta1, beta2, eps = 0.9, 0.999, 1e-8

    best = (-1.0, None, None)
    history = {"epochs": 0, "train_acc": 0.0, "val_acc": 0.0}

    for epoch in range(1, epochs + 1):
        order = rng.permutation(len(ds.x_train))
        for start in range(0, len(order), batch):
            idx = order[start:start + batch]
            x = ds.x_train[idx]
            y = ds.y_train[idx]
            sw = weights[y].astype(np.float32)[:, None] / max(1, len(idx))

            hz = x @ w1.T + b1
            h = np.maximum(hz, 0.0)
            logits = h @ w2.T + b2
            logits -= logits.max(axis=1, keepdims=True)
            e = np.exp(logits)
            probs = e / e.sum(axis=1, keepdims=True)

            onehot = np.zeros_like(probs)
            onehot[np.arange(len(y)), y] = 1.0
            dlogits = (probs - onehot) * sw

            gw2 = dlogits.T @ h
            gb2 = dlogits.sum(axis=0)
            dh = (dlogits @ w2) * (hz > 0)
            gw1 = dh.T @ x
            gb1 = dh.sum(axis=0)

            grads = [gw1, gb1, gw2, gb2]
            t = epoch * (len(order) // batch + 1) + start // batch + 1
            for i, (p, g) in enumerate(zip(params, grads)):
                m[i] = beta1 * m[i] + (1 - beta1) * g
                v[i] = beta2 * v[i] + (1 - beta2) * g * g
                mhat = m[i] / (1 - beta1 ** t)
                vhat = v[i] / (1 - beta2 ** t)
                p -= (lr * mhat / (np.sqrt(vhat) + eps)).astype(np.float32)

        train_acc = accuracy((w1, b1, w2, b2), ds.x_train, ds.y_train)
        val_acc = accuracy((w1, b1, w2, b2), ds.x_val, ds.y_val)
        history = {"epochs": epoch, "train_acc": train_acc, "val_acc": val_acc}

        if val_acc > best[0]:
            best = (val_acc, [p.copy() for p in params], epoch)
        if epoch % 10 == 0 or epoch == epochs:
            print(f"  epoca {epoch:3d}  train {train_acc * 100:5.1f} %  val {val_acc * 100:5.1f} %")

        # Parada temprana: sin mejora en 30 epocas.
        if epoch - best[2] >= 30:
            print(f"  parada temprana en la epoca {epoch} (mejor {best[2]})")
            break

    w1, b1, w2, b2 = best[1]
    history["best_epoch"] = best[2]
    return w1, b1, w2, b2, history


def accuracy(params, x: np.ndarray, y: np.ndarray) -> float:
    w1, b1, w2, b2 = params
    h = np.maximum(x @ w1.T + b1, 0.0)
    pred = np.argmax(h @ w2.T + b2, axis=1)
    return float((pred == y).mean())


def evaluate(model: AxvmModel, x: np.ndarray, y: np.ndarray) -> dict:
    """Metricas del modelo YA cuantizado, que es lo que corre en el ESP32-S3."""
    probs = np.array([axvm_forward(model, row) for row in x])
    pred = probs.argmax(axis=1)
    conf = probs.max(axis=1)

    confusion = np.zeros((len(CLASS_NAMES), len(CLASS_NAMES)), dtype=np.int64)
    for t, p in zip(y, pred):
        confusion[t, p] += 1

    per_class = {}
    for c, name in enumerate(CLASS_NAMES):
        tp = int(((pred == c) & (y == c)).sum())
        fp = int(((pred == c) & (y != c)).sum())
        fn = int(((pred != c) & (y == c)).sum())
        precision = tp / (tp + fp) if tp + fp else 0.0
        recall = tp / (tp + fn) if tp + fn else 0.0
        per_class[name] = {"precision": precision, "recall": recall, "support": int((y == c).sum())}

    noise_mask = y == 0
    # Falso positivo: ruido clasificado como solicitud de ayuda.
    noise_fp = float(((pred[noise_mask] == HELP_CLASS) & (conf[noise_mask] >= 0.75)).mean()) \
        if noise_mask.any() else 0.0

    return {
        "accuracy": float((pred == y).mean()),
        "confusion": confusion.tolist(),
        "per_class": per_class,
        "noise_false_positive_rate_at_0.75": noise_fp,
        "windows": int(len(y)),
    }


# --------------------------------------------------------------------------
# Datos sinteticos para --selftest (validan el pipeline, NO la precision)
# --------------------------------------------------------------------------
def _syllabic(rng, seconds: float, f0: float, bursts: int) -> np.ndarray:
    """Bursts de ruido filtrado con envolvente de silaba (voz sintetica)."""
    n = int(SAMPLE_RATE * seconds)
    out = np.zeros(n)
    for b in range(bursts):
        start = int(n * (0.1 + 0.8 * b / bursts))
        length = int(SAMPLE_RATE * 0.18)
        env = np.hanning(length)
        noise = rng.normal(0.0, 1.0, length)
        # Resonancia simple: media movil corta -> energia en graves/medios.
        k = max(2, int(SAMPLE_RATE / max(f0, 1.0) / 4))
        noise = np.convolve(noise, np.ones(k) / k, mode="same")
        out[start:start + length] += env * noise
    peak = np.max(np.abs(out)) or 1.0
    return out / peak


def _synthetic_dataset(root: str, rng) -> None:
    for name in CLASS_NAMES:
        os.makedirs(os.path.join(root, name), exist_ok=True)

    for i in range(6):
        # help: 3 silabas marcadas, formante bajo (300-900 Hz)
        sig = _syllabic(rng, 2.0, 500 + 120 * i, bursts=3) * 0.55
        write_wav(os.path.join(root, "help", f"help_{i:02d}.wav"),
                  np.clip(sig * 32767, -32768, 32767).astype("<i2"))

        # speech: habla continua mas suave y con mas silabas
        sig = _syllabic(rng, 2.0, 220 + 40 * i, bursts=7) * 0.25
        write_wav(os.path.join(root, "speech", f"speech_{i:02d}.wav"),
                  np.clip(sig * 32767, -32768, 32767).astype("<i2"))

        # noise: ruido de banda ancha de baja amplitud
        sig = rng.normal(0.0, 0.02, SAMPLE_RATE * 2)
        write_wav(os.path.join(root, "noise", f"noise_{i:02d}.wav"),
                  np.clip(sig * 32767, -32768, 32767).astype("<i2"))


# --------------------------------------------------------------------------
# Emision del modelo de demostracion en C
# --------------------------------------------------------------------------
def emit_c(blob: bytes, path: str, provenance: str) -> None:
    lines = [
        "/* Generado por tools/voice_model/train_voice_model.py. No editar a mano.",
        f" * {provenance} */",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "",
        "const uint8_t axt_voice_demo_model[] = {",
    ]
    for i in range(0, len(blob), 12):
        chunk = blob[i:i + 12]
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in chunk) + ",")
    lines.append("};")
    lines.append("const size_t axt_voice_demo_model_len = sizeof(axt_voice_demo_model);")
    lines.append("")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print(f"  fuente C escrita en {path} ({len(blob)} bytes)")


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------
def cmd_train(args) -> int:
    print(f"== dataset: {args.data}")
    ds = load_dataset(args.data, args.val_fraction, args.seed, args.augment)
    print(f"  ventanas train {len(ds.y_train)}, val {len(ds.y_val)}")

    print(f"== entrenamiento (oculta {args.hidden}, {args.epochs} epocas max)")
    w1, b1, w2, b2, history = train_mlp(ds, args.hidden, args.epochs, args.lr, args.seed)
    if history.get("val_acc", 0.0) <= 0.0:
        print("  AVISO: exactitud de validacion 0; el modelo no es utilizable")

    print("== cuantizacion int8")
    blob = axvm_export(w1, b1, w2, b2)
    model = axvm_parse(blob)

    print("== evaluacion del modelo cuantizado")
    metrics = evaluate(model, ds.x_val, ds.y_val)
    metrics.update({
        "hidden": model.n_hidden,
        "model_bytes": len(blob),
        "w1_scale": model.w1_scale,
        "w2_scale": model.w2_scale,
        "history": history,
        "classes": list(CLASS_NAMES),
    })
    print(f"  exactitud (ventanas de validacion): {metrics['accuracy'] * 100:.1f} %")
    for name, m in metrics["per_class"].items():
        print(f"  {name:6s} precision {m['precision'] * 100:5.1f} %  "
              f"recall {m['recall'] * 100:5.1f} %  n={m['support']}")
    print(f"  falsos positivos de ayuda sobre ruido (conf>=75 %): "
          f"{metrics['noise_false_positive_rate_at_0.75'] * 100:.1f} %")

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "wb") as f:
        f.write(blob)
    print(f"  modelo guardado en {args.out} ({len(blob)} bytes, "
          f"{axvm_size(model.n_in, model.n_hidden, model.n_out)} esperados)")

    if args.metrics:
        os.makedirs(os.path.dirname(os.path.abspath(args.metrics)), exist_ok=True)
        with open(args.metrics, "w", encoding="utf-8") as f:
            json.dump(metrics, f, indent=2, ensure_ascii=False)
        print(f"  metricas en {args.metrics}")

    if args.emit_c:
        if getattr(args, "demo_label", False):
            provenance = (
                "Modelo de DEMOSTRACION: entrenado con audio SINTETICO y no validado con voces "
                "reales. Solo sirve para comprobar el pipeline; regeneralo con voces reales "
                "(ver docs/esp32s3/06-modelo-voz.md)."
            )
        else:
            provenance = (
                f"Modelo entrenado: {len(ds.y_train)} ventanas de entrenamiento, "
                f"exactitud de validacion {metrics['accuracy'] * 100:.1f} %."
            )
        emit_c(blob, args.emit_c, provenance)
    return 0


def cmd_selftest(args) -> int:
    print("== autoprueba: audio SINTETICO, valida el pipeline, no la precision real")
    tmp = tempfile.mkdtemp(prefix="axt_voice_selftest_")
    rng = np.random.default_rng(1234)
    _synthetic_dataset(tmp, rng)

    args.demo_label = True
    args.data = tmp
    args.out = os.path.join(tmp, "model.bin")
    args.metrics = os.path.join(tmp, "metrics.json")
    args.hidden = args.hidden or 32
    args.epochs = args.epochs or 60
    rc = cmd_train(args)
    if rc != 0:
        return rc

    with open(args.out, "rb") as f:
        blob = f.read()
    model = axvm_parse(blob)
    print("== comprobaciones del formato AXVM")
    checks = [
        (model.n_in == N_FEATURES, f"n_in == {N_FEATURES}"),
        (model.n_out == len(CLASS_NAMES), "n_out == 3"),
        (len(blob) == axvm_size(model.n_in, model.n_hidden, model.n_out), "tamano exacto"),
        ((HEADER_BYTES + model.n_hidden * model.n_in) % 4 == 0, "b1 alineado a 4 bytes"),
        ((HEADER_BYTES + model.n_hidden * model.n_in + model.n_hidden * 4
          + model.n_out * model.n_hidden) % 4 == 0, "b2 alineado a 4 bytes"),
        (int(np.max(np.abs(model.w1))) <= 127, "w1 dentro de int8"),
    ]
    ok = True
    for passed, label in checks:
        print(f"  [{'ok' if passed else 'FALLO'}] {label}")
        ok &= bool(passed)

    vec = np.zeros(N_FEATURES, dtype=np.float32)
    p = axvm_forward(model, vec)
    print(f"  softmax de vector nulo: {np.round(p, 4).tolist()} (suma {p.sum():.4f})")
    ok &= abs(p.sum() - 1.0) < 1e-4

    print(f"== autoprueba {'correcta' if ok else 'FALLIDA'} ({tmp})")
    return 0 if ok else 1


def cmd_check(args) -> int:
    with open(args.check, "rb") as f:
        blob = f.read()
    model = axvm_parse(blob)
    expected = axvm_size(model.n_in, model.n_hidden, model.n_out)
    print(f"magic AXVM ok, version {MODEL_VERSION}")
    print(f"dimensiones: {model.n_in} -> {model.n_hidden} -> {model.n_out}")
    print(f"bytes: {len(blob)} (esperados {expected})")
    print(f"escalas: w1 {model.w1_scale:.6g}, w2 {model.w2_scale:.6g}")
    print(f"sesgos: |b1| max {np.max(np.abs(model.b1)):.4f}, "
          f"|b2| max {np.max(np.abs(model.b2)):.4f}")
    aligned = (HEADER_BYTES + model.n_hidden * model.n_in) % 4 == 0
    print(f"alineacion de sesgos a 4 bytes: {'ok' if aligned else 'FALLO'}")
    compatible = model.n_in == N_FEATURES and model.n_out == len(CLASS_NAMES)
    print(f"compatible con el firmware (130 entradas, 3 salidas): "
          f"{'si' if compatible else 'NO'}")
    return 0 if (compatible and aligned and len(blob) == expected) else 1


def main(argv: Sequence[str] | None = None) -> int:
    p = argparse.ArgumentParser(description="Entrena el modelo de voz de AxTarget Care")
    p.add_argument("--data", help="carpeta con subcarpetas noise/, speech/ y help/")
    p.add_argument("--out", default="tools/voice_model/build/model.bin",
                   help="ruta del modelo AXVM de salida")
    p.add_argument("--hidden", type=int, default=32, help="neuronas de la capa oculta")
    p.add_argument("--epochs", type=int, default=200)
    p.add_argument("--lr", type=float, default=0.01)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--val-fraction", type=float, default=0.25,
                   help="fraccion de GRABACIONES reservadas para validacion")
    p.add_argument("--augment", type=int, default=2,
                   help="copias aumentadas por ventana de entrenamiento (0 desactiva)")
    p.add_argument("--metrics", default="tools/voice_model/build/metrics.json")
    p.add_argument("--emit-c", help="escribe el modelo como fuente C")
    p.add_argument("--selftest", action="store_true",
                   help="pipeline completo con audio sintetico (no mide precision real)")
    p.add_argument("--check", metavar="MODELO", help="valida un modelo .bin existente")
    args = p.parse_args(argv)

    if args.check:
        return cmd_check(args)
    if args.selftest:
        return cmd_selftest(args)
    if not args.data:
        p.error("indica --data, --selftest o --check")
    return cmd_train(args)


if __name__ == "__main__":
    raise SystemExit(main())
