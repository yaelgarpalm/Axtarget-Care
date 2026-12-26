# Herramientas, dependencias y flasheo de AxTarget Care

Esta guía acompaña la migración a **Waveshare ESP32-S3-Touch-LCD-1.46**. El Arduino UNO Q y su flujo Android siguen siendo compatibles; la app solo activa la conexión ESP32-S3 cuando se pulsa «Conectar pulsera ESP32-S3».

## 1. Herramientas necesarias

### Firmware ESP32-S3

- ESP-IDF **v5.5.4** (la placa requiere ≥ 5.4.1; se compiló y flasheó con 5.5.4).
- Python 3.10–3.12, Git, CMake y Ninja. CMake/Ninja quedan disponibles al ejecutar `export.sh` de ESP-IDF.
- Cable USB-C de datos; un cable de solo carga no sirve.
- Driver USB de la placa en Windows: CH343 o CP210x, según el lote. En Linux y macOS normalmente basta el driver del sistema.
- Opcional: `nRF Connect` para inspeccionar BLE y `openssl`/`curl` para comprobar HTTPS.

Dependencias descargadas por el Component Manager en la primera compilación: LVGL 8.3.x y `espressif/mdns`. Se necesita Internet solo para descargarlas; la detección de caídas, la voz local (Alkove Spot) y la interfaz no dependen de Internet durante el uso.

### App Android

- Android Studio actualizado.
- JDK 17 o posterior compatible con el Gradle Wrapper 9.3.1.
- Android SDK 36 y Build Tools instalados.
- Un teléfono Android 7.0/API 24 o posterior para probar.
- Para Google: Google Play Services actualizado en el teléfono, un proyecto OAuth de Google y un proyecto Supabase configurados.

No se necesita `google-services.json` para este proyecto: el Client ID Web entra mediante `AXTARGET_GOOGLE_WEB_CLIENT_ID` y la app no guarda secretos privados de OAuth.

## 2. Instalar ESP-IDF

### Linux/macOS

```bash
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git "$HOME/esp-idf"
cd "$HOME/esp-idf"
./install.sh esp32s3
. ./export.sh
idf.py --version
```

En cada terminal nueva:

```bash
. "$HOME/esp-idf/export.sh"
```

### Windows PowerShell

Instala Git, Python y el instalador oficial **ESP-IDF Tools Installer** seleccionando ESP-IDF v5.5.4 y el objetivo ESP32-S3. Abre después **ESP-IDF PowerShell** y verifica:

```powershell
idf.py --version
```

Si Windows no reconoce la placa, instala el driver CH343 o CP210x correspondiente y vuelve a conectar el USB.

## 3. Compilar el firmware

```bash
cd firmware/esp32s3_axtarget_care
. "$HOME/esp-idf/export.sh"       # Linux/macOS; en Windows usa ESP-IDF PowerShell
idf.py set-target esp32s3          # solo la primera vez
idf.py build
```

El modelo de voz en uso es **Alkove Spot `esphome-v0.1.0`** (español, Apache-2.0),
incluido en `components/alkove_spot/data/spot-q4.mcu` (2 860 168 B). No se copia
a `data/`: se flashea a la partición `voice_model` (0x510000, 3 MiB) como se
indica en el apartado 5. El firmware compila la librería
`components/alkove_spot/lib/libalkove_spot_esp.a` y mapea los pesos desde flash.
Reconoce «ayuda», «necesito ayuda», «auxilio», «me siento mal» y «necesito
asistencia», con compuerta de nivel/ruido y disparo inmediato de la misma
alerta que una caída; la precisión con personas y ruido de campo no está
validada. Las herramientas
`tools/voice_model/train_voice_model.py` son del prototipo MFCC heredado y no
evalúan a Alkove Spot.

## 4. Identificar el puerto USB

- Linux: `ls /dev/ttyACM* /dev/ttyUSB* 2>/dev/null`.
- macOS: `ls /dev/cu.usb*`.
- Windows PowerShell: `Get-CimInstance Win32_SerialPort | Select-Object DeviceID,Name`.

Conecta la placa directamente, no a través de un hub que solo cargue. En Linux, si aparece permiso denegado, agrega tu usuario al grupo serial y vuelve a iniciar sesión:

```bash
sudo usermod -aG dialout "$USER"
```

## 5. Flashear la placa

Con la placa conectada:

```bash
cd firmware/esp32s3_axtarget_care
. "$HOME/esp-idf/export.sh"
idf.py -p /dev/ttyACM0 flash monitor
```

Sustituye `/dev/ttyACM0` por el puerto real. En macOS usa, por ejemplo, `/dev/cu.usbmodemXXXX`; en Windows, `COM4`:

```powershell
idf.py -p COM4 flash monitor
```

`idf.py flash` escribe bootloader, tabla de particiones, aplicación y la imagen SPIFFS (`storage.bin`) generada desde `data/`. **No escribe el modelo de voz** (`voice_model` no tiene marca de datos en `partitions.csv`). Para instalar tabla, app y pesos del modelo a la vez:

```bash
python -m esptool --chip esp32s3 -p PORT write_flash \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/axtarget_care_esp32s3.bin \
  0x510000 components/alkove_spot/data/spot-q4.mcu
```

Este comando no reescribe `storage` (0x410000) ni `nvs`, así que conserva eventos, token y Wi-Fi. No flashees una imagen SPIFFS vacía ni uses `erase-flash` si quieres conservar esos datos. `idf.py flash` sigue siendo válido para actualizar el firmware cuando la tabla de particiones y el modelo no cambian.

