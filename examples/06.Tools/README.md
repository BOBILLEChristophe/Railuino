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

### `Monitor`
* **EN:** Prints what the other devices (MS2, CS2…) send on the bus, with the locomotive commands decoded (address, speed, direction, functions). Drive a locomotive from the MS2 to read its current address (Loc-ID), e.g. after the MS2 gave it a new MFX SID.
* **FR :** Affiche ce que les autres appareils (MS2, CS2…) envoient sur le bus, avec les commandes de locomotive décodées (adresse, vitesse, sens, fonctions). Pilotez une loco depuis la MS2 pour lire son adresse actuelle (Loc-ID), par exemple après que la MS2 lui a donné un nouveau SID MFX.

### `TestAddressLoco`
* **EN:** Looks for MFX locomotives by address: switches on functions 0 to 5 of addresses 1 to 19, one after the other. Watch which locomotive lights up.
* **FR :** Cherche les locomotives MFX par adresse : allume les fonctions 0 à 5 des adresses 1 à 19, l'une après l'autre. Regardez quelle loco s'allume.

### `Cs2Gateway` (ESP32)
* **EN:** CAN <-> Ethernet gateway of a Central Station 2 (cs2CAN-Protokoll-2_0, 1.2.7): every CAN frame travels as a packet of 13 bytes (identifier, length, data) over TCP on port 15731 (up to 4 programs) and over UDP (received on 15731, sent to port 15730 of the broadcast address). Rocrail (command station "MBUS", type TCP, port 15731), iTrain or JMRI then drive a Gleisbox and what is on the bus over WiFi, without a Central Station. WiFi in `secrets.h` (copy `secrets.h.example`); without a network, access point `Railuino-CS2` (password `railuino`). `g` prints the state.
* **FR :** Passerelle CAN <-> Ethernet d'une Central Station 2 (cs2CAN-Protokoll-2_0, § 1.2.7) : chaque trame CAN circule en paquet de 13 octets (identifiant, longueur, données), en TCP sur le port 15731 (jusqu'à 4 programmes) et en UDP (reçu sur 15731, envoyé au port 15730 de l'adresse de diffusion). Rocrail (centrale « MBUS », type TCP, port 15731), iTrain ou JMRI pilotent ainsi une Gleisbox et ce qui est sur le bus par WiFi, sans Central Station. WiFi dans `secrets.h` (copie de `secrets.h.example`) ; sans réseau, point d'accès `Railuino-CS2` (mot de passe `railuino`). `g` affiche l'état.
