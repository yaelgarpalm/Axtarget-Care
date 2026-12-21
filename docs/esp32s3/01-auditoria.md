# Auditoría de la arquitectura actual de AxTarget Care (Arduino UNO Q)

**Repositorio:** `yaelgarpalm/Axtarget-Care`
**Commit auditado:** `f33e42b` — *Actualizar la identidad de AxTarget Care en Android*
**Fecha de la auditoría:** 2026-12-04
**Alcance:** firmware del UNO Q, servicio Linux, Brick BLE, aplicación Android y contratos de datos compartidos.

> Esta auditoría es la primera fase del proyecto de migración a la placa
> **Waveshare ESP32-S3-Touch-LCD-1.46**. Describe lo que existe hoy, no lo que
> se pretende construir. Las decisiones y el plan están en
> `02-plan-migracion.md`.

---

## 1. Método

1. Lectura completa de `arduino/AxTargetUnoQPulsera/` (sketch, `caida.h`, servicio Python, Brick BLE, API HTTPS).
2. Lectura del cliente BLE, del servicio de monitoreo, de la base local y de la sincronización de la app Android.
3. Verificación del contrato de datos real (claves JSON, tipos y unidades) en ambos extremos.
4. Contraste del hardware nuevo con la documentación oficial de Waveshare y con su repositorio de ejemplos (`waveshareteam/ESP32-S3-Touch-LCD-1.46`), no con suposiciones.

No se ha podido abrir el archivo de Figma desde este entorno (la vista de diseño exige WebGL y una sesión de Figma). La identidad visual se ha tomado de los tokens de diseño ya implementados en Android (`AxTargetDesign.kt`) y del logotipo `docs/assets/axtarget-care.svg`, que son la misma identidad que el archivo de Figma. Esta limitación se detalla en el apartado 8.

---

## 2. Inventario del repositorio

| Ruta | Contenido | Líneas relevantes |
| --- | --- | --- |
| `arduino/AxTargetUnoQPulsera/sketch/sketch.ino` | Adquisición MAX30102 + MPU6050, detección de caídas, JSON para el Bridge | 814 |
| `arduino/AxTargetUnoQPulsera/sketch/caida.h` | Máquina de estados de detección de caídas, sin dependencias de Arduino | 154 |
| `arduino/AxTargetUnoQPulsera/python/main.py` | Sondeo del Bridge, SQLite, publicación al Brick BLE, API HTTPS | 311 |
| `arduino/AxTargetUnoQPulsera/python/api_server.py` | Servidor HTTP acotado con *deadlines* por petición | 175 |
| `arduino/AxTargetUnoQPulsera/python/api_tls.py` | TLS obligatorio, sin *fallback* a HTTP | 19 |
| `arduino/AxTargetUnoQPulsera/bricks/axtarget_ble/app/server.py` | Periférico GATT BlueZ por D-Bus + puente HTTP interno | 365 |
| `arduino/AxTargetXiaoEsp32S3Sense/` | Prototipo previo ESP32-S3 (XIAO Sense) con el mismo servicio BLE | 840 |
| `app/src/main/java/com/axtarget/care/UnoQBleClient.kt` | Cliente GATT del UNO Q | 285 |
| `app/src/main/java/com/axtarget/care/GuardianMonitorService.kt` | Monitoreo, sondeo Wi-Fi, conversión de contador de caídas en alertas | 920 |
| `app/src/main/java/com/axtarget/care/LocalTelemetryDatabase.kt` | Persistencia local de lecturas y eventos | — |
| `app/src/main/java/com/axtarget/care/SupabaseSyncJobService.kt` | Sincronización de dispositivos, lecturas y eventos | — |
| `supabase/migrations/` | Esquema y RLS; `devices.device_type` admite `phone`, `arduino`, `wearable`, `camera`, `fall_sensor`, `unknown` | — |

---

## 3. Arquitectura actual del UNO Q

```
MAX30102 (0x57) ─┐                        ┌── SQLite local (readings)
                 ├─ I2C por software ─ sketch.ino ── Bridge ── python/main.py ── Brick BLE (BlueZ)
MPU6050  (0x68) ─┘    25 kHz, 2 buses                       │                        │
                                                            └── HTTPS :8081 ─────────┘
                                                                  (token Bearer, TLS)
```

La placa Arduino UNO Q ejecuta dos mundos en paralelo: el microcontrolador
(Zephyr) con el sketch y un Linux con contenedores Docker para el servicio
Python y el Brick BLE. La comunicación entre ambos es el *Arduino Bridge*.

### 3.1 Sketch (`sketch.ino`)

