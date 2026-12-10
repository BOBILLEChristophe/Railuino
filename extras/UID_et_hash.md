# UID et hash de Railuino sur le bus CAN Märklin

*Depuis la version 0.16.0.*

Chaque appareil branché sur le bus CAN Märklin (Gleisbox, MS2, CS2, Link S88…) a une **UID** de 32 bits, qui l'identifie, et un **hash** de 16 bits, placé dans l'identifiant de chacune de ses trames CAN. Jusqu'à la version 0.14, Railuino n'avait pas d'UID et tirait son hash au hasard. Cette page explique ce qui a changé et pourquoi.

## Pourquoi un hash, et pourquoi il doit être unique

En dehors du hash, l'identifiant CAN de 29 bits d'une trame Märklin (priorité, commande, bit de réponse) ne contient ni adresse d'expéditeur ni adresse de destinataire : le destinataire éventuel, une locomotive ou un appareil, est désigné dans les données. Si deux appareils envoient au même instant la même commande, par exemple une vitesse, avec des données différentes, leurs trames ont le même identifiant CAN. L'arbitrage du bus ne peut alors pas les départager : les deux trames sont détruites et réémises, parfois plusieurs fois de suite.

Le hash règle ce problème en rendant l'identifiant propre à chaque expéditeur. Le protocole CAN de la CS2 (`cs2CAN-Protokoll-2_0.pdf`, § 1.2.4) prévoit :

- le hash se calcule à partir de l'UID de l'appareil : les 16 bits de poids fort XOR les 16 bits de poids faible, puis la valeur `110` est insérée dans les bits 7 à 9 (les bits 7 à 12 du XOR remontent de trois positions) ;
- ce motif `110` dans les bits 7 à 9 évite qu'une trame soit confondue avec une trame de l'ancienne CS1 ;
- **chaque appareil surveille les hashes qu'il reçoit**, et s'il reçoit le sien, il doit en choisir un autre.

Un appareil qui répond à une commande met toujours **son propre** hash dans l'identifiant, jamais celui du demandeur.

## Ce qui n'allait pas avant la version 0.16

1. **Sur Uno et Mega, toutes les cartes avaient le même hash.** `random()` n'était jamais initialisé, donc il donnait la même valeur à chaque démarrage et sur toutes les cartes. Sur ESP32, `random()` utilise le générateur matériel : ce défaut n'existait pas.
2. **Deux Railuino ne se voyaient pas.** La vérification consistait à envoyer un ping et à regarder les hashes des réponses. Mais Railuino ne répondait pas lui-même au ping.
3. **La vérification n'avait lieu qu'au démarrage.** Un appareil branché plus tard, ou qui ne répondait pas au ping à ce moment-là (un Link S88 endormi, par exemple), n'était jamais détecté.

## Ce que fait maintenant Railuino

### 1. Une UID, choisie dans cet ordre

| Priorité | Origine de l'UID | Quand |
|---|---|---|
| 1 | **Donnée par le croquis** : `ctrl.setUid(0x52123456)` | Toujours prioritaire |
| 2 | **Enregistrée** lors d'un démarrage précédent | Cas normal, à partir du deuxième démarrage |
| 3 | **Fabriquée au premier démarrage**, puis enregistrée | Carte neuve, ou mémoire effacée |

Au premier démarrage, l'UID est fabriquée ainsi :

| Carte | Source |
|---|---|
| **ESP32** | Les 3 derniers octets de l'adresse MAC. Les 3 premiers identifient le fabricant (Espressif) et sont les mêmes sur toutes les cartes. |
| **AVR avec numéro de série** | Les octets 0x0E à 0x17 de la *signature row* du microcontrôleur, mélangés en 24 bits. Sur l'ATmega328PB, la fiche technique les documente comme numéro de série. Sur l'ATmega328P de l'Uno, ils contiennent le lot, la plaquette et la position de la puce : ils ne sont pas documentés, mais ils diffèrent d'une puce à l'autre. Une même puce redonne toujours la même UID, même après un effacement de l'EEPROM. |
| **AVR sans numéro exploitable** | Un mélange de sources de hasard : le bruit d'une entrée analogique laissée en l'air (`A0` par défaut, qui est seulement lue), les variations de durée des mesures, la date et l'heure de compilation. |

La date et l'heure de compilation ne servent jamais seules. Deux cartes chargées avec la même compilation auraient sinon exactement la même UID, ce qui est le cas le plus probable quand on prépare plusieurs cartes d'affilée.

**Format de l'UID :** `0x52` (« R » pour Railuino) suivi de 24 bits, par exemple `0x52A1B2C3`. Märklin réserve certaines valeurs :

