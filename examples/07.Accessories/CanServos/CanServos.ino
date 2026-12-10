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
 * FR — CanServos : nœud CAN de 12 aiguillages à servomoteurs
 *
 * Décodeur d'accessoires sur le bus CAN Märklin, prévu pour un Arduino Nano
 * avec un module MCP2515 (Niren : MCP2515 + TJA1050, quartz 8 MHz). Il
 * reçoit la commande d'accessoire 0x0B de Rocrail (par une CS2/CS3 ou par
 * l'exemple TCP-CAN_Gateway sur un ESP32), d'une MS2 ou d'une CS2/CS3, et
 * déplace lentement le servo de l'aiguillage. Deux modes, au choix dans
 * Rocrail pour chaque aiguillage :
 *
 *   Mode nœud (Rocrail 26.12.9, révision 7629, et plus) : Node ID = NODE_ID,
 *   Address 1 à 12. Rocrail envoie la Loc-ID 0x1C00 + Node ID, la position
 *   en D4 et l'adresse en D6-D7. La Gleisbox ne met pas ces commandes sur la
 *   voie : seul ce nœud réagit.
 *
 *   Mode standard : Node ID 0, Protocol Default (ou NMRA-DCC si DCC = true),
 *   Address FIRST_ADDRESS à FIRST_ADDRESS + 11. Loc-ID 0x3000 (MM) ou
 *   0x3800 (DCC) + adresse - 1. La Gleisbox envoie AUSSI ces commandes sur
 *   la voie : pas de décodeur de voie aux mêmes adresses. Une MS2 commande
 *   les aiguillages dans ce mode.
 *
 * Position 0 (dévié) -> impulsion PULSE_ROUND, position 1 (droit) ->
 * PULSE_STRAIGHT, en microsecondes, réglables servo par servo. Le
 * mouvement dure MOVE_MS ; le signal est coupé RELEASE_AFTER_MS après
 * l'arrivée (le servo ne bourdonne plus, l'aiguille reste en place). La
 * dernière position de chaque aiguillage est gardée en EEPROM : au
 * démarrage, le servo y retourne sans à-coup. Chaque commande est
 * confirmée sur le bus (bit de réponse).
 *
 * Nano / Uno : MCP2515 sur SPI, CS D10, INT D2, SCK D13, MISO D12, MOSI D11,
 * VCC 5 V, GND. Servos sur D3 à D9 et A0 à A4 (bibliothèque Servo : toute
 * broche convient, jusqu'à 12 servos). Servos alimentés par une
 * alimentation 5 V séparée (pas par le Nano), masse commune. Bus : CAN-H,
 * CAN-L, masse commune ; cavalier 120 ohms du module seulement aux deux
 * extrémités du bus.
 *
 * Moniteur série à 115200 bauds, fin de ligne « Nouvelle ligne ». Essai sans
 * bus : numéro de l'aiguillage (1 à 12) puis position, par exemple 31
 * (aiguillage 3 droit), 120 (aiguillage 12 dévié).
 *
 * EN — CanServos: CAN node with 12 servo turnouts
 *
 * Accessory decoder on the Märklin CAN bus, for an Arduino Nano with an
 * MCP2515 module (Niren, 8 MHz quartz), also Uno, Mega and ESP32. Receives
 * the accessory command 0x0B and moves the servo of the turnout slowly.
 *   Node mode (Rocrail 26.12.9, revision 7629, and later): Node ID =
 *   NODE_ID, Address 1 to 12; Loc-ID 0x1C00 + Node ID, position in D4,
 *   address in D6-D7; not sent to the track by the Gleisbox.
 *   Standard mode: Node ID 0, Loc-ID 0x3000 (MM) or 0x3800 (DCC) + address
 *   - 1; ALSO sent to the track by the Gleisbox; usable from an MS2.
 * Position 0 -> PULSE_ROUND, 1 -> PULSE_STRAIGHT (microseconds, per servo);
 * movement time MOVE_MS; signal off RELEASE_AFTER_MS after arrival; last
 * positions kept in EEPROM; each command confirmed (response bit). Nano:
 * servos on D3-D9 and A0-A4, separate 5 V supply, common ground. Serial
 * Monitor at 115200 baud: 31 = turnout 3 straight, 120 = turnout 12 round.
 */

#if defined(ARDUINO_ARCH_AVR)
#include <ACAN2515.h> // Nano / Uno / Mega: lets the Arduino IDE find the MCP2515 library
#include <Servo.h>
#endif
#include <EEPROM.h>
#include <Railuino.h>

// ============================================================================
// FR : réglages / EN : settings
// ============================================================================

// FR : Node ID de ce nœud dans Rocrail (1 à 1023, différent pour chaque
//      nœud) ; 0 : mode nœud désactivé.
// EN : Node ID of this node in Rocrail (1 to 1023, one per node); 0: off.
constexpr uint16_t NODE_ID = 1;
// FR : adresse du premier aiguillage (Address dans Rocrail).
// EN : address of the first turnout (Address in Rocrail).
constexpr uint16_t FIRST_ADDRESS = 1;
// FR : mode standard : true : DCC (NMRA-DCC) ; false : Motorola (Default).
// EN : standard mode: true: DCC (NMRA-DCC); false: Motorola (Default).
constexpr bool DCC = false;

constexpr uint8_t TURNOUTS = 12;

// FR : broche du fil signal de chaque servo / EN : signal pin of each servo
#if defined(ARDUINO_ARCH_ESP32)
const uint8_t PINS[TURNOUTS] = {4, 13, 14, 16, 17, 18, 19, 21, 25, 26, 27, 32};
constexpr uint8_t CAN_RX = 22; // FR : contrôleur TWAI + transceiver / EN : TWAI controller + transceiver
constexpr uint8_t CAN_TX = 23;
#else
const uint8_t PINS[TURNOUTS] = {3, 4, 5, 6, 7, 8, 9, A0, A1, A2, A3, A4};
#endif

// FR : impulsion (µs) de chaque position, servo par servo : à ajuster pour
//      que l'aiguille vienne juste en butée, sans forcer.
// EN : pulse (µs) of each position, servo by servo.
const uint16_t PULSE_ROUND[TURNOUTS] = {775, 775, 775, 775, 775, 775, 775, 775, 775, 775, 775, 775};             // 0
const uint16_t PULSE_STRAIGHT[TURNOUTS] = {1075, 1075, 1075, 1075, 1075, 1075, 1075, 1075, 1075, 1075, 1075, 1075}; // 1

// FR : durée d'un mouvement (ms) ; 0 : immédiat.
// EN : movement time (ms); 0: immediate.
constexpr uint16_t MOVE_MS = 1000;
// FR : coupure du signal après l'arrivée (ms) ; 0 : signal maintenu.
// EN : signal off after arrival (ms); 0: signal kept.
constexpr uint16_t RELEASE_AFTER_MS = 500;
// FR : true : un seul servo bouge à la fois (alimentation modeste,
//      itinéraires) ; false : tous ensemble.
// EN : true: one servo moves at a time; false: all together.
constexpr bool ONE_AT_A_TIME = false;
// FR : true : garde la dernière position de chaque aiguillage en EEPROM.
// EN : true: keeps the last position of each turnout in EEPROM.
constexpr bool SAVE_POSITIONS = true;
constexpr int EEPROM_START = 0; // FR : TURNOUTS + 1 octets / EN : TURNOUTS + 1 bytes

// FR : true : confirme chaque commande sur le bus (bit de réponse).
// EN : true: confirms each command on the bus (response bit).
constexpr bool RESPOND = true;

#if defined(ARDUINO_ARCH_AVR)
// FR : fréquence du quartz du module MCP2515 : 8 MHz sur le Niren.
// EN : frequency of the quartz of the MCP2515 module: 8 MHz on the Niren.
constexpr uint32_t MCP2515_QUARTZ = 8000000UL;
Mcp2515Driver can(10, 2, MCP2515_QUARTZ); // CS, INT, quartz
TrackController ctrl(can, 0, false);
#else
TrackController ctrl(0, false);
#endif

constexpr uint32_t STD_LOC_ID = (DCC ? 0x3800UL : 0x3000UL) + FIRST_ADDRESS - 1;
constexpr uint32_t NODE_LOC_ID = 0x1C00UL + NODE_ID;

// ============================================================================
// FR : sortie servo (bibliothèque Servo sur AVR, LEDC sur ESP32)
// EN : servo output (Servo library on AVR, LEDC on ESP32)
// ============================================================================

#if defined(ARDUINO_ARCH_ESP32)
constexpr uint32_t SERVO_HZ = 50;
constexpr uint8_t SERVO_BITS = 14;
void outBegin(uint8_t t) { ledcAttach(PINS[t], SERVO_HZ, SERVO_BITS); }
void outWrite(uint8_t t, uint16_t us) { ledcWrite(PINS[t], (uint32_t)us * ((1UL << SERVO_BITS) - 1) / (1000000UL / SERVO_HZ)); }
void outRelease(uint8_t t) { ledcWrite(PINS[t], 0); }
#else
Servo out[TURNOUTS];
void outBegin(uint8_t) {}
void outWrite(uint8_t t, uint16_t us)
{
  out[t].writeMicroseconds(us); // FR : valeur mise avant attach() : pas d'à-coup à 1500 µs
  if (!out[t].attached())
    out[t].attach(PINS[t]);
}
void outRelease(uint8_t t) { out[t].detach(); }
#endif

// ============================================================================
// FR : mouvements / EN : movements
// ============================================================================

struct Turnout
{
  float pos;          // FR : impulsion actuelle (µs) / EN : current pulse (µs)
  uint16_t target;    // FR : impulsion visée / EN : target pulse
  bool active;        // FR : signal émis / EN : signal on
  uint32_t reachedAt; // FR : fin du mouvement, 0 : pas encore / EN : end of movement, 0: not yet
};
Turnout turnouts[TURNOUTS];

void savePosition(uint8_t t, uint8_t position)
{
  if (!SAVE_POSITIONS)
    return;
#if defined(ARDUINO_ARCH_ESP32)
  EEPROM.write(EEPROM_START + 1 + t, position);
  EEPROM.commit();
#else
  EEPROM.update(EEPROM_START + 1 + t, position);
#endif
}

uint8_t loadPosition(uint8_t t)
{
  // FR : octet 0 = 0xA5 quand l'EEPROM a déjà été écrite par ce programme
  // EN : byte 0 = 0xA5 once the EEPROM has been written by this sketch
  if (!SAVE_POSITIONS || EEPROM.read(EEPROM_START) != 0xA5)
    return 0;
  return EEPROM.read(EEPROM_START + 1 + t) ? 1 : 0;
}

bool moving()
{
  for (uint8_t t = 0; t < TURNOUTS; t++)
    if (turnouts[t].active && turnouts[t].pos != turnouts[t].target)
      return true;
  return false;
}

void request(uint8_t t, uint8_t position)
{
  Turnout &s = turnouts[t];
  s.target = position ? PULSE_STRAIGHT[t] : PULSE_ROUND[t];
  s.reachedAt = 0;
  if (!s.active)
  {
    outWrite(t, (uint16_t)s.pos); // FR : signal rétabli à la position actuelle / EN : signal back at the current position
    s.active = true;
  }
  savePosition(t, position);
  Serial.print(F("  servo "));
  Serial.print(t + 1);
  Serial.print(position ? F(" droit / straight ") : F(" devie / round "));
  Serial.print((int)s.pos);
  Serial.print(F(" -> "));
  Serial.print(s.target);
  Serial.println(F(" us"));
}

void serviceServos()
{
  static uint32_t last = 0;
  const uint32_t now = millis();
  const uint32_t dt = now - last;
  if (dt < 10)
    return;
  last = now;
  bool busy = false; // FR : un servo bouge déjà (ONE_AT_A_TIME) / EN : a servo is already moving
  for (uint8_t t = 0; t < TURNOUTS; t++)
  {
    Turnout &s = turnouts[t];
    if (!s.active)
      continue;
    if (s.pos != s.target)
    {
      if (ONE_AT_A_TIME && busy)
        continue;
      busy = true;
      const float span = fabs((float)PULSE_STRAIGHT[t] - PULSE_ROUND[t]);
      const float step = MOVE_MS ? span * dt / MOVE_MS : 1e6f;
      if (fabs(s.target - s.pos) <= step)
        s.pos = s.target;
      else
        s.pos += s.target > s.pos ? step : -step;
      outWrite(t, (uint16_t)s.pos);
      if (s.pos == s.target)
        s.reachedAt = now ? now : 1;
    }
    else if (s.reachedAt == 0)
      s.reachedAt = now ? now : 1;
    else if (RELEASE_AFTER_MS && now - s.reachedAt >= RELEASE_AFTER_MS)
    {
      outRelease(t); // FR : plus d'impulsions / EN : no more pulses
      s.active = false;
    }
  }
}

// ============================================================================
// FR : bus CAN / EN : CAN bus
// ============================================================================

// FR : le gestionnaire n'envoie rien : la réponse part de loop().
// EN : the handler sends nothing: the answer leaves from loop().
TrackMessage answer;
bool answerPending = false;

void onCanMessage(const TrackMessage &m, void *)
{
  if (m.response || m.command != Marklin::Cmd::Accessory || m.length < 6)
    return;

  const uint32_t id = m.uid();
  const uint16_t d67 = m.length >= 8 ? (uint16_t(m.data[6]) << 8) | m.data[7] : 0;
  int8_t t = -1; // FR : aiguillage, -1 : pas à nous / EN : turnout, -1: not ours
  bool node = false;

  if (id >= STD_LOC_ID && id < STD_LOC_ID + TURNOUTS)
    t = id - STD_LOC_ID; // FR : mode standard / EN : standard mode
  else if (NODE_ID != 0 && id == NODE_LOC_ID && d67 >= FIRST_ADDRESS && d67 < FIRST_ADDRESS + TURNOUTS)
  {
    t = d67 - FIRST_ADDRESS; // FR : mode nœud : adresse en D6-D7 / EN : node mode: address in D6-D7
    node = true;
  }
  if (t < 0)
    return;

  Serial.print(m);
  Serial.print(F("   aiguillage / turnout "));
  Serial.print(t + 1);
  Serial.print(node ? F(" (noeud / node)") : F(" (standard)"));
  Serial.print(F(" position "));
  Serial.print(m.data[4]);
  Serial.print(F(", courant / current "));
  Serial.println(m.data[5]);

  // FR : un servo se commande à la mise en marche ; « courant 0 » ne fait rien.
  // EN : a servo moves on "current 1"; "current 0" does nothing.
  if (m.data[5] && m.data[4] <= 1)
    request(t, m.data[4]);

  if (RESPOND)
  {
    answer = m;
    answer.response = true;
    answerPending = true;
  }
}

// FR : essai au clavier : « 31 » = aiguillage 3 droit, « 120 » = 12 dévié
// EN : keyboard test: "31" = turnout 3 straight, "120" = 12 round
void serviceSerial()
{
  static char line[6];
  static uint8_t n = 0;
  while (Serial.available())
  {
    const char c = Serial.read();
    if (c == '\n' || c == '\r')
    {
      bool ok = n >= 2 && n <= 3 && (line[n - 1] == '0' || line[n - 1] == '1');
      uint8_t num = 0;
      for (uint8_t i = 0; ok && i < n - 1; i++)
      {
        ok = line[i] >= '0' && line[i] <= '9';
        num = num * 10 + (line[i] - '0');
      }
      if (ok && num >= 1 && num <= TURNOUTS)
        request(num - 1, line[n - 1] - '0');
      else if (n > 0)
        Serial.println(F("? 31 = aiguillage 3 droit / turnout 3 straight, 120 = 12 devie / round"));
      n = 0;
    }
    else if (n < sizeof(line))
      line[n++] = c;
  }
}

void setup()
{
  Serial.begin(115200);
#if defined(ARDUINO_ARCH_ESP32)
  EEPROM.begin(EEPROM_START + 1 + TURNOUTS);
#endif
  if (SAVE_POSITIONS && EEPROM.read(EEPROM_START) != 0xA5)
  {
    for (uint8_t t = 0; t < TURNOUTS; t++)
      EEPROM.write(EEPROM_START + 1 + t, 0);
    EEPROM.write(EEPROM_START, 0xA5);
#if defined(ARDUINO_ARCH_ESP32)
    EEPROM.commit();
#endif
  }

  // FR : chaque servo reprend sa dernière position (dévié la première fois)
  // EN : each servo goes back to its last position (round the first time)
  for (uint8_t t = 0; t < TURNOUTS; t++)
  {
    const uint16_t us = loadPosition(t) ? PULSE_STRAIGHT[t] : PULSE_ROUND[t];
    turnouts[t] = {(float)us, us, true, 0};
    outBegin(t);
    outWrite(t, us);
  }

  ctrl.onMessage(onCanMessage);
  // FR : type annoncé en réponse au ping : Monitor et BusDevices nomment ce nœud.
  // EN : type sent in answer to the ping: Monitor and BusDevices name this node.
  ctrl.setDeviceType(Marklin::Device::RailuinoServos);
#if defined(ARDUINO_ARCH_ESP32)
  const bool ok = ctrl.begin(CAN_RX, CAN_TX);
#else
  const bool ok = ctrl.begin(); // MCP2515 (SPI)
#endif
  if (!ok)
    Serial.println(F("Bus CAN non demarre : cablage, quartz ? / CAN bus not started: wiring, quartz?"));
  // FR : UID de la carte sur le bus (à noter sur la carte) et Node ID Rocrail
  // EN : UID of the board on the bus (write it on the board) and Rocrail Node ID
  Serial.print(F("UID 0x"));
  Serial.print(ctrl.getUid(), HEX);
  Serial.print(F(", hash 0x"));
  Serial.print(ctrl.getHash(), HEX);
  Serial.print(F(", Node ID "));
  Serial.println(NODE_ID);

  Serial.print(F("CanServos : "));
  Serial.print(TURNOUTS);
  Serial.print(F(" servos. Noeud / node : Node ID "));
  Serial.print(NODE_ID);
  Serial.print(F(" (Loc-ID 0x"));
  Serial.print(NODE_LOC_ID, HEX);
  Serial.print(F("), Address "));
  Serial.print(FIRST_ADDRESS);
  Serial.print('-');
  Serial.print(FIRST_ADDRESS + TURNOUTS - 1);
  Serial.print(F(". Standard : "));
  Serial.print(DCC ? F("DCC ") : F("MM "));
  Serial.print(FIRST_ADDRESS);
  Serial.print('-');
  Serial.println(FIRST_ADDRESS + TURNOUTS - 1);
}

void loop()
{
  ctrl.poll();

  if (answerPending)
  {
    answerPending = false;
    ctrl.sendMessage(answer);
  }

  serviceServos();
  serviceSerial();
}
