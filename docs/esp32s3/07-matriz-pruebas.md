# Pruebas y validación

Última ejecución de pruebas automatizadas: **2 de enero de 2027**.
Distingue lo comprobado por compilación o prueba en PC de lo observado en la
placa física (COM5) y de lo que sigue pendiente en hardware.

## Resumen de ejecución

| Prueba | Entorno | Resultado | Notas |
|---|---|---|---|
| Compilación del firmware | ESP-IDF v5.5.4, Windows | **OK** | `idf.py build`; binario de app `0x22bc60` bytes (2 276 448 B), 46 % libre; flasheado con `idf.py -p COM5 app-flash` |
| Pruebas host del firmware | PC, gcc (w64devkit) | **73 comprobaciones, 0 fallos** | `falldet` 15, `voice` heredado 19, `voice_gate` 20, `ble_proto` 19 |
| Autotest de la herramienta de voz heredada | PC, Python | **OK** | `train_voice_model.py --selftest`; no evalúa Alkove Spot |
| Pruebas unitarias Android | Gradle / JVM | **149 pruebas: 149 pasan** | `BleProtocolTest` 9/9, `CaregiverAlertPolicyTest` 2/2, `FallSequenceDetectorTest` 4/4; `MedicationLabelParserTest` 23/23 (3 pruebas actualizadas al modelo actual) |
| APK debug Android | Gradle | **BUILD SUCCESSFUL** | `app-debug.apk` (136 294 696 B) con configuración local; no se instaló en un teléfono |
| APK release Android 2.1.20 | Gradle | **BUILD SUCCESSFUL** | `app-release.apk` (124 020 386 B, SHA-256 `a99bd16a4205147eba275d1b60975d7868eb416c6a70a4c1e1bfd3d039ddffb9`); publicado como `AxTarget-Care-2.1.20.apk` en GitHub Releases; no se instaló en un teléfono |
| APK release Android 2.1.21 | Gradle | **BUILD SUCCESSFUL** | `app-release.apk` (124 020 386 B, SHA-256 `9a40c0128c9e3872774660e853ee0a450338dd3d587b1454967ec12beb18b2d2`); versión 2.1.21 (versionCode 25), publicada como `AxTarget-Care-2.1.21.apk` en GitHub Releases; no se instaló en un teléfono |
| APK release Android 2.1.22 | Gradle | **BUILD SUCCESSFUL** | `app-release.apk` (124 020 386 B, SHA-256 `063b7d3b940ec3a32f6f4e140db5642caa20579584a6b8008d6cf5b6e5a86f30`); versión 2.1.22 (versionCode 26): la app reconoce la pulsera ESP32-S3 conectada por sincronización reciente de estado (antes solo aceptaba «conectada por Bluetooth» del UNO Q y mostraba «Sin conexión» aun vinculada); publicada como `AxTarget-Care-2.1.22.apk` en GitHub Releases; no se instaló en un teléfono |
| APK release Android 2.1.23 | Gradle | **BUILD SUCCESSFUL** | `app-release.apk` (124 020 478 B, SHA-256 `11bc208b4a85984b3a5700e69d9f2f8e0c1cd530fc38f559514fdb74ef7715ad`); versión 2.1.23 (versionCode 27): integra la pull request #1 (avisos al cuidador con la app cerrada, llamada o SMS sin exigir ambos, cámara con posposición de acostarse despacio y zona de descanso, firma de publicación opcional, órbita animada en la app y la web) y `:app:testDebugUnitTest` 149/149; publicada como `AxTarget-Care-2.1.23.apk` en GitHub Releases; no se instaló en un teléfono |
| Modelo Alkove Spot | verificación de archivos | **OK** | `spot-q4.mcu` 2 860 168 B, SHA-256 `6f7f52a2…c9687e`; librería `libalkove_spot_esp.a` SHA-256 `02ad0de8…32c21` |

## Pruebas host (`test/host`)

No requieren ESP-IDF ni placa. Compilan los módulos portables:

- `test_falldet.c` (15 comprobaciones): caída completa confirmada, impacto
  directo, golpe sin caída libre con postura igual (descartada), movimiento
  durante la quietud (descartada), giro continuo sin cambio de postura
  (descartada), ausencia de impacto dentro de la ventana, reinicio y referencia
  de postura. Son **señales sintéticas**, no caídas reales.
- `test_voice.c` (19): pipeline MFCC/modelo/votación heredado del prototipo;
  se conserva para regresión de las herramientas, pero el firmware usa Alkove
  Spot.