- `0x0000 0000` à `0x0000 FFFF` : ce sont les identifiants des locomotives et des accessoires (Loc-ID, § 1.3.1.2), par exemple `0x4007` pour la loco MFX de SID 7 ;
- `0x0000 0000` : adresse de diffusion à tous (§ 1.3.1.1) ;
- `0xFFFF FFFF` : UID non initialisée (§ 1.3.1.1).

Le préfixe `0x52` garantit qu'une UID fabriquée par Railuino ne tombe jamais sur l'une de ces valeurs. `setUid()` refuse ces valeurs et renvoie alors `false`.

**Où l'UID est enregistrée :**

| Carte | Emplacement |
|---|---|
| ESP32 | Preferences (NVS), espace `railuino`, clé `uid` |
| AVR | Les **8 derniers octets de l'EEPROM** : `'R' 'L'`, l'UID sur 4 octets, une version et un octet de contrôle. La table MFX de `MfxRegistry` commence à l'adresse 0, il n'y a donc pas de chevauchement. |

L'UID n'est écrite qu'une fois, et seulement si elle a changé : l'EEPROM ne s'use pas. Une EEPROM vierge se lit `0xFF` partout, donc `0xFFFF FFFF`, qui est justement la valeur « non initialisée » de Märklin.

### 2. Un hash calculé à partir de l'UID

```
h    = (UID >> 16) XOR (UID & 0xFFFF)
hash = ((h << 3) & 0xFC00) | 0x0300 | (h & 0x007F)     // bits 9-8-7 = 110
```

Cette formule garde 13 bits du XOR, soit 8192 hashes possibles ; aucune formule ne peut faire mieux, puisque 3 bits sont imposés. C'est celle des appareils Märklin. Elle a été vérifiée sur les réponses au ping relevées sur un vrai bus :

| Appareil | UID | Hash observé | Hash calculé |
|---|---|---|---|
| Link S88 60883 | `0x53385727` | `0x231F` | `0x231F` |
| Passerelle S88 | `0x43420000` | `0x1B42` | `0x1B42` |
| Passerelle S88 | `0x43425553` | `0xB311` | `0xB311` |

Le hash est donc le même à chaque démarrage, ce qui facilite la lecture des relevés du bus.

### 3. Une vérification au démarrage, puis permanente

- **Au démarrage**, `begin()` envoie un ping et écoute les réponses pendant le délai d'attente (`setTimeout()`, 1 s par défaut). Si un appareil utilise déjà le hash, Railuino en choisit un autre et le vérifie à nouveau.
- **Ensuite, chaque trame reçue est contrôlée** dans `receiveMessage()`, donc dans `poll()` et pendant l'attente des réponses. Si une trame d'un autre appareil porte notre hash, Railuino en change. **Seul le hash change, l'UID reste la même.** Au démarrage suivant, Railuino repart du hash calculé depuis l'UID, et la vérification refait son travail.

**Exceptions.** Dans trois commandes, le champ hash ne contient pas le hash de l'expéditeur ; elles sont ignorées pour cette vérification :

| Commande | Contenu du champ hash |
|---|---|
| `0x21` Config Data Stream | Le hash du **destinataire**, quand le flux répond à une demande (§ 7.2) |
| `0x1D` Statusdaten | Un numéro de paquet (§ 6.x) |
| `0x1B` Bootloader / mise à jour | Un numéro de paquet |

**Le nouveau hash évite ceux déjà vus.** Railuino retient les hashes des autres appareils qu'il voit passer sur le bus : les 16 derniers par défaut (`RAILUINO_SEEN_HASHES` dans `Config.h`, 2 octets chacun), sans compter les numéros de paquet et les hashes qui n'ont pas la forme Märklin (bits 7 à 9 différents de 110). Après une collision, le nouveau hash est tiré au hasard, puis retiré tant qu'il est égal à l'ancien ou à l'un d'eux (`isHashSeen()`). Avant cette version, il n'était comparé qu'à l'ancien, et seul le ping du démarrage pouvait rattraper un nouveau hash déjà pris.

Chaque changement de hash est compté (`getHashChanges()`) et signalé dans le journal :

```
!!! Hash 0x0362 used by another device (command 0x18), new hash 0x4F35
```

### 4. Une réponse au ping

Comme tous les appareils Märklin, Railuino répond maintenant au ping (commande `0x18`, § 6.1) :

| Octets | Contenu |
|---|---|
| 0 à 3 | UID |
| 4 et 5 | Version de la bibliothèque (majeure, mineure) |
| 6 et 7 | Type d'appareil, `0x5200` par défaut (`Marklin::Device::Railuino`) |

