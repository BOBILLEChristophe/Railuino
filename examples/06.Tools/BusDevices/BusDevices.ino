/*********************************************************************
 * Railuino - Hacking your Märklin
 *
 * Copyright (C) 2026 christophe bobille
 *
 * This example is free software; you can redistribute it and/or
 * modify it under the terms of the Creative Commons Zero License,
 * version 1.0, as published by the Creative Commons Organisation.
 * This effectively puts the file into the public domain.
 *
 * This example is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * LICENSE file for more details.
 */

/*
 * FR — Inventaire des appareils du bus CAN Märklin
 *
 * Envoie un ping (commande 0x18, sans données) sur le bus : chaque
 * appareil répond avec sa réponse au ping (cs2CAN-Protokoll-2_0.pdf,
 * § 3.3, « Teilnehmer Ping ») :
 *
 *   données 0-3 : UID de l'appareil
 *   données 4-5 : version du logiciel (majeure, mineure)
 *   données 6-7 : type d'appareil
 *
 * et le hash de ses trames dans l'identifiant CAN. L'exemple rassemble
 * les réponses pendant PING_WAIT_MS, une ligne par appareil (une même UID
 * n'est affichée qu'une fois), et traduit le type :
 *
 *   UID 0x5338 8A8A  hash 0xCF32  version 1.0   type 0x0040  Link S88 (60883) / passerelle S88
 *   UID 0x4743 3A6D  hash 0x4711  version 1.47  type 0x0011  Gleisbox (60113 / 60116)
 *
 * Commandes du moniteur série (115200 bauds) :
 *   p : nouvel inventaire        (aussi toutes les SCAN_EVERY_MS si > 0)
 *
 * Un Link S88 (L88) sans Central Station reste endormi dans son
 * bootloader et ne répond pas au ping. Avec WAKE_L88 = true (par défaut),
 * l'exemple le cherche et le réveille d'abord (classe LinkS88), puis fait
 * l'inventaire : comptez une dizaine de secondes après sa mise sous
 * tension. Un autre appareil qui ne répond pas au ping (ancien décodeur)
 * n'apparaît pas.
 *
 * EN — Inventory of the devices on the Märklin CAN bus
 *
 * Sends a ping (command 0x18, no data) on the bus: every device answers
 * with its UID (data 0-3), its software version (4-5, major, minor) and
 * its device type (6-7), and with the hash of its frames in the CAN
 * identifier. The example gathers the answers for PING_WAIT_MS, prints
 * one line per device (a UID once) and names its type.
 *
 * Serial monitor commands (115200 baud):
 *   p : new inventory            (also every SCAN_EVERY_MS if > 0)
 *
 * A Link S88 (L88) without a Central Station stays asleep in its
 * bootloader and does not answer the ping. With WAKE_L88 = true (default),
 * the example first finds and wakes it up (LinkS88 class), then makes the
 * inventory: count about ten seconds after it is switched on. Another
 * device that does not answer the ping (old decoder) is not listed.
 */

#if defined(ARDUINO_ARCH_AVR)
#include <ACAN2515.h> // Uno / Mega: lets the Arduino IDE find the MCP2515 library
#endif
#include <Railuino.h>

#if defined(ARDUINO_ARCH_ESP32)
// FR : broches CAN de l'ESP32 (contrôleur TWAI).
// EN : CAN pins of the ESP32 (TWAI controller).
constexpr uint8_t CAN_RX = 22;
constexpr uint8_t CAN_TX = 23;
#endif
#if defined(ARDUINO_ARCH_AVR)
// FR : Uno / Mega : module MCP2515 sur le bus SPI, CS 10, INT 2. Indiquez
//      la fréquence écrite sur son quartz : 8 MHz sur la plupart des modules.
// EN : Uno / Mega: MCP2515 module on the SPI bus, CS 10, INT 2. Set the
//      frequency written on its quartz: most cheap modules have 8 MHz.
constexpr uint32_t MCP2515_QUARTZ = 16000000UL; // 8000000UL for 8 MHz
Mcp2515Driver can(10, 2, MCP2515_QUARTZ);       // CS, INT, quartz
#endif

