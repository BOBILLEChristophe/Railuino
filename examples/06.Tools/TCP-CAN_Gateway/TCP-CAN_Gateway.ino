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
 * FR — TCP-CAN Gateway : Rocrail, iTrain, JMRI... sur le bus CAN par WiFi
 * (anciennement Cs2Gateway ; la classe de la bibliothèque garde ce nom)
 *
 * L'ESP32 se comporte comme la passerelle CAN <-> Ethernet d'une Central
 * Station 2 (cs2CAN-Protokoll-2_0, § 1.2.7) : chaque trame CAN circule en
 * paquet de 13 octets (identifiant, longueur, données),
 *   - en TCP sur le port 15731 (4 programmes à la fois), la voie conseillée ;
 *   - en UDP : reçu sur le port 15731, envoyé au port 15730 de l'adresse de
 *     diffusion du réseau, comme la CS2.
 * Un logiciel de commande pilote ainsi une Gleisbox (60113/60116) et ce qui
 * est sur le bus (MS2, Link S88...) sans Central Station.
 *
 * Rocrail : centrale « MBUS », type TCP, adresse de l'ESP32 (affichée au
 * démarrage), port 15731. iTrain : « Märklin Central Station 2/3 », même
 * adresse, port 15731 (tapez l'adresse : le bouton « Trouver » ne la trouve
 * pas). La passerelle répond aux pings comme l'interface d'une CS2 (type
 * 0xFFFF), sans quoi iTrain raccroche au bout d'une seconde.
 * Liste des locos (LOCOS ci-dessous) : la passerelle la donne aux programmes
 * qui demandent le fichier « loks » d'une CS2, comme iTrain au démarrage.
 * Une loco mfx y est décrite par son SID (adresse donnée par la MS2) et son
 * UID : le programme la pilote alors par le Loc-ID 0x4000 + SID.
 * Rocrail en UDP : type UDP, Hostname = adresse de l'ESP32 (pas l'adresse
 * de diffusion), port 15731, second champ 15730 (port d'écoute de Rocrail).
 * Le pare-feu du PC doit laisser entrer l'UDP sur le port 15730.
 *
 * WiFi : copiez secrets.h.example en secrets.h et indiquez votre réseau.
 * Sans réseau au bout de 15 s, l'ESP32 ouvre son propre point d'accès
 * « Railuino-CS2 » (mot de passe « railuino », adresse 192.168.4.1).
 *
 * Moniteur série (115200 bauds) : « g » affiche l'état de la passerelle.
 *
 * EN — TCP-CAN Gateway: Rocrail, iTrain, JMRI... on the CAN bus over WiFi
 * (formerly Cs2Gateway; the class of the library keeps that name)
 *
 * The ESP32 acts as the CAN <-> Ethernet gateway of a Central Station 2:
 * every CAN frame travels as a packet of 13 bytes (identifier, length,
 * data), over TCP on port 15731 (4 programs at a time, the preferred way)
 * and over UDP (received on 15731, sent to port 15730 of the broadcast
 * address). A control program drives a Gleisbox and what is on the bus
 * without a Central Station.
 *
 * Rocrail: command station "MBUS", type TCP, address of the ESP32 (printed
 * at start-up), port 15731. iTrain: "Märklin Central Station 2/3", same
 * address, port 15731 (type the address: "Find" does not find it). The
 * gateway answers the pings as the GUI of a CS2 (type 0xFFFF), else iTrain
 * hangs up after one second.
 * Loco list (LOCOS below): given to the programs that ask for the file
 * "loks" of a CS2, as iTrain does at start-up. An mfx loco is described by
 * its SID (address given by the MS2) and its UID: the program then drives it
 * with the Loc-ID 0x4000 + SID.
 * Rocrail over UDP: type UDP, Hostname = address of the ESP32 (not the
 * broadcast address), port 15731, second field 15730 (Rocrail's listening
 * port). The firewall of the PC must let UDP in on port 15730.
 *
 * WiFi: copy secrets.h.example to secrets.h. Without a network after 15 s,
 * the ESP32 opens its own access point "Railuino-CS2" (password
 * "railuino", address 192.168.4.1).
 *
 * Serial monitor (115200 baud): "g" prints the state of the gateway.
 */

#ifndef ARDUINO_ARCH_ESP32
#error "TCP-CAN_Gateway needs an ESP32 (WiFi) / TCP-CAN_Gateway nécessite un ESP32 (WiFi)"
#endif

#include <WiFi.h>
#include <Railuino.h>
#include <Cs2Gateway.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copiez secrets.h.example en secrets.h / Copy secrets.h.example to secrets.h"
#endif

// FR : broches CAN de l'ESP32 (contrôleur TWAI).
// EN : CAN pins of the ESP32 (TWAI controller).
constexpr uint8_t CAN_RX = 22;
constexpr uint8_t CAN_TX = 23;

// FR : true : passerelle UDP aussi (CS2 d'origine) ; false : TCP seulement.
// EN : true: UDP gateway too (original CS2); false: TCP only.
constexpr bool UDP = true;
constexpr uint32_t WIFI_WAIT_MS = 15000;

// FR : locos données aux programmes (fichier « loks »). mfx : SID et UID du
//      décodeur (le SID se lit sur le bus : la MS2 pilote la loco par le
//      Loc-ID 0x4000 + SID ; ex. 0x4005 -> SID 5). Le SID est donné par la MS2 :
//      s'il change (nouvelle inscription), relevez-le et corrigez ici.
//      MM2, DCC : adresse.
//      Tableau vide : la demande va au bus, sans réponse de la passerelle.
// EN : locos given to the programs (file "loks"). mfx: SID and UID of the
//      decoder (the SID can be read on the bus: the MS2 drives the loco with
//      the Loc-ID 0x4000 + SID; e.g. 0x4005 -> SID 5). The SID is given by the
//      MS2: if it changes (new registration), read it again and fix it here.
//      MM2, DCC: address.
//      Empty table: the request goes to the bus, no answer from the gateway.
const Cs2Gateway::Loco LOCOS[] = {
  // name         address  protocol                            mfx UID
  {"241 A 004",   0x0005,  Cs2Gateway::LocoProtocol::Mfx,      0x73E92A0F},
  // {"BR 89",    3,       Cs2Gateway::LocoProtocol::MM2,      0},
  // {"V 100",    1234,    Cs2Gateway::LocoProtocol::DCC,      0},
};

TrackController ctrl(0, false);
Cs2Gateway gateway(ctrl);

void setup()
{
  Serial.begin(115200);
  while (!Serial)
    ;
  Serial.println(F("Railuino - TCP-CAN Gateway"));

  // FR : réseau de la maison, sinon point d'accès de l'ESP32.
  // EN : house network, else access point of the ESP32.
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false); // FR : pas de mise en veille : moins de latence / EN : no sleep: less latency
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_WAIT_MS)
  {
    delay(250);
    Serial.print('.');
  }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED)
  {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("Railuino-CS2", "railuino");
    Serial.println(F("No WiFi network: access point Railuino-CS2 (password railuino)"));
  }

  if (!ctrl.begin(CAN_RX, CAN_TX))
  {
    Serial.println(F("!!! CAN bus not started"));
    while (true)
      delay(1000);
  }

  gateway.begin(UDP);
  gateway.setLocoList(LOCOS, sizeof(LOCOS) / sizeof(LOCOS[0]));
  ctrl.addListener(&gateway); // FR : chaque trame du bus va au réseau / EN : every bus frame goes to the network
  gateway.printStatus(Serial);
  Serial.println(F("Rocrail: MBUS, type TCP, this address, port 15731."));
}

