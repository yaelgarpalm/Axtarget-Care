# Instalación y configuración (ESP32-S3 + Android)

La guía detallada del firmware está en
[`firmware/esp32s3_axtarget_care/docs/esp32s3/08-instalacion.md`](../../firmware/esp32s3_axtarget_care/docs/esp32s3/08-instalacion.md).
Este documento resume el procedimiento completo verificado y lo que depende de
hardware real.

## 1. Requisitos

- **ESP-IDF 5.5** (probado con 5.5.4). La placa requiere ≥ 5.4.1; el proyecto se
  compiló y flasheó con 5.5.4.
- Python 3.10+ (el entorno de ESP-IDF sirve), Git, CMake y Ninja.
- Cable USB-C de datos. En Windows la placa aparece como *USB JTAG/serial debug
  unit* (o CH343/CP210x según el lote).
- Android: Android Studio, JDK 17+, Android SDK 36 y Gradle Wrapper 9.3.1 del
  repositorio.
- Opcional: `numpy` para las herramientas de voz heredadas y `openssl` para
  regenerar el certificado.

No se necesitan credenciales en el repositorio. `.env.local`, certificados
`.pem`, tokens y APKs no se versionan.

## 2. Compilar y flashear el firmware

```bash
cd firmware/esp32s3_axtarget_care
idf.py set-target esp32s3        # solo la primera vez
idf.py build
idf.py -p COM5 flash monitor     # Linux/macOS: /dev/ttyACM0
```

En Git Bash de Windows `idf.py` no funciona (detecta `MSYSTEM` y se detiene):
usa CMD/PowerShell o `export.bat`.

Particiones (`partitions.csv`, 16 MB):

| Partición | Tipo | Offset | Tamaño |
|---|---|---|---|
| `nvs` | datos (ajustes, token, Wi-Fi) | `0x9000` | 24 KB |
| `factory` | app | `0x10000` | 4 MB |
| `storage` | SPIFFS (eventos) | `0x410000` | 1 MB |
| `voice_model` | datos (Alkove Spot) | `0x510000` | 3 MiB |

`idf.py flash` escribe bootloader, tabla de particiones, app y `storage.bin`
(SPIFFS generado desde `data/`). **No escribe `voice_model`**: para el modelo de
voz hay que flashear los pesos explícitamente (ver
[06-modelo-voz.md](06-modelo-voz.md)):

```bash
python -m esptool --chip esp32s3 -p COM5 write_flash \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/axtarget_care_esp32s3.bin \
  0x510000 components/alkove_spot/data/spot-q4.mcu
```

No uses `erase-flash` ni flashees un `storage.bin` vacío si quieres conservar
eventos, ajustes, token y credenciales Wi-Fi. Usa `idf.py storage-flash` solo
cuando quieras reemplazar su contenido a propósito.

### Arranque esperado (monitor serie)

```
axt_board: ...
axt_storage: Registro en SPIFFS: ...
axt_net: Wi-Fi sin configurar; se mantiene BLE y el monitoreo local...
axt_display: Panel SPD2010 412x412 listo
axt_touch: Táctil listo (...)
axt_max: MAX30102 listo en 0x57 (100 Hz efectivos)   # o "sin respuesta" si no está conectado
axt_qmi: QMI8658 listo (±8 g, ±512 dps, ODR 60 Hz)
axt_voice: modelo Alkove Spot espanol cargado ...
axt_ble: Anunciando como "axtarget watch"
axt_app: tareas iniciadas
```

Si el MAX30102, el QMI8658 o el modelo de voz faltan, el arranque continúa con
el resto de funciones.

## 3. Wi-Fi (opcional)

- **Sin credenciales guardadas**, el firmware no inicia Wi-Fi (no crea punto de
  acceso) y conserva BLE y el monitoreo local.
- Para configurar la red: vincula el reloj por BLE y escribe `"ssid\ncontraseña"`
  en la característica `NET` (el cliente Android `Esp32S3BleClient` ya tiene el
  método, aunque la UI todavía no lo expone; puede hacerse con nRF Connect).
  Las credenciales se guardan en NVS y se aplican **al reiniciar**.
- Con Wi-Fi conectado, la API HTTPS local queda en `https://<ip>:8081` con las
  mismas rutas del UNO Q (`/health`, `/api/v1/sensor`, `/api/v1/stats`), token
  Bearer propio y certificado autofirmado cuya huella SHA-256 se publica en
  `NET`. mDNS: `axtarget-care.local`.

