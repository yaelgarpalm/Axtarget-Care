<p align="center">
  <img src="docs/assets/axtarget-care.svg" alt="Logotipo de AxTarget Care" width="128">
</p>

<h1 align="center">AxTarget Care</h1>

<p align="center"><strong>Monitoreo de posibles caídas, alertas y coordinación del cuidado desde Android.</strong></p>

<p align="center">
  <a href="https://github.com/yaelgarpalm/Axtarget-Care/releases/latest">Descargar última versión</a> ·
  <a href="https://axtarget-care.vercel.app/">Sitio del proyecto</a> ·
  <a href="https://axtarget-care.vercel.app/privacidad">Privacidad</a> ·
  <a href="https://axtarget-care.vercel.app/terminos">Condiciones</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Android-7.0%2B-3DDC84?logo=android&logoColor=white" alt="Android 7.0 o posterior">
  <img src="https://img.shields.io/badge/Kotlin-App-7F52FF?logo=kotlin&logoColor=white" alt="Aplicación Kotlin">
  <img src="https://img.shields.io/badge/OCR-local%20y%20sin%20conexi%C3%B3n-0A57C8" alt="OCR local">
  <img src="https://img.shields.io/badge/Estado-experimental-F2A900" alt="Estado experimental">
</p>

AxTarget Care es una aplicación Android para que una persona pueda activar el monitoreo, solicitar apoyo y compartir con personas cuidadoras la información que decida. Incluye mapas y zonas seguras, consulta de lecturas de salud, administración de medicamentos y lectura local de recetas y envases.

La aplicación es experimental. Sus detecciones y comunicaciones pueden fallar; no sustituye la atención médica ni los servicios de emergencia.

## Contenido

