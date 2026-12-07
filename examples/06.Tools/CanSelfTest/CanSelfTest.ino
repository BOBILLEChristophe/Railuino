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
 * FR — CanSelfTest : diagnostic du bus CAN sans multimètre (ESP32)
 *
 * Montage : ESP32 + transceiver CAN (MCP2562, SN65HVD230...), TX GPIO 23,
 * RX GPIO 22, 250 kbit/s. Moniteur série à 115200 bauds. Le test se lance
 * au démarrage, puis à chaque appui sur Entrée.
 *
 * Test 1 : niveau de la broche RX au repos. Le transceiver doit la tenir
 *          à 1 (bus au repos, « récessif »).
 * Test 2 : auto-test ESP32 + transceiver. L'ESP32 émet une trame en mode
 *          « sans acquittement » et se la relit à travers le transceiver.
 *          Réussi : l'ESP32, le transceiver et ses fils TX/RX sont bons.
 * Test 3 : émission normale (un ping Märklin). Réussi seulement si un
 *          autre appareil du bus (L88, Gleisbox...) acquitte la trame ; ses
 *          réponses au ping s'affichent.
 *
 * Test 2 réussi et test 3 raté : le problème est du côté du bus (CAN-H et
 * CAN-L, masse commune, alimentation de l'autre appareil, 120 ohms).
 *
 * EN — CanSelfTest: CAN bus diagnosis without a multimeter (ESP32)
 *
 * ESP32 + CAN transceiver, TX GPIO 23, RX GPIO 22, 250 kbit/s. Serial
 * Monitor at 115200 baud; runs at start, then at each Enter.
 * Test 1: level of the RX pin at rest (the transceiver holds it at 1).
 * Test 2: self test of the ESP32 and the transceiver: a frame sent in
 *         "no acknowledge" mode is read back through the transceiver.
 * Test 3: normal frame (a Märklin ping): passes only if another device
 *         acknowledges it; its answers to the ping are printed.
 * Test 2 passed and test 3 failed: the problem is on the bus side.
 */

#ifndef ARDUINO_ARCH_ESP32
#error "CanSelfTest needs an ESP32 (TWAI controller) / CanSelfTest nécessite un ESP32 (contrôleur TWAI)"
#endif

#include "driver/twai.h"

// FR : broches CAN de l'ESP32, comme dans les autres exemples.
// EN : CAN pins of the ESP32, as in the other examples.
static const gpio_num_t CAN_TX = GPIO_NUM_23;
static const gpio_num_t CAN_RX = GPIO_NUM_22;

static bool start(twai_mode_t mode)
{
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX, CAN_RX, mode);
  g.alerts_enabled = TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED | TWAI_ALERT_BUS_ERROR |
                     TWAI_ALERT_ERR_PASS | TWAI_ALERT_BUS_OFF;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_250KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  return twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK;
}

static void stop()
{
  twai_stop();
  twai_driver_uninstall();
}

static twai_message_t pingFrame(bool selfRx)
{
  twai_message_t m = {};
  m.extd = 1;
  m.self = selfRx ? 1 : 0;
  m.identifier = 0x00300300;   // ping Märklin
  m.data_length_code = 0;
  return m;
}

static void runTests()
{
  Serial.println("\n================ AUTOTEST CAN ================");

  // ---- Test 1 : niveau RX au repos
  pinMode(CAN_RX, INPUT);
  int high = 0;
  for (int i = 0; i < 200; i++) { high += digitalRead(CAN_RX); delayMicroseconds(50); }
  Serial.printf("Test 1, broche RX (GPIO %d) au repos : %d %% du temps à 1\n", CAN_RX, high / 2);
  if (high > 190)
    Serial.println("  OK : le transceiver est alimenté et le bus est au repos");
  else if (high < 10)
    Serial.println("  PROBLÈME : RX bloquée à 0. Transceiver non alimenté, RX et TX inversés,\n"
                   "  ou bus tenu à l'état dominant (CAN_H et CAN_L en court-circuit vers une tension ?)");
  else
    Serial.println("  Activité sur le bus (un autre appareil émet ?) ou RX instable");

  // ---- Test 2 : auto-test sans acquittement, avec relecture
  if (!start(TWAI_MODE_NO_ACK)) { Serial.println("Test 2 : pilote non démarré"); return; }
  twai_message_t tx = pingFrame(true);
  twai_transmit(&tx, pdMS_TO_TICKS(50));
  twai_message_t rx;
  const bool back = twai_receive(&rx, pdMS_TO_TICKS(200)) == ESP_OK && rx.identifier == tx.identifier;
  uint32_t alerts = 0;
  twai_read_alerts(&alerts, 0);
  Serial.printf("Test 2, auto-test ESP32 + transceiver : %s\n", back ? "RÉUSSI" : "ÉCHEC");
  if (back)
    Serial.println("  L'ESP32 et le transceiver fonctionnent : le problème est côté bus ou côté L88");
  else
    Serial.printf("  L'ESP32 ne se relit pas (alertes %08lX). Vérifie : alimentation du transceiver,\n"
                  "  MCP2562 broche 8 (STBY) à la masse et broche 5 (VIO) au 3,3 V,\n"
                  "  SN65HVD230 broche 8 (Rs) à la masse, GPIO %d -> TXD et GPIO %d <- RXD (pas inversés)\n",
                  (unsigned long)alerts, CAN_TX, CAN_RX);
  stop();

  // ---- Test 3 : émission normale, il faut un acquittement
  if (!start(TWAI_MODE_NORMAL)) { Serial.println("Test 3 : pilote non démarré"); return; }
  tx = pingFrame(false);
  twai_transmit(&tx, pdMS_TO_TICKS(50));
  alerts = 0;
  twai_read_alerts(&alerts, pdMS_TO_TICKS(300));
  const bool acked = alerts & TWAI_ALERT_TX_SUCCESS;
  Serial.printf("Test 3, trame acquittée par un autre appareil : %s\n", acked ? "OUI" : "NON");
  if (acked)
  {
    Serial.println("  Le bus fonctionne : le L88 (ou un autre appareil) répond");
    // Affiche les réponses éventuelles au ping
    uint32_t t0 = millis();
    while (millis() - t0 < 300)
      if (twai_receive(&rx, pdMS_TO_TICKS(20)) == ESP_OK)
      {
        Serial.printf("  <- %08lX [%u]", (unsigned long)rx.identifier, rx.data_length_code);
        for (int i = 0; i < rx.data_length_code; i++) Serial.printf(" %02X", rx.data[i]);
        Serial.println();
      }
  }
  else if (back)
    Serial.println("  Personne n'acquitte. Côté ESP32 tout va bien, donc vérifie : CAN_H et CAN_L\n"
                   "  (essaie de les inverser), la masse commune avec le L88, l'alimentation du L88,\n"
                   "  la résistance de 120 ohms entre CAN_H et CAN_L");
  stop();
  Serial.println("==============================================\nEntrée pour recommencer");
}

void setup()
{
  Serial.begin(115200);
  delay(500);
  runTests();
}

void loop()
{
  if (Serial.available())
  {
    while (Serial.available()) Serial.read();
    runTests();
  }
}
