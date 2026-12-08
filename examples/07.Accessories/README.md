# Accessories / Accessoires

Accessory decoders on the Märklin CAN bus: they receive the accessory command (`0x0B`) from Rocrail (through a CS2/CS3 or the `Cs2Gateway` example), an MS2 or a CS2/CS3 directly from the bus. Compatible with **Arduino Nano / Uno / Mega** (MCP2515 module) and **ESP32** (built-in TWAI controller).

Décodeurs d'accessoires sur le bus CAN Märklin : ils reçoivent la commande d'accessoire (`0x0B`) de Rocrail (par une CS2/CS3 ou l'exemple `Cs2Gateway`), d'une MS2 ou d'une CS2/CS3 directement par le bus. Compatibles avec l'**Arduino Nano / Uno / Mega** (module MCP2515) et l'**ESP32** (contrôleur TWAI intégré).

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
