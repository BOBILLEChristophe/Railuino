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
 * FR — Sniffer du bus CAN Märklin
 *
 * Écoute le bus sans rien commander et affiche chaque trame des autres
 * appareils (CS2/CS3, MS2, Gleisbox, Link S88...), brute puis traduite :
 * commande système, loco (adresse, vitesse, sens, fonction), CV,
 * accessoire, événement S88 (appareil, contact, bus, module, entrée, durée
 * de l'état précédent), ping (version et type d'appareil), bootloader,
 * description d'appareil... Les autres commandes restent en brut.
 *
 *   hash R cmd lg données                    émetteur traduction
 *   8B23   04 6 00 00 40 07 00 64             MS2      loco 0x4007 (16391) speed 100
 *   CF32 R 11 8 00 8A 03 F4 00 01 1A 68       L88      S88 device 138 contact 1012 (bus 1, module 1, input 12) occupied, previous state 67.60 s
 *
 * R : réponse (bit de réponse du protocole) ; sans R : demande ou commande.
 * L'émetteur se déduit du hash, dès que l'appareil a répondu à un ping
 * (la MS2 en envoie toutes les 12 s) ; « ? » avant.
 * Pilotez une loco depuis la MS2 pour lire son adresse actuelle (Loc-ID),
 * par exemple après que la MS2 lui a donné un nouveau SID MFX.
 *
 * Seul sur le bus, le sniffer n'entend rien : il faut au moins un appareil
 * qui émet (centrale, MS2...).
 *
 * Link S88 : sans CS2/CS3, il reste endormi dans son bootloader (la MS2
 * réveille la Gleisbox, pas le L88) et n'envoie pas ses contacts. Avec
 * WAKE_L88 = true (par défaut), le sniffer le réveille (classe LinkS88) :
 * c'est alors la seule chose qu'il envoie sur le bus. Le L88 répond par
 * ses descriptions (commande 0x1D), affichées elles aussi, puis envoie ses
 * contacts. WAKE_L88 = false : le sniffer n'envoie rien du tout.
 *
 * CSV = true : seuls les événements S88 sont écrits, une ligne par contact,
 * pour un programme sur le PC : S88;<appareil>;<contact>;<état> (1 occupé).
 *
 * EN — Sniffer of the Märklin CAN bus
 *
 * Listens to the bus without sending anything and prints every frame of
 * the other devices (CS2/CS3, MS2, Gleisbox, Link S88...), raw then
 * translated: system command, locomotive (address, speed, direction,
 * function), CV, accessory, S88 event (device, contact, bus, module, input,
 * duration of the former state), ping (version and device type),
 * bootloader, device description... Other commands stay raw.
 *
 * R: answer (response bit of the protocol); no R: request or command.
 * The sender comes from the hash, once the device answered a ping (the
 * MS2 sends one every 12 s); "?" before.
 * Drive a locomotive from the MS2 to read its current address (Loc-ID),
 * e.g. after the MS2 gave it a new MFX SID.
 *
 * Alone on the bus, the sniffer hears nothing: at least one device must
 * send (command station, MS2...).
 *
 * Link S88: without a CS2/CS3 it stays asleep in its bootloader (the MS2
 * wakes up the Gleisbox, not the L88) and sends no contacts. With
 * WAKE_L88 = true (default), the sniffer wakes it up (LinkS88 class): it
 * is then the only thing it sends. The L88 answers with its descriptions
 * (command 0x1D), printed too, then sends its contacts. WAKE_L88 = false:
 * the sniffer sends nothing at all.
 *
 * CSV = true: only the S88 events are written, one line per contact, for
 * a program on the PC: S88;<device>;<contact>;<state> (1 occupied).
 */

#if defined(ARDUINO_ARCH_AVR)
#include <ACAN2515.h> // Uno / Mega: lets the Arduino IDE find the MCP2515 library
#endif
#include <Railuino.h>

// FR : true : événements S88 seuls, en CSV ; false : toutes les trames.
// EN : true: S88 events only, as CSV; false: every frame.
constexpr bool CSV = false;
// FR : true : réveille un Link S88 endormi, pour recevoir ses contacts.
// EN : true: wakes up a sleeping Link S88, to receive its contacts.
constexpr bool WAKE_L88 = true;
// FR : false : masque les pings et leurs réponses (la MS2 en envoie toutes
//      les 12 s, le réveil du L88 toutes les 10 s) ; ils servent quand même
//      à nommer les émetteurs.
// EN : false: hides the pings and their answers (every 12 s from the MS2,
//      every 10 s from the L88 wake-up); still used to name the senders.
constexpr bool SHOW_PINGS = true;

