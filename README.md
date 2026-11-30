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

### Ubicación, mapas y zonas seguras

- La aplicación solicita el permiso de ubicación cuando la función elegida lo necesita.
- La cartografía en la app utiliza OpenStreetMap. Las rutas se consultan con OSRM.
- El botón de indicaciones puede abrir Google Maps para que la persona revise la ruta e inicie la navegación en esa aplicación.
- Las zonas seguras permiten configurar y consultar lugares alrededor de la persona. La disponibilidad de la posición en vivo depende del permiso, el monitoreo activo, el proveedor de ubicación y la conexión.

### Cuidadores y cámara

- La persona protegida puede vincular a un cuidador mediante QR o un código.
- El cuidador consulta los datos que la persona haya autorizado y mientras el vínculo siga activo.
- El modo de cámara procesa la detección en el teléfono. El video no se transmite como parte de la sincronización de eventos.

### Salud y pulsera

- La sección de salud presenta lecturas disponibles de frecuencia cardíaca y SpO₂.
- La conexión con la pulsera Arduino UNO Q utiliza Bluetooth LE. Las lecturas físicas requieren una pulsera compatible, encendida y dentro del alcance.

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
4. Configura el proveedor Google en Supabase Auth y registra el callback y el esquema de redirección indicados en la [guía de Supabase](docs/supabase-backend.md#inicio-de-sesión-con-google-en-android).

Nunca agregues <code>.env.local</code>, claves privadas de OAuth, <code>service_role</code> ni credenciales de proveedores a GitHub. Las migraciones de <code>supabase/migrations/</code> deben revisarse contra el estado del proyecto de destino antes de aplicarlas. Consulta la [guía de Supabase](docs/supabase-backend.md) para instrucciones y el estado conocido del esquema.

## Estructura del proyecto

| Ruta | Contenido |
| --- | --- |
| <code>app/src/main/java/com/axtarget/care/</code> | Interfaz Android, monitoreo, ubicación, autenticación, sincronización y módulos de salud y medicamentos. |
| <code>app/src/main/assets/</code> | Modelos y recursos locales usados por la app, incluida la detección visual. |
| <code>app/src/test/</code> | Pruebas unitarias de políticas y lectura de medicamentos. |
| <code>supabase/migrations/</code> | Cambios de esquema y políticas de acceso. |
| <code>supabase/functions/</code> | Funciones de backend y utilidades relacionadas. |
| <code>arduino/</code> | Proyectos y firmware de integración con Arduino UNO Q. |
| <code>web/</code> | Sitio del proyecto, política de privacidad y condiciones. |
| <code>docs/</code> | Guías, capturas, informes y notas técnicas. |

## Validación y límites conocidos

El APK de la última versión está preparado para instalación manual y validación en teléfono. La versión distribuida en esta etapa usa la firma de depuración del proyecto; por eso no es un paquete firmado para Google Play. Si pruebas Google Sign-In, el cliente OAuth de Android debe incluir la huella SHA-1 correspondiente a esa firma.

La validación completa requiere un dispositivo físico para permisos, cámara, ubicación, Bluetooth BLE, llamadas y SMS. La detección de caídas y el OCR pueden producir falsos positivos o resultados incompletos. Confirma cualquier dato de salud o medicamento con su fuente original; la app no prescribe ni modifica tratamientos.

## Descargas

- [Descargar APK de la última versión](https://github.com/yaelgarpalm/Axtarget-Care/releases/latest)
- [Verificar el SHA-256 del APK](SHA256SUMS.txt)
- [Ver todas las versiones](https://github.com/yaelgarpalm/Axtarget-Care/releases)
- [Ver el proyecto en Vercel](https://axtarget-care.vercel.app/)

## Contacto

Para consultas del proyecto y privacidad: [yaelgarpalm@gmail.com](mailto:yaelgarpalm@gmail.com).
