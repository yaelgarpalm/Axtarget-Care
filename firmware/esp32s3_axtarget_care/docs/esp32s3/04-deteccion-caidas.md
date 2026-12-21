# Detección de caídas (QMI8658)

Código: `components/axt_falldet/axt_falldet.c` (algoritmo en C puro, sin
ESP-IDF, compilable en el PC) y `components/axt_motion/axt_qmi8658.c`
(adquisición).

El algoritmo es un port de `arduino/AxTargetUnoQPulsera/sketch/caida.h`. Se
conserva la secuencia (caída libre, impacto, asentamiento, quietud y cambio de
postura) y se amplía con:

- **postura en 3D**: la referencia es el vector de gravedad promediado
  (`antes_x/y/z`) y el cambio es el ángulo entre vectores, no solo X/Y;
- **giroscopio**: el giro medio durante la quietud descarta manipulación del
  equipo sin cambio de postura;
- **impacto directo**: un golpe muy fuerte sin fase de caída libre previa
  también abre el análisis (clave cuando el acelerómetro no llega a ver caída
  libre por la ODR o por el filtro).

## Unidades y escala

| Magnitud | Unidad en el firmware | Origen |
|---|---|---|
| Aceleración | milli-g (`1000` = 1 g) | QMI8658 a ±8 g, 4096 LSB/g: `mg = raw × 1000 / 4096` |
| Velocidad angular | grados por segundo | QMI8658 a ±512 dps: `dps = raw × 512 / 32768`, menos el sesgo calibrado |
| Tiempo | milisegundos | `esp_timer` |

La frecuencia de lectura es **50 Hz** (una muestra cada 20 ms en `axt_app`). El
QMI8658 se configura a ODR 60 Hz para que siempre haya una muestra nueva. El
algoritmo no usa `millis()` ni la orientación del sensor: usa módulos y
direcciones, por lo que funciona con cualquier montaje de la pulsera.

## Máquina de estados

```
                         |a| > 2500 mg (impacto directo)
   NORMAL ───────────────────────────────────────────────▶ ASENTANDO
     ▲   │                                                     │
     │   │ |a| < 500 mg × 2 muestras                           │ asentar_ms = 500 ms
     │   ▼                                                     ▼
     │  LIBRE ── |a| > 1800 mg ───────────────────────────▶ ASENTANDO
     │   │                                                     │
     │   └── sin impacto en 1000 ms ──▶ NORMAL                 ▼
     └────────────────────────────────────────────────── OBSERVANDO (1200 ms)
                                                               │
                                                               ▼
                                            caída / descartada_movimiento / descartada_postura
```

1. **Referencia (`NORMAL`)**: la gravedad de referencia `gx,gy,gz` se inicializa
   con la primera muestra y se sigue con un promedio lento (`0,1` por muestra)
   cuando el módulo está entre el umbral de caída libre y el de impacto directo.
2. **Caída libre (`LIBRE`)**: `|a| < 600 mg` durante al menos 2 muestras
   consecutivas (40 ms a 50 Hz). Se guarda la postura previa y se sigue el pico
   de aceleración y de giro. Si en `1000 ms` no llega un impacto
   (`|a| > 1800 mg`), se descarta (salto o movimiento).
3. **Impacto directo**: sin fase de caída libre, un pico `|a| > 2500 mg` pasa a
   `ASENTANDO` guardando la postura previa.
4. **Asentamiento (`ASENTANDO`)**: durante `500 ms` se ignoran rebotes y se
   registra el pico de aceleración y de giro.
5. **Quietud y postura (`OBSERVANDO`)**: durante `1200 ms` se acumulan la media
   del vector de gravedad y la media del módulo del giro, y el rango
   `max − min` de `|a|`. Al terminar, la nueva postura pasa a ser la referencia
   (se confirme o no el evento).
6. **Veredicto**:
   - `rango > 800 mg` → `descartada_movimiento`;
   - giro medio `> 80 dps` → `descartada_movimiento` (equipo manipulado o
     llevado en movimiento, no una persona inmóvil en el suelo);
   - ángulo entre la postura previa y la final `< 20°` → `descartada_postura`;
   - en otro caso → `caida`.

El tiempo total desde el impacto es de unos 1,7 s (500 ms + 1200 ms), más la
fase de caída libre si existió. Esa ventana se alargó para exigir quietud real
y reducir falsos positivos respecto a la base del UNO Q.

## Umbrales

`axt_fall_default_config()`:

| Parámetro | Valor | Significado |
|---|---|---|
| `libre_mg` | 600 | umbral de caída libre (0,6 g) |
| `libre_min` | 2 | muestras consecutivas (40 ms a 50 Hz) |
| `impacto_mg` | 1800 | impacto tras caída libre (1,8 g) |
| `impacto_directo_mg` | 2500 | impacto alto sin caída libre previa (2,5 g) |
| `ventana_ms` | 1000 | tiempo máximo entre caída libre e impacto |
| `asentar_ms` | 500 | rebotes ignorados tras el golpe |
| `quieto_ms` | 1200 | ventana de observación de quietud y postura |
| `quieto_rango_mg` | 800 | variación máxima de `|a|` para considerarla quietud |
| `giro_min_deg` | 20 | cambio mínimo de postura (ángulo 3D) |
| `gyro_quieto_dps` | 80 | giro medio máximo durante la quietud (0 = no usar giroscopio) |

> Los comentarios de `axt_falldet.h` muestran los valores de la base del UNO Q
> (`500`/`2500`/`3000` mg); los valores efectivos son los de
> `axt_fall_default_config()` de la tabla. Requieren una campaña física de
> caídas controladas y actividades diarias para ajustarlos.

## Calibración

- Al arrancar, `axt_qmi_calibrate(150)` promedia 150 lecturas (≈3 s) con el
  equipo quieto y guarda el sesgo del giroscopio en las tres componentes.
- Desde la pantalla **Protección** (o por BLE con `COMMAND = 5`) se repite con
  200 muestras. El equipo debe estar sobre una mesa y sin moverse; si se mueve,
  el sesgo queda mal y el criterio de giro descartará caídas reales.
- El acelerómetro no se calibra: el algoritmo usa direcciones y módulos, y el
  error de offset de un MEMS es pequeño frente a los umbrales usados.

## Filtrado

- El QMI8658 usa su filtro paso bajo interno (`CTRL5 = 0x0D`).
- La postura final se calcula como media del vector durante la ventana de
  quietud, no con una sola muestra.
- La caída libre exige 2 muestras consecutivas y la detección de impacto usa el
  pico máximo de la ventana.

## Alertas y cancelación

Al confirmarse una caída, `main.c` hace:

1. Incrementa `fall_count`, lo guarda en NVS y lo publica por la característica
   heredada de caídas.
2. `start_alert(AXT_EVT_FALL, 1000, pico_mg, giro)`:
   - registra el evento `fall_confirmed` con fecha, pico y giro,
   - notifica el paquete de 16 bytes por `EVENTS`,
   - reproduce el patrón acústico,
   - muestra la pantalla roja «¿Estás bien?» con cuenta regresiva de 20 s.
3. El usuario puede pulsar «Estoy bien» (registra `fall_cancelled` y detiene el
   tono) o «Enviar alerta ahora» (envío inmediato).
4. Si la cuenta regresiva llega a cero, la alerta se da por enviada.
5. La app ejecuta su flujo de alertas al recibir el evento (caída: cuenta
   regresiva existente; ayuda: alerta inmediata).

Mientras haya una alerta activa no se inicia otra: `s_alert_active` evita que
una caída y una voz simultáneas generen dos alertas.

## Registro

Cada evento se guarda en el CSV de SPIFFS con el formato
`id,tipo,epoch_s,confianza,pico_mg,giro,acked` y en el anillo de 64 eventos en
RAM. La app confirma la recepción escribiendo el id en la característica `ACK`;
el firmware marca `acked` y lo persiste. Protección muestra el estado del
detector y los últimos eventos.

## Riesgos y trabajo pendiente

- **Umbrales sin validar en esta placa.** El QMI8658 y el MPU6050 tienen ruido
  y ancho de banda distintos. Hace falta una campaña de caídas controladas
  (colchoneta) y de actividades de la vida diaria (sentarse, subir escaleras,
  dejar la pulsera en una mesa, correr) y ajustar `impacto_mg`,
  `impacto_directo_mg`, `quieto_rango_mg` y `giro_min_deg`.
- **Pruebas actuales solo sintéticas.** `test/host/test_falldet.c` (15
  comprobaciones) valida la máquina de estados con muestras generadas; no
  sustituye la campaña física.
- **Pulsera en la muñeca.** Si el dispositivo se lleva en el bolso o colgado,
  los umbrales de postura pierden sentido.
- **Sin detección durante el sueño con la pulsera en la mesita:** cualquier
  golpe seguido de quietud puede confirmarse. El criterio de postura y el giro
  son la principal defensa.
