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
 * FR — CanTurnouts : nœud CAN de 6 aiguillages à solénoïdes
 *
 * Décodeur d'accessoires sur le bus CAN Märklin, prévu pour un Arduino Nano
 * avec un module MCP2515 (Niren : MCP2515 + TJA1050, quartz 8 MHz). Il
 * reçoit la commande d'accessoire 0x0B de Rocrail (par une CS2/CS3 ou par
 * l'exemple TCP-CAN_Gateway), d'une MS2 ou d'une CS2/CS3, et alimente la bobine
 * demandée. Deux modes, au choix dans Rocrail pour chaque aiguillage :
 *
 *   Mode nœud (Rocrail 26.12.9, révision 7629, et plus) : Node ID = NODE_ID,
 *   Address 1 à 6. Rocrail envoie la Loc-ID 0x1C00 + Node ID, la position
 *   en D4 et l'adresse en D6-D7. La Gleisbox ne met pas ces commandes sur la
 *   voie : seul ce nœud réagit. Durée de l'impulsion : DEFAULT_PULSE_MS.
 *
 *   Mode standard : Node ID 0, Protocol Default (ou NMRA-DCC si DCC = true),
 *   Address FIRST_ADDRESS à FIRST_ADDRESS + 5. Loc-ID 0x3000 (MM) ou 0x3800
 *   (DCC) + adresse - 1, durée = « Switch time » de Rocrail (D6-D7). La
 *   Gleisbox envoie AUSSI ces commandes sur la voie : pas de décodeur de
 *   voie aux mêmes adresses. Une MS2 commande les aiguillages dans ce mode.
 *
 * Une seule bobine à la fois (les itinéraires basculent les aiguillages les
 * uns après les autres), jamais plus de MAX_PULSE_MS. Chaque commande est
 * confirmée sur le bus (bit de réponse). STOP coupe toutes les bobines.
 *
 * Nano / Uno : MCP2515 sur SPI, CS D10, INT D2, SCK D13, MISO D12, MOSI D11,
 * VCC 5 V, GND. Bobines sur D3 à D8 et A0 à A5 (A6 et A7 du Nano sont des
 * entrées seules ; D9 reste libre). Jamais une bobine sur une broche : ULN2803 (broche 9 à
 * la masse commune, broche 10 COM au + des bobines), alimentation continue.
 * Bus : CAN-H, CAN-L, masse commune ; cavalier 120 ohms du module seulement
 * aux deux extrémités du bus.
 *
 * Moniteur série à 115200 bauds, fin de ligne « Nouvelle ligne ». Essai sans
 * bus : numéro de l'aiguillage puis position, par exemple 31 (aiguillage 3
 * droit), 30 (dévié).
 *
 * EN — CanTurnouts: CAN node with 6 solenoid turnouts
 *
 * Accessory decoder on the Märklin CAN bus, for an Arduino Nano with an
 * MCP2515 module (Niren: MCP2515 + TJA1050, 8 MHz quartz). Receives the
 * accessory command 0x0B from Rocrail (through a CS2/CS3 or the TCP-CAN_Gateway
 * example), an MS2 or a CS2/CS3, and powers the requested coil.
 *   Node mode (Rocrail 26.12.9, revision 7629, and later): Node ID =
 *   NODE_ID, Address 1 to 6; Loc-ID 0x1C00 + Node ID, position in D4,
 *   address in D6-D7; not sent to the track by the Gleisbox.
 *   Standard mode: Node ID 0, Loc-ID 0x3000 (MM) or 0x3800 (DCC) + address
 *   - 1, time in D6-D7; ALSO sent to the track by the Gleisbox.
 * One coil at a time, at most MAX_PULSE_MS; each command is confirmed
 * (response bit); STOP switches every coil off. Never a coil on a pin
 * (ULN2803, DC supply). Serial Monitor at 115200 baud: 31 = turnout 3
 * straight, 30 = round.
 */

#if defined(ARDUINO_ARCH_AVR)
#include <ACAN2515.h> // Nano / Uno / Mega: lets the Arduino IDE find the MCP2515 library
#endif
#include <Railuino.h>

// ============================================================================
// FR : réglages / EN : settings
// ============================================================================

