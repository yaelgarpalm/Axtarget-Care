# Plan de migración a ESP32-S3-Touch-LCD-1.46

**Proyecto:** AxTarget Care · segunda generación de pulsera
**Base:** auditoría `01-auditoria.md` (commit `f33e42b`)
**Destino:** `firmware/esp32s3_axtarget_care/` (ESP-IDF 5.5, LVGL 8.3, NimBLE)

---

## 1. Decisión de arquitectura

### 1.1 Framework: ESP-IDF 5.5 (no Arduino)

| Criterio | ESP-IDF | Arduino |
| --- | --- | --- |
| Control de pantalla QSPI y LVGL | Driver `esp_lcd` + ejemplo oficial de Waveshare | Envoltorio del mismo driver |
| Tareas y prioridades FreeRTOS | Control total (dos núcleos, *pinning*) | Limitado |
| BLE | NimBLE, GATT completo, multiconector | Bluedroid, más pesado |
| Audio | I²S estándar, AFE | Librerías externas |
| Tamaño y arranque | Particiones propias, PSRAM, OTA | Menos control |

El ejemplo oficial de la placa está escrito en ESP-IDF 5.4/5.5 y usa
`esp_lcd_spd2010` (Apache-2.0). Se adopta ESP-IDF porque el proyecto necesita
tareas independientes, audio continuo, BLE y pantalla a la vez.

**Nota de versión:** la documentación de Waveshare pide ESP-IDF ≥ 5.4.1 para
esta placa. El proyecto se compila y flashea con **ESP-IDF 5.5.4** (validado con
`idf.py build` y en placa).

### 1.2 Interfaz: LVGL 8.3 + panel SPD2010

Se usa LVGL 8.3 (la versión del ejemplo oficial), con buffer parcial de 4
líneas (412 × 4 píxeles) en SRAM interna para DMA, `esp_lcd` en QSPI a 80 MHz y
tarea `axt_lvgl` en el **núcleo 0** (prioridad 4), porque los sensores y la voz
ocupan el núcleo 1. La interfaz cubre las **20 vistas de Figma (R01–R20)** más
ajuste de hora y reposo. El táctil SPD2010 se lee por I²C (registros de 16
bits) y se inyecta en LVGL como `lv_indev`. El retroiluminado usa LEDC en GPIO5.

### 1.3 Detección de voz: Alkove Spot español preentrenado

ESP-SR (WakeNet/MultiNet) reconoce inglés y chino y no cubre español de forma
fiable. Se evaluó un clasificador propio (VAD + MFCC + MLP int8 con votación),
cuyo código y herramientas quedan en `tools/voice_model/` y `test/host`
heredado, pero el firmware final **no lo usa para decidir**: sería necesario
entrenarlo con datos reales que no existen aún.

En su lugar se integra **Alkove Spot `esphome-v0.1.0`** (Apache-2.0), un modelo
preentrenado para ESP32-S3 con español. Los pesos
`components/alkove_spot/data/spot-q4.mcu` (2 860 168 B) se mapean desde la
partición `voice_model` (3 MiB en `0x510000`) y la inferencia corre en el núcleo
1, sin Internet:

```
I²S 16 kHz mono → bloques de 512 muestras (32 ms) → Alkove Spot (spot-q4.mcu)
   → score de la frase → compuerta (umbral, nivel sobre el fondo, intervalo y confirmación)
```

- **Expresiones reconocidas:** «ayuda», «necesito ayuda», «auxilio», «me siento mal»
  y «necesito asistencia»; secuencias compiladas con `alkove-esphome==0.1.0`
  (ids y umbrales verificados con `compile_word`).
- **Umbral:** umbrales de Lex para español (`anywhere=-1.18`, `pause=-1.95`) más
  el margen del control de sensibilidad 50–95 (`(sensibilidad − 70) × 0,01`).
  El score **no** es una probabilidad calibrada.
- **Compuerta:** exige pico RMS ≥ 180 y ≥ 1,5× el fondo de los últimos ~4 s
  e intervalo de 8 s; una sola detección aceptada dispara la alerta de
  inmediato, igual que una caída (pantalla con cuenta de 20 s para cancelar).
