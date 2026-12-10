/*********************************************************************
 * Railuino - Hacking your Märklin
 *
 * Copyright (C) 2026 christophe bobille
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * LICENSE file for more details.
 */

#if defined(ARDUINO_ARCH_ESP32)

#include "Cs2Gateway.h"

bool Cs2Gateway::begin(bool udp)
{
  mServer.begin();
  mServer.setNoDelay(true); // a frame goes out at once, not grouped
  mUdpOn = udp && mUdp.begin(PORT_RECEIVE) == 1;
  if (mUdpOn && !mUdpTargetSet)
  {
    // Broadcast address of the network: address OR NOT mask
    const IPAddress ip = WiFi.getMode() == WIFI_AP ? WiFi.softAPIP() : WiFi.localIP();
    const IPAddress mask = WiFi.getMode() == WIFI_AP ? IPAddress(255, 255, 255, 0) : WiFi.subnetMask();
    for (uint8_t i = 0; i < 4; i++)
      mUdpTarget[i] = ip[i] | static_cast<uint8_t>(~mask[i]);
  }
  return true;
}

uint8_t Cs2Gateway::clients()
{
  uint8_t n = 0;
  for (WiFiClient &c : mClients)
    if (c.connected())
      n++;
  return n;
}

IPAddress Cs2Gateway::clientAddress(uint8_t index)
{
  if (index >= MAX_CLIENTS || !mClients[index].connected())
    return IPAddress();
  return mClients[index].remoteIP();
}

void Cs2Gateway::sendToNetwork(const uint8_t packet[PACKET], int8_t exceptClient)
{
  for (uint8_t i = 0; i < MAX_CLIENTS; i++)
    if (i != exceptClient && mClients[i].connected())
      mClients[i].write(packet, PACKET);
  if (mUdpOn && exceptClient != -2) // -2: came by UDP, not sent back
  {
    mUdp.beginPacket(mUdpTarget, PORT_SEND);
    mUdp.write(packet, PACKET);
    mUdp.endPacket();
  }
}

// Bus -> network: every frame received by the TrackController
void Cs2Gateway::handle(const TrackMessage &message)
{
  uint8_t packet[PACKET];
  message.toCs2Packet(packet);
  sendToNetwork(packet, -1);
  mToNetwork++;
}

// Network -> bus, as it is (hash of the program); to the other TCP clients
// too. client: index of the TCP client, -2 for UDP.
void Cs2Gateway::fromNetwork(const uint8_t *packet, size_t size, int8_t client)
{
  TrackMessage message;
  if (!message.fromCs2Packet(packet, size) || !mCtrl.forwardMessage(message))
  {
    mDropped++;
    return;
  }
  mToBus++;
  uint8_t copy[PACKET];
  memcpy(copy, packet, PACKET);
  sendToNetwork(copy, client);

  // A program looks for its Central Station: the answer of a CS2 GUI (UID 0,
  // version 0, type 0xFFFF), to every program, as on the network of a CS2.
  if (mAnswerPingAsCs2 && message.command == Marklin::Cmd::Ping && !message.response)
  {
    TrackMessage answer;
    answer.clear();
    answer.command = Marklin::Cmd::Ping;
    answer.response = true;
    answer.hash = mCtrl.getHash();
    answer.length = 8;
    answer.data[6] = Marklin::Device::CS2Master >> 8;
    answer.data[7] = Marklin::Device::CS2Master & 0xFF;
    uint8_t ping[PACKET];
    answer.toCs2Packet(ping);
    sendToNetwork(ping, -1);
  }
}

void Cs2Gateway::service()
{
  // New TCP clients: a free place, or the oldest one disconnected
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  WiFiClient incoming = mServer.accept();
#else
  WiFiClient incoming = mServer.available();
#endif
  if (incoming)
  {
    bool placed = false;
    for (uint8_t i = 0; i < MAX_CLIENTS && !placed; i++)
      if (!mClients[i].connected())
      {
        mClients[i].stop();
        mClients[i] = incoming;
        mClients[i].setNoDelay(true);
        mBufLen[i] = 0;
        placed = true;
      }
    if (!placed)
      incoming.stop(); // MAX_CLIENTS already connected
  }

  // TCP: a stream, cut in packets of 13 bytes
  for (uint8_t i = 0; i < MAX_CLIENTS; i++)
  {
    WiFiClient &c = mClients[i];
    if (!c.connected())
      continue;
    while (c.available() > 0)
    {
      const int n = c.read(mBuf[i] + mBufLen[i], PACKET - mBufLen[i]);
      if (n <= 0)
        break;
      mBufLen[i] += static_cast<uint8_t>(n);
      if (mBufLen[i] == PACKET)
      {
        fromNetwork(mBuf[i], PACKET, static_cast<int8_t>(i));
        mBufLen[i] = 0;
      }
    }
  }

  // UDP: one datagram, one frame
  if (mUdpOn)
  {
    int size;
    while ((size = mUdp.parsePacket()) > 0)
    {
      uint8_t packet[PACKET];
      if (size != PACKET)
      {
        mDropped++; // as the CS2: any other length is dropped (next
        continue;   // parsePacket() forgets it)
      }
      mUdp.read(packet, PACKET);
      mUdpPeer = mUdp.remoteIP();
      mUdpLastMs = millis();
      fromNetwork(packet, PACKET, -2);
    }
  }
}

void Cs2Gateway::printStatus(Print &out)
{
  out.print(F("TCP-CAN gateway "));
  out.print(WiFi.getMode() == WIFI_AP ? WiFi.softAPIP() : WiFi.localIP());
  out.print(F(", TCP "));
  out.print(PORT_RECEIVE);
  out.print(F(" ("));
  out.print(clients());
  out.print(F(" client(s))"));
  if (mUdpOn)
  {
    out.print(F(", UDP "));
    out.print(PORT_RECEIVE);
    out.print(F(" -> "));
    out.print(mUdpTarget);
    out.print(':');
    out.print(PORT_SEND);
    if (!isSet(mUdpPeer))
      out.print(F(" (nothing received)"));
    else
    {
      out.print(F(" (last from "));
      out.print(mUdpPeer);
      out.print(' ');
      out.print((millis() - mUdpLastMs) / 1000);
      out.print(F(" s ago)"));
    }
  }
  out.print(F(", bus->network "));
  out.print(mToNetwork);
  out.print(F(", network->bus "));
  out.print(mToBus);
  out.print(F(", dropped "));
  out.println(mDropped);
}

#endif // ARDUINO_ARCH_ESP32
