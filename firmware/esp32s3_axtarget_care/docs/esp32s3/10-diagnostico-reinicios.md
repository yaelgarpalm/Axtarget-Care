# Diagnóstico de reinicios

## Hallazgos en los registros incluidos

Se encontraron registros seriales anteriores en `build/log/`:

- `idf_py_stdout_output_13616`: `esp_wifi_init()` devuelve `ESP_ERR_NO_MEM` y
  `ESP_ERROR_CHECK` llama a `abort()` en `axt_net_init()` (línea 329). Este
  camino reinicia el MCU por un subsistema opcional de red que no pudo reservar
  memoria.
- `idf_py_stdout_output_13648`: hay un `IntegerDivideByZero` en el núcleo 0
  justo al comenzar una alerta de caída. La traza almacenada hace referencia a
  un ELF anterior (`a02f0e5ee`), distinto del ELF actual; por eso no se atribuye
  ese segundo fallo a una función concreta sin la imagen correspondiente.
- Prueba en la placa por COM5 con el firmware recién compilado: al no haber
  credenciales Wi-Fi se inicia el AP y HTTPS, luego NimBLE informa
  `BLE_INIT: Malloc failed`, `nimble_port_init: ESP_ERR_NO_MEM` y `app_main()`
  aborta en `ESP_ERROR_CHECK(axt_ble_init(...))`. Este es un reinicio
  reproducido en hardware; el AP automático compite por la memoria interna que
  requiere BLE.
- `idf_py_stdout_output_13616` también registra agotamiento parcial de buffers
  de recepción Wi-Fi. El ESP-IDF instalado en el equipo no pudo reservar la
  cantidad esperada en esa ejecución.

## Cambios aplicados

- Los errores al iniciar `esp_netif`, el loop de eventos o Wi-Fi se devuelven
  como errores recuperables. La llamada a `axt_net_init()` puede fallar sin
  abortar `app_main`; BLE, sensores y monitoreo local continúan disponibles.
- Sin SSID guardado, Wi-Fi queda apagado y se provisiona por BLE; así se evita
  iniciar AP/HTTPS antes de NimBLE.
- Cuando no hay un modelo de voz real, el firmware ya no interpreta voz alta
  como solicitud de ayuda. La clasificación de ayuda queda desactivada hasta
  instalar un modelo entrenado y validado. El cálculo MFCC también se omite en
  ese estado para reducir carga de CPU.

## Estado de validación

Tras apagar el AP automático, se flasheó solo la aplicación (`app-flash`) y la
placa anunció BLE como `axtarget watch`; se observó durante más de 60 segundos sin
reinicio. En esa prueba el panel, táctil, QMI8658 y audio inicializaron. El
MAX30102 no fue detectado. No se reprodujo todavía el panic antiguo de división
por cero, que se registró al activar una alerta de caída. Para cerrarlo hace
falta probar una caída controlada y conservar el monitor serial, ELF y `.map`
de esa misma compilación.

La primera carga usó `idf.py flash`, que incluyó la imagen SPIFFS vacía de
`data/` y borró el historial que estaba guardado solo en la partición del
dispositivo. Los ajustes en NVS y los datos de la app Android no se tocaron.
Luego se quitó `FLASH_IN_PROJECT` para que futuros flasheos de firmware no
reescriban esa partición; `idf.py storage-flash` queda como acción explícita.
La carpeta `test/host` no puede reproducir el controlador Wi-Fi, el panel ni el
audio.