#if defined(ARDUINO_ARCH_ESP32)
// CAN pins of the ESP32 (TWAI controller).
// Broches CAN de l'ESP32 (contrôleur TWAI).
constexpr uint8_t CAN_RX = 22;
constexpr uint8_t CAN_TX = 23;
#endif
#if defined(ARDUINO_ARCH_AVR)
// Uno / Mega: MCP2515 module on the SPI bus, CS 10, INT 2. Set the
// frequency written on its quartz: most cheap modules have 8 MHz.
// Uno / Mega : module MCP2515 sur le bus SPI, CS 10, INT 2. Indiquez la
// fréquence écrite sur son quartz : 8 MHz sur la plupart des modules.
constexpr uint32_t MCP2515_QUARTZ = 16000000UL; // 8000000UL for 8 MHz
Mcp2515Driver can(10, 2, MCP2515_QUARTZ);       // CS, INT, quartz
#endif

#if defined(ARDUINO_ARCH_AVR)
TrackController ctrl(can, 0, false);
#else
TrackController ctrl(0, false);
#endif

LinkS88 l88(ctrl); // FR : réveil du L88 (WAKE_L88) / EN : wake-up of the L88 (WAKE_L88)

// ============================================================================
// FR : outils d'affichage / EN : printing helpers
// ============================================================================

uint16_t word16(const TrackMessage &m, uint8_t i)
{
  return (static_cast<uint16_t>(m.data[i]) << 8) | m.data[i + 1];
}

void printHex(uint32_t value, uint8_t digits)
{
  Serial.print(F("0x"));
  for (int8_t d = digits - 1; d >= 0; d--)
    Serial.print((value >> (4 * d)) & 0x0F, HEX);
}

// FR : UID de la trame, « all » pour 0 / EN : UID of the frame, "all" for 0
void printUid(const TrackMessage &m)
{
  const uint32_t uid = m.uid();
  if (uid == 0)
    Serial.print(F("all"));
  else
    printHex(uid, 8);
}

void printLoco(const TrackMessage &m)
{
  Serial.print(F("loco "));
  printHex(m.uid(), 4);
  Serial.print(F(" ("));
  Serial.print(m.uid());
  Serial.print(F(")"));
}

// FR : durée en 10 ms, en secondes / EN : duration in 10 ms, in seconds
void printDuration(uint16_t d)
{
  Serial.print(d / 100);
  Serial.print('.');
  if (d % 100 < 10)
    Serial.print('0');
  Serial.print(d % 100);
  Serial.print(F(" s"));
}

// FR : numéro de CV dans data[4..5] (index en haut) / EN : CV number in data[4..5] (index on top)
void printCv(const TrackMessage &m)
{
  Serial.print(F(" CV "));
  Serial.print(word16(m, 4) & 0x03FF);
  const uint8_t index = m.data[4] >> 2;
  if (index != 0)
  {
    Serial.print(F(" index "));
    Serial.print(index);
  }
}

/*
 * FR : nom du type d'appareil (réponse au ping), comme BusDevices.
 * EN : name of the device type (answer to the ping), as BusDevices.
 */
const __FlashStringHelper *typeName(uint16_t type)
{
  switch (type)
  {
  case Marklin::Device::TrackFormatProcessor:
    return F("track format processor / booster");
  case Marklin::Device::Gleisbox:
  case Marklin::Device::GleisboxNew:
    return F("Gleisbox");
  case Marklin::Device::Connect6021:
    return F("Connect 6021");
  case Marklin::Device::MS2:
    return F("Mobile Station 2");
  case Marklin::Device::LinkS88:
    return F("Link S88 / S88 gateway");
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
    return F("Rocrail CAN-GC2a");
  case Marklin::Device::RocrailPi01:
    return F("Rocrail Pi01CAN");
  case Marklin::Device::RocrailWio:
    return F("Rocrail WIO");
  case Marklin::Device::Rocrail:
    return F("Rocrail node");
  default:
    if (type >= 0x0031 && type <= 0x003F)
      return F("Mobile Station 2");
    return F("unknown type");
  }
}

// ============================================================================
// FR : traduction par commande / EN : translation per command
// ============================================================================

