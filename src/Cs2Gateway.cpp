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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

// To one program: TCP client index, or -2 for UDP
void Cs2Gateway::sendToClient(const uint8_t packet[PACKET], int8_t client)
{
  if (client >= 0 && client < MAX_CLIENTS && mClients[client].connected())
    mClients[client].write(packet, PACKET);
  else if (client == -2 && mUdpOn)
  {
    mUdp.beginPacket(mUdpTarget, PORT_SEND);
    mUdp.write(packet, PACKET);
    mUdp.endPacket();
  }
}

// CRC-CCITT of the config data stream (polynomial 0x1021, start 0xFFFF)
static uint16_t crcCcitt(const uint8_t *data, size_t n)
{
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < n; i++)
  {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (uint8_t b = 0; b < 8; b++)
      crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021) : static_cast<uint16_t>(crc << 1);
  }
  return crc;
}

static uint32_t adler32(const uint8_t *data, size_t n)
{
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; i++)
  {
    a = (a + data[i]) % 65521;
    b = (b + a) % 65521;
  }
  return b << 16 | a;
}

/*
 Answer to "loks", as a CS2 (and can2lan, railroad project, G. Bertelsmann):
  - the request with the response bit;
  - command 0x21, a frame of 6 bytes: length of the data (4 bytes, without
    the padding) and CRC-CCITT of the padded data (2 bytes);
  - the data in frames of 8 bytes: size of the text (4 bytes), the text in
    the zlib format, zeros up to a multiple of 8.
 The zlib data uses "stored" blocks (not compressed): every zlib reader
 accepts them, no compression library needed.
*/
void Cs2Gateway::sendLocoList(const TrackMessage &request, int8_t client)
{
  uint8_t packet[PACKET];
  TrackMessage echo = request;
  echo.response = true;
  echo.toCs2Packet(packet);
  sendToClient(packet, client);

  // Text of lokomotive.cs2
  const size_t room = 80 + static_cast<size_t>(mLocoCount) * 200;
  char *text = static_cast<char *>(malloc(room));
  if (text == nullptr)
    return;
  size_t len = snprintf(text, room, "[lokomotive]\nversion\n .major=0\n .minor=1\nsession\n .id=1\n");
  for (uint8_t i = 0; i < mLocoCount && len < room; i++)
  {
    const Loco &l = mLocos[i];
    uint16_t locId = l.address;
    const char *type = "mm2_prg";
    if (l.protocol == LocoProtocol::Mfx)
    {
      locId = 0x4000 + l.address;
      type = "mfx";
    }
    else if (l.protocol == LocoProtocol::DCC)
    {
      locId = 0xC000 + l.address;
      type = "dcc";
    }
    int n = snprintf(text + len, room - len,
                     "lokomotive\n .name=%s\n .uid=0x%x\n .adresse=0x%x\n .typ=%s\n",
                     l.name, locId, l.address, type);
    if (n > 0)
      len += n;
    if (l.protocol == LocoProtocol::Mfx && len < room)
    {
      n = snprintf(text + len, room - len, " .sid=0x%x\n .mfxuid=0x%lx\n", l.address,
                   static_cast<unsigned long>(l.mfxUid));
      if (n > 0)
        len += n;
    }
  }
  if (len >= room)
    len = room - 1; // too long a name: cut, the CRC stays right

  // Data: size of the text, zlib (header, stored blocks of 65535 bytes at most, Adler-32)
  const size_t blocks = len == 0 ? 1 : (len + 65534) / 65535;
  const size_t raw = 4 + 2 + blocks * 5 + len + 4;
  const size_t padded = (raw + 7) / 8 * 8;
  uint8_t *data = static_cast<uint8_t *>(calloc(padded, 1));
  if (data == nullptr)
  {
    free(text);
    return;
  }
  uint8_t *p = data;
  *p++ = len >> 24;
  *p++ = len >> 16;
  *p++ = len >> 8;
  *p++ = len;
  *p++ = 0x78; // deflate, window 32 KB
  *p++ = 0x01;
  size_t done = 0;
  do
  {
    const size_t n = len - done > 65535 ? 65535 : len - done;
    *p++ = done + n == len ? 0x01 : 0x00; // last block, stored
    *p++ = n;
    *p++ = n >> 8;
    *p++ = ~n;
    *p++ = ~n >> 8;
    memcpy(p, text + done, n);
    p += n;
    done += n;
  } while (done < len);
  const uint32_t ad = adler32(reinterpret_cast<const uint8_t *>(text), len);
  *p++ = ad >> 24;
  *p++ = ad >> 16;
  *p++ = ad >> 8;
  *p++ = ad;
  const uint16_t crc = crcCcitt(data, padded);

  TrackMessage frame;
  frame.clear();
  frame.command = Marklin::Cmd::ConfigDataStream;
  frame.hash = request.hash; // as can2lan and MFX-Track-Station
  frame.length = 6;
  frame.data[0] = raw >> 24;
  frame.data[1] = raw >> 16;
  frame.data[2] = raw >> 8;
  frame.data[3] = raw;
  frame.data[4] = crc >> 8;
  frame.data[5] = crc;
  frame.toCs2Packet(packet);
  sendToClient(packet, client);
  frame.length = 8;
  for (size_t i = 0; i < padded; i += 8)
  {
    memcpy(frame.data, data + i, 8);
    frame.toCs2Packet(packet);
    sendToClient(packet, client);
    if (client == -2)
      delay(1); // UDP: let the program read
  }
  mToNetwork += 2 + padded / 8;
  mLocoListsSent++;
  free(data);
  free(text);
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
  if (!message.fromCs2Packet(packet, size))
  {
    mDropped++;
    return;
  }

  // The file "loks" asked by a program: the gateway answers as a CS2, the
  // request does not go to the bus.
  if (mLocoCount > 0 && message.command == Marklin::Cmd::ConfigData && !message.response &&
      message.length == 8 && memcmp(message.data, "loks\0\0\0\0", 8) == 0)
  {
    sendLocoList(message, client);
    return;
  }

  if (!mCtrl.forwardMessage(message))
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
