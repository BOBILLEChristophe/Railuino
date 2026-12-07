# S88 Feedback Examples / Exemples de rétrosignalisation S88

This folder contains complementary sketches for S88 feedback on the Märklin CAN bus, compatible out-of-the-box with **ESP32** (`ARDUINO_ARCH_ESP32`) and **Arduino Uno / Mega** (`ARDUINO_ARCH_AVR`).

Ce dossier contient des exemples complémentaires pour la gestion de la rétrosignalisation S88 sur le bus CAN Märklin, compatibles automatiquement avec **ESP32** (`ARDUINO_ARCH_ESP32`) et **Arduino Uno / Mega** (`ARDUINO_ARCH_AVR`).

---

## 1. Included Sketches / Programmes inclus

### `S88-to-CAN-Bridge`
* **EN:** Reads physical S88 shift-register modules wired directly to the microcontroller (via `TrackReporterS88`), broadcasts state changes onto the Märklin CAN bus as official `0x11` frames, and answers on-demand CAN polling queries (`0x10` / `0x11`). The chain is read with `reporter.update()`, one module per turn of `loop()`, so the CAN frames keep being handled even with 32 modules.
* **FR :** Lit des modules S88 filaires branchés directement sur le microcontrôleur (via `TrackReporterS88`), diffuse les changements d'état sur le bus CAN Märklin sous forme de trames officielles `0x11`, et répond aux requêtes d'interrogation CAN à la demande (`0x10` / `0x11`). La chaîne est lue avec `reporter.update()`, un module par tour de `loop()` : les trames CAN continuent d'être traitées, même avec 32 modules.

### `S88-Local-Monitor`
* **EN:** Reads physical S88 shift-register modules wired directly to the board (via `TrackReporterS88`, without any CAN bus interface) and prints contact changes along with a grouped 16-bit binary overview (`Mod 1: 0010 0000 1000 0000`) to the Serial Monitor (`115200` baud).
* **FR :** Lit des modules S88 filaires câblés directement sur la carte (via `TrackReporterS88`, sans aucune interface bus CAN) et affiche dans le moniteur série (`115200` bauds) les changements d'état ainsi qu'une vue binaire groupée sur 16 bits (`Mod 1: 0010 0000 1000 0000`).

### `L88-Monitor`
* **EN:** Uses a Link S88 (Märklin L88, 60883) without a Central Station, with the `LinkS88` class: finds it on the CAN bus, wakes it up if it sleeps, reads the description of its settings, sends the wanted number of modules for each bus (`BUS1_MODULES`… at the top of the sketch) when they differ, and prints every contact change with its bus, module and input. Commands in the Serial Monitor: `p` prints the settings again, `s<channel>=<value>` changes a setting (e.g. `s2=3`: 3 modules on bus 1; line ending "New Line"), `c` (ESP32) the counters of the CAN bus. On Uno / Mega the texts of the settings are not kept (RAM): the numbers of the 12 settings are listed at the top of the sketch. Formerly `L88-Config`.
* **FR :** Utilise un Link S88 (Märklin L88, 60883) sans Central Station, avec la classe `LinkS88` : le trouve sur le bus CAN, le réveille s'il dort, lit la description de ses réglages, envoie le nombre de modules voulu pour chaque bus (`BUS1_MODULES`… en tête du programme) s'il diffère, et affiche chaque changement de contact avec son bus, son module et son entrée. Commandes dans le moniteur série : `p` réaffiche les réglages, `s<canal>=<valeur>` change un réglage (par ex. `s2=3` : 3 modules sur le bus 1 ; fin de ligne « Nouvelle ligne »), `c` (ESP32) les compteurs du bus CAN. Sur Uno / Mega, les textes des réglages ne sont pas gardés (RAM) : les numéros des 12 réglages sont rappelés en tête du programme. Anciennement `L88-Config`.

