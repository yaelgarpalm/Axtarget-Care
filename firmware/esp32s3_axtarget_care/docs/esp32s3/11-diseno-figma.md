# Adaptación del diseño de Figma al reloj

Referencia: página **«03 · Tzinda · Reloj circular»**, archivo AxTarget Care
[Protección y cuidados | iOS + Android](https://www.figma.com/design/ExirG6S3SEqep5r1V88hlJ/Axtarget-Care%C2%B7-Protecci%C3%B3n-y-cuidados-%7C-iOS---Android?node-id=0-1).
El frame de hardware indica 412 × 412 px, recorte circular, texto dentro de
R184 y controles dentro de R196.

La interfaz LVGL aplica el mismo lenguaje visual: fondo negro, superficies
carbón, texto claro, acciones azules, alertas rojas y estados correctos verdes.
La acción principal mide 76 px. Los indicadores superiores se colocaron cerca
del centro para que no se pierdan en las esquinas del panel circular.

| Frame | Vista LVGL implementada |
|---|---|
| R01 Inicio | Reloj TZINDA, fecha y hora, estado de protección, accesos circulares a Pulso y Ayuda |
| R02 Menú | Cuadrícula de cuatro accesos: Protección, Pulso, Voz y Ajustes |
| R03 Frecuencia cardíaca | Lectura grande, SpO₂ y acción «Medir ahora» |
| R04 Midiendo pulso | Instrucción para colocar el dedo |
| R05 Sin lectura | Estado del sensor y reintento |
| R06 Protección activa | Monitoreo, caídas, eventos y calibración |
| R07 Protección pausada | Estado pausado y acción para reanudar |
| R08 Posible caída | Cuenta regresiva de 20 s, cancelar y enviar ahora |
| R09 Pedir ayuda | Mantener pulsado 2 s para solicitar ayuda |
| R10 Avisando al teléfono | Estado de envío y paso al resultado |
| R11 Teléfono notificado | Confirmación visual cuando hay conexión BLE |
| R12 Sin conexión | Reintento de la solicitud |
| R13 Mensaje de voz | Entrada al flujo de nota local |
| R14 Grabando nota | Temporizador y estado de grabación |
| R15 Nota lista | Vista de nota lista y controles visuales |
| R16 Ajustes y conexión | Menú de conexión, sonido, brillo y bloqueo |
| R17 Vincular reloj | Estado BLE/Wi-Fi e identificación del reloj |
| R18 Sonido | Volumen, umbral de voz y prueba de tono |
| R19 Brillo | Brillo configurable y botones de ajuste |
| R20 Bloqueo | Pantalla tenue con hora y toque para despertar tras 1 min sin actividad |
| Extra · Ajustar hora | Botones ±1 h y ±1 min; la app sincroniza fecha/hora al conectar por BLE |

Las 20 vistas de Figma se construyen al iniciar LVGL; se agrega una pantalla de ajustes de hora. La telemetría y los temporizadores
no cambian la pantalla por su cuenta: la medición conserva R04 hasta pulsar
«Ver resultados» y la solicitud de ayuda conserva R10 hasta pulsar «Ver
resultado». El resultado de ayuda comprueba el estado BLE antes de mostrar R11
o R12. R13–R15 son vistas de interfaz: grabación y reproducción de notas
todavía no están conectadas a almacenamiento de audio. El modelo de detección
de voz está cargado para reconocer «ayuda», «necesito ayuda», «auxilio», «me
siento mal» y «necesito asistencia»; la detección de caídas usa el QMI8658. El MAX30102 queda pendiente de conexión
física; R03/R04/R05 siguen navegables mientras se instala el cableado. El
reposo se activa a los 60 s de inactividad con brillo tenue y despierta con un toque.
La comprobación visual final debe hacerse en la pantalla física circular: el
emulador del host no reproduce el recorte, brillo ni densidad del panel.