## 4. Modelo de voz

Alkove Spot `esphome-v0.1.0` (Apache-2.0) en
`components/alkove_spot/data/spot-q4.mcu` (2 860 168 B, partición `voice_model`).
Reconoce «ayuda», «necesito ayuda», «auxilio», «me siento mal» y «necesito
asistencia», con compuerta de nivel/ruido, intervalo de 8 s y disparo
inmediato de la misma alerta que una caída. En placa se validó con PCM de
16 kHz (5 frases) y con el micrófono real frente al altavoz interno (alerta
tipo 2 iniciada); la precisión con personas y ruido reales no está validada. Detalle y procedimiento en [06-modelo-voz.md](06-modelo-voz.md).

## 5. App Android

```bash
export ANDROID_HOME=<ruta-del-SDK>
./gradlew.bat :app:testDebugUnitTest
./gradlew.bat :app:assembleDebug
```

APK: `app/build/outputs/apk/debug/app-debug.apk`.

En la app:

1. Abre la sección de dispositivos y pulsa **Conectar pulsera ESP32-S3** (o
   **Buscar pulsera ESP32-S3** en la pantalla de vinculación).
2. La app crea el vínculo sola. Si Android muestra una solicitud de
   emparejamiento, acéptala (sin PIN).
3. La app lee `CONFIG`/`STATUS`/`VITALS`/`NET` de uno en uno, escribe la hora
   (`TIME`), se suscribe a `STATUS`, `VITALS`, `EVENTS` y a las características
   heredadas, y confirma cada evento con `ACK`.
4. En la misma tarjeta, ajusta brillo, volumen, sensibilidad de voz y si se
   detectan caídas y palabras de ayuda, y pulsa **Guardar y enviar a la
   pulsera**. Los valores se guardan en el teléfono y se reenvían al conectar.
5. Una caída recibida por Bluetooth abre la cuenta regresiva de 20 s en el
   teléfono; la voz o la ayuda manual disparan la alerta al instante. Después
   se envían SMS y llamadas a los contactos de confianza, aunque el monitoreo
   del acelerómetro del teléfono esté apagado.
6. Con URL base, huella y token presentes, el polling HTTPS se usa como respaldo
   del BLE.
7. La app conserva intacto el flujo del Arduino UNO Q; si `esp32s3_ble_enabled`
   no está activo, se comporta como antes.

Protocolo e integración en [04-protocolo-ble.md](04-protocolo-ble.md).

## 6. Regenerar el certificado

```bash
bash tools/certs/gen_cert.sh components/axt_net/certs
idf.py build flash
```

Al cambiar el certificado cambia la huella: hay que volver a leer `NET` y
actualizarla en la app.

## 7. Problemas frecuentes

| Síntoma | Causa probable | Solución |
|---|---|---|
| `idf.py` no hace nada | variable `MSYSTEM` (Git Bash) | usa CMD/PowerShell o `export.bat` |
| No aparece el puerto | cable solo de carga o controlador | cable de datos y driver USB |
| Pantalla negra | retroiluminación o reset por EXIO | revisa `axt_display`/`axt_touch` en el log |
| Táctil sin respuesta | SPD2010 no arrancó de BIOS a CPU | revisa los mensajes `axt_touch` |
| `MAX30102 no responde` | cableado o alimentación | 3V3, GND, SDA=GPIO11, SCL=GPIO10; ACK en `0x57` |
| Caídas falsas al dejar la pulsera | umbrales sin calibrar en personas | ajusta `axt_fall_default_config()` tras la campaña física |
| Voz no carga | partición `voice_model` ausente o pesos incompatibles | flashea tabla, app y `spot-q4.mcu`; revisa `axt_voice` por serial |
| La app no ve el dispositivo | filtro por nombre | filtra por el UUID heredado `6b9f0001-…` |
| TLS falla en la app | huella desactualizada | vuelve a leer `NET` y actualiza la huella |

## 8. Volver al Arduino UNO Q

El firmware del UNO Q sigue en `arduino/AxTargetUnoQPulsera/` y la app conserva
`UnoQBleClient` como respaldo; no hay que desinstalar ni migrar datos para
volver a él.
