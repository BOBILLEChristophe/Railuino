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
 * FR — L88-WiFiConfig : régler un Link S88 depuis le navigateur (ESP32)
 *
 * L'ESP32 trouve le Link S88 (Märklin L88, 60883) sur le bus CAN, le
 * réveille s'il dort, lit la description de ses réglages (classe LinkS88)
 * et sert une page web, construite à partir de ces descriptions :
 *   - chaque réglage (modules par bus, cycles, durée d'un bit, clavier...),
 *     traduit en français, avec ses limites ; « Appliquer » l'envoie au L88,
 *     qui répond « accepté » ou « refusé » et le garde après une coupure ;
 *   - l'état des contacts, par bus et par module, et les derniers
 *     événements S88.
 * Rien n'est écrit en dur : un autre L88, ou un L88 mis à jour, s'affiche
 * tout seul.
 *
 * Aucune connexion Internet n'est nécessaire : la page est servie par
 * l'ESP32, sur votre réseau WiFi ou sur son propre point d'accès.
 *   - WiFi : copiez secrets.h.example en secrets.h et indiquez votre réseau.
 *   - Sans réseau au bout de 15 s : point d'accès « Railuino-L88 » (mot de
 *     passe « railuino »), page sur http://192.168.4.1/.
 *   - Le moniteur série (115200 bauds) donne l'adresse de la page.
 *
 * Câblage : transceiver CAN (MCP2562, SN65HVD230...), RX GPIO 22, TX
 * GPIO 23, 250 kbit/s. Le L88 est alimenté par sa prise mini-DIN : 18 à
 * 19 V continu sur la broche 1. Sans ESP32 : 05.S88/L88-Monitor, réglages
 * par le moniteur série (Uno, Mega, ESP32).
 *
 * EN — L88-WiFiConfig: set a Link S88 from the browser (ESP32)
 *
 * The ESP32 finds the Link S88 (Märklin L88, 60883) on the CAN bus, wakes
 * it up if it sleeps, reads the description of its settings (LinkS88
 * class) and serves a web page built from these descriptions: every
 * setting, translated into French, with its limits ("Appliquer" sends it;
 * the L88 answers accepted or refused and keeps it after a power cut), the
 * state of the contacts per bus and module, and the last S88 events.
 *
 * No Internet connection is needed: the page is served by the ESP32, on
 * your WiFi network or on its own access point. WiFi: copy
 * secrets.h.example to secrets.h. Without a network after 15 s: access
 * point "Railuino-L88" (password "railuino"), page on http://192.168.4.1/.
 * The Serial Monitor (115200 baud) gives the address of the page.
 *
 * Wiring: CAN transceiver, RX GPIO 22, TX GPIO 23, 250 kbit/s. The L88 is
 * powered through its mini-DIN socket: 18 to 19 V DC on pin 1. Without an
 * ESP32: 05.S88/L88-Monitor, settings from the Serial Monitor.
 */

#ifndef ARDUINO_ARCH_ESP32
#error "L88-WiFiConfig needs an ESP32 (WiFi); without WiFi use 05.S88/L88-Monitor / L88-WiFiConfig nécessite un ESP32 (WiFi) ; sinon 05.S88/L88-Monitor"
#endif

#include <WiFi.h>
#include <WebServer.h>
#include <Railuino.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copiez secrets.h.example en secrets.h / Copy secrets.h.example to secrets.h"
#endif

// ============================================================================
// À ADAPTER / TO ADAPT
// ============================================================================
constexpr uint8_t CAN_RX = 22;
constexpr uint8_t CAN_TX = 23;
static const char *AP_NAME = "Railuino-L88";
static const char *AP_PASSWORD = "railuino"; // FR : 8 caractères au moins / EN : 8 characters at least
constexpr uint32_t WIFI_WAIT_MS = 15000;

// ============================================================================
// CAN, L88
// ============================================================================
Esp32IdfTwaiDriver can(CAN_RX, CAN_TX);
TrackController ctrl(can, 0, false, 500);
LinkS88 l88(ctrl);
WebServer server(80);

