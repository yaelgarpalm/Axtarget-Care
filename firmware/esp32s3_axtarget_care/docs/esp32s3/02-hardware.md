# Hardware

## Placa

Waveshare **ESP32-S3-Touch-LCD-1.46** (ESP32-S3R8: 2 núcleos Xtensa LX7 hasta
240 MHz, 512 KB SRAM, 16 MB flash, 8 MB PSRAM OPI).

- Pantalla TFT circular 412 × 412, controlador de pantalla y táctil SPD2010.
- IMU QMI8658 (acelerómetro + giroscopio), RTC PCF85063A, expansor TCA9554PWR.
- Micrófono I²S, decodificador PCM5101, amplificador y altavoz.
- Wi-Fi 2,4 GHz y Bluetooth 5 LE, ranura TF, carga de batería Li-ion 3,7 V.

Configuración del proyecto: `CONFIG_SPIRAM_MODE_OCT`, 240 MHz, 16 MB de flash y
tabla de particiones propia (`partitions.csv`): `nvs` 24 KB, `factory` 4 MB en
`0x10000`, `storage` (SPIFFS) 1 MB en `0x410000` y `voice_model` 3 MiB en
`0x510000` para los pesos de Alkove Spot.

## Pines

Todos los pines de esta tabla están tomados de la sección *Internal Hardware
Connections* de la documentación oficial
(<https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.46>) y coinciden con los
valores de `components/axt_board/include/axt_board.h`.

| Función | Señal | GPIO / EXIO |
|---|---|---|
| I²C interno | SCL | GPIO10 (no reutilizable) |
| I²C interno | SDA | GPIO11 (no reutilizable) |
| Pantalla QSPI | SDA0 / SDA1 / SDA2 / SDA3 | GPIO46 / 45 / 42 / 41 |
| Pantalla QSPI | SCK | GPIO40 |
| Pantalla | CS | GPIO21 |
| Pantalla | TE | GPIO18 |
| Pantalla | BL (retroiluminación) | GPIO5 (LEDC) |
| Pantalla | RST | EXIO2 |
| Táctil | INT | GPIO4 |
| Táctil | RST | EXIO1 |
| IMU | INT1 / INT2 | EXIO5 / EXIO4 |
| RTC | INT | GPIO9 |
| Micrófono | WS / SCK / SD | GPIO2 / GPIO15 / GPIO39 |
| Altavoz (PCM5101) | DIN / LRCK / BCK | GPIO47 / GPIO38 / GPIO48 |
| Tarjeta TF | D0 / CMD / SCK / CS | GPIO16 / 17 / 14 / EXIO3 |
| Batería | ADC | GPIO8 = ADC1 canal 7, divisor ×3 |
| Botón de encendido | PWR | GPIO6 |
| Retención de alimentación | PWR_HOLD | GPIO7 |

Parámetros del panel: `SPI2_HOST`, modo 0, 80 MHz, comandos de 32 bits,
parámetros de 8 bits, `quad_mode`, espejo desactivado, reset por EXIO2.

> GPIO6/GPIO7 (encendido) provienen del ejemplo oficial de Waveshare, no de la
> tabla de conexiones internas; confírmalos con el esquema de tu revisión de la
> placa antes de contar con el apagado por software.

## Bus I²C

Un solo bus a 400 kHz compartido por cinco dispositivos. Todas las lecturas y
escrituras pasan por `axt_i2c_*` con mutex (`axt_i2c_lock(100)`), porque el
táctil, el IMU, el RTC y el sensor de pulso se consultan desde tareas
distintas.

| Dispositivo | Dirección | Origen de la dirección |
|---|---|---|
| TCA9554PWR (expansor) | `0x20` | Fijada por A0–A2 a nivel bajo en la placa |
| PCF85063A (RTC) | `0x51` | Fija en el datasheet |
| SPD2010 (táctil) | `0x53` | Ejemplo ESP-IDF de Waveshare |
| QMI8658 (IMU) | `0x6B` | `SA0` alto en esta placa (`0x6A` si se baja) |
| MAX30102 (externo) | `0x57` | Fija en el datasheet; no es configurable |

