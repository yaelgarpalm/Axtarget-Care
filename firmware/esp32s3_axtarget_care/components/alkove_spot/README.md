# Alkove Spot for ESP32-S3

Vendored ESP-IDF release `esphome-v0.1.0` of Alkove Spot, with the Spanish
keyword model `spot-q4.mcu`. Code and model are Apache-2.0. The model is stored
in the separate `voice_model` flash partition so normal app flashes do not
overwrite the history in `storage`.

Pinned release checksums:

| File | SHA-256 |
|---|---|
| `lib/libalkove_spot_esp.a` | `02ad0de8f3c4891acf82e3f1b971489dbbdce10f5308d4e1adda4b3ccd532c21` |
| `data/spot-q4.mcu` | `6f7f52a2337fdae34304e3110c734bb55cc94c77a4c616bbd89574737ac9687e` |

Lex pronunciations were compiled with `alkove-esphome==0.1.0` and
`alkove==0.5.0` for the matching engine release.