- **Activación:** una detección aceptada llama a `start_alert` igual que una
  caída: evento `voice_help_detected` (tipo 2), pantalla roja «¿Estás bien?»
  con cuenta de 20 s, «Estoy bien» / «Enviar alerta ahora», tono y aviso BLE
  inmediato, **sin exigir confirmación táctil**.
- **Validación:** en placa se detectaron las 5 frases con PCM de 16 kHz y, con
  el micrófono real y «ayuda» por el altavoz interno, la detección inició la
  alerta tipo 2 (confianza 831); se canceló a los 4,5 s sin toque real,
  pendiente de revisar. No hay campaña con personas ni ruido real; la falsa
  activación previa a los umbrales nuevos no se reprodujo ni se revalidó en campo.

### 1.4 Comunicación

- **BLE (NimBLE):** se conserva el servicio `6b9f0001-…` con sus tres
  características para compatibilidad con la app actual, y se añade el
  servicio extendido `6b9f0010-…` con estado, constantes vitales, eventos con
  ACK, configuración, hora, comandos, información y red. Detalle en
  `04-protocolo-ble.md`.
- **Wi-Fi:** estación (STA) opcional con credenciales configuradas por BLE
  (`NET`) y aplicadas al reiniciar. **Sin credenciales guardadas la radio queda
  apagada** (no hay punto de acceso por defecto) para conservar memoria y
  mantener BLE y monitoreo local. Servidor HTTPS local compatible con el del
  UNO Q (`/health`, `/api/v1/sensor`, `/api/v1/stats`), con token Bearer y
  certificado autofirmado cuya huella SHA-256 se publica por BLE. Sin Internet
  para detectar; Internet solo si el teléfono lo necesita.
- **Android:** `UnoQBleClient` se conserva como respaldo; `Esp32S3BleClient` +
  `BleProtocol` + `Esp32S3LocalAuth` atienden al ESP32-S3 (tarjeta propia,
  eventos, `ACK`, hora, `NET` y polling HTTPS), activados al pulsar «Conectar
  pulsera ESP32-S3».

### 1.5 Organización del firmware

```
firmware/esp32s3_axtarget_care/
├── CMakeLists.txt
├── partitions.csv
├── sdkconfig.defaults
├── main/                     arranque y orquestación
└── components/
    ├── axt_board/            pines, I²C, TCA9554, batería, RTC, energía
    ├── axt_display/          panel SPD2010 + puerto LVGL
    ├── axt_touch/            táctil SPD2010 → lv_indev
    ├── axt_max30102/         driver + procesamiento de pulso/SpO₂
    ├── axt_motion/           driver QMI8658 (acc + giro)
    ├── axt_falldet/          detector de caídas (portable, con pruebas host)
    ├── axt_audio/            micrófono I²S y tonos/avisos por PCM5101
    ├── axt_voice/            captura I²S y detección Alkove Spot
    ├── alkove_spot/          librería ESP-NN y pesos spot-q4.mcu (Apache-2.0)
    ├── axt_events/           gestor de eventos con fecha y cola
    ├── axt_storage/          NVS (ajustes) + registro persistente
    ├── axt_ble/              GATT legacy + extendido
    ├── axt_net/              Wi-Fi STA + HTTPS local
    └── axt_ui/               20 vistas Figma (R01–R20), ajuste de hora y reposo
```

### 1.6 Tareas y núcleos

| Tarea | Núcleo | Prioridad | Periodo / bloqueo |
| --- | --- | --- | --- |
| `axt_app` (sensores, caídas, eventos, UI/BLE) | 1 | 6 | 20 ms (QMI) / 40 ms (MAX30102) |
| `axt_voice` (captura + Alkove Spot) | 1 | 4 | bloques de 512 muestras (32 ms a 16 kHz) |
| `axt_lvgl` (pantalla/táctil) | 0 | 4 | continua |
| `axt_tone` (altavoz) | 0 | 4 | por tono |
| NimBLE / HTTPS | 0 | — | por evento / petición |

La voz **no** espera a BLE, a I²C ni a la pantalla: corre en su propia tarea y
solo publica el resultado por cola. El detector de caídas se ejecuta en
`axt_app` con presupuesto fijo de 20 ms y nunca se bloquea por audio o red.

---

## 2. Fases de trabajo

