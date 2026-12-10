# Accessories / Accessoires

Accessory decoders on the Märklin CAN bus: they receive the accessory command (`0x0B`) from Rocrail (through a CS2/CS3 or the `TCP-CAN_Gateway` example), an MS2 or a CS2/CS3 directly from the bus. Compatible with **Arduino Nano / Uno / Mega** (MCP2515 module) and **ESP32** (built-in TWAI controller).

Décodeurs d'accessoires sur le bus CAN Märklin : ils reçoivent la commande d'accessoire (`0x0B`) de Rocrail (par une CS2/CS3 ou l'exemple `TCP-CAN_Gateway`), d'une MS2 ou d'une CS2/CS3 directement par le bus. Compatibles avec l'**Arduino Nano / Uno / Mega** (module MCP2515) et l'**ESP32** (contrôleur TWAI intégré).

---

### `CanTurnouts`
* **EN:** CAN node with 6 solenoid turnouts, made for an Arduino Nano with a Niren MCP2515 module (8 MHz quartz). Two modes, chosen in Rocrail for each turnout. **Node mode** (Rocrail 26.12.9, revision 7629, and later): Node ID = `NODE_ID`, Address 1 to 6; Rocrail sends Loc-ID `0x1C00` + Node ID, the position in D4 and the address in D6-D7, and the Gleisbox does not put it on the track. **Standard mode**: Node ID 0, Loc-ID `0x3000` (MM) or `0x3800` (DCC) + address − 1, time in D6-D7 (Rocrail's "Switch time"); also sent to the track by the Gleisbox, and usable from an MS2. One coil at a time (routes), at most `MAX_PULSE_MS`; each command confirmed with the response bit; STOP switches every coil off. Nano: MCP2515 on CS D10 / INT D2, coils on D3–D8 and A0–A5 through a ULN2803 (never a coil on a pin), DC supply. Serial Monitor at `115200` baud: `31` = turnout 3 straight, `30` = round.
* **FR :** Nœud CAN de 6 aiguillages à solénoïdes, prévu pour un Arduino Nano avec un module MCP2515 Niren (quartz 8 MHz). Deux modes, choisis dans Rocrail pour chaque aiguillage. **Mode nœud** (Rocrail 26.12.9, révision 7629, et plus) : Node ID = `NODE_ID`, Address 1 à 6 ; Rocrail envoie la Loc-ID `0x1C00` + Node ID, la position en D4 et l'adresse en D6-D7, et la Gleisbox ne la met pas sur la voie. **Mode standard** : Node ID 0, Loc-ID `0x3000` (MM) ou `0x3800` (DCC) + adresse − 1, durée en D6-D7 (« Switch time » de Rocrail) ; envoyé aussi sur la voie par la Gleisbox, utilisable depuis une MS2. Une bobine à la fois (itinéraires), au plus `MAX_PULSE_MS` ; chaque commande confirmée par le bit de réponse ; STOP coupe toutes les bobines. Nano : MCP2515 sur CS D10 / INT D2, bobines sur D3–D8 et A0–A5 par un ULN2803 (jamais une bobine sur une broche), alimentation continue. Moniteur série à `115200` bauds : `31` = aiguillage 3 droit, `30` = dévié.

```
0000 0B 8 00 00 1C 01 00 01 00 01   aiguillage / turnout 1 (noeud / node) position 0, courant / current 1
  aiguillage / turnout 1 devie / round, pin 3, 250 ms
```

| Aiguillage / turnout | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Dévié / round (0), Nano | D3 | D5 | D7 | A0 | A2 | A4 |
| Droit / straight (1), Nano | D4 | D6 | D8 | A1 | A3 | A5 |

### `CanServos`
* **EN:** CAN node with 12 servo turnouts, for an Arduino Nano with a Niren MCP2515 module (8 MHz quartz); also Uno, Mega (Servo library) and ESP32 (LEDC). Same two modes as `CanTurnouts` (node mode: Node ID = `NODE_ID`, Address 1 to 12; standard mode: Node ID 0, MM or DCC addresses). Position 0 → `PULSE_ROUND`, 1 → `PULSE_STRAIGHT` (µs, per servo); slow movement (`MOVE_MS`), signal off `RELEASE_AFTER_MS` after arrival (no buzzing), optional one servo at a time (`ONE_AT_A_TIME`), last positions kept in EEPROM (no jerk at start-up). Nano: servos on D3–D9 and A0–A4, separate 5 V supply, common ground. Serial Monitor at `115200` baud: `31` = turnout 3 straight, `120` = turnout 12 round.
* **FR :** Nœud CAN de 12 aiguillages à servomoteurs, pour un Arduino Nano avec un module MCP2515 Niren (quartz 8 MHz) ; aussi Uno, Mega (bibliothèque Servo) et ESP32 (LEDC). Mêmes deux modes que `CanTurnouts` (mode nœud : Node ID = `NODE_ID`, Address 1 à 12 ; mode standard : Node ID 0, adresses MM ou DCC). Position 0 → `PULSE_ROUND`, 1 → `PULSE_STRAIGHT` (µs, par servo) ; mouvement lent (`MOVE_MS`), signal coupé `RELEASE_AFTER_MS` après l'arrivée (plus de bourdonnement), un seul servo à la fois en option (`ONE_AT_A_TIME`), dernières positions gardées en EEPROM (pas d'à-coup au démarrage). Nano : servos sur D3–D9 et A0–A4, alimentation 5 V séparée, masse commune. Moniteur série à `115200` bauds : `31` = aiguillage 3 droit, `120` = aiguillage 12 dévié.

| Aiguillage / turnout | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Servo, Nano | D3 | D4 | D5 | D6 | D7 | D8 | D9 | A0 | A1 | A2 | A3 | A4 |
