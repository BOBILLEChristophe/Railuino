/*
 * Railuino - L88-Stop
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
 * Arrêter automatiquement une locomotive quand elle arrive sur un contact de
 * rétrosignalisation lu par un Link S88 (Märklin L88, 60883).
 *
 * Sur le même bus CAN Märklin se trouvent :
 *   - une centrale qui produit le signal de voie (Gleisbox 60113/60116,
 *     Central Station, ou la centrale MFX-Track-Station) ;
 *   - un L88, déjà configuré (nombre de modules sur ses bus...) ; il envoie
 *     sur le bus un événement S88 (commande 0x11) à chaque changement d'état
 *     d'un contact : ses 16 entrées (contacts 1 à 16) et les modules S88
 *     reliés à ses bus (bus 1 : 1001..., bus 2 : 2001..., bus 3 : 3001...) ;
 *   - cette carte (ESP32 ou Arduino Uno / Mega) avec Railuino.
 *
 * Quand le contact choisi (CONTACT, ici l'entrée 3 du L88) passe à
 * "occupé", la carte envoie une vitesse 0 à la locomotive choisie (LOCO,
 * ici la locomotive MFX de SID 7). Elle ne fait rien d'autre : c'est la
 * brique de base d'un arrêt en gare, d'un bloc ou d'une navette.
 *
 * Railuino n'a pas besoin de réveiller ni de configurer le L88 : il écoute
 * seulement ses événements. Le L88 garde ses réglages après une coupure.
 *
 * ---------------------------------------------------------------------------
 * EN - What this example is for
 * ---------------------------------------------------------------------------
 * Automatically stop a locomotive when it reaches a feedback contact read by
 * a Link S88 (Märklin L88, 60883).
 *
 * On the same Märklin CAN bus:
 *   - a command station producing the track signal (Gleisbox 60113/60116,
 *     Central Station, or the MFX-Track-Station command station);
 *   - an L88, already configured (number of modules on its buses...); it
 *     sends an S88 event (command 0x11) on the bus at each change of a
 *     contact: its 16 inputs (contacts 1 to 16) and the S88 modules on its
 *     buses (bus 1: 1001..., bus 2: 2001..., bus 3: 3001...);
 *   - this board (ESP32 or Arduino Uno / Mega) with Railuino.
 *
 * When the chosen contact (CONTACT, here input 3 of the L88) becomes
 * "occupied", the board sends speed 0 to the chosen locomotive (LOCO, here
 * the MFX locomotive with SID 7). It does nothing else: the basic brick of
 * a station stop, a block or a shuttle.
 *
 * Railuino does not need to wake up or configure the L88: it only listens
 * to its events. The L88 keeps its settings after a power cut.
 *
 * ---------------------------------------------------------------------------
 * Câblage / Wiring (250 kbit/s)
 * ---------------------------------------------------------------------------
 *   ESP32 : TWAI intégré + transceiver (SN65HVD230...), RX GPIO 22, TX GPIO 23
 *   Uno / Mega : module MCP2515 sur SPI / on SPI, CS 10, INT 2
 */

#if defined(ARDUINO_ARCH_AVR)
#include <ACAN2515.h> // Uno / Mega : lets the Arduino IDE find the MCP2515 library
#endif
#include <Railuino.h>

// ============================================================================
// À ADAPTER / TO ADAPT
// ============================================================================

// FR : Contact surveillé. 1 à 16 : entrées du L88 ; 1001-1016 : premier module
//      du bus 1, 1017-1032 : deuxième module du bus 1 ; 2001... : bus 2 ;
//      3001... : bus 3.
// EN : Watched contact. 1 to 16: inputs of the L88; 1001-1016: first module
//      of bus 1, 1017-1032: second module of bus 1; 2001...: bus 2;
//      3001...: bus 3.
constexpr uint16_t CONTACT = 3;

// FR : Locomotive à arrêter (Loc-ID Märklin) : base du protocole + adresse.
//      MFX : Marklin::Addr::MFX + SID, la SID que la centrale a donnée à la
//      loco à son inscription (affichée par Rocrail ou la centrale).
//      Autres protocoles : Marklin::Addr::MM2 + adresse (1 à 255),
//      Marklin::Addr::DCC + adresse.
// EN : Locomotive to stop (Märklin Loc-ID): protocol base + address.
//      MFX: Marklin::Addr::MFX + SID, the SID the command station gave the
//      locomotive at registration (shown by Rocrail or the command station).
//      Other protocols: Marklin::Addr::MM2 + address (1 to 255),
//      Marklin::Addr::DCC + address.
constexpr uint32_t LOCO = Marklin::Addr::MFX + 7;

// FR : Identifiant du L88 (octets 0-1 de l'événement), pour ne réagir qu'à
//      lui si plusieurs L88 sont sur le bus. 0 = tous les L88.
//      La centrale MFX-Track-Station lui donne le dernier octet de son UID
//      (L88 53388A8A -> 0x8A = 138).
// EN : Identifier of the L88 (bytes 0-1 of the event), to react to this one
//      only when several L88 are on the bus. 0 = any L88.
//      The MFX-Track-Station command station gives it the last byte of its
//      UID (L88 53388A8A -> 0x8A = 138).
constexpr uint16_t L88_DEVICE = 0;