### `L88-WiFiConfig` (ESP32)
* **EN:** Sets a Link S88 from the browser. The ESP32 finds the L88 (`LinkS88` class) and serves a web page built from the descriptions the L88 sends: every setting, translated into French, with its limits (*Appliquer* sends it; the L88 answers accepted or refused and keeps it after a power cut), the state of the contacts per bus and module, and the last S88 events. No Internet connection is needed: the page is served by the ESP32 on your WiFi network (`secrets.h`, copy of `secrets.h.example`) or, without a network after 15 s, on its own access point `Railuino-L88` (password `railuino`, http://192.168.4.1/). The Serial Monitor gives the address of the page.
* **FR :** Règle un Link S88 depuis le navigateur. L'ESP32 trouve le L88 (classe `LinkS88`) et sert une page web construite à partir des descriptions que le L88 envoie : chaque réglage, traduit en français, avec ses limites (*Appliquer* l'envoie ; le L88 répond accepté ou refusé et le garde après une coupure), l'état des contacts par bus et par module, et les derniers événements S88. Aucune connexion Internet n'est nécessaire : la page est servie par l'ESP32 sur votre réseau WiFi (`secrets.h`, copie de `secrets.h.example`) ou, sans réseau au bout de 15 s, sur son propre point d'accès `Railuino-L88` (mot de passe `railuino`, http://192.168.4.1/). Le moniteur série donne l'adresse de la page.

### `L88-Stop`
* **EN:** Stops a locomotive when it reaches a feedback contact read by a Link S88 (Märklin L88, 60883) on the same CAN bus. The watched contact (`CONTACT`: 1-16 for the L88 inputs, 1001… bus 1, 2001… bus 2, 3001… bus 3), the locomotive (`LOCO`, e.g. `Marklin::Addr::MFX + 7`) and optionally the L88 identifier (`L88_DEVICE`) are `constexpr` at the top of the sketch. Railuino only listens: the L88 must already be configured (it keeps its settings).
* **FR :** Arrête une locomotive quand elle arrive sur un contact de rétrosignalisation lu par un Link S88 (Märklin L88, 60883) relié au même bus CAN. Le contact surveillé (`CONTACT` : 1-16 pour les entrées du L88, 1001… bus 1, 2001… bus 2, 3001… bus 3), la locomotive (`LOCO`, par ex. `Marklin::Addr::MFX + 7`) et, si besoin, l'identifiant du L88 (`L88_DEVICE`) sont des `constexpr` en tête du programme. Railuino ne fait qu'écouter : le L88 doit déjà être configuré (il garde ses réglages).

---

## 2. Wiring / Câblage matériel

### CAN Bus Interface / Interface Bus CAN (250 kbit/s)

| Signal | ESP32 (TWAI + SN65HVD230) | Arduino Uno (MCP2515 SPI) | Arduino Mega (MCP2515 SPI) |
| :--- | :--- | :--- | :--- |
| **CAN TX** | `GPIO 23` | *Via MCP2515* | *Via MCP2515* |
| **CAN RX** | `GPIO 22` | *Via MCP2515* | *Via MCP2515* |
| **SPI SCK** | — | `D13` | `D52` |
| **SPI MISO** | — | `D12` | `D50` |
| **SPI MOSI** | — | `D11` | `D51` |
| **MCP2515 CS** | — | `D10` | `D10` |
| **MCP2515 INT** | — | `D2` | `D2` |

> **Note (MCP2515 Quartz) :** Check the crystal frequency printed on your MCP2515 board (`8000000UL` for 8 MHz or `16000000UL` for 16 MHz) and update `MCP2515_QUARTZ` in the sketch accordingly.  
> **Note (Quartz MCP2515) :** Vérifiez la fréquence inscrite sur le quartz de votre module MCP2515 (`8000000UL` pour 8 MHz ou `16000000UL` pour 16 MHz) et ajustez `MCP2515_QUARTZ` dans le code en conséquence.

### S88 Bus (`S88-to-CAN-Bridge` only / uniquement)

| S88 Pin (6-pin / RJ45) | Direction | ESP32 Pin | Arduino Uno / Mega Pin |
| :--- | :--- | :--- | :--- |
| **DATA** | S88 → MCU | `GPIO 33` | `D4` |
| **CLOCK** | MCU → S88 | `GPIO 25` | `D5` |
| **LOAD (PS)** | MCU → S88 | `GPIO 26` | `D6` |
| **RESET** | MCU → S88 | `GPIO 27` | `D7` |
| **GND** | Common | `GND` | `GND` |
| **+5V (VCC)** | Power | `5V` *(see note)* | `5V` |

> ⚠️ **Voltage Level Warning (ESP32) :** Classic Märklin S88 modules operate at **5 V**, whereas ESP32 GPIOs are **3.3 V** tolerant only. Use a level shifter (or a voltage divider on the `DATA` line from S88 to `GPIO 33`) when powering S88 modules at 5 V with an ESP32.  
> ⚠️ **Attention aux niveaux logiques (ESP32) :** Les modules S88 classiques fonctionnent en **5 V**, alors que les broches de l'ESP32 sont en **3,3 V**. Utilisez un adaptateur de niveau logique (ou un pont diviseur sur la ligne `DATA` entre le S88 et `GPIO 33`) si vos modules S88 sont alimentés en 5 V avec un ESP32.
> ⚠️ **12 V S88-N modules:** with modules supplied with 12 V, a level shifter is needed in both directions with any board (ESP32, Uno or Mega): `DATA` must not bring 12 V to the board, and a 3.3 V or 5 V `CLOCK` / `LOAD` / `RESET` is too low for CMOS circuits supplied with 12 V.  
> ⚠️ **Modules S88-N en 12 V :** avec des modules alimentés en 12 V, un adaptateur de niveau est nécessaire dans les deux sens, quelle que soit la carte (ESP32, Uno ou Mega) : `DATA` ne doit pas amener 12 V sur la carte, et des signaux `CLOCK` / `LOAD` / `RESET` en 3,3 V ou 5 V sont trop faibles pour des circuits CMOS alimentés en 12 V.

> **S88 bus speed / Vitesse du bus S88:** `reporter.setBitTime(200);` slows the bus down (one bit every 200 µs instead of 100 µs) for long cables. / ralentit le bus (un bit toutes les 200 µs au lieu de 100 µs) pour des câbles longs.

> **Blocking or not / Bloquant ou non:** `reporter.refresh()` reads the whole chain at once and blocks the program meanwhile (about 55 ms for 32 modules); `reporter.update()` reads one module per call and returns `true` when the whole chain has been read, without blocking `loop()`. Use `update()` as soon as the CAN bus is used. / `reporter.refresh()` lit toute la chaîne d'un coup et bloque le programme pendant ce temps (environ 55 ms pour 32 modules) ; `reporter.update()` lit un module par appel et renvoie `true` quand toute la chaîne est lue, sans bloquer `loop()`. Préférez `update()` dès que le bus CAN est utilisé.

---

## 3. Serial Output Format / Format de sortie Série (`115200` baud)

* To see the S88 events sent by a Link S88 or a Central Station, as CSV for a program on the PC, use **`06.Tools/Monitor`** with `CSV = true` (formerly `S88_sniffer`): `S88;<device>;<contact>;<state>`. / Pour voir les événements S88 envoyés par un Link S88 ou une Central Station, en CSV pour un programme sur le PC, utilisez **`06.Tools/Monitor`** avec `CSV = true` (anciennement `S88_sniffer`).
* **`S88-to-CAN-Bridge`** outputs transmitted bus events:
  ```text
  READY;S88-to-CAN-Bridge
  TX;S88;1;1
  TX;S88;1;0
  ```
  *(Format: `<PREFIX>;<Contact_1..512>;<State_0_or_1>`)*



