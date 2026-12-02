/*
 * Railuino - L88-Config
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
 *
 * ---------------------------------------------------------------------------
 * FR - À quoi sert cet exemple
 * ---------------------------------------------------------------------------
 * Utiliser un Link S88 (Märklin L88, 60883) SANS Central Station : la classe
 * LinkS88 le trouve sur le bus CAN, le réveille s'il dort, lit la
 * description de ses réglages, applique les réglages voulus (nombre de
 * modules S88 sur chacun de ses bus, ci-dessous) et affiche les contacts.
 *
 *   - Au démarrage, la console affiche le L88 et ses réglages.
 *   - Les réglages différents de ceux voulus sont envoyés au L88, qui
 *     répond "accepté" ou "refusé" ; il les garde après une coupure.
 *   - Chaque contact qui change s'affiche : numéro (1-16 : entrées du L88,
 *     1001... bus 1, 2001... bus 2, 3001... bus 3), bus, module, entrée.
 *   - Tapez "p" dans la console pour réafficher les réglages.
 *
 * Le L88 est alimenté par sa prise mini-DIN : 18 à 19 V continu sur la
 * broche 1, comme sur un réseau Märklin (son sélecteur 5 V / 12 V ne règle
 * que l'alimentation de ses modules S88).
 *   - Tapez "c" (ESP32, pilote ESP-IDF) pour les compteurs du bus CAN.
 *
 * ---------------------------------------------------------------------------
 * EN - What this example is for
 * ---------------------------------------------------------------------------
 * Use a Link S88 (Märklin L88, 60883) WITHOUT a Central Station: the
 * LinkS88 class finds it on the CAN bus, wakes it up if it sleeps, reads
 * the description of its settings, applies the wanted settings (number of
 * S88 modules on each of its buses, below) and prints the contacts.
 *
 *   - At start, the console prints the L88 and its settings.
 *   - The settings that differ from the wanted ones are sent to the L88,
 *     which answers "accepted" or "refused"; it keeps them after a power
 *     cut.
 *   - Each contact that changes is printed: number (1-16: inputs of the
 *     L88, 1001... bus 1, 2001... bus 2, 3001... bus 3), bus, module, input.
 *   - Type "p" in the console to print the settings again.
 *
 * The L88 is powered through its mini-DIN socket: 18 to 19 V DC on pin 1,
 * as on a Märklin layout (its 5 V / 12 V switch only sets the supply of
 * its S88 modules).
 *   - Type "c" (ESP32, ESP-IDF driver) for the counters of the CAN bus.
 *
 * ---------------------------------------------------------------------------
 * Câblage / Wiring (250 kbit/s)
 * ---------------------------------------------------------------------------
 *   ESP32 : TWAI intégré + transceiver (SN65HVD230...), RX GPIO 22, TX GPIO 23
 *   Uno / Mega : module MCP2515 sur SPI / on SPI, CS 10, INT 2
 *   On Uno / Mega, the texts of the settings are not kept (RAM): numbers only.
 */

#if defined(ARDUINO_ARCH_AVR)
#include <ACAN2515.h> // Uno / Mega : lets the Arduino IDE find the MCP2515 library
#endif
#include <Railuino.h>

// ============================================================================
// À ADAPTER / TO ADAPT
// ============================================================================

// FR : nombre de modules S88 sur chaque bus du L88 (0 à 31). Un bus réglé à
//      0 n'est pas lu : il faut indiquer les modules réellement branchés.
// EN : number of S88 modules on each bus of the L88 (0 to 31). A bus set to
//      0 is not read: give the modules really connected.
constexpr uint16_t BUS1_MODULES = 1; // RJ45-1
constexpr uint16_t BUS2_MODULES = 0; // RJ45-2
constexpr uint16_t BUS3_MODULES = 0; // 6 broches / 6-pin

// ============================================================================
// MATÉRIEL / HARDWARE
// ============================================================================
#if defined(ARDUINO_ARCH_ESP32)
constexpr uint8_t CAN_RX = 22;
constexpr uint8_t CAN_TX = 23;
// FR : 1 = pilote TWAI de l'ESP-IDF (corrections des errata de l'ESP32,
//      reprise après bus-off, compteurs : tapez "c") ; 0 = ACAN_ESP32.
// EN : 1 = TWAI driver of the ESP-IDF (ESP32 errata workarounds, bus-off
//      recovery, counters: type "c"); 0 = ACAN_ESP32.
#define USE_IDF_TWAI 1
#if USE_IDF_TWAI
Esp32IdfTwaiDriver can(CAN_RX, CAN_TX);
#else
Esp32TwaiDriver can(CAN_RX, CAN_TX);
#endif
TrackController ctrl(can, 0, false, 500);
#elif defined(ARDUINO_ARCH_AVR)
// FR : vérifiez la fréquence du quartz du MCP2515 (8 ou 16 MHz).
// EN : check the frequency of the MCP2515 crystal (8 or 16 MHz).
constexpr uint8_t  MCP2515_CS     = 10;
constexpr uint8_t  MCP2515_INT    = 2;
constexpr uint32_t MCP2515_QUARTZ = 8000000UL;
Mcp2515Driver can(MCP2515_CS, MCP2515_INT, MCP2515_QUARTZ);
TrackController ctrl(can, 0, false, 500);
#else
#error "Architecture non supportée / not supported: ESP32, Arduino Uno or Arduino Mega."
#endif

