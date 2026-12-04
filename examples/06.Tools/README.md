# Tools / Outils

Sketches to run and check a layout: what is on the bus, how it behaves. Compatible with **ESP32** (built-in TWAI controller) and **Arduino Uno / Mega** (MCP2515 module).

Programmes pour exploiter et contrôler un réseau : ce qui est sur le bus, comment il se comporte. Compatibles avec l'**ESP32** (contrôleur TWAI intégré) et l'**Arduino Uno / Mega** (module MCP2515).

---

### `BusDevices`
* **EN:** Inventory of the Märklin CAN bus. Sends a ping (command `0x18`, no data) and lists every device that answers, one line each: UID, hash of its frames, software version and device type, named (track format processor / booster, Gleisbox, Connect 6021, MS2, Link S88, wireless device, CS2/CS3 master, Railuino). Serial Monitor at `115200` baud; `p` for a new inventory, `SCAN_EVERY_MS` for an automatic one. A device asleep in its bootloader (a Link S88 just switched on) does not answer the ping: try `p` again a few seconds later.
* **FR :** Inventaire du bus CAN Märklin. Envoie un ping (commande `0x18`, sans données) et liste chaque appareil qui répond, une ligne par appareil : UID, hash de ses trames, version du logiciel et type d'appareil traduit (processeur de format de voie / booster, Gleisbox, Connect 6021, MS2, Link S88, appareil sans fil, CS2/CS3 maître, Railuino). Moniteur série à `115200` bauds ; `p` pour un nouvel inventaire, `SCAN_EVERY_MS` pour un inventaire automatique. Un appareil endormi dans son bootloader (un Link S88 tout juste allumé) ne répond pas au ping : relancez `p` quelques secondes plus tard.

```
2 device(s) on the bus, besides this one:
  UID 0x5338 8A8A  hash 0xCF32  version 1.0  type 0x0040  Link S88 (60883) / S88 gateway
  UID 0x4743 3A6D  hash 0x4711  version 1.47  type 0x0011  Gleisbox (60113 / 60116, recent firmware)
This one: UID 0x52DF 8F98  hash 0xBB5C  (Railuino)
```
