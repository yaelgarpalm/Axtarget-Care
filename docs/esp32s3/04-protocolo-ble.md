# Protocolo BLE

Implementación: `components/axt_ble/` (NimBLE). Todos los enteros van en
**little-endian**. El nombre anunciado es `axtarget watch`.

## Compatibilidad

El dispositivo expone **dos servicios**:

1. **Heredado** — mismos UUID y mismo formato que el UNO Q. La app actual puede
   seguir leyendo pulso, SpO₂ y contador de caídas sin cambios.
2. **Extendido** — estado completo, eventos con fecha, acuse de recibo,
   configuración, hora, comandos, información y red.

El paquete de anuncio principal lleva el nombre `axtarget watch`; la respuesta
de escaneo lleva el UUID del servicio heredado `6b9f0001-…` (ambos no caben
juntos en 31 bytes). La app busca sin filtro de UUID y acepta el dispositivo
por su nombre (o por el UUID heredado si aún no llega el nombre).

## Seguridad

- Emparejamiento con bonding, LE Secure Connections, `NoInputNoOutput`
  (sin PIN), sin protección MITM.
- Las escrituras exigen enlace cifrado (`WRITE_ENC`); el `INFO` y el `NET`
  exigen cifrado para lectura (`READ_ENC`).
- El firmware inicia la seguridad al conectar; si el teléfono no empareja, las
  escrituras devuelven `Insufficient Encryption`.
- MTU preferido 247 bytes.

## Servicio heredado

Base: `6b9f0001-6e2a-4f72-a11d-545a696e6461`

| Característica | UUID | Propiedades | Formato |
|---|---|---|---|
| Pulso | `6b9f0002-…` | read, notify | `uint16` LE (BPM) |
| SpO₂ | `6b9f0003-…` | read, notify | `uint8` (%) |
| Caídas | `6b9f0004-…` | read, notify | `uint32` LE (contador acumulado) |

## Servicio extendido

Base: `6b9f0010-6e2a-4f72-a11d-545a696e6461`

| Característica | UUID | Propiedades | Longitud | Cadencia |
|---|---|---|---|---|
| STATUS | `6b9f0011-…` | read, notify | 20 B | 1 s |
| VITALS | `6b9f0012-…` | read, notify | 12 B | 2 s |
| EVENTS | `6b9f0013-…` | notify | 16 B | por evento |
| ACK | `6b9f0014-…` | write (cifrado) | 4 B | a demanda |
| CONFIG | `6b9f0015-…` | read, write (cifrado) | 16 B | a demanda |
| TIME | `6b9f0016-…` | write (cifrado) | 8 B | a demanda |
| COMMAND | `6b9f0017-…` | write (cifrado) | 1 B | a demanda |
| INFO | `6b9f0018-…` | read (cifrado) | texto | a demanda |
| NET | `6b9f0019-…` | read, write (cifrado) | texto | a demanda |

### STATUS — 20 bytes

| Offset | Tipo | Campo |
|---|---|---|
| 0 | u8 | versión mayor del firmware |
| 1 | u8 | versión menor |
| 2 | u8 | parche |
| 3 | u8 | `flags` (ver abajo) |
| 4 | u8 | batería (%) |
| 5 | u16 | batería (mV) |
| 7 | u8 | `device_state` |
| 8 | u8 | calidad de la lectura (%) |
| 9 | u32 | uptime (s) |
| 13 | u32 | contador de caídas |
| 17 | 3 B | reservado (0) |

`flags`:

| Bit | Significado |
|---|---|
| 0 | monitoreo activo |
| 1 | detección de caídas activada |
| 2 | detección de voz activada |
| 3 | MAX30102 respondiendo |
| 4 | IMU respondiendo |
| 5 | cargando (no implementado: la placa no expone el estado) |
| 6 | enlace cifrado |
| 7 | modelo de voz cargado (Alkove Spot desde la partición `voice_model`) |

`device_state`: `0` inactivo, `1` monitoreando, `2` alerta por caída,
`3` alerta por ayuda, `4` error.

### VITALS — 12 bytes

| Offset | Tipo | Campo |
|---|---|---|
| 0 | u16 | BPM |
| 2 | u8 | SpO₂ (%) — 0 si no es válida |
| 3 | u8 | calidad (%) |
| 4 | u8 | `flags`: bit0 dedo presente, bit1 lectura válida, bit2 saturada |
| 5 | u8 | reservado |
| 6 | u32 | hora del evento (epoch, s) |

### EVENTS — 16 bytes (notify)