LinkS88 l88(ctrl);

// FR : réglages déjà comparés à ceux voulus / EN : settings already compared
bool configured = false;

// ============================================================================
// CALLBACKS (appelés par ctrl.poll() / called by ctrl.poll())
// ============================================================================

// FR : un contact a changé / EN : a contact changed
void onContact(uint16_t device, uint16_t contact, bool occupied, uint16_t duration, void *)
{
  Serial.print(F("Contact "));
  Serial.print(contact);
  if (LinkS88::busOf(contact) == 0)
    Serial.print(F(" (L88)"));
  else
  {
    Serial.print(F(" (bus "));
    Serial.print(LinkS88::busOf(contact));
    Serial.print(F(", module "));
    Serial.print(LinkS88::moduleOf(contact));
    Serial.print(F(", input "));
    Serial.print(LinkS88::inputOf(contact));
    Serial.print(')');
  }
  Serial.print(occupied ? F(" occupied") : F(" free"));
  // FR : durée de l'état précédent, en 10 ms / EN : duration of the former state, in 10 ms
  if (duration != 0xFFFF)
  {
    Serial.print(F(", previous state "));
    Serial.print(duration / 100); // FR : secondes / EN : seconds
    Serial.print('.');
    if (duration % 100 < 10)
      Serial.print('0');
    Serial.print(duration % 100);
    Serial.print(F(" s"));
  }
  Serial.print(F(", device "));
  Serial.println(device);
}

// FR : réponse du L88 à un réglage / EN : answer of the L88 to a setting
void onChannelResult(uint8_t channel, uint16_t value, bool accepted, void *)
{
  Serial.print(F("Setting "));
  Serial.print(channel);
  Serial.print(F(" = "));
  Serial.print(value);
  Serial.println(accepted ? F(" : accepted") : F(" : REFUSED"));
}

// FR : envoie un réglage s'il diffère de la valeur actuelle du L88.
// EN : sends a setting if it differs from the current value of the L88.
void apply(uint8_t channel, uint16_t wanted)
{
  const LinkS88::Channel *c = l88.findChannel(channel);
  if (c != nullptr && c->value == wanted)
    return; // FR : déjà bon / EN : already right
  if (!l88.setChannel(channel, wanted))
  {
    Serial.print(F("Setting "));
    Serial.print(channel);
    Serial.println(F(" : value out of the limits of the L88"));
  }
}

// ============================================================================
// SETUP & LOOP
// ============================================================================
void setup()
{
  Serial.begin(115200);
  while (!Serial && millis() < 3000)
    ;

  const bool ok = ctrl.begin();
  if (!ok)
  {
    Serial.println(F("CAN : demarrage impossible / start failed"));
    while (true)
      delay(1000);
  }

  l88.onContact(onContact);
  l88.onChannelResult(onChannelResult);
  l88.begin(); // FR : la recherche commence / EN : the search starts
  Serial.println(F("Searching for the Link S88..."));
}

void loop()
{
  // FR : tout se passe ici : recherche, réveil, descriptions, réponses,
  //      contacts. Ne pas bloquer loop().
  // EN : everything happens here: search, wake-up, descriptions, answers,
  //      contacts. Do not block loop().
  ctrl.poll();

  // FR : une fois les réglages lus, une seule comparaison avec ceux voulus.
  // EN : once the settings are read, one comparison with the wanted ones.
  if (l88.described() && !configured)
  {
    configured = true;
    l88.printTo(Serial);
    apply(LinkS88::BUS1_LENGTH, BUS1_MODULES);
    apply(LinkS88::BUS2_LENGTH, BUS2_MODULES);
    apply(LinkS88::BUS3_LENGTH, BUS3_MODULES);
  }

  // FR : L88 perdu (débranché...) : on recommencera quand il reviendra.
  // EN : L88 lost (unplugged...): start again when it comes back.
  if (!l88.present() && configured)
  {
    configured = false;
    Serial.println(F("Link S88 lost"));
  }

  if (Serial.available() > 0)
  {
    const char c = Serial.read();
    if (c == 'p')
      l88.printTo(Serial);
#if defined(ARDUINO_ARCH_ESP32) && USE_IDF_TWAI
    // FR : trames perdues, erreurs, bus-off / EN : frames lost, errors, bus-off
    if (c == 'c')
      can.printStatus(Serial);
#endif
  }
}