void printSystem(const TrackMessage &m)
{
  if (m.length < 5)
  {
    Serial.print(F("system"));
    return;
  }
  const uint8_t sub = m.data[4];
  switch (sub)
  {
  case Marklin::SysCmd::Stop:
    Serial.print(F("power off (stop)"));
    break;
  case Marklin::SysCmd::Go:
    Serial.print(F("power on (go)"));
    break;
  case Marklin::SysCmd::Halt:
    Serial.print(F("halt: every locomotive stops"));
    break;
  case Marklin::SysCmd::LocoEmergency:
    Serial.print(F("emergency stop of "));
    printLoco(m);
    return;
  case Marklin::SysCmd::LocoCycleEnd:
    Serial.print(F("end of cycle of "));
    printLoco(m);
    return;
  case Marklin::SysCmd::LocoProtocol:
    Serial.print(F("track protocol of "));
    printLoco(m);
    return;
  case Marklin::SysCmd::AccessoryTime:
    Serial.print(F("switching time of the accessories"));
    break;
  case Marklin::SysCmd::MfxFastRead:
    Serial.print(F("MFX fast read"));
    break;
  case Marklin::SysCmd::TrackProtocol:
    Serial.print(F("track protocols"));
    break;
  case Marklin::SysCmd::MfxRegCounter:
    Serial.print(F("MFX re-registration counter"));
    break;
  case Marklin::SysCmd::Overload:
    Serial.print(F("OVERLOAD"));
    if (m.length >= 6)
    {
      Serial.print(F(", channel "));
      Serial.print(m.data[5]);
    }
    break;
  case Marklin::SysCmd::Status:
    Serial.print(F("channel"));
    if (m.length >= 6)
    {
      Serial.print(' ');
      Serial.print(m.data[5]);
    }
    if (m.length == 8)
    {
      Serial.print(F(" = "));
      Serial.print(word16(m, 6));
    }
    else if (m.response && m.length == 7)
      Serial.print(m.data[6] ? F(" accepted") : F(" refused"));
    break;
  case Marklin::SysCmd::Identifier:
    Serial.print(F("identifier"));
    if (m.length >= 7)
    {
      Serial.print(' ');
      Serial.print(word16(m, 5));
    }
    break;
  case Marklin::SysCmd::MfxSeek:
    Serial.print(F("MFX seek"));
    break;
  case Marklin::SysCmd::Reset:
    Serial.print(F("system reset"));
    break;
  default:
    Serial.print(F("system, sub-command "));
    printHex(sub, 2);
    break;
  }
  Serial.print(F(", device "));
  printUid(m);
}

// FR : événement S88 (0x11, 8 octets) / EN : S88 event (0x11, 8 bytes)
void printS88Event(const TrackMessage &m)
{
  const uint16_t device = word16(m, 0);
  const uint16_t contact = word16(m, 2);
  Serial.print(F("S88 device "));
  Serial.print(device);
  Serial.print(F(" contact "));
  Serial.print(contact);
  if (LinkS88::busOf(contact) != 0)
  {
    Serial.print(F(" (bus "));
    Serial.print(LinkS88::busOf(contact));
    Serial.print(F(", module "));
    Serial.print(LinkS88::moduleOf(contact));
    Serial.print(F(", input "));
    Serial.print(LinkS88::inputOf(contact));
    Serial.print(')');
  }
  Serial.print(m.data[5] ? F(" occupied") : F(" free"));
  const uint16_t duration = word16(m, 6);
  if (duration != 0xFFFF)
  {
    Serial.print(F(", previous state "));
    printDuration(duration);
  }
}

