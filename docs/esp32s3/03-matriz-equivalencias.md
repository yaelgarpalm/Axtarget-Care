# Equivalencias UNO Q ↔ ESP32-S3 y riesgos

Alcance: la comparación se hizo contra `arduino/AxTargetUnoQPulsera/` presente
en el repositorio (`sketch/sketch.ino`, `sketch/caida.h`, `python/main.py`) y
contra el firmware `firmware/esp32s3_axtarget_care/`.

## Matriz de equivalencias

| Función del UNO Q | Dónde estaba | Implementación en ESP32-S3 | Estado |
|---|---|---|---|
| Lectura BPM | `sketch.ino` (bloques MAX30102) | `components/axt_max30102` — mismo procesamiento: promedio ×4, 400 sps, detección de picos con envolvente, mediana de IBI | Migrado; pendiente prueba física del sensor |
| Estimación de SpO₂ | `sketch.ino` | `axt_max30102.c` — razón de razones, 2 s por ventana, 3 ventanas válidas | Migrado; experimental |
| Detección de dedo / saturación / calidad | `sketch.ino` | `axt_max30102.c` — umbrales de IR, `saturated`, heurística de calidad | Migrado |
| Códigos de error del sensor | `sketch.ino` | `axt_max_err_t`, mismos valores 0–7 | Migrado |
| Detección de caídas con MPU6050 | `sketch/caida.h` | `components/axt_falldet` con QMI8658: libre → impacto (o impacto directo) → asentar → quietud → postura 3D, con giroscopio | Migrado y ampliado; umbrales sin validar en campaña física |
| Umbrales de caída | `caida.h` | `axt_fall_default_config()`: 600 mg libre, 1800 mg impacto, 2500 mg impacto directo, 500 ms asentar, 1200 ms quietud, 800 mg rango, 20° y 80 dps de giro | Ajustados; sin validar con personas |
| Lecturas periódicas de sensores | bucle de Arduino | `axt_app` (núcleo 1, 20/40 ms) con FreeRTOS | Reescrito |
| Servicio BLE | bridge + `python/main.py` | `components/axt_ble` (NimBLE) con servicio heredado idéntico + servicio extendido | Migrado |
| Características BLE de pulso, SpO₂ y caídas | servicio original | Mismos UUID `6b9f0001`–`6b9f0004` y mismos formatos | Compatible |
| App Android | conexión UNO Q (`UnoQBleClient`) | `UnoQBleClient` como respaldo + `Esp32S3BleClient`/`BleProtocol` para ESP32-S3 (tarjeta propia, eventos, ACK, hora, NET y polling HTTPS) | Integrado; pendiente prueba en teléfono |
| Almacenamiento local | Linux del UNO Q | NVS (ajustes) + SPIFFS (CSV de eventos, anillo de 64) | Reemplazado |
| Servidor HTTP local | `python/main.py` | `axt_net.c` con `esp_https_server`, mismas rutas y JSON | Compatible; pendiente prueba con Wi-Fi |
| Autenticación por token Bearer | `python/main.py` | Token de 32 hex en NVS, comparación en tiempo constante | Migrado |
| Certificado TLS + huella | fijación de huella en la app | Certificado autofirmado generado en la compilación, huella publicada por `NET` | Migrado |
| Wi-Fi | red del entorno Linux | STA opcional; sin credenciales la radio queda apagada (sin AP por defecto); credenciales por BLE `NET` y reinicio | Nuevo comportamiento |
| Alerta acústica | (no existía en la placa) | `axt_audio_alert()` por PCM5101 + amplificador | **Nuevo** |
| Pantalla e interacción | (no existía) | `axt_ui` LVGL 8.3, vistas R01–R20 de Figma y ajuste de hora, 412 × 412 circular | **Nuevo**; falta revisión visual en placa |
| Detección de voz | (no existía) | `axt_voice` + Alkove Spot español preentrenado (local, sin Internet); «ayuda», «necesito ayuda», «auxilio», «me siento mal», «necesito asistencia»; compuerta de nivel/ruido y disparo inmediato de la alerta igual que una caída | **Nuevo**; validado en placa con PCM y alerta tipo 2; precisión con personas sin medir |
| Hora y fecha | reloj del Linux del UNO Q | RTC PCF85063A + ajuste por BLE `TIME` o pantalla de hora | Equivalente |
| Batería | (dependía del hardware) | ADC GPIO8 con calibración por eFuse; estado de carga no disponible | Equivalente; sin medir |
| Arduino Bridge / contenedores Docker | Linux del UNO Q | **Eliminado**: no hay bridge, ni Linux, ni Python en el dispositivo | Retirado |