| Offset | Tipo | Campo |
|---|---|---|
| 0 | u8 | tipo de evento |
| 1 | u8 | `flags`: bit0 confirmado por el usuario |
| 2 | u32 | id del evento (creciente) |
| 6 | u32 | hora (epoch, s) |
| 10 | u16 | confianza 0…1000 |
| 12 | u16 | pico de aceleración (mg) |
| 14 | u8 | cambio de postura (grados) |
| 15 | u8 | reservado |

Tipos: `1` caída confirmada, `2` solicitud de ayuda por voz, `3` ayuda manual,
`4` caída cancelada, `5` sistema.

La app debe reintentar el ACK hasta que lo confirme; si se desconecta antes,
los eventos siguen registrados en el dispositivo y se reenvían por
`GET /api/v1/stats` y el registro de eventos.

### ACK — 4 bytes (write)

`uint32` LE con el id del evento recibido. El dispositivo marca el evento como
confirmado y lo persiste.

### CONFIG — 16 bytes

| Offset | Tipo | Campo |
|---|---|---|
| 0 | u8 | brillo 0…100 |
| 1 | u8 | volumen 0…100 |
| 2 | u8 | `flags`: bit0 voz, bit1 caídas |
| 3 | u8 | umbral de confianza de voz (%) |
| 4 | i16 | desplazamiento de zona horaria (min) |
| 6 | 10 B | reservado |

Al escribir CONFIG el dispositivo aplica los valores, los guarda en NVS y
devuelve los mismos valores en la siguiente lectura.

### TIME — 8 bytes (write)

`uint64` LE con el epoch en **milisegundos**. El dispositivo ajusta su reloj y
el RTC.

### COMMAND — 1 byte (write)

| Valor | Comando |
|---|---|
| 1 | iniciar monitoreo |
| 2 | detener monitoreo |
| 3 | cancelar la alerta actual |
| 4 | borrar el registro de eventos |
| 5 | calibrar el giroscopio (≈4 s) |

### INFO — texto (read)

`AxTarget Care ESP32-S3-Touch-LCD-1.46`. Sirve para identificar el modelo.

### NET — texto (read) y escritura

Lectura (JSON):

```json
{"net":"<huella sha256 del certificado>","ip":"<ip de la placa>","ap":false,"token":"<32 hex>"}
```

La app usa `ip` + `token` para consultar `https://<ip>:8081/api/v1/sensor` y
`net` para fijar la huella del certificado TLS. `ap` es `false`: sin
credenciales guardadas el firmware no inicia Wi-Fi (no hay punto de acceso por
puerto) y solo queda BLE.

Escritura: `"ssid\ncontraseña"` (una sola escritura, máx. 128 bytes). Las
credenciales se guardan en NVS y **se aplican al reiniciar**.

## Secuencia recomendada para la app

1. Escanear sin filtro y aceptar el dispositivo por su nombre `axtarget watch`
   (o por el UUID heredado `6b9f0001-…` si aún no llega el nombre).
2. Conectar. Si el teléfono no tiene el vínculo, la app llama a `createBond()`
   y espera el emparejamiento «Just Works» (sin PIN); al quedar vinculado
   conecta. El firmware inicia la seguridad al conectar y confirma con el bit 6
   de `STATUS.flags` (cifrado).
3. Escribir `TIME` con la hora del teléfono (una vez por conexión).
4. Leer `CONFIG`, `STATUS`, `VITALS` y `NET` de uno en uno (Android GATT solo
   admite una operación a la vez). Con lo leído, la app envía la configuración
   guardada en el teléfono (`CONFIG`) si existe; si no, adopta la de la pulsera.
   La provisión Wi-Fi (`NET`) todavía no se expone en la interfaz.
5. Suscribirse a `STATUS`, `VITALS`, `EVENTS` (y las tres heredadas si se
   mantiene el código anterior).
6. Por cada `EVENTS`: guardar en Room/Supabase, ejecutar el flujo de alertas y
   escribir el id en `ACK`.
7. Escribir `COMMAND` 1 o 2 según el estado de monitoreo que el usuario elija.

## Integración Android

La app del repositorio conserva las funciones del UNO Q (`UnoQBleClient` sigue
como respaldo) y suma una ruta dedicada para el ESP32-S3:

- **`BleProtocol.kt`**: UUID, constantes y serialización/parseo de `STATUS`,
  `VITALS`, `EVENTS`, `ACK`, `CONFIG`, `TIME` y `NET`. Cubierto por
  `BleProtocolTest` (9 pruebas).