- **MAX30102** en `0x57`, Part ID `0x15`, LEDs a `0x3C` (~12 mA), promedio ×4,
  400 sps efectivos → **100 muestras/s**. FIFO vaciada cada 40 ms.
- **MPU6050** en `0x68`, rango ±8 g (**4096 LSB/g**), DLPF ~21 Hz,
  **50 muestras/s**.
- **I2C por software** con *open-drain* emulado, ~25 kHz, un bus físico por
  sensor (D7/D6 y D3/D2). No comparte bus.
- Estado en variables `volatile` globales; el sketch expone `get_data()` por
  Bridge y devuelve un JSON con 20 claves.
- **Detección de dedo** por histéresis sobre IR (`>50000` entra, `<30000` sale).
- **Pulso**: filtro de media móvil + envolvente con caída 0.995, detección de
  pico, mediana de 5 intervalos inter-latido, rechazo de artefactos.
- **SpO₂**: razón de razones sobre ventanas de 2 s (200 muestras), con
  `SpO2 = 110 − 25·R`, índice de perfusión 0.05–20 %, publicación solo tras
  3 ventanas válidas consecutivas.
- **Pico de aceleración** (`mag_max_mg` / `mag_min_mg`) expuesto con un
  protocolo de "leído/no leído" (`g_picoLeido`) porque el golpe dura
  centésimas y el Bridge se consulta a 1 Hz.

### 3.2 Detección de caídas (`caida.h`)

Máquina de estados con cuatro fases y veredicto explícito:

| Fase | Criterio | Valores actuales |
| --- | --- | --- |
| `NORMAL` | Referencia de gravedad = media lenta (α = 0.1) | — |
| `LIBRE` | \|a\| < 0.5 g durante 2 muestras (40 ms) | `libreMg=500`, `libreMin=2` |
| `ASENTANDO` | Impacto \|a\| > 2.5 g dentro de 1 s | `impactoMg=2500`, `ventanaMs=1000`, `asentarMs=1000` |
| `OBSERVANDO` | 2 s de quietud (rango < 300 mg) y giro de gravedad ≥ 35° | `quietoMs=2000`, `quietoRangoMg=300`, `giroMinDeg=35` |

Salidas: `CAIDA`, `DESCARTADA_MOVIMIENTO`, `DESCARTADA_POSTURA`, `NADA`. La
comparación de postura evita la falsa alarma clásica de "levantar la placa y
dejarla sobre la mesa". El aviso visual dura 3 s (`CAIDA_AVISO_MS`).

> El comentario del sketch cita `pruebas/test_caida.cpp`, pero **ese archivo no
> existe en el repositorio**. No hay evidencia versionada de pruebas del
> detector.

### 3.3 Servicio Linux (`python/main.py`)

- Sondea `Bridge.call("get_data")` **cada 1 s**, añade `source="arduino"` y
  `captured_at_ms`.
- Guarda cada muestra en SQLite (`readings`) con retención de 30 días y
  100 000 filas.
- Publica la muestra al Brick BLE por `POST http://127.0.0.1:8765/api/v1/reading`.
- Expone por HTTPS: `GET /health`, `GET /api/v1/stats`, `GET /api/v1/sensor`,
  `POST /api/v1/sensor`. Requiere `Authorization: Bearer <token>` de al menos
  32 caracteres (`AXTARGET_API_TOKEN`). TLS obligatorio mediante
  `AXTARGET_TLS_CERT_FILE` / `AXTARGET_TLS_KEY_FILE`.

### 3.4 Brick BLE (`server.py`)

Periférico GATT implementado sobre BlueZ con D-Bus (`dbus-next`):

| Elemento | UUID | Formato |
| --- | --- | --- |
| Servicio | `6b9f0001-6e2a-4f72-a11d-545a696e6461` | primario |
| Pulso | `6b9f0002-6e2a-4f72-a11d-545a696e6461` | `uint16` little-endian |
| SpO₂ | `6b9f0003-6e2a-4f72-a11d-545a696e6461` | `uint8` |
| Caídas | `6b9f0004-6e2a-4f72-a11d-545a696e6461` | `uint32` little-endian (contador) |

Nombre anunciado: `AxTarget`. Solo notifica cuando el valor cambia. No hay
lectura de batería, versión, estado de sensores ni eventos con fecha.

### 3.5 Aplicación Android

- `UnoQBleClient`: escanea por el UUID del servicio, **exige emparejamiento
  previo** (`UnoQBlePolicy`), activa las tres notificaciones y emite un
  `JSONObject` cuando las tres tienen valor:
  `{"source":"arduino_ble","bpm":…,"spo2":…,"caidas":…,"captured_at_ms":…}`.