- `test_voice_gate.c` (20): compuerta de decisión (score contra umbral efectivo,
  margen de sensibilidad, nivel mínimo y relación con el fondo, intervalo de
  8 s y disparo inmediato con una sola detección, incluso con score apenas
  sobre el umbral o con sensibilidad del 82 %).
- `test_ble.c` (19): serialización/parseo de los paquetes heredados y
  extendidos (STATUS, VITALS, EVENTS, ACK, CONFIG, TIME, COMMAND, NET).

## Pruebas Android

- `BleProtocolTest` (9 pruebas): parseo de `STATUS`, `VITALS`, `EVENTS`,
  `CONFIG` y `NET`, construcción de paquetes `CONFIG`, `TIME`, `ACK` y
  credenciales de red, con longitudes y valores little-endian.
- `:app:testDebugUnitTest`: 143 pruebas, 140 correctas. Los 3 fallos de
  `MedicationLabelParserTest` ya existían antes de esta integración y no se
  tocaron.
- `:app:assembleDebug`: compila el APK con la app del repositorio más la
  integración ESP32-S3 (`BleProtocol`, `Esp32S3BleClient`, `Esp32S3LocalAuth`,
  tarjeta de dispositivo, eventos y polling HTTPS).
- No se ejecutaron pruebas instrumentadas ni en teléfono físico.

## Pruebas en la placa física (COM5, registros previos)

Estas observaciones provienen del monitor serie de la placa durante las
sesiones de flasheo y arranque documentadas en
[10-diagnostico-reinicios.md](10-diagnostico-reinicios.md):

| Ítem | Resultado observado | Estado |
|---|---|---|
| Flasheo | `idf.py -p COM5 flash` correcto | OK |
| Arranque estable | > 60 s sin reinicios en la observación serial | OK |
| Pantalla SPD2010 412 × 412 | Inicializa y dibuja | OK (sin revisión visual completa de las 20 vistas) |
| Táctil SPD2010 | Inicializa | Pendiente de prueba táctil guiada |
| QMI8658 | Inicializa (±8 g, ±512 dps, ODR 60 Hz) y calibra | OK; falta campaña de caídas reales |
| MAX30102 | **No respondía** (`0x57` sin ACK) en la prueba | Pendiente de conectar el sensor y verificar Part ID `0x15` |
| Audio (micrófono/altavoz) | Inicializa; tono interno de 1 kHz captado por el micrófono (~17 000 RMS, con recorte) y voz TTS reproducida por el altavoz integrado captada por el micrófono | OK en prueba acústica interna; pendiente con personas |
| Modelo de voz Alkove Spot | Cargado desde `voice_model`; PCM de 16 kHz con las 5 frases (6 eventos, mejor score 0,001); micrófono real con «ayuda» por el altavoz interno: detectada −1,710 con umbral efectivo −1,830 (82 %) y `alerta iniciada: tipo 2, confianza 831` (misma `start_alert` que las caídas); se canceló a los 4,5 s sin toque real | Motor, 5 frases y alerta de voz OK en placa; **sin validación con personas ni ruido real**; la falsa activación previa no se reprodujo ni se revalidó en campo; revisar la cancelación sin toque durante el tono |
| BLE | Anuncia `axtarget watch` y empareja | OK en placa (COM5): `axt_ble: Anunciando como "axtarget watch"` (nombre en el paquete de anuncio principal, UUID heredado en la respuesta de escaneo; la app busca sin filtro de UUID y acepta por nombre). Con el teléfono del usuario intentando vincular, el firmware corregido mostró `axt_ble: Teléfono conectado (handle 1)` y `axt_ble: Enlace cifrado: sí`; el fallo «se queda en Vinculando…» era que faltaba `ble_store_config_init()` y el emparejamiento no podía guardar claves. El teléfono quedó vinculado y cifrado; la app 2.1.22 corrige la detección del vínculo ESP32-S3 (mostraba «Sin conexión» aunque estuviera conectada). Pendiente confirmar en pantalla el estado, la configuración, los eventos/ACK y las alertas |

## Matriz de pruebas por área

