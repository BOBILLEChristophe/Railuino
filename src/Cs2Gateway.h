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

#ifndef RAILUINO_CS2_GATEWAY_H
#define RAILUINO_CS2_GATEWAY_H

#if defined(ARDUINO_ARCH_ESP32)

#include <WiFi.h>
#include <WiFiUdp.h>
#include "TrackController.h"

/**
 * CAN <-> Ethernet gateway of the Central Station 2 (cs2CAN-Protokoll-2_0,
 * 1.2.7), on an ESP32: Rocrail, iTrain, JMRI... connect to it as to a CS2
 * or CS3 and drive the Gleisbox, the MS2, the Link S88 of the CAN bus.
 *
 * Every CAN frame travels as a packet of 13 bytes:
 *   bytes 0-3   CAN identifier, 29 bits, most significant byte first
 *   byte  4     length (DLC, 0 to 8)
 *   bytes 5-12  data, padded with 0
 *
 * - TCP, port 15731 (the way preferred by Rocrail and the CS3): up to
 *   MAX_CLIENTS programs at the same time. The stream is cut in packets
 *   of 13 bytes.
 * - UDP, as the CS2 gateway: received on port 15731, sent to port 15730
 *   of the broadcast address of the network (setUdpTarget() to change
 *   it). A datagram of another length than 13 is dropped.
 *
 * Bus -> network: every frame received by the TrackController (handle())
 * goes to every TCP client and, if enabled, by UDP. Network -> bus: the
 * frame is sent as it is, with the hash of the program that made it
 * (TrackController::forwardMessage()); it also goes to the other TCP
 * clients, so that two programs see each other's commands. The frames
 * sent by the sketch itself (ctrl.setLocoSpeed()...) are not sent to the
 * network: the CAN controller does not receive its own frames.
 *
 *   #include <Railuino.h>
 *   #include <Cs2Gateway.h>
 *   TrackController ctrl(0, false);
 *   Cs2Gateway gateway(ctrl);
 *   setup(): WiFi, ctrl.begin(...), gateway.begin(), ctrl.addListener(&gateway)
 *   loop():  ctrl.poll();   // also calls gateway.service()
 *
 * Everything runs in loop() (poll()): no task, no lock.
 */
class Cs2Gateway : public TrackListener
{
public:
  static const uint16_t PORT_RECEIVE = 15731; ///< TCP, and UDP received
  static const uint16_t PORT_SEND = 15730;    ///< UDP sent
  static const uint8_t MAX_CLIENTS = 4;
  static const uint8_t PACKET = TrackMessage::CS2_PACKET;

  explicit Cs2Gateway(TrackController &ctrl) : mCtrl(ctrl), mServer(PORT_RECEIVE) {}

  /**
   * Starts the TCP server and, if udp is true, the UDP gateway. WiFi must
   * be connected (or the ESP32 in access point mode).
   */
  bool begin(bool udp = true);

  /**
   * Answers the pings of the programs as the GUI of a CS2 does (type
   * Marklin::Device::CS2Master, 0xFFFF), on top of the devices of the bus.
   * iTrain ("Märklin Central Station 2/3") hangs up after one second
   * without that answer. On by default.
   */
  void setAnswerPingAsCs2(bool on) { mAnswerPingAsCs2 = on; }

  /** Protocol of a loco of the list given to the programs. */
  enum class LocoProtocol : uint8_t { Mfx, MM2, DCC };

  /** One loco of the list (file lokomotive.cs2 of a CS2). */
  struct Loco
  {
    const char *name;      ///< name shown by the program
    uint16_t address;      ///< mfx: SID; MM2, DCC: address
    LocoProtocol protocol; ///< Mfx, MM2 or DCC
    uint32_t mfxUid;       ///< mfx: UID of the decoder, 0 otherwise
  };

  /**
   * Loco list given to the programs as a CS2 does: on the request of the
   * file "loks" (command 0x20), the gateway answers with the request
   * (response bit), then the file lokomotive.cs2 in a config data stream
   * (0x21), to the program that asked only. iTrain asks for it at start-up:
   * an mfx loco of the list is driven by its Loc-ID 0x4000 + SID.
   * The table must stay in memory (static or global). count 0 (default):
   * no answer, the request goes to the bus.
   */
  void setLocoList(const Loco *locos, uint8_t count) { mLocos = locos; mLocoCount = count; }

  /** UDP destination (default: broadcast address of the network). */
  void setUdpTarget(IPAddress ip) { mUdpTarget = ip; mUdpTargetSet = true; }

  /** TCP clients connected now. */
  uint8_t clients();

  /** Address of TCP client index (0 to MAX_CLIENTS - 1), 0.0.0.0 if none. */
  IPAddress clientAddress(uint8_t index);

  /**
   * UDP has no connection: the gateway remembers who sent the last packet.
   * udpPeer(): its address (0.0.0.0 before the first packet); udpActive():
   * true if a packet came less than timeoutMs ago.
   */
  IPAddress udpPeer() const { return mUdpPeer; }
  bool udpActive(uint32_t timeoutMs = 120000UL) const
  {
    return isSet(mUdpPeer) && millis() - mUdpLastMs < timeoutMs;
  }

  /** True if the address is not 0.0.0.0 (works with the cores 2 and 3). */
  static bool isSet(const IPAddress &a) { return (a[0] | a[1] | a[2] | a[3]) != 0; }
  static bool same(const IPAddress &a, const IPAddress &b)
  {
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3];
  }

  /** Counters: frames bus -> network, network -> bus, packets dropped. */
  uint32_t framesToNetwork() const { return mToNetwork; }
  uint32_t framesToBus() const { return mToBus; }
  uint32_t dropped() const { return mDropped; }

  /** Number of loco lists ("loks") sent to the programs. */
  uint16_t locoListsSent() const { return mLocoListsSent; }

  /** One line: address, clients, counters. */
  void printStatus(Print &out);

  // Packet of 13 bytes <-> message: TrackMessage::toCs2Packet(),
  // fromCs2Packet().

  // TrackListener
  void handle(const TrackMessage &message) override;
  void service() override;

private:
  TrackController &mCtrl;
  WiFiServer mServer;
  WiFiClient mClients[MAX_CLIENTS];
  uint8_t mBuf[MAX_CLIENTS][PACKET];
  uint8_t mBufLen[MAX_CLIENTS] = {};
  WiFiUDP mUdp;
  bool mUdpOn = false;
  bool mAnswerPingAsCs2 = true;
  const Loco *mLocos = nullptr;
  uint8_t mLocoCount = 0;
  uint16_t mLocoListsSent = 0;
  bool mUdpTargetSet = false;
  IPAddress mUdpTarget;
  IPAddress mUdpPeer;
  uint32_t mUdpLastMs = 0;
  uint32_t mToNetwork = 0;
  uint32_t mToBus = 0;
  uint32_t mDropped = 0;

  void sendToNetwork(const uint8_t packet[PACKET], int8_t exceptClient);
  void fromNetwork(const uint8_t *packet, size_t size, int8_t client);
  void sendToClient(const uint8_t packet[PACKET], int8_t client);
  void sendLocoList(const TrackMessage &request, int8_t client);
};

#endif // ARDUINO_ARCH_ESP32
#endif // RAILUINO_CS2_GATEWAY_H