// FR : temps laissé aux appareils pour répondre (ms).
// EN : time given to the devices to answer (ms).
constexpr uint32_t PING_WAIT_MS = 1000;
// FR : nouvel inventaire automatique toutes les ... ms (0 : seulement avec « p »).
// EN : new inventory every ... ms (0: only with "p").
constexpr uint32_t SCAN_EVERY_MS = 0;
// FR : true : réveille d'abord un Link S88 endormi (attente WAKE_WAIT_MS au plus).
// EN : true: first wakes up a sleeping Link S88 (waits WAKE_WAIT_MS at most).
constexpr bool WAKE_L88 = true;
constexpr uint32_t WAKE_WAIT_MS = 10000;
// FR : nombre maximal d'appareils retenus par inventaire.
// EN : most devices kept per inventory.
#if defined(ARDUINO_ARCH_AVR)
constexpr uint8_t MAX_DEVICES = 8; // FR : RAM du Uno / EN : RAM of the Uno
#else
constexpr uint8_t MAX_DEVICES = 24;
#endif

#if defined(ARDUINO_ARCH_AVR)
TrackController ctrl(can, 0, false);
#else
TrackController ctrl(0, false);
#endif

// FR : réveille le Link S88 (réponse au bootloader, puis identifiant).
// EN : wakes up the Link S88 (bootloader answer, then identifier).
LinkS88 l88(ctrl);

struct BusDevice
{
  uint32_t uid;
  uint16_t hash;
  uint8_t major;
  uint8_t minor;
  uint16_t type;
};

BusDevice devices[MAX_DEVICES];
uint8_t deviceCount = 0;
uint32_t lastScan = 0;

/*
 * FR : nom du type d'appareil. Le protocole CS2 2.0 ne définit que
 *      0x0000, 0x0010, 0x0020, 0x0030, 0xFFE0 et 0xFFFF ; les autres
 *      valeurs ont été relevées sur des appareils réels.
 * EN : name of the device type. The CS2 protocol 2.0 defines only
 *      0x0000, 0x0010, 0x0020, 0x0030, 0xFFE0 and 0xFFFF; the others
 *      were seen on real devices.
 */
const __FlashStringHelper *typeName(uint16_t type)
{
  switch (type)
  {
  case Marklin::Device::TrackFormatProcessor:
    return F("track format processor (60213/60214/60215), booster");
  case Marklin::Device::Gleisbox:
    return F("Gleisbox (60112 / 60113)");
  case Marklin::Device::GleisboxNew:
    return F("Gleisbox (60113 / 60116, recent firmware)");
  case Marklin::Device::Connect6021:
    return F("Connect 6021 (60128)");
  case Marklin::Device::MS2:
    return F("Mobile Station 2 (60653)");
  case Marklin::Device::LinkS88:
    return F("Link S88 (60883) / S88 gateway");
  case Marklin::Device::Wireless:
    return F("wireless device");
  case Marklin::Device::CS2Master:
    return F("Central Station 2/3 (master)");
  case Marklin::Device::Railuino:
    return F("Railuino");
  case Marklin::Device::RailuinoTurnouts:
    return F("Railuino, solenoid turnouts node (CanTurnouts)");
  case Marklin::Device::RailuinoServos:
    return F("Railuino, servo turnouts node (CanServos)");
  case Marklin::Device::RocrailGC2a:
    return F("Rocrail CAN-GC2a (16 I/O)");
  case Marklin::Device::RocrailPi01:
    return F("Rocrail Pi01CAN");
  case Marklin::Device::RocrailWio:
    return F("Rocrail WIO");
  case Marklin::Device::Rocrail:
    return F("Rocrail node");
  default:
    if (type >= 0x0031 && type <= 0x003F)
      return F("Mobile Station 2 (other variant)");
    return F("unknown type");
  }
}

void printHex(uint32_t value, uint8_t digits)
{
  for (int8_t shift = (digits - 1) * 4; shift >= 0; shift -= 4)
    Serial.print((value >> shift) & 0x0F, HEX);
}

bool scanning = false;

