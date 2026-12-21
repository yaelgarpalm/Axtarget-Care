# AxTarget Care · ESP32-S3-Touch-LCD-1.46

Documentación del firmware que sustituye al Arduino UNO Q como dispositivo
central de AxTarget Care.

La implementación vive en `firmware/esp32s3_axtarget_care/` y **no sustituye**
a `arduino/AxTargetUnoQPulsera/` ni a `app/`: conviven en el mismo repositorio.

| Documento | Contenido |
|---|---|
| [01-arquitectura.md](01-arquitectura.md) | Componentes, tareas, núcleos, concurrencia y arranque |
| [02-hardware.md](02-hardware.md) | Pines, bus I²C, MAX30102, audio, energía |
| [03-protocolo-ble.md](03-protocolo-ble.md) | Servicios, características, paquetes y migración de la app |
| [04-deteccion-caidas.md](04-deteccion-caidas.md) | Algoritmo migrado del UNO Q al QMI8658 |
| [05-salud-max30102.md](05-salud-max30102.md) | Frecuencia cardíaca, SpO₂, criterios de validez |
| [06-modelo-voz.md](06-modelo-voz.md) | Modelo preentrenado español, palabras y partición flash |
| [07-pruebas.md](07-pruebas.md) | Matriz de pruebas y qué se probó realmente |
| [08-instalacion.md](08-instalacion.md) | Compilación, flasheo, Wi-Fi, modelo de voz |
| [09-equivalencias.md](09-equivalencias.md) | Equivalencias UNO Q ↔ ESP32-S3 y riesgos |
| [10-diagnostico-reinicios.md](10-diagnostico-reinicios.md) | Diagnóstico de reinicios y estabilidad en placa |
| [11-diseno-figma.md](11-diseno-figma.md) | Adaptación visual al reloj circular de Figma |

## Estado real de las entregas

Esta tabla distingue el código implementado de lo que falta validar con la
placa, el teléfono o voces reales. Las pruebas de hardware previas están
registradas en [07-pruebas.md](07-pruebas.md); la nueva paleta Figma todavía
requiere revisión visual en el reloj físico.

| Entrega | Estado | Nota |
|---|---|---|
| Firmware ESP32-S3 | Compila y flasheado en COM5 | ESP-IDF 5.5.4; `idf.py build` OK (`0x22bc60` B, 46 % libre); flasheo con `app-flash`; arranque observado sin reinicios |
| Interfaz táctil LVGL (20 vistas Figma + hora) | Adaptada a R01–R20 de Figma; reposo con reloj y ajuste de hora | Área segura circular y dibujo DMA interno; falta revisión visual directa en el reloj real |
| MAX30102 (BPM, SpO₂, dedo, calidad) | Implementado | Pendiente de conexión física del sensor; el firmware lo muestra sin lectura |
| Detección de caídas con QMI8658 | Implementado | Probado con señales sintéticas en el host, no con personas |
| Detección de voz | Alkove Spot español preentrenado | «ayuda», «necesito ayuda», «auxilio», «me siento mal» y «necesito asistencia»; en placa la detección por micrófono real inició la alerta tipo 2 (como una caída); falta validación con personas y ruido |
| Modelo de IA | Spot español preentrenado (Apache-2.0) | Se mapea desde partición `voice_model`; detalles en [06-modelo-voz.md](06-modelo-voz.md) |
| Protocolo BLE | Implementado y documentado | La app sincroniza la hora al conectar, confirma eventos con `ACK` y consulta HTTPS; falta validar en un teléfono |
| App Android | Integrada (`BleProtocol`, `Esp32S3BleClient`, `Esp32S3LocalAuth`, tarjeta de dispositivo, eventos y polling HTTPS) | `:app:testDebugUnitTest` 139/142 (3 fallos preexistentes ajenos); `:app:assembleDebug` OK; falta validar en un teléfono |
| Backend / Supabase | Sin cambios | El dispositivo replica la API HTTP del UNO Q |
| Documentación e instalación | Completa | Este directorio |
| Diagrama de arquitectura | Incluido | [01-arquitectura.md](01-arquitectura.md) |
| Tabla de equivalencias | Incluida | [09-equivalencias.md](09-equivalencias.md) |
| Matriz de pruebas | Incluida | [07-pruebas.md](07-pruebas.md) |

## Aviso

Las mediciones de frecuencia cardíaca y SpO₂ son **experimentales** y no
constituyen un instrumento médico certificado. La detección de caídas y la
detección de voz son ayudas, no un sistema de emergencias garantizado.