// FR : Node ID de ce nœud dans Rocrail (1 à 1023, différent pour chaque
//      nœud, pas celui d'un module CAN Rocrail présent) ; 0 : mode nœud
//      désactivé.
// EN : Node ID of this node in Rocrail (1 to 1023, one per node); 0: node
//      mode off.
constexpr uint16_t NODE_ID = 1;
// FR : adresse du premier aiguillage (Address 1 dans Rocrail) ; les 5
//      suivantes sont prises.
// EN : address of the first turnout (Address 1 in Rocrail).
constexpr uint16_t FIRST_ADDRESS = 1;
// FR : mode standard : true : DCC (NMRA-DCC) ; false : Motorola (Default).
// EN : standard mode: true: DCC (NMRA-DCC); false: Motorola (Default).
constexpr bool DCC = false;

constexpr uint8_t TURNOUTS = 6;

// FR : { bobine « dévié » (position 0), bobine « droit » (position 1) }
// EN : { "round" coil (position 0), "straight" coil (position 1) }
#if defined(ARDUINO_ARCH_ESP32)
const uint8_t PINS[TURNOUTS][2] = {{4, 13}, {14, 16}, {17, 18}, {19, 21}, {25, 26}, {27, 32}};
constexpr uint8_t CAN_RX = 22; // FR : contrôleur TWAI + transceiver / EN : TWAI controller + transceiver
constexpr uint8_t CAN_TX = 23;
#else
const uint8_t PINS[TURNOUTS][2] = {{3, 4}, {5, 6}, {7, 8}, {A0, A1}, {A2, A3}, {A4, A5}}; // FR : D9 libre / EN : D9 free
#endif

// FR : niveau qui alimente la bobine : HIGH pour ULN2803 et MOSFET, LOW pour
//      la plupart des modules relais.
// EN : level that powers the coil: HIGH for ULN2803 and MOSFET, LOW for
//      most relay modules.
constexpr uint8_t COIL_ON = HIGH;

// FR : durée de l'impulsion quand la commande n'en donne pas (mode nœud),
//      maximum, et pause entre deux impulsions.
// EN : pulse time when the command gives none (node mode), maximum, and
//      pause between two pulses.
constexpr uint16_t DEFAULT_PULSE_MS = 250;
constexpr uint16_t MAX_PULSE_MS = 1000;
constexpr uint16_t GAP_MS = 50;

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
// FR : file des impulsions, une bobine à la fois
// EN : queue of pulses, one coil at a time
// ============================================================================

struct Pulse
{
  uint8_t turnout;  // 0..TURNOUTS-1
  uint8_t position; // 0 / 1
  uint16_t ms;
};

constexpr uint8_t QUEUE_SIZE = 12;
Pulse queue[QUEUE_SIZE];
uint8_t qHead = 0, qCount = 0;

int8_t activePin = -1;
uint32_t pulseStart = 0;
uint16_t pulseMs = 0;
uint32_t idleSince = 0;

void request(uint8_t turnout, uint8_t position, uint16_t ms)
{
  if (ms == 0)
    ms = DEFAULT_PULSE_MS;
  if (ms > MAX_PULSE_MS)
    ms = MAX_PULSE_MS;
  for (uint8_t i = 0; i < qCount; i++) // FR : déjà en attente : nouvelle position / EN : already queued: new position
  {
    Pulse &p = queue[(qHead + i) % QUEUE_SIZE];
    if (p.turnout == turnout)
    {
      p.position = position;
      p.ms = ms;
      return;
    }
  }
  if (qCount == QUEUE_SIZE)
    return;
  queue[(qHead + qCount) % QUEUE_SIZE] = {turnout, position, ms};
  qCount++;
}

void allOff()
{
  for (uint8_t t = 0; t < TURNOUTS; t++)
  {
    digitalWrite(PINS[t][0], !COIL_ON);
    digitalWrite(PINS[t][1], !COIL_ON);
  }
  activePin = -1;
  qCount = 0;
}