## Lo que desaparece a propósito

- **Arduino Bridge**: todo el acceso a periféricos es directo por ESP-IDF.
- **Entorno Linux y contenedores**: el firmware corre sobre FreeRTOS; no hay
  `python/main.py` equivalente porque `axt_net.c` cubre la API.
- **Dependencia del teléfono para detectar**: las caídas y la voz se resuelven
  en la placa. El teléfono recibe eventos, no los genera.

## Riesgos técnicos

| Riesgo | Impacto | Mitigación |
|---|---|---|
| Umbrales de caída ajustados sin campaña física | Falsos positivos o caídas no detectadas | Campaña de caídas controladas y actividades diarias; ajustar `impacto_mg`, `impacto_directo_mg`, `quieto_rango_mg`, `giro_min_deg` |
| Precisión de voz en condiciones reales | Cinco frases cubiertas; probado en placa con PCM y voz por el altavoz interno (disparó la alerta tipo 2), sin personas ni ruido reales | Probar con distintos hablantes, distancias y ruido antes de depender de las alertas; la compuerta exige nivel sobre el fondo y una detección dispara la alerta con 20 s para cancelar; ajustar sensibilidad si hace falta |
| Cobertura limitada de frases | Solo se reconocen cinco expresiones fijas; el habla espontánea no se interpreta | Documentado en [06-modelo-voz.md](06-modelo-voz.md); el botón manual y las caídas siguen operativos |
| Dirección del QMI8658 (`0x6B`/`0x6A`) | El IMU no responde y no hay caídas | Ya respondió en `0x6B` en la prueba de COM5; el firmware registra el fallo y sigue funcionando si falta |
| Táctil SPD2010 en modo BIOS/CPU | Pantalla sin interacción | El driver envía la secuencia de arranque; inicializó en COM5, falta prueba táctil guiada |
| Bus I²C compartido con 5 dispositivos | Lecturas perdidas si una tarea monopoliza | Mutex con tiempo límite y sondeo en ráfagas de 8 muestras |
| Audio + LVGL + BLE en el núcleo 0 | Tirones de interfaz | Prioridades fijas; voz y sensores en el núcleo 1 |
| App Android sin probar en teléfono | Eventos, ACK, configuración BLE o polling HTTPS podrían fallar en la práctica | `BleProtocolTest` 9/9 y compilación OK; el cliente empareja solo y la UI envía CONFIG; falta prueba real de emparejamiento y flujo de alertas |
| Consumo | Autonomía corta con Wi-Fi + BLE + pantalla | Medir; apagar Wi-Fi sin credenciales ya es el comportamiento por defecto y se puede bajar el brillo |
| Certificado por unidad | Emparejamiento tras reflashear | Regenerar solo a propósito y volver a fijar la huella en la app |
| Evento BLE sin recuperación histórica en la app | Una desconexión justo durante el aviso puede perder la entrega | El firmware guarda el evento en CSV; `ACK` confirma recepción y el historial se consulta por HTTPS |

## Criterio de aceptación de la migración

Se puede dar por cerrada cuando, en la placa física:

1. Las 20 vistas R01–R20 y el ajuste de hora responden al táctil sin bloqueos.
2. El MAX30102 entrega BPM y SpO₂ estables en reposo y los descarta al retirar
   el dedo.
3. Diez caídas controladas generan diez eventos y veinte actividades diarias no
   generan ninguno.
4. Una petición de ayuda real («ayuda», «necesito ayuda», «auxilio», «me siento mal», «necesito asistencia») dispara la
   alerta sin tocar la pantalla, y una conversación de 10 minutos no dispara
   ninguna.
5. La app recibe pulso, SpO₂, caídas y voz por BLE, los guarda, confirma con
   `ACK` y los sincroniza con Supabase.
6. Todo lo anterior funciona con el teléfono sin Internet (excepto la
   sincronización, que es la única parte que depende de la red).