void loop()
{
  // FR : reçoit le bus, et le réseau (gateway.service()) : le plus souvent possible.
  // EN : receives the bus, and the network (gateway.service()): as often as possible.
  ctrl.poll();

  // FR : programmes qui se connectent ou se déconnectent (TCP), et qui
  //      envoient ou se taisent (UDP, qui n'a pas de connexion)
  // EN : programs connecting or disconnecting (TCP), and sending or going
  //      quiet (UDP, which has no connection)
  static IPAddress tcp[Cs2Gateway::MAX_CLIENTS];
  for (uint8_t i = 0; i < Cs2Gateway::MAX_CLIENTS; i++)
  {
    const IPAddress ip = gateway.clientAddress(i);
    if (!Cs2Gateway::same(ip, tcp[i]))
    {
      Serial.print(F("TCP: "));
      const bool up = Cs2Gateway::isSet(ip);
      Serial.print(up ? ip : tcp[i]);
      Serial.print(up ? F(" connected (") : F(" disconnected ("));
      tcp[i] = ip;
      Serial.print(gateway.clients());
      Serial.println(F(" client(s))"));
    }
  }
  static bool udp = false;
  if (gateway.udpActive() != udp)
  {
    udp = !udp;
    Serial.print(F("UDP: "));
    Serial.print(gateway.udpPeer());
    Serial.println(udp ? F(" sending") : F(" quiet for 2 min"));
  }

  // FR : liste des locos envoyée à un programme / EN : loco list sent to a program
  static uint16_t lists = 0;
  if (gateway.locoListsSent() != lists)
  {
    lists = gateway.locoListsSent();
    Serial.print(F("Loco list (loks) sent: "));
    Serial.print(sizeof(LOCOS) / sizeof(LOCOS[0]));
    Serial.println(F(" loco(s)"));
  }

  if (Serial.available() > 0 && Serial.read() == 'g')
    gateway.printStatus(Serial);
}
