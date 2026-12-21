# Detección de palabras de auxilio

El firmware usa Alkove Spot `esphome-v0.1.0`, un modelo preentrenado de código y pesos Apache-2.0 para ESP32-S3. Los pesos españoles se guardan en `components/alkove_spot/data/spot-q4.mcu`; el motor Xtensa/ESP-NN está en `components/alkove_spot/lib/`.

El detector busca estas cinco expresiones en audio mono de 16 kHz capturado por el micrófono I²S de la pulsera:

- «ayuda»
- «necesito ayuda»
- «auxilio»
- «me siento mal»
- «necesito asistencia»

Las secuencias fonéticas se compilaron con `alkove-esphome==0.1.0` y `alkove==0.5.0`; se comprobó con `alkove-esphome.compile_word` (con `alkove==0.3.3`, la versión que exige el componente) que los ids (1..58), la probabilidad y los umbrales coinciden con los del firmware para las cinco frases:

| Frase | Fonemas (Lex) | p | Ids | anywhere | pause |
|---|---|---|---|---|---|
| ayuda | ajuða | 0,9999 | `12 28 4 55 12` | −1,18 | −1,95 |
| necesito ayuda | neθesitoajuða | 0,9857 | `44 5 54 5 39 1 33 8 12 28 4 55 12` | −1,18 | −1,95 |
| auxilio | awɣsiljo | 0,9959 | `12 29 57 39 1 47 28 8` | −1,18 | −1,95 |
| me siento mal | mesjentomal | 0,9974 | `43 5 39 28 5 44 33 8 43 12 47` | −1,18 | −1,95 |
| necesito asistencia | neθesitoasistenθja | 0,9806 | `44 5 54 5 39 1 33 8 12 39 1 39 33 5 44 54 28 12` | −1,18 | −1,95 |

Para cambiar frases hay que regenerar las secuencias con esas versiones y comprobar que coincidan con el modelo incluido. El detector funciona sin red.

## Compuerta de decisión

El motor entrega candidatos `(palabra, score, umbral)`; la compuerta en C puro (`components/axt_voice/axt_voice_gate.c`, con 20 comprobaciones en `test/host`) decide si el candidato dispara la alerta:

1. **Score:** debe llegar al umbral efectivo = umbral del variante (`anywhere=-1.18` o `pause=-1.95`) + margen de sensibilidad de la UI: `(sensibilidad − 70) × 0,01`, con sensibilidad 50–95. El NVS de la placa de prueba tiene 82 %, así que el umbral efectivo es −1,06 / −1,83. El score **no** es una probabilidad calibrada.
2. **Nivel:** el pico de RMS de la ventana debe ser ≥ 180 y ≥ 1,5 veces la mediana del fondo de los últimos ~4 s (descarta golpes de ruido y voces demasiado bajas).
3. **Intervalo:** 8 s entre alertas aceptadas.
4. **Disparo inmediato:** una detección aceptada inicia la misma alerta que una caída (`start_alert`): pantalla roja «¿Estás bien?» con cuenta de 20 s para cancelar («Estoy bien»), «Enviar alerta ahora», tono de alerta, evento y aviso BLE. No exige una segunda frase ni confirmación táctil.

El evento se registra como `voice_help_detected` (tipo 2) y la app lo trata como aviso inmediato; las caídas registran `fall_confirmed`.

## Memoria y flash

La partición `voice_model` ocupa 3 MiB desde `0x510000`; el archivo de pesos mide 2 860 168 bytes. Se mapea directamente desde flash y reserva 34 880 bytes de scratch en RAM interna; la salida se procesa por bloques de 512 muestras (32 ms). Tras cargar el modelo queda muy poca RAM interna libre (~1,7 KB), por lo que la voz no crea tareas adicionales. El firmware ocupa 0x22bc60 bytes de la partición de aplicación de 4 MiB (46 % libre).