- [Capturas](#capturas)
- [Funciones](#funciones)
- [Modos de uso](#modos-de-uso)
- [Privacidad y funcionamiento sin conexión](#privacidad-y-funcionamiento-sin-conexión)
- [Requisitos](#requisitos)
- [Compilar y ejecutar](#compilar-y-ejecutar)
- [Configurar la autenticación y la sincronización](#configurar-la-autenticación-y-la-sincronización)
- [Pulsera ESP32-S3-Touch-LCD-1.46](#pulsera-esp32-s3-touch-lcd-146)
- [Estructura del proyecto](#estructura-del-proyecto)
- [Validación y límites conocidos](#validación-y-límites-conocidos)
- [Descargas](#descargas)
- [Contacto](#contacto)

## Capturas

<p align="center">
  <img src="docs/screenshots/bienvenida.png" alt="Bienvenida de AxTarget Care" width="235">
  <img src="docs/screenshots/resumen.png" alt="Resumen con monitoreo, salud y acceso a ayuda" width="235">
  <img src="docs/screenshots/zonas-seguras.png" alt="Mapa de zonas seguras con OpenStreetMap" width="235">
</p>

Las imágenes muestran pantallas Android con datos de prueba. La ubicación que aparece en las capturas no representa una ubicación real de una persona.

## Funciones

### Alertas y monitoreo

- La persona puede activar o detener el monitoreo desde la aplicación.
- Ante una posible caída, se muestra una cuenta regresiva de 20 segundos para cancelar el aviso o pedir ayuda.
- La app puede intentar iniciar una llamada o preparar un SMS a contactos de confianza. El resultado depende de los permisos concedidos, la SIM, la cobertura y el comportamiento del teléfono; la app no puede garantizar que un mensaje se entregue o que una llamada sea contestada.
- Los eventos y el estado técnico de los intentos se conservan para su consulta.
- El monitoreo necesita contactos y al menos uno de los permisos de SMS o de llamadas. Sin SMS solo se llama y no se envía la ubicación.

### Ubicación, mapas y zonas seguras

- La aplicación solicita el permiso de ubicación cuando la función elegida lo necesita.
- La cartografía en la app utiliza OpenStreetMap. Las rutas se consultan con OSRM.
- El botón de indicaciones puede abrir Google Maps para que la persona revise la ruta e inicie la navegación en esa aplicación.
- Las zonas seguras permiten configurar y consultar lugares alrededor de la persona. La disponibilidad de la posición en vivo depende del permiso, el monitoreo activo, el proveedor de ubicación y la conexión.

### Cuidadores y cámara

- La persona protegida puede vincular a un cuidador mediante QR o un código.
- El cuidador consulta los datos que la persona haya autorizado y mientras el vínculo siga activo.
- El modo de cámara procesa la detección en el teléfono. El video no se transmite como parte de la sincronización de eventos.
- Una caída rápida desde una postura erguida avisa tras 2 segundos. Una postura baja alcanzada despacio espera 15 segundos. Con «Hay cama o sillón a la vista» activado, acostarse despacio no avisa, y un desmayo lento tampoco.
- La cámara solo vigila con la app abierta; la pantalla se mantiene encendida mientras detecta.
- El cuidador recibe avisos de posibles caídas y peticiones de ayuda con la app cerrada. La app consulta los eventos cada 30 segundos desde un servicio visible; Android puede retrasarlo con el teléfono en reposo, por lo que no sustituye los SMS ni las llamadas. No son notificaciones push.

### Salud y pulsera

- La sección de salud presenta lecturas disponibles de frecuencia cardíaca y SpO₂.
- La conexión con la pulsera Arduino UNO Q utiliza Bluetooth LE. Las lecturas físicas requieren una pulsera compatible, encendida y dentro del alcance.
- También se puede conectar la pulsera **ESP32-S3-Touch-LCD-1.46**: pulso y SpO₂ con MAX30102, detección de caídas con QMI8658, solicitud de ayuda por voz en español, pantalla táctil propia y Wi-Fi opcional. Ver [Pulsera ESP32-S3-Touch-LCD-1.46](#pulsera-esp32-s3-touch-lcd-146).

### Medicamentos y OCR local

- El formulario permite guardar los datos disponibles de cada medicamento: nombre, principio activo, concentración, forma farmacéutica, vía, cantidad por toma, instrucciones de ingesta y existencias.
- Los campos de dosis y pauta pueden completarse después. Los recordatorios se habilitan cuando se define una pauta válida.
- Una receta puede agrupar varios medicamentos e incluir diagnóstico o título, médico, fecha de emisión, vigencia y notas generales.
- El lector procesa fotos de cajas, frascos y recetas en el teléfono con ML Kit. En imágenes oscuras puede ajustar exposición y contraste antes de analizar el texto.
- La lectura es una propuesta editable: revisa los nombres, concentraciones, dosis e indicaciones frente al envase o la receta antes de guardar. El OCR puede omitir o interpretar mal texto.
- Las fotos del escaneo y los adjuntos de recetas permanecen en el dispositivo. Los datos que confirmes pueden sincronizarse con Supabase si inicias sesión.

## Modos de uso

| Modo | Uso |
| --- | --- |
| **Persona protegida** | Monitoreo, solicitud de ayuda, contactos, zonas seguras, salud y medicamentos. |
| **Cuidador o familiar** | Vincularse con una persona y consultar los datos que esta comparta. |
| **Cámara independiente** | Ejecutar la detección local de movimiento desde un segundo teléfono y compartir los eventos autorizados. |

Después de iniciar sesión, la app presenta una configuración inicial de permisos acorde con el rol y las funciones disponibles en el teléfono. Puedes omitirla; si falta un permiso, la función correspondiente puede volver a solicitarlo cuando la abras. La disponibilidad final depende de Android y del dispositivo.

## Privacidad y funcionamiento sin conexión

AxTarget Care mantiene en el teléfono las funciones locales que no requieren cuenta o red. El inicio de sesión, los vínculos entre teléfonos y la sincronización requieren conexión y configuración de Supabase.

- El OCR de medicamentos se ejecuta localmente; la foto no se envía a Supabase ni a un proveedor de OCR.
- El video de la cámara y los adjuntos de recetas no se sincronizan.
- La ubicación se comparte en vivo únicamente con permiso, sesión y monitoreo activo; al detener el monitoreo o retirar el permiso, la app elimina la coordenada remota.
- La información de medicamentos permanece privada para la persona propietaria hasta que autorice compartirla con un cuidador vinculado.
- No introduzcas claves privadas en el código ni en el APK. La clave publicable de Supabase para Android no reemplaza las reglas RLS de la base.

Consulta la [política de privacidad](https://axtarget-care.vercel.app/privacidad) y las [condiciones del servicio](https://axtarget-care.vercel.app/terminos). Para detalles técnicos de los datos sincronizados, autenticación y permisos, revisa la [guía del backend](docs/supabase-backend.md).

## Requisitos

- Android Studio con soporte para el Android Gradle Plugin usado por el proyecto.
- Android SDK 36 para compilar.
- JDK 17 o posterior compatible con el Gradle Wrapper 9.3.1.
- Para usar el APK: teléfono Android 7.0 (API 24) o posterior.
- Para probar inicio de sesión y sincronización: configuración de Supabase y Google.
- Para probar Bluetooth, llamadas, SMS, cámara y ubicación en tiempo real: teléfono y hardware compatibles.

### Firma de publicación

Crea `keystore.properties` en la raíz (excluido de Git), o define las mismas claves como variables de entorno:

    AXTARGET_KEYSTORE_FILE=axtarget-release.jks
    AXTARGET_KEYSTORE_PASSWORD=...
    AXTARGET_KEY_ALIAS=axtarget
    AXTARGET_KEY_PASSWORD=...

Sin ellas, `release` conserva la firma de depuración. El inicio de sesión con Google necesita registrar la huella SHA-1 del certificado nuevo.

La app fija Java 17 como destino de compilación. El SDK y el JDK de compilación no cambian la versión mínima del teléfono.

## Compilar y ejecutar

Clona el repositorio y abre su carpeta raíz en Android Studio:

    git clone https://github.com/yaelgarpalm/Axtarget-Care.git
    cd Axtarget-Care

Para compilar una versión de depuración en Windows:

    .\gradlew.bat :app:assembleDebug

El archivo APK se genera en:

    app/build/outputs/apk/debug/app-debug.apk

Para ejecutar las pruebas unitarias y compilar la variante aislada de auditoría:

    .\gradlew.bat -PaxtargetAudit=true :app:testDebugUnitTest :app:assembleDebug

La variante de auditoría usa un identificador de paquete separado y no necesita las credenciales remotas de la app normal. Las pruebas unitarias no verifican permisos ni el comportamiento de hardware real.

Esta edición usa el identificador Android `com.axtarget.care`. Android la instala por separado de instalaciones anteriores y no copia automáticamente los datos locales ni la sesión; los registros sincronizados se recuperan al iniciar sesión con la misma cuenta de Supabase.

## Configurar la autenticación y la sincronización

1. Copia <code>.env.example</code> a <code>.env.local</code> en la raíz del repositorio. Gradle lee ese archivo local, que está excluido de Git.
2. Define <code>AXTARGET_SUPABASE_URL</code>, <code>AXTARGET_SUPABASE_PUBLISHABLE_KEY</code> y <code>AXTARGET_SUPABASE_REDIRECT_URL</code>. También puedes definirlos como variables de entorno durante la compilación.
3. Para iniciar sesión con Google en Android, define <code>AXTARGET_GOOGLE_WEB_CLIENT_ID</code> y configura los clientes OAuth Web y Android en Google Auth Platform. El cliente Android debe coincidir con el nombre de paquete y la huella SHA-1 del certificado del APK que se instala.
4. Configura el proveedor Google en Supabase Auth y registra el callback y el esquema de redirección indicados en la [guía de Supabase](docs/supabase-backend.md#inicio-de-sesión-con-google-en-android). La app intenta Credential Manager y, si el proveedor nativo falla, abre automáticamente el flujo OAuth de Supabase en el navegador.

Nunca agregues <code>.env.local</code>, claves privadas de OAuth, <code>service_role</code> ni credenciales de proveedores a GitHub. Las migraciones de <code>supabase/migrations/</code> deben revisarse contra el estado del proyecto de destino antes de aplicarlas. Consulta la [guía de Supabase](docs/supabase-backend.md) para instrucciones y el estado conocido del esquema.

## Pulsera ESP32-S3-Touch-LCD-1.46

El firmware `firmware/esp32s3_axtarget_care/` migra la pulsera del Arduino UNO Q a la placa Waveshare ESP32-S3-Touch-LCD-1.46 (ESP-IDF 5.5, LVGL 8.3, NimBLE). Se anuncia por Bluetooth como **`axtarget watch`** (nombre en el paquete de anuncio principal; el UUID heredado va en la respuesta de escaneo). Conserva el servicio BLE heredado `6b9f0001…` y añade un servicio extendido `6b9f0010…` con estado, constantes vitales, eventos con acuse, configuración, hora, comandos y red.

<p align="center">
  <img src="docs/esp32s3/arquitectura.png" alt="Arquitectura del firmware ESP32-S3 y su integración con la app Android" width="900">
</p>

Funciones implementadas en el firmware:

- **MAX30102** en el bus I²C compartido (0x57): pulso, SpO₂, calidad de señal y detección de dedo.
- **QMI8658** (0x6B): detección de caídas por caída libre → impacto → quietud → cambio de postura, con calibración de giroscopio, alerta visual y acústica y cuenta regresiva de 20 s cancelable en la pantalla.
- **Voz local**: Alkove Spot `esphome-v0.1.0` español preentrenado (Apache-2.0) embebido en la partición `voice_model`; reconoce «ayuda», «necesito ayuda», «auxilio», «me siento mal» y «necesito asistencia» sin Internet, con umbral configurable, compuerta de nivel/ruido y activación inmediata sin toque. La precisión real con personas y ruido de campo aún no se ha medido. Ver [modelo de voz](docs/esp32s3/06-modelo-voz.md).
- **Pantalla táctil LVGL** de 412×412 con las 20 vistas de Figma (R01–R20), ajuste de hora y reposo, con la identidad visual de AxTarget Care.
- **BLE + Wi-Fi**: eventos en tiempo real por Bluetooth y API HTTPS local (puerto 8081) con certificado autofirmado, huella publicada por BLE y *pinning* en la app. Sin credenciales Wi-Fi la radio queda apagada y solo queda BLE con monitoreo local.
- Detección local de caídas y alertas sin Internet; Wi-Fi y sincronización son opcionales.
- **Emparejamiento BLE**: la pulsera anuncia `axtarget watch` y empareja con enlace cifrado (NimBLE guarda las claves con `ble_store_config_init()` y reintenta si hay un vínculo antiguo).

La app Android mantiene intacto el flujo del UNO Q (`UnoQBleClient` como respaldo) y suma `BleProtocol`, `Esp32S3BleClient` y `Esp32S3LocalAuth`: tarjeta de dispositivo ESP32-S3, hora por BLE (`TIME`), confirmación de eventos (`ACK`), `NET` y polling HTTPS. La ruta ESP32-S3 se activa al pulsar «Conectar pulsera ESP32-S3» en la sección de dispositivos o «Buscar pulsera ESP32-S3» en la pantalla de vinculación. La app escanea sin filtro de UUID, acepta el nombre `axtarget watch` (o `AxTarget S3`) y empareja con enlace cifrado; con la ruta activa, el servicio no abre una segunda conexión GATT con el UNO Q. Desde la versión 2.1.22 la app reconoce el vínculo ESP32-S3 cuando la pulsera sincroniza estado en los últimos 15 s. Documentación:

| Documento | Contenido |
| --- | --- |
| [Auditoría](docs/esp32s3/01-auditoria.md) | Estado del UNO Q, hardware verificado y hallazgos |
| [Plan de migración](docs/esp32s3/02-plan-migracion.md) | Decisiones, fases y riesgos |
| [Matriz de equivalencias](docs/esp32s3/03-matriz-equivalencias.md) | Qué se conserva, se mejora o no se migra |
| [Protocolo BLE](docs/esp32s3/04-protocolo-ble.md) | UUID, paquetes, flujos y pruebas con nRF Connect |
| [Instalación y configuración](docs/esp32s3/05-instalacion-configuracion.md) | Compilación, flasheo, Wi-Fi, HTTPS y calibración |
| [Modelo de voz](docs/esp32s3/06-modelo-voz.md) | Dataset, entrenamiento, exportación y límites |
| [Matriz de pruebas](docs/esp32s3/07-matriz-pruebas.md) | Pruebas unitarias, compilación y pendientes de hardware |
| [Herramientas y flasheo](docs/esp32s3/08-herramientas-y-flasheo.md) | Dependencias, drivers, Google, compilación y flasheo paso a paso |
| [Conexión de dispositivos](docs/diagramas/conexion-dispositivos.png) | Diagrama visual de Android, UNO Q, ESP32-S3, sensores, Wi-Fi y Supabase |
| [Arquitectura IA/ML](docs/diagramas/ia-ml-axtarget-care.png) | Procesamiento local de vitales, caídas, voz, OCR y sincronización |

Compilación rápida:

    cd firmware/esp32s3_axtarget_care
    idf.py build
    idf.py -p /dev/ttyACM0 flash monitor

## Estructura del proyecto

| Ruta | Contenido |
| --- | --- |
| <code>app/src/main/java/com/axtarget/care/</code> | Interfaz Android, monitoreo, ubicación, autenticación, sincronización y módulos de salud y medicamentos. |
| <code>app/src/main/assets/</code> | Modelos y recursos locales usados por la app, incluida la detección visual. |
| <code>app/src/test/</code> | Pruebas unitarias de políticas y lectura de medicamentos. |
| <code>firmware/esp32s3_axtarget_care/</code> | Firmware ESP-IDF de la pulsera ESP32-S3: sensores, voz, LVGL, BLE y HTTPS. |
| <code>tools/</code> | Entrenamiento del modelo de voz, certificados y conversión de recursos. |
| <code>supabase/migrations/</code> | Cambios de esquema y políticas de acceso. |
| <code>supabase/functions/</code> | Funciones de backend y utilidades relacionadas. |
| <code>arduino/</code> | Proyectos y firmware de integración con Arduino UNO Q. |
| <code>web/</code> | Sitio del proyecto, política de privacidad y condiciones. |
| <code>docs/</code> | Guías, capturas, informes y notas técnicas. |

## Validación y límites conocidos

El APK de la última versión está preparado para instalación manual y validación en teléfono. La versión distribuida en esta etapa usa la firma de depuración del proyecto; por eso no es un paquete firmado para Google Play. Si pruebas Google Sign-In, el cliente OAuth de Android debe incluir la huella SHA-1 correspondiente a esa firma.

La validación completa requiere un dispositivo físico para permisos, cámara, ubicación, Bluetooth BLE, llamadas y SMS. La detección de caídas y el OCR pueden producir falsos positivos o resultados incompletos. Confirma cualquier dato de salud o medicamento con su fuente original; la app no prescribe ni modifica tratamientos.

El firmware ESP32-S3 se ha validado por compilación (`idf.py build` con ESP-IDF 5.5.4) y con pruebas de host (73 comprobaciones: detector de caídas 15, pipeline de voz heredado 19, compuerta de voz 20, protocolo BLE 19). La app Android pasa `:app:testDebugUnitTest` (149 de 149, incluida `BleProtocolTest` 9/9) y compila con `:app:assembleDebug` (`app-debug.apk` 136 294 696 B) y `:app:assembleRelease` (`app-release.apk` 124 020 478 B, versión 2.1.23). La app empareja la pulsera ESP32-S3 sola, envía la configuración de brillo/volumen/voz/caídas desde el teléfono por BLE y convierte las caídas recibidas en la cuenta regresiva de 20 s y llamadas/SMS a los contactos; esto último aún no se probó en un teléfono físico. En placa (COM5) se observaron flasheo, arranque estable, inicialización de pantalla, táctil, QMI8658, audio, carga de Alkove Spot y anuncio BLE «axtarget watch» (confirmado en el arranque por COM5 con el firmware actual: `axt_ble: Anunciando como "axtarget watch"`; el nombre va en el paquete de anuncio principal y el UUID heredado en la respuesta de escaneo; la app busca sin filtro de UUID y acepta por nombre); con el teléfono del usuario intentando vincular, el firmware actual mostró `axt_ble: Teléfono conectado (handle 1)` y `axt_ble: Enlace cifrado: sí` tras añadir `ble_store_config_init()` (antes faltaba y el emparejamiento se quedaba en «Vinculando…»); el teléfono quedó vinculado y la app 2.1.22 corrige la detección del vínculo ESP32-S3 (mostraba «Sin conexión» aunque estuviera conectada); falta confirmar en pantalla el estado, la configuración, los eventos/ACK y las alertas. En pruebas acústicas internas, el motor reconoció las cinco frases con PCM de 16 kHz y, con el altavoz integrado reproduciendo «ayuda» y el micrófono real captándola, la detección inició la misma alerta que una caída (`alerta iniciada: tipo 2`, pantalla «¿Estás bien?», cuenta de 20 s, tono y aviso BLE); esa alerta se canceló a los 4,5 s sin toque real, pendiente de revisar. La versión 2.1.23 añade avisos al cuidador con la app cerrada, la posposición de acostarse despacio en la cámara, la firma de publicación opcional y la órbita animada; estas novedades solo se validaron por compilación y pruebas unitarias, no en teléfono físico. Las pruebas pendientes están en la [matriz de pruebas](docs/esp32s3/07-matriz-pruebas.md): MAX30102 conectado, recorrido táctil de R01–R20, caídas reales, voz con personas y ruido reales, teléfono Android extremo a extremo, Wi-Fi/HTTPS y batería.

## Descargas

- [Descargar APK de la última versión](https://github.com/yaelgarpalm/Axtarget-Care/releases/latest)
- [Verificar el SHA-256 del APK](SHA256SUMS.txt)
- [Ver todas las versiones](https://github.com/yaelgarpalm/Axtarget-Care/releases)
- [Ver el proyecto en Vercel](https://axtarget-care.vercel.app/)

## Contacto

Para consultas del proyecto y privacidad: [yaelgarpalm@gmail.com](mailto:yaelgarpalm@gmail.com).