void describe(const TrackMessage &m)
{
  switch (m.command)
  {
  case Marklin::Cmd::System:
    printSystem(m);
    break;
  case Marklin::Cmd::Discovery:
    Serial.print(F("MFX discovery"));
    break;
  case Marklin::Cmd::Bind:
    Serial.print(F("MFX bind, UID "));
    printUid(m);
    if (m.length >= 6)
    {
      Serial.print(F(", SID "));
      Serial.print(word16(m, 4));
    }
    break;
  case Marklin::Cmd::Verify:
    Serial.print(F("MFX verify, UID "));
    printUid(m);
    break;
  case Marklin::Cmd::Speed:
    printLoco(m);
    if (m.length == 6)
    {
      Serial.print(F(" speed "));
      Serial.print(word16(m, 4));
    }
    else
      Serial.print(F(" speed?"));
    break;
  case Marklin::Cmd::Direction:
    printLoco(m);
    if (m.length == 5)
    {
      Serial.print(F(" direction "));
      Serial.print(m.data[4]);
    }
    else
      Serial.print(F(" direction?"));
    break;
  case Marklin::Cmd::Function:
    printLoco(m);
    if (m.length >= 6)
    {
      Serial.print(F(" function "));
      Serial.print(m.data[4]);
      Serial.print(m.data[5] ? F(" on") : F(" off"));
    }
    else if (m.length == 5)
    {
      Serial.print(F(" function "));
      Serial.print(m.data[4]);
      Serial.print('?');
    }
    break;
  case Marklin::Cmd::ReadConfig:
    Serial.print(F("read "));
    printLoco(m);
    if (m.length >= 6)
      printCv(m);
    if (m.response && m.length >= 7)
    {
      Serial.print(F(" = "));
      Serial.print(m.data[6]);
    }
    else if (m.response)
      Serial.print(F(" not read"));
    break;
  case Marklin::Cmd::WriteConfig:
    Serial.print(F("write "));
    printLoco(m);
    if (m.length >= 7)
    {
      printCv(m);
      Serial.print(F(" = "));
      Serial.print(m.data[6]);
    }
    break;
  case Marklin::Cmd::Accessory:
    Serial.print(F("accessory "));
    printHex(m.uid(), 4);
    if (m.length >= 5)
    {
      Serial.print(F(" position "));
      Serial.print(m.data[4]);
    }
    if (m.length >= 6)
      Serial.print(m.data[5] ? F(" power on") : F(" power off"));
    break;
  case Marklin::Cmd::S88Poll:
    Serial.print(F("S88 polling, device "));
    printUid(m);
    if (m.length >= 5)
    {
      Serial.print(F(", modules "));
      Serial.print(m.data[4]);
    }
    break;
  case Marklin::Cmd::S88Event:
    if (m.length == 8)
      printS88Event(m);
    else if (m.length >= 4)
    {
      Serial.print(F("S88 state query, device "));
      Serial.print(word16(m, 0));
      Serial.print(F(" contact "));
      Serial.print(word16(m, 2));
    }
    break;
  case Marklin::Cmd::Ping:
    if (m.response && m.length == 8)
    {
      Serial.print(F("ping answer, UID "));
      printUid(m);
      Serial.print(F(", version "));
      Serial.print(m.data[4]);
      Serial.print('.');
      Serial.print(m.data[5]);
      Serial.print(F(", "));
      Serial.print(typeName(word16(m, 6)));
    }
    else
      Serial.print(F("ping: who is on the bus?"));
    break;
  case Marklin::Cmd::Bootloader:
    Serial.print(F("bootloader"));
    if (m.length == 0)
      Serial.print(F(" query (all)"));
    else
    {
      Serial.print(F(", device "));
      printUid(m);
      if (m.response && m.length == 8)
      {
        // FR : réponse : version et type, comme au ping / EN : answer: version and type, as for the ping
        Serial.print(F(", version "));
        Serial.print(m.data[4]);
        Serial.print('.');
        Serial.print(m.data[5]);
        Serial.print(F(", "));
        Serial.print(typeName(word16(m, 6)));
        Serial.print(F(" (in its bootloader)"));
      }
      else if (m.length >= 5)
      {
        Serial.print(m.data[4] == 0x11 ? F(", leave the bootloader (0x11)") : F(", byte "));
        if (m.data[4] != 0x11)
          printHex(m.data[4], 2);
      }
    }
    break;
  case Marklin::Cmd::StatusData:
    // FR : paquets : numéro dans le hash (0x0301...) / EN : packets: number in the hash
    if (m.response && m.length == 8 && m.hash >= 0x0301 && m.hash < 0x0340)
    {
      Serial.print(F("description, packet "));
      Serial.print(m.hash - 0x0300);
    }
    else
    {
      Serial.print(m.response ? F("description end, device ") : F("description request, device "));
      printUid(m);
      if (m.length >= 5)
      {
        Serial.print(F(", index "));
        Serial.print(m.data[4]);
      }
      if (m.response && m.length >= 6)
      {
        Serial.print(F(", "));
        Serial.print(m.data[5]);
        Serial.print(F(" packets"));
      }
    }
    break;
  case Marklin::Cmd::ConfigData:
    Serial.print(F("config data query"));
    if (m.length > 0)
    {
      Serial.print(F(" \""));
      for (uint8_t i = 0; i < m.length; i++)
        if (m.data[i] >= 0x20 && m.data[i] < 0x7F)
          Serial.print(static_cast<char>(m.data[i]));
      Serial.print('"');
    }
    break;
  case Marklin::Cmd::ConfigDataStream:
    Serial.print(F("config data stream"));
    break;
  default:
    break; // FR : brut seulement / EN : raw only
  }
}

// ============================================================================
// FR : qui envoie ? Le hash de l'identifiant CAN désigne l'émetteur ; les
//      réponses au ping (et au bootloader) donnent son type.
// EN : who sends? The hash of the CAN identifier names the sender; the
//      answers to the ping (and to the bootloader) give its type.
// ============================================================================

