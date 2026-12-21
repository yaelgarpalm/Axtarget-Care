# Frecuencia cardíaca y SpO₂ (MAX30102)

Código: `components/axt_max30102/axt_max30102.c`.

Es un port de los bloques MAX30102 de `sketch/sketch.ino` (UNO Q): se conservan
constantes, filtros y criterios de validez. Cambia el acceso al bus (I²C de
ESP-IDF con mutex) y el reloj: los tiempos se cuentan en muestras, no con
`millis()`, porque la FIFO se lee en ráfagas.

> **Aviso.** Las cifras de pulso y SpO₂ son **experimentales**. El MAX30102 es
> un sensor de prototipo, no un oxímetro médico, y este firmware no está
> certificado para diagnóstico. No debe usarse para tomar decisiones clínicas.

## Configuración del sensor

| Registro | Valor | Efecto |
|---|---|---|
| `FIFO_CFG` (0x08) | `0x5F` | promedio ×4, rollover activo, aviso a 17 muestras |
| `SPO2_CFG` (0x0A) | `0x2F` | rango 4096 nA, 400 sps, ancho de pulso 411 µs (18 bits) |
| `LED1_PA` / `LED2_PA` | `0x3C` | corriente de LED ≈ 12,5 mA |
| `MODE_CFG` (0x09) | `0x03` | SpO₂ (rojo + IR) |

Con promedio ×4 y 400 sps la cadencia efectiva es **100 muestras por segundo**;
`axt_max_poll()` se llama cada 40 ms y vacía la FIFO de 3 en 3 bytes por canal
(6 por muestra).

Tras configurar se leen de vuelta `MODE_CFG` y `SPO2_CFG` para confirmar que el
sensor aceptó la escritura; si no coinciden, el estado queda como error de
lectura en lugar de fingir que funciona.

## Detección de dedo

- IR ≥ 50 000 cuentas → se considera dedo presente y se reinicia el algoritmo.
- IR < 30 000 → se considera retirado y se limpian pulso, SpO₂ y calidad.
- IR ≥ 250 000 → lectura saturada: se descarta la ventana de SpO₂.
- Tras poner el dedo se esperan 1500 ms de estabilización antes de buscar
  latidos.

## Frecuencia cardíaca

1. Se separa la componente continua con dos medias exponenciales (α = 0,02) y
   se filtra la alterna del IR con un paso bajo de α = 0,25; se invierte el
   signo para que el pico del pulso sea positivo.
2. Detección de picos con envolvente: `env = max(sig, env × 0,995)` y umbral
   `0,5 × env`. Un latido es un cruce ascendente del umbral con envolvente
   > 30 y al menos 300 ms desde el anterior.
3. Intervalos entre latidos (IBI) válidos entre 333 y 1500 ms (40–180 bpm).
4. Filtro de mediana de 5 IBI: un intervalo a más de ±33 % de la mediana se
   rechaza; tras 3 rechazos seguidos se reinicia el buffer.
5. BPM = `60000 / mediana` cuando hay al menos 3 IBI.
6. Si pasan 3 s sin latidos se limpia todo (el dedo se movió o se retiró).

## SpO₂ por razón de razones

Cada 200 muestras (2 s) se calcula sobre la ventana:

```
ir_rms  = sqrt(mean((ir  - ir_dc)²))      red_rms = sqrt(mean((red - red_dc)²))
ir_mean = mean(ir_dc)                     red_mean = mean(red_dc)
pi      = 100 × ir_rms / ir_mean          (índice de perfusión)
R       = (red_rms / red_mean) / (ir_rms / ir_mean)
SpO₂    = 110 − 25 × R
```

La ventana es válida solo si `ir_rms > 20`, `red_rms > 20`, hay BPM, no está
saturada, `0,05 ≤ pi ≤ 20` y el resultado es ≥ 70 %.

- Suavizado exponencial: `0,7 × anterior + 0,3 × nueva`.
- Solo se publica SpO₂ tras **3 ventanas válidas consecutivas**, y cualquier
  ventana inválida lo devuelve a 0. Esto evita mostrar un 97 % de una sola
  lectura ruidosa.

Los coeficientes 110 y 25 son los del sketch original; son una aproximación
habitual para el MAX30102 y **no** una calibración contra un oxímetro de
referencia.

## Calidad de señal (0…100)

| Situación | Calidad |
|---|---|
| Sin dedo | 0 |
| Dedo pero sin pulso todavía | 20 si la envolvente > 30, si no 5 |
| Con pulso | `30 + 30 × pi + 40 × estabilidad`, recortado a 100 |

`estabilidad = 1 − |último IBI − mediana| / mediana`. Refleja regularidad del
ritmo y perfusión, no exactitud.

## Estados y errores

`axt_max_state_t` publica `bpm`, `spo2`, `finger`, `ir`, `red`, `saturated`,
`ok`, `err`, `overflow`, `quality` y `valid`.

| Código | Texto | Qué revisar |
|---|---|---|
| 0 | ok | — |
| 1 | SCL pegada en bajo | corto o sensor desconectado |
| 2 | SCL forzada en alto | otra salida en el mismo pin |
| 3 | SDA pegada en bajo | corto o SDA/SCL invertidos |
| 4 | sin ACK en 0x57 | 3V3, GND, SDA y SCL |
| 5 | Part ID distinto de 0x15 | módulo falso o mal contacto |
| 6 | comunicación inestable | cable largo, pull-ups duplicadas |
| 7 | dejó de entregar muestras | el sensor se reinició (alimentación) |

Si el sensor no responde al arrancar, el firmware sigue funcionando: la
pantalla de salud muestra «sensor sin respuesta», la app ve el bit `MAX_OK` a 0
y las caídas y la voz no se ven afectadas.

## Integración I²C

Comparte el bus a 400 kHz con el táctil, el RTC y el IMU. Todas las lecturas
pasan por el mutex del bus con un tiempo límite de 100 ms; cada sondeo vacía
hasta 8 muestras por transacción para no monopolizar el bus.

La dirección `0x57` es fija y no colisiona con `0x20`, `0x51`, `0x53` ni
`0x6B`. Cableado en [02-hardware.md](02-hardware.md).

## Pendiente de validar en hardware

1. Que el Part ID lea `0x15` con el módulo conectado al header.
2. Que la detección de dedo funcione con la piel real (los umbrales de IR
   dependen de la presión y del LED).
3. Comparar BPM contra un pulsómetro comercial en reposo y en movimiento.
4. Comparar SpO₂ contra un oxímetro en el rango 90–100 % (nunca en personas
   con hipoxia real sin supervisión).
5. Medir `overflow` de la FIFO a 100 sps para confirmar que 40 ms de sondeo
   bastan.