C'est ce qui permet à deux Railuino sur le même bus de voir le hash l'un de l'autre.

Märklin n'a défini que quelques types d'appareils : `0x0000` (processeur de format de voie, booster), `0x0010` (Gleisbox), `0x0020` (Connect 6021), `0x0030` (MS2), `0xFFE0` (appareils sans fil), `0xFFFF` (CS2 maître). Le Link S88 répond `0x0040`. La valeur `0x5200` n'est pas une valeur Märklin. Elle peut être changée avec `setDeviceType()`, et la réponse au ping peut être coupée avec `setAnswerPing(false)`.

Les nœuds Railuino annoncent leur rôle, pour que Monitor et BusDevices les distinguent :

| Type | Constante | Appareil |
|---|---|---|
| `0x5200` | `Marklin::Device::Railuino` | Railuino (par défaut : centrale, outil...) |
| `0x5210` | `Marklin::Device::RailuinoTurnouts` | nœud d'aiguillages à bobines (exemple CanTurnouts) |
| `0x5211` | `Marklin::Device::RailuinoServos` | nœud d'aiguillages à servos (exemple CanServos) |

Monitor et BusDevices reconnaissent aussi les nœuds CAN de Rocrail, d'après les valeurs des sources de Rocrail communiquées par son auteur : `0x460C` (CAN-GC2a), `0x4681` (Pi01CAN), `0x46FE` (WIO), `0x46FF` (autre nœud Rocrail).

## Utilisation

**Dans la plupart des cas, il n'y a rien à faire** : il suffit de ne pas donner de hash au constructeur, ou de donner `0`, comme dans les exemples.

```cpp
TrackController ctrl(0, DEBUG);   // hash 0 : calculé à partir de l'UID

void setup() {
  Serial.begin(115200);
  ctrl.begin();
  Serial.print("UID 0x");  Serial.println(ctrl.getUid(), HEX);
  Serial.print("Hash 0x"); Serial.println(ctrl.getHash(), HEX);
}
```

En mode débogage, `begin()` affiche aussi l'UID, son origine et le hash :

```
UID 0x52A1B2C3 (stored), hash 0x0362
```

**Remplacer une carte en panne sans changer d'UID.** Relevez l'UID de l'ancienne carte, puis sur la nouvelle :

```cpp
ctrl.setUid(0x52A1B2C3, true);   // true : enregistrée, inutile de la redonner ensuite
ctrl.begin();
```

**Imposer une UID à chaque démarrage, sans l'enregistrer :** `ctrl.setUid(0x52A1B2C3);`, avant `begin()`.

**Votre croquis utilise la fin de l'EEPROM (AVR) :** appelez `ctrl.setUidStorage(false)` avant `begin()`. L'UID est alors refabriquée à chaque démarrage ; elle reste la même si la puce a un numéro de série. Avec PlatformIO, on peut aussi déplacer l'enregistrement :

```ini
build_flags = -D RAILUINO_UID_EEPROM_ADDRESS=512
```

Comme pour le quartz du MCP2515, un `#define` placé dans le croquis n'a aucun effet : la bibliothèque est compilée à part. L'entrée analogique lue pour le bruit se change de la même façon (`-D RAILUINO_UID_ANALOG_PIN=A3`).

**Effacer l'UID enregistrée**, pour qu'une nouvelle soit fabriquée au prochain démarrage : `DeviceUid::forget();`.

## Compatibilité avec les croquis existants

- **Un croquis qui donne un hash**, par exemple `TrackController ctrl(0xDF24)`, le garde. Il n'est pas vérifié au démarrage, comme avant, mais il est maintenant surveillé en permanence et changé en cas de collision. Le croquis reçoit quand même une UID, utilisée pour répondre au ping.
- **Sur AVR, les 8 derniers octets de l'EEPROM sont maintenant utilisés** (voir plus haut pour l'éviter).
- `generateHash()` existe toujours. Au lieu de tirer un hash au hasard, elle part du hash calculé depuis l'UID et le vérifie par un ping.

## Points à vérifier sur un réseau réel

- Comment une MS2, une CS2 ou une CS3 réagissent à un appareil qui répond au ping avec un type inconnu (`0x5200`). En cas de problème : `setAnswerPing(false)`, ou un autre type avec `setDeviceType()`.
- La présence d'octets de lot différents d'une puce à l'autre dans la *signature row* de l'ATmega2560 (Mega). S'ils sont tous identiques, Railuino passe automatiquement aux sources de hasard.