// FR : derniers événements S88, du plus ancien au plus récent (anneau).
// EN : last S88 events, oldest to newest (ring).
struct Event
{
  uint32_t at;       // millis()
  uint16_t contact;
  uint8_t state;
  uint16_t duration; // FR : état précédent, en 10 ms (0xFFFF : inconnu) / EN : former state, in 10 ms
};
constexpr uint8_t MAX_EVENTS = 40;
Event events[MAX_EVENTS];
uint8_t eventCount = 0, eventHead = 0;

// FR : contacts vus au moins une fois / EN : contacts seen at least once
struct Contact
{
  uint16_t number;
  uint8_t state;
};
constexpr uint8_t MAX_CONTACTS = 160;
Contact contacts[MAX_CONTACTS];
uint8_t contactCount = 0;

void onContact(uint16_t device, uint16_t contact, bool occupied, uint16_t duration, void *)
{
  (void)device;
  Serial.printf("Contact %u : %s\n", contact, occupied ? "occupé / occupied" : "libre / free");
  events[eventHead] = {millis(), contact, static_cast<uint8_t>(occupied), duration};
  eventHead = (eventHead + 1) % MAX_EVENTS;
  if (eventCount < MAX_EVENTS)
    eventCount++;
  for (uint8_t i = 0; i < contactCount; i++)
    if (contacts[i].number == contact)
    {
      contacts[i].state = occupied;
      return;
    }
  if (contactCount < MAX_CONTACTS)
    contacts[contactCount++] = {contact, static_cast<uint8_t>(occupied)};
}

void onChannelResult(uint8_t channel, uint16_t value, bool accepted, void *)
{
  Serial.printf("Réglage / setting %u = %u : %s\n", channel, value, accepted ? "accepté / accepted" : "REFUSÉ / REFUSED");
}

// ============================================================================
// PAGE WEB / WEB PAGE
// ============================================================================
#include "Page.h"

// FR : chaîne JSON (les textes du L88 sont en UTF-8 : Länge, µs).
// EN : JSON string (the texts of the L88 are UTF-8: Länge, µs).
void jsonString(String &out, const char *s)
{
  out += '"';
  for (; *s; s++)
  {
    const char c = *s;
    if (c == '"' || c == '\\')
    {
      out += '\\';
      out += c;
    }
    else if (static_cast<uint8_t>(c) < 0x20)
      out += ' ';
    else
      out += c;
  }
  out += '"';
}

void handleState()
{
  String o;
  o.reserve(6000);
  char b[96];
  snprintf(b, sizeof(b), "{\"l88\":{\"present\":%s,\"described\":%s,\"uid\":\"%08lX\",\"version\":\"%u.%u\",",
           l88.present() ? "true" : "false", l88.described() ? "true" : "false",
           static_cast<unsigned long>(l88.uid()), l88.versionMajor(), l88.versionMinor());
  o += b;
  snprintf(b, sizeof(b), "\"serial\":%lu,\"id\":%u,\"name\":\"Link S88\",\"article\":",
           static_cast<unsigned long>(l88.serialNumber()), l88.identifier());
  o += b;
  jsonString(o, l88.article());
  o += "},\"channels\":[";
  for (uint8_t i = 0; i < l88.channelCount(); i++)
  {
    const LinkS88::Channel &c = l88.channel(i);
    if (i)
      o += ',';
    snprintf(b, sizeof(b), "{\"n\":%u,\"type\":%u,\"value\":%u,\"low\":%u,\"high\":%u,\"result\":%d,", c.number,
             c.type, c.value, c.low, c.high, l88.channelResult(c.number));
    o += b;
    o += "\"label\":";
    jsonString(o, c.label);
    o += ",\"unit\":";
    jsonString(o, c.unit);
    o += ",\"choices\":[";
    const uint8_t n = c.choices < LinkS88::MAX_CHOICES ? c.choices : LinkS88::MAX_CHOICES;
    for (uint8_t k = 0; k < n; k++)
    {
      if (k)
        o += ',';
      jsonString(o, c.choice[k]);
    }
    o += "]}";
  }
  o += "],\"contacts\":[";
  for (uint8_t i = 0; i < contactCount; i++)
  {
    snprintf(b, sizeof(b), "%s{\"n\":%u,\"s\":%u}", i ? "," : "", contacts[i].number, contacts[i].state);
    o += b;
  }
  o += "],\"events\":[";
  for (uint8_t i = 0; i < eventCount; i++)
  {
    const Event &e = events[(eventHead + MAX_EVENTS - 1 - i) % MAX_EVENTS]; // FR : du plus récent / EN : newest first
    snprintf(b, sizeof(b), "%s{\"n\":%u,\"s\":%u,\"d\":%u,\"ago\":%lu}", i ? "," : "", e.contact, e.state,
             e.duration, static_cast<unsigned long>((millis() - e.at) / 1000));
    o += b;
  }
  o += "]}";
  server.send(200, "application/json", o);
}