- **`Esp32S3BleClient.kt`**: conexión BLE dedicada al S3. Empareja la pulsera
  sola (receptor de `ACTION_BOND_STATE_CHANGED`, `createBond()` y tiempo límite
  de 20 s), reconecta si falla y lee `CONFIG`/`STATUS`/`VITALS`/`NET` de forma
  secuencial; después escribe `TIME` y avisa a la interfaz (`onConfig`,
  `onReady`). Se suscribe a `STATUS`/`VITALS`/`EVENTS` y a las tres
  características heredadas, y envía `ACK` por cada evento recibido.
- **`Esp32S3LocalAuth.kt`**: guarda por dispositivo la URL base, la huella
  TLS y el token que publica `NET`, para el polling HTTPS.
- **`MainActivity` + `GuardianMonitorService`**: tarjeta del dispositivo
  ESP32-S3 en la sección de dispositivos con estado (conectada/desconectada),
  batería, voz, caídas, última sincronización, último evento y configuración
  enviada. El botón «Conectar pulsera ESP32-S3» (y «Buscar pulsera ESP32-S3» en
  la pantalla de vinculación) activa `esp32s3_ble_enabled`; con eso el servicio
  usa `Esp32S3BleClient` y **no** abre `UnoQBleClient` en modo BLE (evita dos
  conexiones GATT). «Conectar o volver a conectar» y «Buscar de nuevo» reinician
  el cliente.
- **Configuración desde el teléfono**: la tarjeta incluye deslizadores de
  brillo, volumen y sensibilidad de voz, y conmutadores de detección de caídas
  y de voz. «Guardar y enviar a la pulsera» guarda los valores en el teléfono
  (`esp32s3_cfg_*`) y, si está conectada, escribe `CONFIG`; al reconectar se
  reenvía la configuración del teléfono. Si el teléfono no tiene una guardada,
  adopta la que lee de la pulsera.
- **Eventos**: `handleEsp32Event` recibe `FALL` (1), `VOICE_HELP` (2),
  `MANUAL_HELP` (3), `FALL_CANCELLED` (4) y `SYSTEM` (5), persiste el evento en
  el registro local (y en Supabase cuando hay red) y ejecuta el flujo de
  alertas existente. La caída abre la cuenta regresiva de 20 s en el teléfono
  y la ayuda por voz o manual dispara la alerta de inmediato; al terminar, el
  servicio envía SMS y llama a los contactos de confianza. `FALL_CANCELLED`
  cancela la cuenta regresiva. Esto funciona aunque el monitoreo del
  acelerómetro del teléfono esté apagado, siempre que la pulsera esté
  vinculada: el servicio no se detiene mientras `bracelet_connection_enabled`
  esté activo.
- **Polling HTTPS**: cuando `esp32s3_prefer_poll` está activo y hay URL base,
  huella y token guardados, `GuardianMonitorService` consulta
  `https://<ip>:8081/api/v1/sensor` y `/api/v1/stats` fijando la huella
  SHA-256 (sin desactivar la validación TLS). Los mismos valores de
  `esp32s3_base_url`/`esp32s3_fingerprint` usa `ArduinoConnectionSettings` como
  respaldo cuando no hay BLE.
- **Registro del dispositivo**: `SupabaseSyncJobService` registra el
  dispositivo `esp32s3-axtarget-care` igual que el del UNO Q.

Pendiente en Android (no implementado o no probado en teléfono):

- Exponer en la UI la provisión Wi-Fi (`NET`); el cliente ya tiene el método.
- Los comandos `COMMAND` (1 iniciar, 2 detener vigilancia, 3 cancelar alerta,
  4 borrar eventos, 5 calibrar IMU) tienen método en el cliente pero no botones
  en la interfaz.
- No hay recuperación histórica de eventos por BLE en la app: si se pierde una
  notificación `EVENTS` sin `ACK`, el evento sigue en el CSV del dispositivo y
  se obtiene por HTTPS (`/api/v1/stats`).
- Falta probar emparejamiento, reconexión, ACK, configuración desde el
  teléfono, alertas y sincronización con un teléfono físico.

Si en el futuro se cambian UUID o estructuras, hay que versionar: el campo
`version_major/minor/patch` de `STATUS` permite que la app negocie. La práctica
segura es añadir un servicio nuevo y retirar el viejo en una versión mayor del
firmware, nunca reutilizar un UUID con otro formato.

## Límites

- Una conexión BLE simultánea para comandos (el firmware admite 2 conexiones a
  nivel de NimBLE, pero solo notifica al último handle conectado).
- No hay característica de lectura del historial completo: para eso están el
  CSV en SPIFFS y `GET /api/v1/stats` por HTTPS.
- Los eventos se guardan con estado `acked`; el firmware marca el ACK y lo
  persiste inmediatamente.