| Fase | Contenido | Verificación |
| --- | --- | --- |
| 0 | Auditoría | `01-auditoria.md` |
| 1 | Plan, matriz de equivalencias, diagrama | revisión documental |
| 2 | Esqueleto + placa (I²C, TCA9554, batería, energía) | `idf.py build` |
| 3 | Pantalla + táctil + LVGL | `idf.py build` |
| 4 | MAX30102 + QMI8658 + detector | `idf.py build` + pruebas host |
| 5 | Eventos, almacenamiento, BLE | `idf.py build` |
| 6 | Interfaz (20 vistas Figma R01–R20 + ajuste de hora) | `idf.py build` + revisión visual pendiente en placa |
| 7 | Audio + voz (Alkove Spot) | `idf.py build` + carga del modelo en placa |
| 8 | Wi-Fi + HTTPS | `idf.py build` |
| 9 | Android: cliente nuevo, integración, pruebas | `testDebugUnitTest` |
| 10 | Documentación, matriz de pruebas, empaquetado | revisión final |

Después de cada fase se compila y se corrigen los errores antes de avanzar.

---

## 3. Riesgos técnicos y mitigación

| Riesgo | Probabilidad | Impacto | Mitigación |
| --- | --- | --- | --- |
| Umbrales de caída no calibrados para el QMI8658 real | Media | Alto | Misma escala (±8 g → 4096 LSB/g); calibración inicial y registro de eventos para ajuste; pruebas host con señales sintéticas |
| Ruido del micrófono integrado | Media | Medio | Compuerta de nivel (pico RMS frente al fondo), umbral configurable e intervalo de 8 s; una detección aceptada dispara la alerta con 20 s para cancelar; validación pendiente con voces y ruido reales |
| Modelo de voz sin datos propios | Alta | Medio | Alkove Spot preentrenado (5 frases); el botón manual y las caídas siguen operativos; falta medir falsos positivos y omisiones con personas |
| Memoria PSRAM insuficiente para LVGL + audio | Baja | Alto | Buffers parciales, colas acotadas, PSRAM octal configurada |
| Conflictos en el bus I²C (táctil, RTC, IMU, MAX) | Media | Medio | Mutex único por bus, 400 kHz, acceso exclusivo por transacción |
| TLS local pesado | Media | Medio | Certificado autofirmado generado una vez y guardado; una conexión a la vez |
| BLE con el teléfono sin emparejar | Baja | Medio | Se conserva la política actual (solo dispositivos vinculados) |
| Deriva visual respecto a Figma | Media | Medio | Tokens de la app + logotipo; revisión con el archivo original antes de cerrar |
| Consumo alto por audio continuo | Media | Medio | Audio solo con monitoreo activo, VAD primero, *light sleep* entre bloques |

---

## 4. Compatibilidad y migración controlada

1. **BLE:** la app actual seguirá conectándose al servicio `6b9f0001-…`. Las
   características nuevas viven en otro servicio, así que un teléfono con la
   versión anterior sigue funcionando sin cambios.
2. **Android:** la app detecta qué servicio ofrece el dispositivo y usa el
   cliente adecuado (UNO Q o ESP32-S3). Se conservan el emparejamiento, el
   modo Wi-Fi y la huella del certificado.
3. **Supabase:** el ESP32-S3 se registra como dispositivo nuevo
   (`logical_id = esp32s3-axtarget-care`, `device_type = wearable`). No se
   modifica el esquema: los tipos permitidos ya incluyen `wearable`.
4. **UNO Q:** no se toca ni se elimina. Su documentación se marca como
   "hardware anterior".
5. **Datos:** los eventos nuevos (`fall_confirmed`, `voice_help_detected`,
   `manual_help`) se mapean a las categorías que la app ya sincroniza.

---

## 5. Criterios de aceptación

- El firmware compila sin errores para `esp32s3` y produce un binario con las
  particiones correctas.
- Las pruebas host del detector de caídas y de la cadena de voz pasan.
- El servicio BLE legacy expone los mismos UUID y formatos que el UNO Q.
- El servicio extendido entrega eventos con fecha, estado y batería.
- La app compila y sus pruebas unitarias siguen pasando.
- Cada prueba de la matriz indica si se ejecutó en hardware, en simulación o
  solo se diseñó.