// FR : envoie le réglage ; la réponse du L88 arrive dans ctrl.poll() (channelResult()).
// EN : sends the setting; the answer of the L88 comes in ctrl.poll() (channelResult()).
void handleSet()
{
  if (!l88.present())
    return server.send(200, "application/json", "{\"sent\":false,\"error\":\"L88 absent\"}");
  const long ch = server.arg("channel").toInt();
  const long val = server.arg("value").toInt();
  if (ch < 1 || ch > 255 || l88.findChannel(static_cast<uint8_t>(ch)) == nullptr)
    return server.send(200, "application/json", "{\"sent\":false,\"error\":\"canal inconnu\"}");
  if (val < 0 || val > 65535 || !l88.setChannel(static_cast<uint8_t>(ch), static_cast<uint16_t>(val)))
    return server.send(200, "application/json", "{\"sent\":false,\"error\":\"hors limites\"}");
  server.send(200, "application/json", "{\"sent\":true}");
}

// FR : relit les descriptions du L88 / EN : reads the descriptions of the L88 again
void handleReload()
{
  l88.describe();
  server.send(200, "application/json", "{\"ok\":true}");
}

// ============================================================================
// SETUP & LOOP
// ============================================================================
void setup()
{
  Serial.begin(115200);
  delay(500);
  Serial.println(F("\n=== L88-WiFiConfig ==="));

  if (!ctrl.begin())
  {
    Serial.println(F("CAN : démarrage impossible / start failed"));
    while (true)
      delay(1000);
  }
  l88.onContact(onContact);
  l88.onChannelResult(onChannelResult);
  l88.begin();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("WiFi : %s", WIFI_SSID);
  const uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_WAIT_MS)
  {
    delay(250);
    ctrl.poll(); // FR : la recherche du L88 continue / EN : the search for the L88 goes on
    Serial.print('.');
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED)
    Serial.printf("Page : http://%s/\n", WiFi.localIP().toString().c_str());
  else
  {
    WiFi.disconnect();
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_NAME, AP_PASSWORD);
    Serial.printf("Pas de réseau / no network : point d'accès / access point \"%s\" (%s), page : http://%s/\n",
                  AP_NAME, AP_PASSWORD, WiFi.softAPIP().toString().c_str());
  }

  server.on("/", [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/set", HTTP_POST, handleSet);
  server.on("/api/reload", HTTP_POST, handleReload);
  server.begin();
  Serial.println(F("Searching for the Link S88..."));
}

void loop()
{
  // FR : recherche, réveil, descriptions, réponses, contacts : tout est dans poll().
  // EN : search, wake-up, descriptions, answers, contacts: all in poll().
  ctrl.poll();
  server.handleClient();

  static bool shown = false;
  if (l88.described() && !shown)
  {
    shown = true;
    l88.printTo(Serial);
  }
  if (!l88.present())
    shown = false;
}