void servicePulses()
{
  const uint32_t now = millis();
  if (activePin >= 0)
  {
    if (now - pulseStart >= pulseMs)
    {
      digitalWrite(activePin, !COIL_ON);
      activePin = -1;
      idleSince = now;
    }
    return;
  }
  if (qCount == 0 || now - idleSince < GAP_MS)
    return;

  const Pulse p = queue[qHead];
  qHead = (qHead + 1) % QUEUE_SIZE;
  qCount--;
  activePin = PINS[p.turnout][p.position ? 1 : 0];
  pulseStart = now;
  pulseMs = p.ms;
  digitalWrite(activePin, COIL_ON);
  Serial.print(F("  aiguillage / turnout "));
  Serial.print(p.turnout + 1);
  Serial.print(p.position ? F(" droit / straight") : F(" devie / round"));
  Serial.print(F(", pin "));
  Serial.print(activePin);
  Serial.print(F(", "));
  Serial.print(p.ms);
  Serial.println(F(" ms"));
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
  if (m.response)
    return;

  // FR : STOP : bobines coupées / EN : STOP: coils off
  if (m.command == Marklin::Cmd::System && m.length >= 5 && m.data[4] == Marklin::SysCmd::Stop)
  {
    allOff();
    Serial.println(F("STOP"));
    return;
  }

  if (m.command != Marklin::Cmd::Accessory || m.length < 6)
    return;

  const uint32_t id = m.uid();
  const uint16_t d67 = m.length >= 8 ? (uint16_t(m.data[6]) << 8) | m.data[7] : 0;
  int8_t t = -1;   // FR : aiguillage, -1 : pas à nous / EN : turnout, -1: not ours
  uint16_t ms = 0; // FR : 0 : DEFAULT_PULSE_MS
  bool node = false;

  if (id >= STD_LOC_ID && id < STD_LOC_ID + TURNOUTS)
  {
    t = id - STD_LOC_ID; // FR : mode standard : durée en D6-D7 / EN : standard mode: time in D6-D7
    ms = d67 * 10UL > MAX_PULSE_MS ? MAX_PULSE_MS : d67 * 10;
  }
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

  if (m.data[5] && m.data[4] <= 1)
    request(t, m.data[4], ms);

  if (RESPOND)
  {
    answer = m;
    answer.response = true;
    answerPending = true;
  }
}

// FR : essai au clavier : « 31 » = aiguillage 3 droit
// EN : keyboard test: "31" = turnout 3 straight
void serviceSerial()
{
  static char line[4];
  static uint8_t n = 0;
  while (Serial.available())
  {
    const char c = Serial.read();
    if (c == '\n' || c == '\r')
    {
      if (n == 2 && line[0] >= '1' && line[0] < '1' + TURNOUTS && (line[1] == '0' || line[1] == '1'))
        request(line[0] - '1', line[1] - '0', DEFAULT_PULSE_MS);
      else if (n > 0)
        Serial.println(F("? 31 = aiguillage 3 droit / turnout 3 straight, 30 = devie / round"));
      n = 0;
    }
    else if (n < sizeof(line))
      line[n++] = c;
  }
}

void setup()
{
  for (uint8_t t = 0; t < TURNOUTS; t++)
    for (uint8_t i = 0; i < 2; i++)
    {
      digitalWrite(PINS[t][i], !COIL_ON);
      pinMode(PINS[t][i], OUTPUT);
    }

  Serial.begin(115200);
  ctrl.onMessage(onCanMessage);
  // FR : type annoncé en réponse au ping : Monitor et BusDevices nomment ce nœud.
  // EN : type sent in answer to the ping: Monitor and BusDevices name this node.
  ctrl.setDeviceType(Marklin::Device::RailuinoTurnouts);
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

  Serial.print(F("CanTurnouts : "));
  Serial.print(TURNOUTS);
  Serial.print(F(" aiguillages / turnouts. Noeud / node : Node ID "));
  Serial.print(NODE_ID);
  Serial.print(F(" (Loc-ID 0x"));
  Serial.print(NODE_LOC_ID, HEX);
  Serial.print(F("), Address "));
  Serial.print(FIRST_ADDRESS);
  Serial.print(F("-"));
  Serial.print(FIRST_ADDRESS + TURNOUTS - 1);
  Serial.print(F(". Standard : "));
  Serial.print(DCC ? F("DCC ") : F("MM "));
  Serial.print(FIRST_ADDRESS);
  Serial.print(F("-"));
  Serial.print(FIRST_ADDRESS + TURNOUTS - 1);
  Serial.print(F(" (Loc-ID 0x"));
  Serial.print(STD_LOC_ID, HEX);
  Serial.println(F("...)."));
}

void loop()
{
  ctrl.poll();

  if (answerPending)
  {
    answerPending = false;
    ctrl.sendMessage(answer);
  }

  servicePulses();
  serviceSerial();
}
