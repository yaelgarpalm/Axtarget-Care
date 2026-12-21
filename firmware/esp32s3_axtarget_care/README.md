# AxTarget Care · firmware ESP32-S3-Touch-LCD-1.46

Firmware del dispositivo central de AxTarget Care sobre la placa
Waveshare ESP32-S3-Touch-LCD-1.46. Sustituye al Arduino UNO Q sin eliminarlo:
`arduino/AxTargetUnoQPulsera/` sigue en el repositorio.

Qué hace:

- Frecuencia cardíaca y SpO₂ con un MAX30102 externo (mediciones
  experimentales, no es un dispositivo médico).
- Detección de caídas con el QMI8658 integrado (libre → impacto → quietud →
  postura) y alerta con sonido y pantalla.
- Detección local de «ayuda», «necesito ayuda» y «auxilio» con Alkove Spot
  preentrenado en español, sin Internet. Ver
  `docs/esp32s3/06-modelo-voz.md`.
- Interfaz táctil LVGL con las 20 vistas de Figma (R01–R20), ajuste de hora y
  reposo con reloj, con la identidad visual de AxTarget.
- BLE (servicio heredado compatible + servicio extendido) y Wi-Fi con la misma
  API HTTPS que el UNO Q.

## Compilar

```bash
idf.py set-target esp32s3   # solo la primera vez
idf.py build
idf.py -p <PUERTO> flash monitor
```

Requiere ESP-IDF 5.5. En Windows, `idf.py` no funciona desde Git Bash (detecta
`MSYSTEM` y se detiene): usa CMD/PowerShell o `export.bat`.

## Estructura

```
main/                 orquestación (tareas, política de alertas, BLE ↔ UI)
components/
  axt_board/          I²C con mutex, expansor, batería, RTC, alimentación
  axt_display/        panel SPD2010 por QSPI + puerto LVGL
  axt_touch/          táctil SPD2010
  axt_motion/         QMI8658
  axt_max30102/       pulso y SpO₂
  axt_falldet/        detección de caídas (C puro, sin ESP-IDF)
  axt_audio/          micrófono y altavoz I²S
  axt_voice/          audio I²S y detección Alkove Spot español
  axt_events/         registro de eventos
  axt_storage/        NVS + SPIFFS
  axt_ble/            NimBLE: servicios y protocolo
  axt_net/            Wi-Fi, HTTPS local, mDNS
  axt_ui/             pantallas LVGL y logotipo
test/host/            pruebas de escritorio de los módulos portables
tools/                utilidades heredadas de voz y generador de certificados
docs/                 documentación técnica (ver docs/esp32s3/README.md)
data/                 contenido de la partición SPIFFS (eventos y ajustes)
```

## Pruebas

Las pruebas de `test/host` no necesitan ESP-IDF ni la placa: compilan
`axt_falldet`, `axt_mfcc`/`axt_model`/`axt_vote` y `axt_ble_proto` para el PC.

```bash
cd test/host && make test
```

Los binarios que pueda haber en `test/host/` son artefactos de una compilación
anterior en otra máquina y no se ejecutan aquí (están en `.gitignore`).

El modelo de voz en uso (Alkove Spot, `components/alkove_spot/data/spot-q4.mcu`)
se verifica por su SHA-256 y por el log `axt_voice` al arrancar; las herramientas
`tools/voice_model/` son del pipeline MFCC heredado y no evalúan Alkove Spot:

```bash
python tools/voice_model/train_voice_model.py --selftest
python tools/voice_model/train_voice_model.py --check <modelo.bin>
```

## Documentación

Todo el detalle (arquitectura, pines, protocolo BLE, algoritmos, pruebas e
instalación) está en [`docs/esp32s3/`](docs/esp32s3/README.md).

> `docs/` y `tools/` se incluyen dentro de esta carpeta para que el proyecto se
> pueda compilar y documentar de forma aislada. Si se prefiere la disposición
> del repositorio completo (ambos en la raíz), basta con moverlos: el
> `CMakeLists.txt` de `axt_net` busca el generador de certificados en las dos
> ubicaciones.

## Aviso

Las mediciones de pulso y SpO₂ son orientativas y no sustituyen a un
dispositivo médico. La detección de caídas y de voz son ayudas: no garantizan
el aviso a un contacto de confianza.