- `GuardianMonitorService`: en modo Wi-Fi sondea
  `/api/v1/sensor` cada **5 s** con HTTPS y huella SHA-256 fijada
  (`ArduinoHttps`), y en modo BLE usa `UnoQBleClient`. Convierte el **delta del
  contador de caídas** en una cuenta regresiva de 20 s y en eventos
  `possible_fall` en la cola local. Guarda el último contador como línea base
  para tolerar el reinicio de la placa.
- `LocalTelemetryDatabase.recordArduinoSample`: guarda la muestra cruda y
  encola mediciones `heart_rate` y `spo2` válidas.
- `SupabaseSyncJobService`: registra el dispositivo con `logical_id`
  `arduino-uno-q`, nombre "Arduino UNO Q · puente de datos", tipo `arduino`.

### 3.6 Contrato de datos actual

Claves producidas por el sketch y consumidas por el teléfono:

| Clave | Tipo | Unidad | Uso en la app |
| --- | --- | --- | --- |
| `bpm` | int | lpm | medición `heart_rate` |
| `spo2` | int | % (0 = sin dato) | medición `spo2` |
| `dedo` | 0/1 | — | diagnóstico |
| `ir`, `rojo` | uint | cuentas ADC | diagnóstico |
| `saturado` | 0/1 | — | calidad |
| `max_ok`, `max_err`, `max_ovf` | int | — | diagnóstico del sensor |
| `mpu_ok`, `mpu_err` | int | — | diagnóstico |
| `ax_mg`, `ay_mg`, `az_mg`, `mag_mg` | int | milli-g | diagnóstico |
| `mag_max_mg`, `mag_min_mg` | int | milli-g | pico del golpe |
| `caida` | 0/1 | — | aviso puntual |
| `caidas` | uint32 | conteo | **disparador de alertas** |
| `descartes` | uint32 | conteo | diagnóstico |

---

## 4. Flujo de una alerta hoy

1. El sketch confirma una caída y suma 1 a `g_caidas`.
2. El teléfono lo ve en la siguiente notificación BLE o en el siguiente sondeo
   Wi-Fi (hasta 5 s después).
3. Si el monitoreo está activo y no hay un incidente en curso, arranca la
   cuenta regresiva de 20 s.
4. Si el usuario no cancela, se ejecuta el flujo de alertas existente (SMS,
   llamada, Supabase, cuidadores).
5. Si el incidente ya estaba activo, los eventos adicionales se guardan como
   `possible_fall` pendientes (máximo 10 por lote).

**No existe** detección de voz, ni estado de batería, ni eventos con fecha y
hora propios del dispositivo, ni acuse de recibo de eventos.

---

## 5. Hallazgos y limitaciones (qué debe corregir la migración)

| # | Hallazgo | Impacto | Prioridad |
| --- | --- | --- | --- |
| A1 | La alerta depende del teléfono: sin él, la pulsera no avisa ni deja rastro | Pérdida de eventos | Alta |
| A2 | Contador de caídas sin fecha; reinicio de la placa → la app pierde eventos entre reinicios | Eventos perdidos | Alta |
| A3 | No hay eventos de voz ni botón físico/táctil de ayuda en el dispositivo | Cobertura funcional | Alta |
| A4 | No hay batería, versión ni estado de sensores en el protocolo | Diagnóstico | Media |
| A5 | BLE solo notifica si cambia el valor; no hay acuse de recibo ni reenvío | Entrega no garantizada | Media |
| A6 | El sketch cita pruebas del detector que no están en el repositorio | Trazabilidad | Media |
| A7 | Sondeo del Bridge a 1 Hz: el pico de aceleración se resume en dos valores | Poca granularidad | Baja |
| A8 | I2C por software a ~25 kHz y dos buses dedicados | No aprovecha hardware | Baja |
| A9 | `MainActivity.kt` supera 6 000 líneas | Mantenibilidad | Baja (fuera de alcance) |
| A10 | Figma no accesible desde el entorno de desarrollo | Riesgo de deriva visual | Media |

Puntos fuertes que **deben conservarse**: algoritmo de caídas con veredicto
explícito, procesamiento de SpO₂ con validación por ventanas, exigencia de
emparejamiento BLE, TLS con huella fijada, token local, funcionamiento sin
Internet y persistencia local + Supabase.

---

## 6. Hardware de destino: datos verificados

Fuente: documentación oficial de Waveshare (`docs.waveshare.com/ESP32-S3-Touch-LCD-1.46`)
y repositorio de ejemplos `waveshareteam/ESP32-S3-Touch-LCD-1.46` (ejemplo
ESP-IDF `ESP32-S3-Touch-LCD-1.46-Test`).

### 6.1 Pinout interno (no inventado)