### Modo BOOT/RESET

Si el puerto desaparece o `esptool` no entra en modo descarga:

1. Desconecta y conecta el USB.
2. Mantén presionado **BOOT**.
3. Pulsa y suelta **RESET**.
4. Suelta **BOOT** cuando aparezca el puerto serie.
5. Repite el comando de flasheo.

Para borrar completamente NVS, Wi-Fi, token HTTPS, eventos y datos persistentes antes de una prueba limpia:

```bash
idf.py -p PORT erase-flash
idf.py -p PORT flash monitor
```

Usa `erase-flash` solo cuando sea aceptable perder la configuración almacenada.

## 6. Qué verificar en el monitor

```text
idf.py -p PORT monitor
```

Debe anunciarse como `axtarget watch`, inicializarse la pantalla de 412×412, la interfaz LVGL con las vistas R01–R20, el QMI8658, el audio, el modelo `Alkove Spot espanol cargado` y el servicio BLE. Si no hay credenciales Wi-Fi aparece `Wi-Fi sin configurar; se mantiene BLE y el monitoreo local` (no hay punto de acceso por defecto). El MAX30102 no estaba conectado en la última prueba en COM5. La validación de MAX30102, táctil recorriendo las vistas, caídas reales, voz con personas, batería y consumo requiere la placa física; las pruebas host no sustituyen esas comprobaciones.

## 7. Inicio de sesión con Google en Android

La app usa primero Credential Manager con el **Client ID OAuth Web** y envía a Supabase el ID token más el nonce original. Si el proveedor nativo falla o el teléfono no tiene Credential Manager actualizado, la app abre automáticamente el flujo OAuth de Supabase en el navegador como respaldo. El callback vuelve a `com.axtarget.care://auth-callback` y se valida con PKCE.

Configura todos estos valores fuera del repositorio:

1. Google Auth Platform: cliente OAuth **Web** con el callback exacto `https://<PROYECTO>.supabase.co/auth/v1/callback`.
2. Google Auth Platform: cliente OAuth **Android** con paquete `com.axtarget.care` y la huella SHA-1 del certificado que firma el APK instalado.
3. Supabase → Authentication → Providers → Google: Client IDs en este orden: Web,Android; secreto del cliente Web en el Dashboard.
4. Supabase → URL Configuration → Redirect URLs: `com.axtarget.care://auth-callback`.
5. Entorno de compilación local: `AXTARGET_GOOGLE_WEB_CLIENT_ID=<ID_WEB>.apps.googleusercontent.com`.

El archivo JSON `client_secret_*.json` que se recibió para esta revisión declara `installed`, por lo que corresponde a una aplicación de escritorio y no es el Client ID Web requerido por este flujo. No lo copies al repositorio ni lo uses como `AXTARGET_GOOGLE_WEB_CLIENT_ID`; crea un cliente OAuth **Web application** adicional y conserva el JSON privado fuera del proyecto. El cliente Android es otro registro independiente.

Para el APK debug generado en este entorno, la huella de la clave debug es:

```text
SHA-1: 47:F0:DE:7B:81:CE:68:04:5E:B1:B0:40:D6:BF:4D:1C:6B:8C:08:BF
```

No uses esa huella para una distribución release/Google Play: registra la huella del certificado release o la que muestra Play App Signing. Obtén cualquier huella local con:

```bash
keytool -list -v -keystore ~/.android/debug.keystore \
  -alias androiddebugkey -storepass android -keypass android \
  | grep -E 'SHA1:|SHA256:'
```

El error exacto `DEVELOPER_ERROR`, una pantalla que vuelve sin sesión o un mensaje de Client ID normalmente significa paquete/huella/Client ID mal registrados. No se debe copiar un secreto privado al APK ni al ZIP.

## 8. Pruebas y límites

- `test/host`: 73 comprobaciones (falldet 15, pipeline de voz heredado 19, compuerta de voz 20, protocolo BLE 19) sobre módulos portables; sin placa.
- `idf.py build` con ESP-IDF 5.5.4: compila el firmware, no prueba sensores reales.
- `./gradlew :app:testDebugUnitTest`: 143 pruebas, 140 pasan; 3 fallos preexistentes en `MedicationLabelParserTest`. `BleProtocolTest` 9/9.
- `./gradlew :app:assembleDebug`: compila el APK de depuración.
- Observado en placa (COM5): flasheo (`app-flash`), arranque estable, pantalla, táctil (init), QMI8658, audio, carga de Alkove Spot y anuncio BLE «axtarget watch». En pruebas acústicas internas, el motor detectó las 5 frases con PCM de 16 kHz y la detección de «ayuda» con el micrófono real (voz por el altavoz integrado) inició la alerta tipo 2, igual que una caída. El TTS del PC no llegó al micrófono en ese montaje. MAX30102 sin conectar en esa prueba.
- Teléfono y placa reales: necesarios para Google, callback del navegador, BLE/ACK/eventos, táctil recorriendo R01–R20, MAX30102, caídas y voz reales, Wi-Fi/HTTPS y batería.
- El modelo de voz no está validado con personas ni con ruido real, ni es un sistema de emergencia certificado; ver [07-matriz-pruebas.md](07-matriz-pruebas.md).

Nunca incluyas `.env.local`, `local.properties`, tokens, claves privadas OAuth, certificados `.pem`/`.key`, `service_role`, APKs ni directorios `build/` en el código fuente compartido.
