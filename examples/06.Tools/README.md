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
* **EN:** A Link S88 without a Central Station sleeps in its bootloader and does not answer the ping: with `WAKE_L88 = true` (default), the example first wakes it up (`LinkS88` class, up to 10 s), then makes the inventory.
* **FR :** Un Link S88 sans Central Station dort dans son bootloader et ne répond pas au ping : avec `WAKE_L88 = true` (par défaut), l'exemple le réveille d'abord (classe `LinkS88`, 10 s au plus), puis fait l'inventaire.

### `Monitor`
* **EN:** Sniffer of the Märklin CAN bus: listens without sending anything and prints every frame of the other devices (CS2/CS3, MS2, Gleisbox, Link S88…), raw then translated: system commands (stop, go, halt, overload, settings of a device, identifier…), locomotives (address, speed, direction, function), CV read and write, accessories, S88 events (device, contact with bus / module / input, duration of the former state), S88 polling, ping (version and device type), bootloader, device descriptions (0x1D). Drive a locomotive from the MS2 to read its current address (Loc-ID). With `CSV = true`, only the S88 events, one line each, for a program on the PC: `S88;<device>;<contact>;<state>` (replaces `05.S88/S88_sniffer`). Alone on the bus it hears nothing. A Link S88 sleeps without a CS2/CS3 (the MS2 wakes up only the Gleisbox): with `WAKE_L88 = true` (default) Monitor wakes it up, its only frames on the bus, so that the L88 sends its contacts; `WAKE_L88 = false`: Monitor sends nothing.
* **FR :** Sniffer du bus CAN Märklin : écoute sans rien envoyer et affiche chaque trame des autres appareils (CS2/CS3, MS2, Gleisbox, Link S88…), brute puis traduite : commandes système (stop, go, halt, surcharge, réglages d'un appareil, identifiant…), locos (adresse, vitesse, sens, fonction), lecture et écriture de CV, accessoires, événements S88 (appareil, contact avec bus / module / entrée, durée de l'état précédent), interrogation S88, ping (version et type d'appareil), bootloader, descriptions d'appareil (0x1D). Pilotez une loco depuis la MS2 pour lire son adresse actuelle (Loc-ID). Avec `CSV = true`, seulement les événements S88, une ligne chacun, pour un programme sur le PC : `S88;<appareil>;<contact>;<état>` (remplace `05.S88/S88_sniffer`). Seul sur le bus, il n'entend rien. Un Link S88 dort sans CS2/CS3 (la MS2 ne réveille que la Gleisbox) : avec `WAKE_L88 = true` (par défaut), Monitor le réveille, seules trames qu'il envoie, pour que le L88 envoie ses contacts ; `WAKE_L88 = false` : Monitor n'envoie rien.

```
8B23   04 6 00 00 40 07 00 64             MS2      loco 0x4007 (16391) speed 100
CF32 R 11 8 00 8A 03 F4 00 01 1A 68       L88      S88 device 138 contact 1012 (bus 1, module 1, input 12) occupied, previous state 67.60 s
```

### `TestAddressLoco`
* **EN:** Looks for MFX locomotives by address: switches on functions 0 to 5 of addresses 1 to 19, one after the other. Watch which locomotive lights up.
* **FR :** Cherche les locomotives MFX par adresse : allume les fonctions 0 à 5 des adresses 1 à 19, l'une après l'autre. Regardez quelle loco s'allume.

### `TCP-CAN_Gateway` (ESP32, anciennement `Cs2Gateway`)
* **EN:** CAN <-> Ethernet gateway of a Central Station 2 (cs2CAN-Protokoll-2_0, 1.2.7): every CAN frame travels as a packet of 13 bytes (identifier, length, data) over TCP on port 15731 (up to 4 programs) and over UDP (received on 15731, sent to port 15730 of the broadcast address). Rocrail (command station "MBUS", type TCP, port 15731), iTrain or JMRI then drive a Gleisbox and what is on the bus over WiFi, without a Central Station. WiFi in `secrets.h` (copy `secrets.h.example`); without a network, access point `Railuino-CS2` (password `railuino`). `g` prints the state.
* **FR :** Passerelle CAN <-> Ethernet d'une Central Station 2 (cs2CAN-Protokoll-2_0, § 1.2.7) : chaque trame CAN circule en paquet de 13 octets (identifiant, longueur, données), en TCP sur le port 15731 (jusqu'à 4 programmes) et en UDP (reçu sur 15731, envoyé au port 15730 de l'adresse de diffusion). Rocrail (centrale « MBUS », type TCP, port 15731), iTrain ou JMRI pilotent ainsi une Gleisbox et ce qui est sur le bus par WiFi, sans Central Station. WiFi dans `secrets.h` (copie de `secrets.h.example`) ; sans réseau, point d'accès `Railuino-CS2` (mot de passe `railuino`). `g` affiche l'état.

### `CanSelfTest` (ESP32)
* **EN:** Diagnosis of the CAN bus without a multimeter, in three tests (Serial Monitor, again with Enter). 1: level of the RX pin at rest (the transceiver must hold it at 1). 2: self test, a frame sent in "no acknowledge" mode and read back through the transceiver: passed, the ESP32, the transceiver and its TX / RX wires are right. 3: a Märklin ping sent normally: passed only if another device acknowledges it (its answers are printed). Test 2 passed and test 3 failed: look at the bus side (CAN-H / CAN-L, common ground, supply of the other device, 120 ohms). TX GPIO 23, RX GPIO 22.
* **FR :** Diagnostic du bus CAN sans multimètre, en trois tests (moniteur série, à relancer avec Entrée). 1 : niveau de la broche RX au repos (le transceiver doit la tenir à 1). 2 : auto-test, une trame émise en mode « sans acquittement » et relue à travers le transceiver : réussi, l'ESP32, le transceiver et ses fils TX / RX sont bons. 3 : un ping Märklin émis normalement : réussi seulement si un autre appareil l'acquitte (ses réponses s'affichent). Test 2 réussi et test 3 raté : chercher du côté du bus (CAN-H / CAN-L, masse commune, alimentation de l'autre appareil, 120 ohms). TX GPIO 23, RX GPIO 22.
