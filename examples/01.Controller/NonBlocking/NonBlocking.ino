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
 * FR — Commandes non bloquantes
 *
 * getLocoSpeed(), readConfig()... attendent la réponse de la Gleisbox
 * (jusqu'à 1 s, 10 s pour un CV) : loop() s'arrête pendant ce temps. Leurs
 * variantes requestXxx() envoient la commande et rendent la main tout de
 * suite ; la réponse arrive plus tard dans une fonction du sketch, appelée
 * par poll().
 *
 * Ici, loop() fait clignoter la LED sans jamais s'arrêter, pendant que :
 *   - toutes les 2 s, la vitesse de la loco est demandée (requestLocoSpeed) ;
 *   - au démarrage, le CV 1 (adresse) est lu (requestConfig), ce qui peut
 *     prendre plusieurs secondes ;
 *   - la touche « v » du moniteur série change la vitesse sans attendre
 *     (setLocoSpeedAsync), avec un compte rendu quand la Gleisbox a répondu.
 *
 * EN — Non-blocking commands
 *
 * getLocoSpeed(), readConfig()... wait for the answer of the Gleisbox (up
 * to 1 s, 10 s for a CV): loop() stops meanwhile. Their requestXxx()
 * variants send the command and return at once; the answer arrives later
 * in a function of the sketch, called by poll().
 *
 * Here loop() blinks the LED without ever stopping while:
 *   - every 2 s the speed of the locomotive is asked (requestLocoSpeed);
 *   - at start-up CV 1 (address) is read (requestConfig), which can take
 *     seconds;
 *   - key "v" of the serial monitor changes the speed without waiting
 *     (setLocoSpeedAsync), with a report once the Gleisbox has answered.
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

// FR : adresse MFX (SID) de votre loco, voir l'exemple Speed.
// EN : MFX address (SID) of your locomotive, see the Speed example.
constexpr uint16_t SID = 7;
constexpr uint32_t LOCO = Marklin::Addr::MFX + SID;

constexpr uint32_t ASK_EVERY_MS = 2000; // FR : vitesse demandée / EN : speed asked
constexpr uint32_t BLINK_MS = 250;
#if defined(LED_BUILTIN)
constexpr uint8_t LED = LED_BUILTIN;
#else
constexpr uint8_t LED = 2; // FR : LED de la plupart des cartes ESP32 / EN : most ESP32 boards
#endif

#if defined(ARDUINO_ARCH_AVR)
TrackController ctrl(can, 0, false);
#else
TrackController ctrl(0, false);
#endif

// FR : appelée par poll() avec la réponse (ok) ou à l'expiration du délai.
// EN : called by poll() with the answer (ok) or when the timeout expires.
void onSpeed(bool ok, const TrackMessage &answer, void *)
{
  if (!ok)
  {
    Serial.println(F("Speed: no answer"));
    return;
  }
  Serial.print(F("Speed: "));
  Serial.println(TrackController::speedOf(answer));
}

void onCv1(bool ok, const TrackMessage &answer, void *)
{
  uint8_t value;
  if (ok && TrackController::cvOf(answer, &value))
  {
    Serial.print(F("CV 1 = "));
    Serial.println(value);
  }
  else
    Serial.println(F("CV 1: not read"));
}

// FR : le contexte (dernier paramètre) transmet la vitesse demandée.
// EN : the context (last parameter) carries the speed asked.
void onSpeedSet(bool ok, const TrackMessage &, void *context)
{
  Serial.print(F("Speed "));
  Serial.print(*static_cast<uint16_t *>(context));
  Serial.println(ok ? F(" set") : F(": no answer"));
}

uint16_t wanted = 0;
uint32_t lastAsk = 0, lastBlink = 0;

void setup()
{
  Serial.begin(115200);
  while (!Serial)
    ;
  pinMode(LED, OUTPUT);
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
  ctrl.setPower(true);
  ctrl.requestConfig(LOCO, 1, onCv1);
  Serial.println(F("Type v to change the speed."));
}

void loop()
{
  // FR : traite les réponses et les délais : à appeler le plus souvent possible.
  // EN : handles the answers and the timeouts: call it as often as possible.
  ctrl.poll();

  const uint32_t now = millis();
  if (now - lastBlink >= BLINK_MS)
  {
    lastBlink = now;
    digitalWrite(LED, !digitalRead(LED)); // FR : ne s'arrête jamais / EN : never stops
  }
  if (now - lastAsk >= ASK_EVERY_MS)
  {
    lastAsk = now;
    ctrl.requestLocoSpeed(LOCO, onSpeed);
  }
  if (Serial.available() > 0 && Serial.read() == 'v')
  {
    wanted = wanted == 0 ? 200 : 0;
    ctrl.setLocoSpeedAsync(LOCO, wanted, onSpeedSet, &wanted);
  }
}
