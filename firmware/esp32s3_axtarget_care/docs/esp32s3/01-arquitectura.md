# Arquitectura del firmware

El firmware es un proyecto ESP-IDF para ESP32-S3 con FreeRTOS. No usa Arduino,
Arduino Bridge ni Linux: todos los periféricos se acceden directamente por los
drivers de ESP-IDF. El código está dividido en componentes con una API pública
en `include/`.

## Componentes

| Componente | Responsabilidad | Depende de |
|---|---|---|
| `axt_board` | Bus I²C con mutex (GPIO10/11), expansor TCA9554PWR (`0x20`), batería (ADC GPIO8), RTC PCF85063A (`0x51`), retención de alimentación | ESP-IDF |
| `axt_display` | Panel SPD2010 412 × 412 por QSPI, puerto LVGL 8.3, retroiluminación LEDC, 4 líneas de DMA en SRAM interna | `axt_board`, LVGL |
| `axt_touch` | Táctil SPD2010 (`0x53`), arranque de BIOS a CPU y lectura de coordenadas | `axt_board` |
| `axt_motion` | QMI8658 (`0x6B`): ±8 g, ±512 dps, ODR 60 Hz, calibración de sesgo del giroscopio | `axt_board` |
| `axt_max30102` | MAX30102 (`0x57`): BPM, SpO₂, dedo, calidad, errores 0–7 | `axt_board` |
| `axt_falldet` | Detector de caídas en C puro (sin ESP-IDF): libre → impacto → asentar → quietud → postura, con giroscopio y ruta de impacto directo | — |
| `axt_audio` | Micrófono I²S1 (16 kHz) y altavoz I²S0 (22 050 Hz, PCM5101); tonos de alerta | ESP-IDF |
| `axt_voice` | Captura de audio y clasificación local con **Alkove Spot español** preentrenado (`components/alkove_spot/`) | `axt_audio`, `alkove_spot` |
| `axt_events` | Anillo de 64 eventos en RAM y CSV en SPIFFS con estado de ACK | `axt_storage` |
| `axt_storage` | NVS (ajustes, contadores) y SPIFFS (eventos) | ESP-IDF |
| `axt_ble` | NimBLE: servicio heredado (compatible UNO Q) y servicio extendido (estado, eventos, ACK, configuración, hora, comandos, red) | `axt_events`, settings |
| `axt_net` | Wi-Fi STA opcional, servidor HTTPS local en `:8081` con la API del UNO Q, mDNS `axtarget-care.local` y huella del certificado | ESP-IDF |
| `axt_ui` | Interfaz LVGL: vistas R01–R20 de Figma, ajuste de hora, reposo y alertas | LVGL, `axt_board` |
| `main` (`axt_app`) | Orquestación: tareas de sensores, política de alertas, registro de eventos, puente BLE ↔ UI | todos |

## Tareas

| Tarea | Núcleo | Prioridad | Periodo / bloqueo | Función |
|---|---|---|---|---|
| `axt_app` | 1 | 6 | 20 ms | Lee QMI8658 y alimenta `axt_falldet`; cada 40 ms lee MAX30102; actualiza UI, eventos y BLE |
| `axt_voice` | 1 | 4 | bloques de 512 muestras (32 ms a 16 kHz) | Captura del micrófono e inferencia Alkove Spot; nunca toca I²C, pantalla ni BLE |
| `axt_lvgl` | 0 | 4 | continua | `lv_timer_handler()` y refresco de pantalla |
| `axt_tone` | 0 | 4 | por tono | Escritura de tonos en el altavoz I²S |
| NimBLE / HTTPS | 0 | — | por evento | Pila BLE y servidor HTTPS de ESP-IDF |

Los sensores y la voz están en el núcleo 1; la interfaz, el audio de salida y
las comunicaciones en el núcleo 0. El detector de caídas nunca espera a la
voz, a la pantalla ni a BLE: se ejecuta dentro de `axt_app` con un presupuesto
fijo de 20 ms.

## Bus I²C y concurrencia