| Función | Señal | GPIO |
| --- | --- | --- |
| I²C compartido | SCL / SDA | **10 / 11** |
| LCD QSPI | SCK, SDA0..3, CS, TE | 40, 46, 45, 42, 41, 21, 18 |
| LCD reset / backlight | EXIO2 / BL | TCA9554 P2 / **5** (PWM LEDC) |
| Táctil | SDA/SCL, INT, RST | 11/10, **4**, EXIO1 |
| QMI8658 | INT1 / INT2 | EXIO5 / EXIO4 |
| RTC PCF85063 | INT | **9** |
| Micrófono I²S | WS, SCK, SD | **2, 15, 39** |
| PCM5101 (altavoz) | DIN, LRCK, BCK | **47, 38, 48** |
| TF card (SDMMC) | CLK, CMD, D0, CS | 14, 17, 16, EXIO3 |
| Batería | ADC1 canal 7 | **8** (divisor ×3, calibración 0.990476) |
| Botón PWR | entrada / retención | **6 / 7** |
| Expansor GPIO | TCA9554PWR | `0x20` |

### 6.2 Direcciones I²C y conflictos

| Dispositivo | Dirección | Estado |
| --- | --- | --- |
| TCA9554PWR | `0x20` | integrado |
| PCF85063 | `0x51` | integrado |
| SPD2010 (táctil) | `0x53` | integrado |
| QMI8658 | `0x6B` (SA0 = alto) | integrado |
| **MAX30102** | **`0x57`** | **externo, libre** |

El MAX30102 no colisiona con ningún dispositivo integrado. Debe conectarse al
header I²C (GPIO10/11, 3V3, GND) con *pull-ups* de 4.7 kΩ si el módulo no los
trae. El bus funciona a 400 kHz en el ejemplo oficial; el MAX30102 admite
400 kHz. El táctil usa registros de 16 bits en el mismo bus, por lo que el
acceso debe ser exclusivo (mutex) para evitar tramas mezcladas.

### 6.3 Recursos del SoC

ESP32-S3R8, 240 MHz, 512 KB SRAM + **8 MB PSRAM octal**, **16 MB flash**.
La pantalla de 412 × 412 en RGB565 necesita 339 488 B por *frame buffer*
completo; se usarán dos buffers parciales en PSRAM para LVGL.

---

## 7. Qué implica para la migración

- El UNO Q parte el trabajo en dos procesadores y un Linux; el ESP32-S3 debe
  hacerlo todo en un solo firmware: adquisición, algoritmos, interfaz, audio,
  BLE y Wi-Fi.
- El detector de caídas es portable tal cual (unidades en milli-g y
  milisegundos). El QMI8658 a ±8 g entrega **4096 LSB/g**, la misma escala que
  el MPU6050 a ±8 g, por lo que los umbrales en mg siguen siendo válidos; la
  frecuencia de muestreo (50 Hz) y la orientación deben verificarse en placa.
- El MAX30102 puede reutilizar la lógica de señal completa; solo cambia el
  acceso al bus (driver I²C de ESP-IDF en lugar de bit-banging).
- El contrato BLE de tres características debe mantenerse para no romper la
  app actual, y ampliarse con un servicio nuevo para eventos, estado y
  configuración.
- La app Android debe seguir funcionando con el UNO Q (compatibilidad) y
  detectar el ESP32-S3 como un dispositivo nuevo.

---

## 8. Limitaciones de esta auditoría

1. **Figma**: el archivo no es accesible desde el entorno (WebGL/sesión). La
   identidad se tomó de los tokens de la app y del logotipo del repositorio.
   Si el archivo cambia, la interfaz debe revisarse contra él.
2. **Hardware físico**: no hay placa conectada a este entorno. Todo lo que
   dependa de medición real (ruido del QMI8658, calidad del micrófono,
   autonomía) queda marcado como pendiente de validación en la matriz de
   pruebas.
3. **Modelo de voz**: no existe un modelo entrenado en el repositorio. La
   migración incluye el *runtime* y el procedimiento reproducible; el modelo
   debe entrenarse con audios reales antes de activar la detección.

---

## 9. Conclusión

La implementación del UNO Q es funcional y tiene dos activos valiosos: el
detector de caídas con veredicto explícito y el procesamiento de SpO₂ con
validación por ventanas. Su debilidad estructural es la dependencia del
teléfono y del Linux de la placa para todo lo que ocurre después de leer los
sensores.

La migración a la ESP32-S3-Touch-LCD-1.46 elimina esa dependencia: el
dispositivo podrá detectar, avisar, registrar y comunicar por sí mismo. El
plan de migración, la matriz de equivalencias y los riesgos se detallan en
`02-plan-migracion.md` y `03-matriz-equivalencias.md`.
