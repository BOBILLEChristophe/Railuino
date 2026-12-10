# Railuino

Bibliothèque Arduino / PlatformIO pour piloter un réseau Märklin par son bus CAN (Gleisbox, MS2, CS2) depuis un **ESP32** ou un **Arduino Uno / Mega avec un MCP2515**.
Réécriture de la bibliothèque [Railuino](https://code.google.com/archive/p/railuino/) de Joerg Pleumann.

![Montage complet : carte ESP32, Gleisbox, Mobile Station 2 et locomotive sur la voie](extras/images/montage.jpg)

*Railuino sur un ESP32 (à gauche), relié au bus CAN de la Gleisbox Märklin. La Mobile Station 2 reste branchée : les deux pilotent la même locomotive.*

*English below.*

Vidéo : https://youtu.be/x5fVPsChlIA

## Ce que fait la bibliothèque

- Marche / arrêt de la voie, arrêt d'urgence d'une locomotive
- Locomotives MM2, MFX et DCC : vitesse, sens de marche, fonctions
- Aiguillages et accessoires
- Lecture et écriture des CV des décodeurs
- Rétrosignalisation S88

## Cartes prises en charge

![Carte ESP32 avec transceiver CAN MCP2562, raccordée à la Gleisbox](extras/images/carte-esp32.jpg)

*La carte de test, dessinée pour [Locoduino](https://www.locoduino.org) : un ESP32 DevKit, un transceiver CAN MCP2562 et un régulateur d'alimentation. Le bus CAN (fils orange et vert) et l'alimentation (fils rouge et noir) arrivent par le même câble, branché sur la Gleisbox.*

| Carte | Contrôleur CAN | Pilote Railuino | Bibliothèque CAN |
| --- | --- | --- | --- |
| ESP32 | TWAI intégré + transceiver (MCP2562…) | `Esp32TwaiDriver` (par défaut) | [ACAN_ESP32](https://github.com/pierremolinaro/acan-esp32) ≥ 3.0.3 |
| ESP32 | TWAI intégré + transceiver | `Esp32IdfTwaiDriver` | pilote TWAI de l'ESP-IDF, inclus dans le core ESP32 |
| ESP32 | MCP2515 sur le bus SPI | `Mcp2515Driver` | [ACAN2515](https://github.com/pierremolinaro/acan2515) ≥ 2.1.3 |
| Arduino Uno, Mega | MCP2515 sur le bus SPI | `Mcp2515Driver` (par défaut) | [ACAN2515](https://github.com/pierremolinaro/acan2515) ≥ 2.1.3 |

Sans pilote indiqué, `TrackController` prend le pilote par défaut de la carte. Pour en choisir un autre, ou pour régler le MCP2515 :

```cpp
#include <ACAN2515.h>
#include <Railuino.h>

Mcp2515Driver can(10, 2, 8000000UL);  // CS, INT, quartz
TrackController ctrl(can, 0xDF24);
```

**`Esp32IdfTwaiDriver`** passe par le pilote TWAI de l'ESP-IDF au lieu d'ACAN_ESP32 : il applique les corrections des errata matériels du contrôleur de l'ESP32 (trame reçue après une erreur, débordement de la FIFO…), relance le contrôleur tout seul après un bus-off, et donne des compteurs (`printStatus()` : trames perdues, erreurs, bus-off). Avec `setDropWhenAlone(true)`, les trames envoyées pendant que personne ne les acquitte (seul sur le bus) sont jetées au lieu de partir toutes d'un coup au retour d'un appareil. Même usage : `Esp32IdfTwaiDriver can(22, 23); TrackController ctrl(can, 0xDF24);`, ou `-DRAILUINO_ESP32_IDF_TWAI` pour en faire le pilote par défaut. Il est proposé à l'essai : un octet décalé a été reçu une fois au banc avec ACAN_ESP32, juste après le branchement d'un Link S88.

**Module MCP2515 : vérifiez son quartz.** La plupart des modules bon marché ont un quartz de **8 MHz**, alors que la valeur par défaut est 16 MHz. Avec une mauvaise valeur, le débit du bus est faux et rien ne passe. Les exemples ont une constante `MCP2515_QUARTZ` à changer en tête du croquis.

Un `#define RAILUINO_MCP2515_QUARTZ` placé dans le croquis **n'a aucun effet** : la bibliothèque est compilée à part. Ces valeurs par défaut ne se changent que par les options de compilation, possibles avec PlatformIO :

```ini
build_flags = -D RAILUINO_MCP2515_QUARTZ=8000000UL -D RAILUINO_MCP2515_CS=10 -D RAILUINO_MCP2515_INT=2
```

**IDE Arduino, Uno et Mega :** incluez `<ACAN2515.h>` **avant** `<Railuino.h>`, comme ci-dessus. L'IDE ne trouve les bibliothèques qu'à partir des `#include` du croquis ; sans cette ligne, la compilation échoue avec « 'ACAN2515' does not name a type ».

Pour un autre contrôleur CAN, dérivez la classe `CanDriver` (`src/CanDriver.h`).

## Installation

**PlatformIO** : dans le `platformio.ini` de votre projet

```ini
lib_deps = bobillechristophe/Railuino@^0.18.1
```

Les dépendances (ACAN_ESP32 ou ACAN2515) sont installées automatiquement. Pour suivre la version en cours de développement : `lib_deps = https://github.com/BOBILLEChristophe/Railuino.git`.

**IDE Arduino** : *Outils → Gérer les bibliothèques*, cherchez **Railuino** et cliquez sur *Installer*. Acceptez *Tout installer* pour ajouter aussi ACAN_ESP32 (ESP32) et ACAN2515 (Uno, Mega). Les nouvelles versions apparaissent ensuite dans le gestionnaire.

## Premier programme

```cpp
#if defined(ARDUINO_ARCH_AVR)
#include <ACAN2515.h>   // Uno, Mega : pour que l'IDE Arduino trouve la bibliothèque
#endif
#include <Railuino.h>

#if defined(ARDUINO_ARCH_ESP32)
constexpr uint8_t CAN_RX = 22;   // TWAI de l'ESP32
constexpr uint8_t CAN_TX = 23;
#endif
constexpr uint16_t LOCO = ADDR_MFX + 7;

TrackController ctrl(0xDF24); // hash ; 0 = généré automatiquement

void setup() {
  Serial.begin(115200);
#if defined(ARDUINO_ARCH_ESP32)
  const bool canOk = ctrl.begin(CAN_RX, CAN_TX);
#else
  const bool canOk = ctrl.begin();     // MCP2515 : SPI, CS 10, INT 2
#endif
  if (!canOk) {                        // câblage, broches, quartz du MCP2515
    Serial.println("Bus CAN non démarré");
    return;
  }
  if (!ctrl.setPower(true)) {          // la Gleisbox doit être branchée
    Serial.println("Pas de réponse de la Gleisbox");
    return;
  }
  ctrl.setLocoFunction(LOCO, 0, 1);   // feux
  if (!ctrl.setLocoSpeed(LOCO, 300))  // 0 à 1000
    Serial.println("Pas de réponse pour cette adresse");
}

void loop() {}
```

Chaque commande renvoie `true` quand la centrale a répondu. La loco ne roule que si son adresse est la bonne : pour une loco MFX, c'est celle que la MS2 lui a attribuée (voir *Locomotives MFX*).

**Commandes non bloquantes.** `getLocoSpeed()`, `readConfig()`… attendent la réponse (jusqu'au délai d'attente, 10 s pour un CV), et `loop()` s'arrête pendant ce temps. Leurs variantes `requestLocoSpeed()`, `requestLocoDirection()`, `requestLocoFunction()`, `requestAccessory()`, `requestConfig()`, ainsi que `setLocoSpeedAsync()`, `setLocoDirectionAsync()` et `setLocoFunctionAsync()`, envoient la commande et rendent la main tout de suite. La réponse, ou son absence à l'expiration du délai, arrive plus tard dans une fonction du sketch, appelée par `poll()` :

```cpp
void onSpeed(bool ok, const TrackMessage &answer, void *context)
{
  if (ok)
    Serial.println(TrackController::speedOf(answer));
}
...
ctrl.requestLocoSpeed(Marklin::Addr::MFX + 7, onSpeed);   // rend la main
...
void loop() { ctrl.poll(); ... }
```

`request()` fait de même avec n'importe quel message. Jusqu'à `RAILUINO_MAX_REQUESTS` demandes attendent en même temps (4 sur AVR, 8 ailleurs, `Config.h`). Voir l'exemple `NonBlocking`.

Pour recevoir les messages des autres appareils (MS2, rétrosignalisation…), enregistrez une fonction avec `ctrl.onMessage(...)` et appelez `ctrl.poll()` dans `loop()` : voir l'exemple `06.Tools/Monitor`. Les constantes du protocole sont dans `MarklinProtocol.h` (`Marklin::Cmd::Speed`, `Marklin::Direction::Toggle`…).

Le constructeur prend toujours le hash en premier : `TrackController(hash, debug = false, timeout_ms = 1000, loopback = false)`. Pour changer seulement le délai d'attente : `ctrl.setTimeout(500)`.

## UID et hash

Depuis la version 0.16, Railuino a une **UID** sur le bus CAN, comme les appareils Märklin. Elle est fabriquée au premier démarrage, puis enregistrée :
- sur ESP32, à partir de l'adresse MAC, et enregistrée en Preferences ;
- sur Uno et Mega, à partir du numéro de série de la puce ou, à défaut, de sources de hasard, et enregistrée dans les 8 derniers octets de l'EEPROM.

Avec un hash `0` (cas des exemples), le hash des trames est calculé à partir de cette UID avec la formule Märklin. Il est vérifié au démarrage, puis à chaque trame reçue, et changé si un autre appareil l'utilise. Railuino répond aussi au ping.

`ctrl.setUid(...)` permet d'imposer une UID, par exemple pour remplacer une carte sans changer d'UID. Tout est expliqué dans [extras/UID_et_hash.md](extras/UID_et_hash.md).

## Locomotives MFX

Une loco MFX n'a pas d'adresse fixe : la centrale lui donne un numéro (SID), et l'adresse à utiliser est `0x4000 + SID`. `MfxRegistry` tient la table UID (fixe, propre au décodeur) → adresse :

- **avec une MS2** (mode observateur, par défaut) : la MS2 inscrit les locos, Railuino écoute et apprend leurs adresses ; `mfx.locIdOf(0xFFE9B194)` donne l'adresse actuelle de la loco, même si la MS2 l'a changée ;
- **sans MS2** (mode maître) : Railuino inscrit lui-même les locos (Discovery → Bind → Verify).

```cpp
MfxRegistry mfx(ctrl);          // ou (ctrl, MfxRegistry::Mode::Master)
// setup() :
mfx.setAutoSave(true);          // table gardée après un redémarrage
mfx.begin();
// loop() :
ctrl.poll();
ctrl.setLocoSpeed(mfx.locIdOf(0xFFE9B194), 300);
```

Voir `examples/03.Mfx`.

## Link S88 (L88) sans Central Station

`LinkS88` utilise un Link S88 (Märklin L88, 60883) sans centrale Märklin : il le trouve sur le bus CAN, le réveille s'il dort, lit la description de ses réglages (nombre de modules sur chaque bus, cycles, temps de bit…), les modifie, et décode ses contacts (1-16 : entrées du L88, 1001… bus 1, 2001… bus 2, 3001… bus 3). Tout se passe dans `ctrl.poll()`, sans bloquer. Les réglages sont lus 5 s après la première réponse du L88 (il lui faut ce temps après sa mise sous tension), chacun deux fois : une description n'est gardée que si les deux copies sont identiques.

```cpp
LinkS88 l88(ctrl);
// setup() :
l88.onContact(onContact);       // void onContact(uint16_t device, uint16_t contact, bool occupied, uint16_t duration, void *)
l88.begin();
// loop() :
ctrl.poll();
if (l88.described() && !done) { l88.setChannel(LinkS88::BUS1_LENGTH, 2); done = true; }
```

Le L88 garde ses réglages après une coupure. Il est alimenté par sa prise mini-DIN : 18 à 19 V continu sur la broche 1, comme sur un réseau Märklin (son sélecteur 5 V / 12 V ne règle que l'alimentation de ses modules S88). Voir `examples/05.S88/L88-Monitor` (moniteur série, toutes cartes) et `examples/05.S88/L88-WiFiConfig` (page de réglage dans le navigateur, ESP32).

## Exemples

Dans `examples/01.Controller` :

| Exemple | Rôle | Cartes |
| --- | --- | --- |
| Power | Marche / arrêt toutes les 5 s | toutes |
| Speed | Fait rouler une loco puis l'arrête | toutes |
| Direction | Change le sens de marche | toutes |
| Headlight | Allume et éteint les feux | toutes |
| Function | Fonctions 0 à 12 une par une | toutes |
| Turnout | Manœuvre un aiguillage | toutes |
| CV | Lit les CV d'un décodeur | toutes |
| NonBlocking | Commandes non bloquantes : vitesse demandée, CV lu et vitesse changée sans arrêter `loop()` (la LED clignote sans interruption) | toutes |
| SerialCommand | Commandes texte depuis le moniteur série (`help`) | toutes |
| DesktopStation | Passerelle pour le logiciel Desktop Station (d'après Uwe Monreal) | toutes |
| TcpCommand | Mêmes commandes en TCP (port 15731) | ESP32 |
| WebControl | Interface web (pages dans `data/`) ; locos MFX désignées par leur UID (`data-uid`), adresse suivie automatiquement ; aiguillages | ESP32 |

Dans `examples/02.Drivers` : `Mcp2515OnEsp32`, un ESP32 avec un module MCP2515 au lieu de son contrôleur intégré.

Dans `examples/06.Tools`, les outils d'exploitation et de diagnostic du bus, pour toutes les cartes :

| Exemple | Rôle |
|---|---|
| BusDevices | Inventaire du bus : envoie un ping et liste les appareils qui répondent (UID, hash, version, type traduit : Gleisbox, MS2, Link S88, CS2/CS3…) |
| Monitor | Sniffer : affiche et traduit les trames du bus (système, locos, CV, accessoires, événements S88, ping, descriptions…) ; option CSV pour les événements S88 |
| TestAddressLoco | Cherche les adresses MFX occupées : allume les fonctions de chaque adresse, l'une après l'autre |
| CanSelfTest | ESP32 : diagnostic du bus CAN sans multimètre (broche RX, auto-test du transceiver, acquittement par un autre appareil) |
| TCP-CAN_Gateway (anciennement Cs2Gateway) | ESP32 : passerelle CAN ↔ Ethernet d'une CS2 (TCP 15731, UDP 15731/15730) ; Rocrail, iTrain, JMRI pilotent la Gleisbox et le bus par WiFi |
 Détails dans [examples/06.Tools/README.md](examples/06.Tools/README.md).

Dans `examples/05.S88` : `L88-Monitor` (trouve, règle et lit un Link S88, réglages par le moniteur série), `L88-WiFiConfig` (ESP32 : réglages du L88 dans le navigateur, sans Internet), `L88-Stop` (arrête une loco sur un contact du L88), `S88-Local-Monitor` et `S88-to-CAN-Bridge` (modules S88 câblés directement). Détails dans [examples/05.S88/README.md](examples/05.S88/README.md).

TcpCommand et WebControl lisent les identifiants WiFi dans un fichier `secrets.h`, à créer dans le dossier de l'exemple à partir de `secrets.h.example`. Ce fichier est ignoré par Git.

TcpCommand et WebControl n'ont pas de mot de passe : tout appareil de votre réseau local peut piloter le réseau ferré. Ne les rendez pas accessibles depuis Internet (pas de redirection de port sur la box).

## Développer la bibliothèque

Le dépôt s'ouvre directement dans VS Code avec PlatformIO. `platformio.ini` compile **un** exemple (WebControl par défaut) avec la bibliothèque de `src/` ; changez `src_dir` pour en essayer un autre.

- `pio test -e native` : tests unitaires sur PC, sans carte, avec un bus CAN simulé (`test/`).
- `sh extras/build_examples.sh` : compile tous les exemples pour toutes leurs cartes.

GitHub Actions lance ces deux vérifications à chaque envoi et à chaque pull request.

Historique des changements : [CHANGELOG.md](CHANGELOG.md).

## Licence

Bibliothèque (`src/`) : GNU LGPL 2.1 ou ultérieure, voir [LICENSE](LICENSE). Exemples : Creative Commons Zero.
Copyright (C) 2012 Joerg Pleumann, (C) 2024 – 2026 Christophe Bobille, (C) 2026 Uwe Monreal.

---

## English

Arduino / PlatformIO library to control a Märklin layout through its CAN bus (Gleisbox, MS2, CS2) from an **ESP32** or an **Arduino Uno / Mega with an MCP2515**. Rewrite of Joerg Pleumann's Railuino 0.9.

- Install with PlatformIO: `lib_deps = bobillechristophe/Railuino@^0.18.1`, or, in the Arduino IDE, *Tools → Manage Libraries*, search for **Railuino** and install it with its dependencies.
- Non-blocking commands: `requestLocoSpeed()`, `requestLocoDirection()`, `requestLocoFunction()`, `requestAccessory()`, `requestConfig()`, `setLocoSpeedAsync()`, `setLocoDirectionAsync()`, `setLocoFunctionAsync()`, and `request()` for any message: they return at once; the answer (or its timeout) comes to an `AnswerHandler` called from `poll()`. Values: `speedOf()`, `directionOf()`, `functionOf()`, `positionOf()`, `powerOf()`, `cvOf()`. See the `NonBlocking` example.
- `Cs2Gateway` (ESP32, `#include <Cs2Gateway.h>`): CAN <-> Ethernet gateway of a CS2 (cs2CAN-Protokoll-2_0, 1.2.7), packets of 13 bytes over TCP port 15731 (up to 4 clients) and UDP (15731 in, 15730 out, broadcast). A `TrackListener`: `ctrl.addListener(&gateway)`, then `ctrl.poll()`. Frames from the network keep their hash (`TrackController::forwardMessage()`). Packets: `TrackMessage::toCs2Packet()` / `fromCs2Packet()`. Example `06.Tools/Cs2Gateway`.
- Include `<Railuino.h>` only. Incoming messages (MS2, feedback): `onMessage()` + `poll()`, see the `06.Tools/Monitor` example; text commands: `CommandParser`; protocol constants: `MarklinProtocol.h`. The constructor always takes the hash first: `TrackController(hash, debug = false, timeout_ms = 1000, loopback = false)`.
- UID and hash (0.16): the controller has a device UID on the CAN bus, made once (ESP32: MAC address; AVR: chip serial number, or noise) and stored (Preferences / last 8 bytes of EEPROM); `setUid()` gives one. With hash `0`, the hash is computed from the UID as Märklin devices do, checked at start and on every received frame, and changed on a collision; pings are answered. See [extras/UID_et_hash.md](extras/UID_et_hash.md) (French).
- MFX: `MfxRegistry` keeps UID -> Loc-ID; observer mode with an MS2 (learns its Bind messages), master mode without (Discovery, Bind, Verify). See `examples/03.Mfx`.
- Link S88: `LinkS88` uses a Märklin L88 (60883) without a Central Station: finds it, wakes it up, reads the description of its settings, changes them (`setChannel()`), and decodes its contacts (`onContact()`), all in `ctrl.poll()`. See `examples/05.S88/L88-Monitor` (Serial Monitor) and `05.S88/L88-WiFiConfig` (ESP32, settings page in the browser).
- CAN drivers: `Esp32TwaiDriver` (ESP32 default, ACAN_ESP32), `Esp32IdfTwaiDriver` (ESP32, TWAI driver of the ESP-IDF: errata workarounds, bus-off recovery, counters, `setDropWhenAlone()`; `-DRAILUINO_ESP32_IDF_TWAI` makes it the default) and `Mcp2515Driver` (AVR default, also on ESP32). Pass one to `TrackController(can, hash)` to choose; derive `CanDriver` for another controller. ESP32 pins go to `begin(rx, tx)`.
- **MCP2515 modules: check the quartz.** Most cheap modules have an 8 MHz quartz; the default is 16 MHz. Declare the driver: `Mcp2515Driver can(10, 2, 8000000UL); TrackController ctrl(can, 0xDF24);` (the examples have an `MCP2515_QUARTZ` constant). A `#define RAILUINO_MCP2515_QUARTZ` in the sketch has no effect; `-D RAILUINO_MCP2515_QUARTZ=...` build flags work with PlatformIO.
- **Arduino IDE, Uno and Mega:** include `<ACAN2515.h>` before `<Railuino.h>`, otherwise the IDE does not find the library ("'ACAN2515' does not name a type").
- Examples are in `examples/01.Controller` (see the table above). TcpCommand and WebControl need an ESP32 and a `secrets.h` file created from `secrets.h.example`.
- Development: `platformio.ini` builds one example against `src/`; `pio test -e native` runs the unit tests; `sh extras/build_examples.sh` builds every example. GitHub Actions runs both on every push.

License: LGPL 2.1 or later for the library, CC0 for the examples.
