<p align="center">
  <img src="docs/assets/axtarget-care.svg" alt="Logotipo de AxTarget Care" width="128">
</p>

<h1 align="center">AxTarget Care</h1>

<p align="center">Monitoreo de posibles caídas y coordinación del cuidado en Android.</p>

AxTarget Care ayuda a la persona protegida a avisar a sus contactos si necesita ayuda. También permite a un cuidador consultar los eventos, la ubicación y los datos de salud que la persona decida compartir.

## Capturas de la aplicación

<p align="center">
  <img src="docs/screenshots/bienvenida.png" alt="Pantalla de bienvenida con el logotipo de AxTarget Care" width="235">
  <img src="docs/screenshots/resumen.png" alt="Resumen de la persona protegida con monitoreo, salud y ayuda" width="235">
  <img src="docs/screenshots/zonas-seguras.png" alt="Pantalla de Zonas seguras con cartografía OpenStreetMap y ubicación de prueba" width="235">
</p>

De izquierda a derecha, bienvenida, resumen y zonas seguras. Capturas de Android con datos de prueba.

## Modos de uso

| Modo | Qué permite hacer |
| --- | --- |
| **Persona protegida** | Activar el monitoreo, pedir ayuda, administrar contactos y zonas seguras, consultar lecturas de la pulsera y registrar medicamentos. |
| **Cuidador o familiar** | Vincularse por QR o código y consultar la información que autorice la persona vinculada. |
| **Cámara independiente** | Usar un teléfono como cámara de detección local y compartir los eventos autorizados con la persona vinculada. El video permanece en el dispositivo. |

## Funciones principales

- **Alertas de caída.** Ante una posible caída, una cuenta regresiva de 20 segundos permite cancelar el aviso. Si vence o se solicita ayuda, la app intenta contactar por SMS y llamada según los permisos, la SIM y la cobertura disponibles.
- **Ubicación y zonas seguras.** Al abrir el mapa, la app busca la ubicación del teléfono si cuenta con permiso. La cartografía es de OpenStreetMap y las rutas dentro de la app usan OSRM. Desde las indicaciones se puede abrir Google Maps para iniciar la navegación allí.
- **Pulsera y salud.** La app recibe lecturas válidas de pulso y SpO₂ de la pulsera Arduino UNO Q vinculada por Bluetooth LE. El nombre que anuncia la pulsera al emparejarse es `Tzinda`.
- **Medicamentos.** El registro admite principio activo, concentración, forma, vía, cantidad por toma, instrucciones de ingesta y existencias. Puedes guardar los datos disponibles aunque falten la dosis o el horario; los recordatorios se activan por separado cuando defines una pauta. Una receta agrupa varios medicamentos y conserva su diagnóstico, médico, fecha, vigencia y notas.
- **Primer ingreso.** La bienvenida y el tutorial se adaptan al modo seleccionado. Al iniciar sesión, Android solicita los permisos correspondientes a ese modo.

## Compilar y probar

La aplicación está escrita en Kotlin. El proyecto usa el SDK 36 para compilar y admite teléfonos con Android 7.0 (API 24) o posterior. Abre la raíz del repositorio en Android Studio o ejecuta el siguiente comando en Windows.

```powershell
.\gradlew.bat :app:assembleDebug
```

El APK de depuración queda en `app/build/outputs/apk/debug/app-debug.apk`. Este comando ejecuta las pruebas unitarias y compila una variante aislada de las cuentas remotas.

```powershell
.\gradlew.bat -PtzindaAudit=true :app:testDebugUnitTest :app:assembleDebug
```

### Configuración de Supabase

Para activar el inicio de sesión, la sincronización y los vínculos entre teléfonos, copia [`.env.example`](.env.example) a `.env.local` y configura `TZINDA_SUPABASE_URL`, `TZINDA_SUPABASE_PUBLISHABLE_KEY` y `TZINDA_SUPABASE_REDIRECT_URL`. La aplicación Android utiliza la clave publicable. Las claves privadas, incluida `service_role`, se configuran en el servidor. [Guía de Supabase](docs/supabase-backend.md) · [Migraciones](supabase/migrations)

**Continuar con Google** muestra el selector de cuentas nativo de Android y guarda la sesión de forma segura con Supabase Auth. Desde **Ajustes → Cerrar sesión** puedes volver a la pantalla de acceso y entrar o crear una cuenta. [Configurar Google](docs/supabase-backend.md#inicio-de-sesión-con-google-en-android)

El escáner de medicamentos usa el reconocimiento de texto de ML Kit incluido en Android. La lectura de fotos de envases y recetas, incluida una corrección local de exposición y contraste cuando la imagen está oscura, se hace en el teléfono y permite revisar cada resultado antes de guardarlo. Las imágenes no se envían a un servicio de OCR. Los registros y metadatos de recetas pueden sincronizarse con Supabase; el archivo adjunto de la receta permanece solo en el teléfono.

### Pulsera Arduino UNO Q

El repositorio incluye el firmware Bluetooth LE y una integración local de pruebas mediante Wi-Fi con HTTPS, huella del certificado y token. [Proyectos para Arduino App Lab](arduino/) · [Paquetes del proyecto](outputs/)

## Estado y alcance

La detección de caídas es experimental y puede omitir caídas o generar falsas alarmas. Ante una emergencia, utiliza los servicios de emergencia de tu localidad. La validación de SMS y llamadas, del vínculo entre teléfonos y de la pulsera requiere dispositivos físicos. [Resultados de auditorías anteriores](docs/auditoria/README.md)