struct Sender
{
  uint16_t hash;
  uint16_t type;
};
constexpr uint8_t MAX_SENDERS = 8;
Sender senders[MAX_SENDERS];
uint8_t senderCount = 0;

void learnSender(const TrackMessage &m)
{
  if (!m.response || m.length != 8 ||
      (m.command != Marklin::Cmd::Ping && m.command != Marklin::Cmd::Bootloader))
    return;
  const uint16_t type = word16(m, 6);
  for (uint8_t i = 0; i < senderCount; i++)
    if (senders[i].hash == m.hash)
    {
      senders[i].type = type;
      return;
    }
  if (senderCount < MAX_SENDERS)
    senders[senderCount++] = {m.hash, type};
}

// FR : nom court du type, sur 9 colonnes / EN : short name of the type, 9 columns
const __FlashStringHelper *shortName(uint16_t type)
{
  switch (type)
  {
  case Marklin::Device::TrackFormatProcessor:
    return F("booster  ");
  case Marklin::Device::Gleisbox:
  case Marklin::Device::GleisboxNew:
    return F("Gleisbox ");
  case Marklin::Device::Connect6021:
    return F("6021     ");
  case Marklin::Device::LinkS88:
    return F("L88      ");
  case Marklin::Device::CS2Master:
    return F("CS2/CS3  ");
  case Marklin::Device::Railuino:
    return F("Railuino ");
  case Marklin::Device::RailuinoTurnouts:
    return F("RL coils ");
  case Marklin::Device::RailuinoServos:
    return F("RL servos");
  case Marklin::Device::RocrailGC2a:
    return F("GC2a     ");
  case Marklin::Device::RocrailPi01:
    return F("Pi01CAN  ");
  case Marklin::Device::RocrailWio:
    return F("WIO      ");
  case Marklin::Device::Rocrail:
    return F("Rocrail  ");
  default:
    if (type == Marklin::Device::MS2 || (type >= 0x0031 && type <= 0x003F))
      return F("MS2      ");
    return F("?        ");
  }
}

// FR : émetteur de la trame, s'il a déjà répondu à un ping ; sinon « ? ».
//      Les paquets d'une description portent un numéro (0x0301...) à la
//      place du hash : « ... ».
// EN : sender of the frame, if it already answered a ping; else "?". The
//      packets of a description carry a number (0x0301...) instead of the
//      hash: "...".
void printSender(const TrackMessage &m)
{
  if (m.command == Marklin::Cmd::StatusData && m.response && m.length == 8 && m.hash >= 0x0301 &&
      m.hash < 0x0340)
  {
    Serial.print(F("...      "));
    return;
  }
  for (uint8_t i = 0; i < senderCount; i++)
    if (senders[i].hash == m.hash)
    {
      Serial.print(shortName(senders[i].type));
      return;
    }
  Serial.print(F("?        "));
}

void onCanMessage(const TrackMessage &m, void *)
{
  learnSender(m);
  if (!SHOW_PINGS && m.command == Marklin::Cmd::Ping)
    return;
  if (CSV)
  {
    if (m.command == Marklin::Cmd::S88Event && m.length == 8)
    {
      Serial.print(F("S88;"));
      Serial.print(word16(m, 0));
      Serial.print(';');
      Serial.print(word16(m, 2));
      Serial.print(';');
      Serial.println(m.data[5]);
    }
    return;
  }

  Serial.print(m); // FR : brut : hash, R, commande, longueur, données / EN : raw
  // FR : aligne la traduction / EN : aligns the translation
  for (uint8_t i = m.length; i < 8; i++)
    Serial.print(F("   "));
  Serial.print(F("   "));
  printSender(m);
  describe(m);
  Serial.println();
}

void setup()
{
  Serial.begin(115200);
  while (!Serial)
    ;
  ctrl.onMessage(onCanMessage);
#if defined(ARDUINO_ARCH_ESP32)
  const bool ok = ctrl.begin(CAN_RX, CAN_TX);
#else
  const bool ok = ctrl.begin(); // MCP2515 (SPI)
#endif
  if (!ok)
  {
    Serial.println(CSV ? F("ERR;CAN_INIT_FAILED") : F("CAN bus not started: check the wiring (and the quartz of the MCP2515)"));
    while (true)
      delay(1000);
  }
  if (WAKE_L88)
    l88.begin(); // FR : cherche et réveille le L88 dans ctrl.poll() / EN : finds and wakes the L88 in ctrl.poll()
  Serial.println(CSV ? F("READY;Monitor") : F("Listening to the CAN bus..."));
}

void loop()
{
  ctrl.poll();
}
