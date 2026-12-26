# Instalación y configuración

## Requisitos

- **ESP-IDF 5.5** con soporte para `esp32s3` (probado con 5.5.4).
- Python 3.10+ (el entorno de ESP-IDF sirve).
- Controlador USB de la placa (ESP32-S3 usa USB nativo; en Windows aparece como
  *USB JTAG/serial debug unit*).
- Para el modelo de voz: `numpy` (`python -m pip install numpy`).
- Para regenerar el certificado: `openssl` en el `PATH`.

## Compilar

```bash
cd firmware/esp32s3_axtarget_care
idf.py set-target esp32s3        # solo la primera vez; ya hay sdkconfig.defaults
idf.py build
```

`components/axt_net/CMakeLists.txt` genera el certificado autofirmado la
primera vez si faltan `certs/servercert.pem` y `certs/prkey.pem`. Los `.pem`
**no se versionan**: cada unidad debe tener el suyo porque la app fija su
huella.

### Si compilas desde Git Bash en Windows

`idf.py` imprime *«MSys/Mingw is no longer supported»* y **no hace nada**
cuando detecta la variable `MSYSTEM`. Usa el *ESP-IDF PowerShell/CMD* o
`export.bat`, o elimina la variable antes de invocarlo. En Git Bash `env -u
MSYSTEM` no basta; lánzalo desde un proceso que no herede la variable.

## Flashear

```bash
idf.py -p COM5 flash monitor     # Windows
idf.py -p /dev/ttyACM0 flash monitor   # Linux/macOS
```

Particiones (`partitions.csv`, 16 MB): `nvs` 24 KB, `factory` 4 MB,
`storage` SPIFFS 1 MB en `0x410000`.

En el arranque deben aparecer, en este orden aproximado:

```
axt_board: ...
axt_storage: Registro en SPIFFS: ...
axt_net: token de API configurado (32 caracteres), huella <sha256>
axt_display: Panel SPD2010 412x412 listo
axt_touch: Táctil listo (estado ...)
axt_max: MAX30102 listo en 0x57 (100 Hz efectivos)
axt_qmi: QMI8658 listo (±8 g, ±512 dps, ODR 60 Hz)
axt_voice: modelo Alkove Spot español cargado (con partición y pesos presentes)
axt_ble: Anunciando como "axtarget watch"
axt_app: tareas iniciadas
```

Si el MAX30102 o el QMI8658 no responden, el arranque continúa y el aviso queda
en el log: no es un fallo fatal.

## Modelo de voz

El modelo preentrenado ocupa la partición `voice_model` (3 MiB en `0x510000`). La instalación inicial escribe tabla de particiones, app y pesos; usa los comandos y precaución para conservar `storage` en [06-modelo-voz.md](06-modelo-voz.md).

## Wi-Fi

Wi-Fi es opcional. Con credenciales guardadas, el dispositivo inicia como
estación y reintenta cada 5 s si pierde la conexión. Sin credenciales, deja la
radio Wi-Fi apagada para conservar memoria de BLE y del monitoreo.

Para configurar la red, vincula el dispositivo por BLE y escribe en la
característica **NET** el texto `"ssid\ncontraseña"` (una sola escritura desde
la app); después reinicia. Las credenciales se guardan en NVS.

La partición `storage` contiene el historial de eventos. `idf.py flash` y
`idf.py app-flash` no la reescriben. Solo usa `idf.py storage-flash` cuando
quieras reemplazar deliberadamente su contenido (por ejemplo, instalar un
modelo de voz nuevo).

Con mDNS activo, el equipo responde como `axtarget-care.local` en la red local.

## API local

Misma API que el UNO Q, en `https://<ip>:8081`:

| Ruta | Método | Autenticación |
|---|---|---|
| `/` | GET | no |
| `/health` | GET | no |
| `/api/v1/sensor` | GET | `Authorization: Bearer <token>` |
| `/api/v1/sensor` | POST | `Authorization: Bearer <token>` |
| `/api/v1/stats` | GET | `Authorization: Bearer <token>` |

El token de 32 caracteres se genera la primera vez y se puede leer por la
característica **NET** (JSON con `token`) o en la pantalla de configuración.
Nunca está en el repositorio.

```bash
curl -k -H "Authorization: Bearer $TOKEN" https://192.168.4.1:8081/api/v1/sensor
curl -k -H "Authorization: Bearer $TOKEN" https://192.168.4.1:8081/api/v1/stats
```

`-k` es necesario porque el certificado es autofirmado. La app fija la huella
SHA-256 que publica el dispositivo en lugar de desactivar la validación.

## Emparejar con la app

1. Abre la app, ve a la sección de dispositivos y pulsa **Conectar pulsera
   ESP32-S3** (o busca `axtarget watch` / el UUID heredado `6b9f0001-…`).
2. Acepta el emparejamiento (no hay PIN).
3. `Esp32S3BleClient` escribe la hora (`TIME`), lee `STATUS`/`VITALS`/`CONFIG`/
   `INFO`/`NET`, se suscribe a `STATUS`/`VITALS`/`EVENTS` y a las tres
   características heredadas, y confirma cada evento con `ACK`.

Protocolo completo e integración Android en
[03-protocolo-ble.md](03-protocolo-ble.md).

## Regenerar el certificado

```bash
bash tools/certs/gen_cert.sh components/axt_net/certs
idf.py build flash
```

Cambiar el certificado cambia la huella: la app debe volver a emparejarse y
aceptar la nueva. Hazlo solo en una unidad conocida.

## Problemas frecuentes

| Síntoma | Causa probable | Solución |
|---|---|---|
| `idf.py` no hace nada | variable `MSYSTEM` (Git Bash) | usa CMD/PowerShell o el `export.bat` de ESP-IDF |
| No aparece el puerto | cable solo de carga o controlador | usa un cable de datos e instala los drivers |
| Pantalla negra | retroiluminación o reset por EXIO | revisa `axt_board`/`axt_touch` en el log; EXIO2 debe liberar el reset |
| Táctil sin respuesta | el SPD2010 no arrancó de BIOS a CPU | el driver envía la secuencia de arranque; revisa los mensajes `axt_touch` |
| `MAX30102 no responde` | cableado o alimentación | 3V3, GND, SDA=GPIO11, SCL=GPIO10; `i2cdetect` debe ver `0x57` |
| Caídas falsas al dejar la pulsera | umbrales sin calibrar | ajusta `axt_fall_default_config()` tras la campaña de pruebas |
| Modelo de voz no cargado | partición `voice_model` ausente o pesos incompatibles | flashea tabla, app y `spot-q4.mcu`; comprueba `axt_voice` por serial |
| La app no ve el dispositivo | filtro por nombre | filtra por el UUID heredado `6b9f0001-…` |
| `TLS` falla en la app | huella desactualizada | vuelve a leer `NET` y actualiza la huella |

## Volver al Arduino UNO Q

El firmware del UNO Q sigue en `arduino/AxTargetUnoQPulsera/` y el dispositivo
ESP32-S3 mantiene el servicio BLE heredado y la API HTTP, así que la app puede
seguir hablando con cualquiera de los dos sin ramas nuevas.