Un solo bus a 400 kHz comparte TCA9554PWR (`0x20`), PCF85063A (`0x51`),
SPD2010 (`0x53`), QMI8658 (`0x6B`) y MAX30102 (`0x57`). Todas las operaciones
pasan por `axt_i2c_lock(100)` / `axt_i2c_unlock()`. El MAX30102 vacía la FIFO
en ráfagas de hasta 8 muestras por transacción para no monopolizar el bus.

## Flujo de eventos y alertas

1. **Caída confirmada** (`axt_falldet` → `AXT_EVT_FALL`): se registra
   `fall_confirmed`, se notifica el paquete `EVENTS`, suena el tono, la UI
   muestra la alerta roja con cuenta regresiva de 20 s cancelable («Estoy
   bien») y, al agotarse o pulsar «Enviar alerta ahora», se envía a la app.
2. **Ayuda por voz** (`axt_voice` → `AXT_EVT_VOICE_HELP`): con la confianza
   suficiente se registra `voice_help_detected`, se notifica `EVENTS`, suena el
   tono y la UI muestra la pantalla de solicitud de ayuda. **No exige
   confirmación táctil**: la app recibe el evento de inmediato.
3. **Ayuda manual** (botón «Pedir ayuda» → `AXT_EVT_MANUAL_HELP`): misma ruta
   inmediata que la voz.
4. **Eventos de la app**: `GuardianMonitorService` recibe los eventos del
   dispositivo, los persiste en el registro local y ejecuta el flujo de
   alertas existente (llamadas/avisos a contactos de confianza).

Una alerta activa (`s_alert_active`) impide que una caída y una voz simultáneas
generen dos alertas.

## Arranque (`main.c`)

1. `axt_storage` / ajustes en NVS.
2. `axt_board`: I²C, expansor, ADC de batería y RTC.
3. `axt_display` + `axt_touch`: panel SPD2010 412 × 412 y LVGL.
4. `axt_motion`: QMI8658 y calibración inicial del giroscopio (150 muestras).
5. `axt_max30102`: configuración y verificación de registros.
6. `axt_audio`: micrófono y altavoz.
7. `axt_voice`: carga de Alkove Spot desde la partición `voice_model`.
8. `axt_events` sobre SPIFFS.
9. `axt_ble`: anuncia `axtarget watch`.
10. `axt_net`: solo inicia Wi-Fi si hay credenciales guardadas; sin credenciales
    deja la radio apagada y mantiene BLE y monitoreo local.
11. `axt_ui`: construye las vistas R01–R20 de Figma y la pantalla de ajuste de
    hora; muestra `R01` y el reposo con reloj.
12. `axt_app`: inicia las tareas de sensores y voz.

Si el MAX30102, el QMI8658 o el modelo de voz no están disponibles, el arranque
continúa y el estado se refleja en la UI y en los bits de `STATUS`.

## Almacenamiento

- **NVS**: ajustes (brillo, volumen, detección de voz/caídas, umbral, zona
  horaria), token de API, credenciales Wi-Fi, contador de caídas.
- **SPIFFS** (`storage`): CSV `id,tipo,epoch_s,confianza,pico_mg,giro,acked`.
- **Partición `voice_model`** (3 MiB en `0x510000`): pesos `spot-q4.mcu`.

## Límites conocidos

- Anillo de 64 eventos en RAM; el historial completo está en el CSV y en
  `GET /api/v1/stats`.
- No hay `deep sleep`: la pantalla se apaga por inactividad (reposo), pero el
  monitoreo sigue activo.
- La hora depende del RTC PCF85063A y se ajusta por BLE (`TIME`) o desde la
  pantalla de hora.
- La placa no expone el estado de carga: el bit `AXT_STATUS_CHARGING` queda a 0.
- El modelo de voz reconoce «ayuda», «necesito ayuda», «auxilio», «me siento mal»
  y «necesito asistencia», con compuerta de nivel/ruido; una detección aceptada
  dispara la misma alerta que una caída. La precisión real depende de la
  validación con personas y ruido de campo.
- Las lecturas de BPM y SpO₂ son experimentales, no certificadas.