// ============================================================================
// MATÉRIEL / HARDWARE
// ============================================================================
#if defined(ARDUINO_ARCH_ESP32)
// FR : broches CAN de l'ESP32 (contrôleur TWAI intégré).
// EN : CAN pins of the ESP32 (built-in TWAI controller).
constexpr uint8_t CAN_RX = 22;
constexpr uint8_t CAN_TX = 23;
#elif defined(ARDUINO_ARCH_AVR)
// FR : module MCP2515 sur le bus SPI. Vérifiez la fréquence inscrite sur son
//      quartz : 8000000UL (8 MHz) ou 16000000UL (16 MHz).
// EN : MCP2515 module on the SPI bus. Check the frequency printed on its
//      crystal: 8000000UL (8 MHz) or 16000000UL (16 MHz).
constexpr uint8_t  MCP2515_CS     = 10;
constexpr uint8_t  MCP2515_INT    = 2;
constexpr uint32_t MCP2515_QUARTZ = 8000000UL;
Mcp2515Driver can(MCP2515_CS, MCP2515_INT, MCP2515_QUARTZ);
#else
#error "Architecture non supportée / not supported: ESP32, Arduino Uno or Arduino Mega."
#endif

// FR : délai d'attente des réponses (ms). Hash 0 : calculé à partir de l'UID
//      de la carte et vérifié sur le bus (voir extras/UID_et_hash.md).
// EN : answer timeout (ms). Hash 0: computed from the UID of the board and
//      checked on the bus (see extras/UID_et_hash.md).
constexpr uint32_t EXCHANGE_TIMEOUT_MS = 500;
constexpr uint16_t NODE_HASH = 0;

#if defined(ARDUINO_ARCH_AVR)
TrackController ctrl(can, NODE_HASH, false, EXCHANGE_TIMEOUT_MS);
#else
TrackController ctrl(NODE_HASH, false, EXCHANGE_TIMEOUT_MS);
#endif

// FR : posé par le callback, traité dans loop(). "volatile" : variable
//      partagée entre le callback et loop().
// EN : set by the callback, handled in loop(). "volatile": shared between
//      the callback and loop().
volatile bool stopRequested = false;

// ============================================================================
// RÉCEPTION / RECEPTION
// ============================================================================
// FR : appelée par ctrl.poll() pour chaque trame reçue. Règle de Railuino :
//      aucune méthode de TrackController ici (pas de setLocoSpeed...) ; on
//      note seulement ce qu'il faut faire, loop() le fera.
// EN : called by ctrl.poll() for every frame received. Railuino rule: no
//      TrackController method here (no setLocoSpeed...); only note what to
//      do, loop() does it.
void onCanMessage(const TrackMessage &m, void *)
{
  // FR : événement S88 complet (8 octets) / EN : full S88 event (8 bytes)
  //   data[0..1] identifiant du L88 / L88 identifier
  //   data[2..3] numéro du contact / contact number
  //   data[4]    ancien état / old state (0 libre-free, 1 occupé-occupied)
  //   data[5]    nouvel état / new state
  //   data[6..7] durée de l'ancien état, en 10 ms / duration of the old state,
  //              in 10 ms (0xFFFF : inconnue / unknown)
  if (m.command != Marklin::Cmd::S88Event || m.length != 8)
    return;

  const uint16_t device = (static_cast<uint16_t>(m.data[0]) << 8) | m.data[1];
  const uint16_t contact = (static_cast<uint16_t>(m.data[2]) << 8) | m.data[3];
  const uint8_t newState = m.data[5];

  if (L88_DEVICE != 0 && device != L88_DEVICE)
    return; // FR : un autre L88 / EN : another L88

  // FR : le L88 n'envoie qu'un événement par changement : "libre -> occupé"
  //      n'arrive qu'une fois par passage, pas besoin d'anti-rebond.
  // EN : the L88 sends one event per change: "free -> occupied" arrives once
  //      per passage, no debounce needed.
  if (contact == CONTACT && newState == 1)
    stopRequested = true;
}

// ============================================================================
// SETUP & LOOP
// ============================================================================
void setup()
{
  Serial.begin(115200);

  // FR : le callback est enregistré avant le démarrage du bus.
  // EN : the callback is registered before starting the bus.
  ctrl.onMessage(onCanMessage);

#if defined(ARDUINO_ARCH_ESP32)
  const bool ok = ctrl.begin(CAN_RX, CAN_TX);
#else
  const bool ok = ctrl.begin();
#endif
  if (!ok)
  {
    // FR : câblage, transceiver ou quartz du MCP2515 à vérifier.
    // EN : check the wiring, the transceiver or the MCP2515 crystal.
    Serial.println(F("CAN : demarrage impossible / start failed"));
    while (true)
      delay(1000);
  }

  Serial.print(F("Pret / Ready : contact "));
  Serial.print(CONTACT);
  Serial.print(F(" -> stop loco 0x"));
  Serial.println(LOCO, HEX);
}

void loop()
{
  // FR : indispensable et sans délai bloquant : lit le bus CAN et appelle
  //      onCanMessage() pour chaque trame.
  // EN : required, with no blocking delay: reads the CAN bus and calls
  //      onCanMessage() for each frame.
  ctrl.poll();

  if (stopRequested)
  {
    stopRequested = false;

    // FR : vitesse 0 (échelle Märklin 0 à 1000). La centrale l'envoie à la
    //      loco ; Rocrail et la MS2 la voient aussi.
    // EN : speed 0 (Märklin scale 0 to 1000). The command station sends it
    //      to the locomotive; Rocrail and the MS2 see it too.
    const bool sent = ctrl.setLocoSpeed(LOCO, 0);

    Serial.print(F("Contact "));
    Serial.print(CONTACT);
    Serial.print(F(" occupe / occupied : stop loco 0x"));
    Serial.print(LOCO, HEX);
    Serial.println(sent ? F(" OK") : F(" : pas de reponse / no answer"));
  }
}