// FR : appelée par ctrl.poll() pour chaque trame reçue.
// EN : called by ctrl.poll() for every frame received.
void remember(const TrackMessage &m, void *)
{
  if (!scanning)
    return;
  // FR : réponse au ping : 8 octets, bit de réponse.
  // EN : ping answer: 8 bytes, response bit.
  if (m.command != Marklin::Cmd::Ping || !m.response || m.length < 8)
    return;
  const uint32_t uid = m.uid();
  for (uint8_t i = 0; i < deviceCount; i++)
    if (devices[i].uid == uid)
      return; // FR : déjà vu / EN : already seen
  if (deviceCount >= MAX_DEVICES)
    return;
  BusDevice &d = devices[deviceCount++];
  d.uid = uid;
  d.hash = m.hash;
  d.major = m.data[4];
  d.minor = m.data[5];
  d.type = (uint16_t)(m.data[6] << 8 | m.data[7]);
}

void scan()
{
  deviceCount = 0;
  Serial.println();
  Serial.println(F("Ping..."));

  // FR : ping : commande 0x18, UID 0, sans données.
  // EN : ping: command 0x18, UID 0, no data.
  TrackMessage ping = TrackMessage::make(Marklin::Cmd::Ping, 0, 0);
  if (!ctrl.sendMessage(ping))
  {
    Serial.println(F("!!! Ping not sent (CAN bus)"));
    return;
  }

  // FR : toutes les trames reçues pendant PING_WAIT_MS passent par
  //      remember() ; seules les réponses au ping sont retenues.
  // EN : every frame received for PING_WAIT_MS goes through remember();
  //      only the ping answers are kept.
  scanning = true;
  const uint32_t start = millis();
  while (millis() - start < PING_WAIT_MS)
  {
    ctrl.poll();
    yield();
  }
  scanning = false;

  Serial.print(deviceCount);
  Serial.println(F(" device(s) on the bus, besides this one:"));
  for (uint8_t i = 0; i < deviceCount; i++)
  {
    const BusDevice &d = devices[i];
    Serial.print(F("  UID 0x"));
    printHex(d.uid >> 16, 4);
    Serial.print(' ');
    printHex(d.uid & 0xFFFF, 4);
    Serial.print(F("  hash 0x"));
    printHex(d.hash, 4);
    Serial.print(F("  version "));
    Serial.print(d.major);
    Serial.print('.');
    Serial.print(d.minor);
    Serial.print(F("  type 0x"));
    printHex(d.type, 4);
    Serial.print(F("  "));
    Serial.println(typeName(d.type));
  }
  Serial.print(F("This one: UID 0x"));
  printHex(ctrl.getUid() >> 16, 4);
  Serial.print(' ');
  printHex(ctrl.getUid() & 0xFFFF, 4);
  Serial.print(F("  hash 0x"));
  printHex(ctrl.getHash(), 4);
  Serial.println(F("  (Railuino)"));
  lastScan = millis();
}

void setup()
{
  Serial.begin(115200);
  while (!Serial)
    ;

  Serial.println(F("Railuino - devices on the Märklin CAN bus"));
#if defined(ARDUINO_ARCH_ESP32)
  const bool ok = ctrl.begin(CAN_RX, CAN_TX);
#else
  const bool ok = ctrl.begin();
#endif
  if (!ok)
  {
    Serial.println(F("!!! CAN bus not started"));
    while (true)
      delay(1000);
  }
  ctrl.onMessage(remember);

  if (WAKE_L88)
  {
    // FR : cherche un Link S88 et le réveille s'il dort.
    // EN : looks for a Link S88 and wakes it up if it sleeps.
    l88.begin();
    Serial.print(F("Looking for a Link S88"));
    const uint32_t start = millis();
    while (!l88.present() && millis() - start < WAKE_WAIT_MS)
    {
      ctrl.poll();
      static uint32_t dot = 0;
      if (millis() - dot >= 1000)
      {
        dot = millis();
        Serial.print('.');
      }
      yield();
    }
    Serial.println(l88.present() ? F(" awake") : F(" none"));
  }

  scan();
  Serial.println(F("Type p for a new inventory."));
}

void loop()
{
  if (Serial.available() > 0 && Serial.read() == 'p')
    scan();
  if (SCAN_EVERY_MS > 0 && millis() - lastScan >= SCAN_EVERY_MS)
    scan();
  ctrl.poll(); // FR : répond aux pings des autres / EN : answers the pings of the others
}