No hay conflicto de direcciones entre los cinco. El bus no debe alimentarse a
5 V: el MAX30102 y el resto de dispositivos son de 3,3 V.

**Verificación pendiente en la unidad física:**

```
idf.py -p <PUERTO> monitor     # y en otra terminal, con el SDK de ESP-IDF
```

o un barrido I²C con un sketch temporal. Si el QMI8658 no responde en `0x6B`,
prueba `0x6A`: algunas revisiones llevan `SA0` a nivel bajo.

## MAX30102 (sensor externo)

Es el único sensor que no viene en la placa. Se conecta al *multi-function
header*:

| MAX30102 | Placa |
|---|---|
| VIN | 3V3 |
| GND | GND |
| SDA | GPIO11 (SDA) |
| SCL | GPIO10 (SCL) |
| INT | no conectado (se lee la FIFO por sondeo) |

![Diagrama de conexión del MAX30102](max30102-conexion.svg)

Consideraciones:

- El módulo suele llevar resistencias de pull-up de 4,7 kΩ; la placa ya tiene
  las suyas en el bus interno. Con dos juegos en paralelo el bus sigue dentro
  de especificación, pero si aparecen errores de ACK con el cable largo,
  retira las del módulo.
- Cable corto (< 15 cm) y trenzado con GND; a 400 kHz un cable largo produce
  lecturas corruptas del FIFO.
- El sensor consume ~50 mA con los LED al máximo (`0x3C` en `LED1_PA` y
  `LED2_PA`); la autonomía se resiente cuando hay dedo.
- El firmware detecta dedo por el nivel de IR (> 50 000 cuentas para activar,
  < 30 000 para desactivar) y descarta lecturas saturadas (≥ 250 000).

Detalle del algoritmo en [05-salud-max30102.md](05-salud-max30102.md).

## Audio

- **Micrófono**: I²S1, 16 kHz, ranuras de 32 bits, canal derecho, `>>14` para
  pasar a 16 bits (igual que el ejemplo de Waveshare). Alimenta a `axt_voice`
  en bloques de 512 muestras (32 ms).
- **Altavoz**: I²S0 a 22 050 Hz, 16 bits, PCM5101 + amplificador. Los tonos se
  sintetizan con una tabla de seno de 64 muestras y se escriben en bloques de
  256 muestras desde una tarea dedicada.

## Energía

- ADC de batería en GPIO8 (ADC1 canal 7) con atenuación 12 dB y calibración por
  eFuse cuando está disponible. Tensión real = `mv × 3 / 0,990476`.
- El porcentaje se interpola en una tabla de descarga de Li-ion
  (3,30 V → 0 %, 3,70 V → 40 %, 4,15 V → 100 %). Es una aproximación, no un
  medidor de carga.
- El estado de carga no se lee: la placa no expone el pin del cargador al SoC,
  por lo que `AXT_STATUS_CHARGING` queda siempre a 0.

## Verificación en hardware y pendientes

Observado en la placa de prueba (COM5, ver [07-pruebas.md](07-pruebas.md)):
QMI8658 responde en `0x6B`, el panel SPD2010 inicializa y el táctil SPD2010
arranca. El MAX30102 **no respondía** en esa sesión (sensor no conectado).

Falta verificar en hardware:

1. MAX30102 conectado al header: ACK en `0x57` y Part ID `0x15`.
2. Pulsar y recorrer las 20 vistas R01–R20 con el dedo en el reloj físico.
3. Nivel de retroiluminación mínimo visible y ausencia de parpadeo con LEDC.
4. Consumo real en reposo, con pantalla encendida y con el MAX30102 activo.
5. Que el divisor y la calibración de la batería den la tensión medida con un
   multímetro en la misma unidad.