La partición de historial `storage` se mantiene en `0x410000` con 1 MiB. Para el detector nuevo se escribe la tabla de particiones, la app y el modelo una vez; después basta `idf.py -p COM5 app-flash` para actualizar la app sin tocar modelo ni historial:

```powershell
python -m esptool --chip esp32s3 -p COM5 write_flash `
  0x8000 build/partition_table/partition-table.bin `
  0x10000 build/axtarget_care_esp32s3.bin `
  0x510000 components/alkove_spot/data/spot-q4.mcu
```

Después de flashear, el log esperado incluye `modelo Alkove Spot espanol cargado`, `palabras: ayuda, necesito ayuda, auxilio, me siento mal, necesito asistencia` y `tarea de escucha iniciada (16 kHz, umbral …%)`. Si no existe la partición/modelo o no alcanza la RAM interna, la detección de voz queda inactiva y el resto del equipo sigue funcionando.

## Pruebas hechas y límites

Todo lo siguiente se midió en la placa física (COM5) con firmware de diagnóstico temporal, ya retirado del firmware final; el diagnóstico permanente (`AXT_VOICE_DIAG_LEVELS`) queda en 0.

- **Motor con PCM limpio (16 kHz):** se reprodujeron las cinco frases TTS en español de Windows directamente al motor. Detectó las cinco (6 eventos): «ayuda» −1,854 (pausa) y 0,001 (anywhere dentro de «necesito ayuda»), «necesito ayuda» −1,050, «auxilio» −1,910, «me siento mal» −1,619 y «necesito asistencia» −1,380; mejor score 0,001. Esto valida ids, modelo y umbrales en el ESP32-S3.
- **Micrófono y altavoz:** con un tono interno de 1 kHz a ganancia 100, el micrófono captó unos 17 000 RMS (con recorte). Con la frase «ayuda» reproducida por el altavoz integrado y grabada por el micrófono, el motor de Python detectó tres veces «ayuda» (anywhere −1,02; pausa −1,42 y −1,46). En el bucle de escucha real del ESP32, la detección produjo `palabra de auxilio 'ayuda' detectada (score -1.710; umbral -1.830; pico 4273; fondo 2575)` y de inmediato `alerta iniciada: tipo 2, confianza 831`, la misma `start_alert` que usan las caídas. Unos 4,5 s después el registro mostró `alerta cancelada por el usuario` sin que nadie tocara la pantalla; queda pendiente comprobar si el tono provoca un toque fantasma en «Estoy bien» (también aplicaría a las caídas).
- **TTS desde el PC:** en este montaje el audio reproducido por el PC (winsound/SAPI) no llegó al micrófono (captura sin voz); las pruebas previas basadas solo en RMS no son una validación acústica válida.
- **Pendiente:** no hay medición con personas reales ni con ruido real (sensibilidad, falsos positivos por hora, distancia máxima). La falsa activación observada antes de subir umbrales no se reprodujo en estas pruebas, pero tampoco se ha revalidado en un entorno real. Antes de depender de la alerta hay que probar con varios hablantes, distancias, acentos y ruido, revisar la cancelación sin toque durante el tono y ajustar la sensibilidad (la placa de prueba está en 82 %). No es un sistema de emergencia certificado.

## Procedencia

- Modelo y motor: [Alkove Spot para ESP32-S3 (Apache-2.0)](https://github.com/alkove-ai/alkove/releases/tag/esphome-v0.1.0).
- Manifiesto y suma SHA-256: [bundle.json](https://raw.githubusercontent.com/alkove-ai/alkove/esphome-v0.1.0/integrations/esphome/components/alkove_spot/bundle.json).
- Versión más reciente del modelo: [alkove-spot-1, idiomas incluidos y limitaciones](https://huggingface.co/alkove-ai/alkove-spot-1).

El detector del firmware usa el binario fijado en el release `esphome-v0.1.0`, no la variante ONNX de sherpa-onnx ni el anterior MLP sintético.