| Área | Prueba hecha | Tipo | Resultado |
|---|---|---|---|
| 1. Pantalla | `idf.py build` + arranque en COM5 (panel SPD2010 y LVGL) | Hardware | Inicializa; falta revisión visual de R01–R20 |
| 2. Táctil | Inicialización en COM5 | Hardware | Inicializa; falta pulsar cada botón |
| 3. MAX30102 | Inicialización en COM5; `test_falldet` no aplica | Hardware | Sin lectura: sensor no conectado; pendiente |
| 4. QMI8658 | Inicialización, lectura y calibración en COM5 | Hardware | OK en init; lecturas reales pendientes de registro |
| 5. Algoritmo de caídas | `test_falldet` (15 comprobaciones, señales sintéticas) | Unitario | Pasa; faltan caídas reales y falsos positivos (ADL) |
| 6. Clasificación de voz | Compilación; `test_voice_gate` (20); `test_voice` heredado; en placa: 5 frases con PCM de 16 kHz, captura del micrófono y «ayuda» por el altavoz interno con alerta tipo 2 iniciada | Compilación + hardware + unitario | Motor, 5 frases, compuerta y alerta evaluados en placa; precisión con personas/ruido **no medida** |
| 7. BLE | `test_ble` (19) en host; anuncio en COM5 | Unitario + hardware | Anuncio OK; sin prueba con teléfono |
| 8. Wi-Fi / HTTPS | Revisión de código y compilación; sin credenciales en la placa de prueba | — | Pendiente de configurar red y probar `curl` |
| 9. Batería | Revisión del ADC/calibración; sin medida con multímetro | — | Pendiente de medición |
| 10. Eventos en Android | `BleProtocolTest` 9/9; compilación de la app | Unitario | Pasa; pendiente recepción real en teléfono, alerta con llamadas y CONFIG por BLE |
| 11. Supabase | Sin cambios en backend; compilación Android | — | Pendiente de prueba con cuenta y red |
| 12. Alertas | Flujo de alertas existente invocado desde `GuardianMonitorService`; compilación | Código + compilación | Pendiente de prueba extremo a extremo |

## Pruebas de falsos positivos y negativos

| Caso | Cómo se probó | Resultado |
|---|---|---|
| Caída válida (libre + impacto + quietud + cambio de postura) | `test_falldet` sintético | Confirma caída |
| Impacto directo sin caída libre | `test_falldet` sintético | Confirma si hay quietud y cambio de postura |
| Golpe/golpe fuerte con postura igual (falso positivo) | `test_falldet` sintético | Descartado por postura |
| Movimiento tras impacto (falso positivo) | `test_falldet` sintético | Descartado por movimiento |
| Giro continuo sin cambio de postura (equipo en mano) | `test_falldet` sintético | Descartado por movimiento (giroscopio) |
| Caída libre sin impacto (falso positivo) | `test_falldet` sintético | Vuelve a normal sin evento |
| Voz de emergencia real (personas) | No probada en campo | **Pendiente** |
| Frases con voz TTS (5 frases) | PCM de 16 kHz al motor en la placa + grabación del micrófono con la voz por el altavoz integrado | 5 frases detectadas con PCM; «ayuda» detectada por el motor en la captura (Python −1,02…−1,46; ESP −1,710) e inició la alerta tipo 2 |
| TTS del PC hacia el micrófono | Reproducción en el PC y captura de 6 s del micrófono | Sin voz en la captura: el audio del PC no llegó al micrófono en ese montaje |
| Conversación normal / ruido ambiental (falso positivo de voz) | No medida con personas ni ruido real; se observó 1 falsa activación previa con umbrales anteriores | **Pendiente** |

## Lo que no está validado

- Las 20 vistas de Figma y el reposo **no se revisaron visualmente** en el reloj
  físico tras el último cambio de interfaz.
- No hay campaña de caídas controladas ni de actividades diarias.
- No hay medición de precisión de voz (sensibilidad, falsos positivos por hora)
  con hablantes reales, distancias y ruido. Solo se probó con voz TTS y el
  altavoz integrado; en ese montaje la detección disparó la alerta tipo 2, que
  se canceló a los 4,5 s sin toque real: hay que comprobar si el tono produce
  un toque fantasma en «Estoy bien» (también aplicaría a las caídas).
- No hay prueba de extremo a extremo con teléfono Android emparejado: eventos,
  ACK, hora, configuración desde el teléfono, alertas, sincronización Supabase
  ni aviso a contactos. El APK debug compilado no se instaló ni se abrió en un
  teléfono en esta revisión.
- No hay prueba con Wi-Fi, mDNS, HTTPS con huella, ni medición de autonomía o
  de carga de batería.
- La placa no expone el estado de carga del cargador; no se probó la gestión
  energética en reposo real.
