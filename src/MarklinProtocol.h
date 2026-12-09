
/*********************************************************************
 * Railuino - Hacking your Märklin
 *
 * Copyright (C) 2012 Joerg Pleumann
 * Copyright (C) 2024 – 2026 christophe bobille
 * Copyright (C) 2026 Uwe Monreal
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

#ifndef RAILUINO_MARKLIN_PROTOCOL_H
#define RAILUINO_MARKLIN_PROTOCOL_H

#include <stdint.h>

/**
 * Constants of the Märklin CAN protocol (CS2 CAN protocol 2.0,
 * https://streaming.maerklin.de/public-media/cs2/cs2CAN-Protokoll-2_0.pdf).
 *
 * The macros of Config.h (ADDR_MFX, DIR_FORWARD, ACC_STRAIGHT...) are kept
 * for existing sketches; new code can use these typed constants.
 */
namespace Marklin
{
  /**
   * Commands (bits 17..24 of the CAN identifier).
   */
  namespace Cmd
  {
    constexpr uint8_t System = 0x00;      ///< system command, sub-command in data[4]
    constexpr uint8_t Discovery = 0x01;   ///< MFX locomotive discovery
    constexpr uint8_t Bind = 0x02;        ///< MFX bind (assign a SID to a UID)
    constexpr uint8_t Verify = 0x03;      ///< MFX verify
    constexpr uint8_t Speed = 0x04;       ///< locomotive speed
    constexpr uint8_t Direction = 0x05;   ///< locomotive direction
    constexpr uint8_t Function = 0x06;    ///< locomotive function
    constexpr uint8_t ReadConfig = 0x07;  ///< read a decoder CV
    constexpr uint8_t WriteConfig = 0x08; ///< write a decoder CV
    constexpr uint8_t Accessory = 0x0B;   ///< switch an accessory
    constexpr uint8_t S88Poll = 0x10;     ///< feedback polling (state of a device's contacts)
    constexpr uint8_t S88Event = 0x11;    ///< feedback event (S88 Link...)
    constexpr uint8_t Ping = 0x18;        ///< ping: every device answers
    constexpr uint8_t Bootloader = 0x1B;  ///< bootloader (Gleisbox wake-up)
    constexpr uint8_t StatusData = 0x1D;  ///< device description, packet number in the hash
    constexpr uint8_t ConfigData = 0x20;  ///< config data query (file name), answered by 0x21
    constexpr uint8_t ConfigDataStream = 0x21; ///< config data stream, hash of the receiver or packet number
  }

  /**
   * Sub-commands of Cmd::System (data[4]).
   */
  namespace SysCmd
  {
    constexpr uint8_t Stop = 0x00;             ///< track power off
    constexpr uint8_t Go = 0x01;               ///< track power on
    constexpr uint8_t Halt = 0x02;             ///< all locomotives stop
    constexpr uint8_t LocoEmergency = 0x03;    ///< emergency stop of one locomotive
    constexpr uint8_t LocoCycleEnd = 0x04;     ///< remove a locomotive from the track cycle
    constexpr uint8_t LocoProtocol = 0x05;     ///< track sub-protocol of a locomotive (data[5])
    constexpr uint8_t AccessoryTime = 0x06;    ///< switching time of accessory decoders
    constexpr uint8_t MfxFastRead = 0x07;      ///< fast read for MFX
    constexpr uint8_t TrackProtocol = 0x08;    ///< enable track protocols
    constexpr uint8_t MfxRegCounter = 0x09;    ///< MFX re-registration counter
    constexpr uint8_t Overload = 0x0A;         ///< overload (short circuit) reported by a device, channel in data[5]
    constexpr uint8_t Status = 0x0B;           ///< read / set a configuration or measurement channel of a device
    constexpr uint8_t Identifier = 0x0C;       ///< identifier given to a device (Link S88...)
    constexpr uint8_t MfxSeek = 0x30;          ///< MFX seek
    constexpr uint8_t Reset = 0x80;            ///< system reset
  }

  /**
   * Track protocols for SysCmd::TrackProtocol (bit field in data[5]).
   */
  namespace TrackProtocol
  {
    constexpr uint8_t MM2 = 0x01;
    constexpr uint8_t MFX = 0x02;
    constexpr uint8_t DCC = 0x04;
    constexpr uint8_t All = MM2 | MFX | DCC;
  }

  /**
   * Base of the locomotive and accessory identifiers (Loc-ID), to which
   * the address (or the MFX SID) is added: ADDR_MFX + 7 = 0x4007.
   */
  namespace Addr
  {
    constexpr uint16_t MM2 = 0x0000;
    constexpr uint16_t SX1 = 0x0800;
    constexpr uint16_t MFX = 0x4000;
    constexpr uint16_t SX2 = 0x8000;
    constexpr uint16_t DCC = 0xC000;
    constexpr uint16_t AccSX1 = 0x2000;
    constexpr uint16_t AccMM2 = 0x2FFF; ///< + address from 1
    constexpr uint16_t AccDCC = 0x3800;
  }

  /**
   * Accessory positions (Cmd::Accessory, data[4]), same values as the
   * ACC_* macros of Config.h.
   */
  namespace Acc
  {
    constexpr uint8_t Round = 0;    ///< also red, right, Hp0, off
    constexpr uint8_t Straight = 1; ///< also green, Hp1, on
    constexpr uint8_t Yellow = 2;   ///< also left, Hp2
    constexpr uint8_t White = 3;    ///< also Sh0
  }

  /**
   * Locomotive direction (Cmd::Direction, data[4]).
   */
  enum class Direction : uint8_t
  {
    Keep = 0,
    Forward = 1,
    Reverse = 2,
    Toggle = 3
  };

  /**
   * Device types answered to Cmd::Ping (data[6..7]).
   */
  namespace Device
  {
    constexpr uint16_t TrackFormatProcessor = 0x0000; ///< track format processor 60213 / 60214, booster
    constexpr uint16_t Gleisbox = 0x0010;       ///< Gleisbox 60112 / 60113
    constexpr uint16_t GleisboxNew = 0x0011;    ///< seen with firmware 1.47
    constexpr uint16_t Connect6021 = 0x0020;    ///< Connect 6021 (60128)
    constexpr uint16_t MS2 = 0x0030;            ///< Mobile Station 2 (60653, Gleisbox and wireless)
    constexpr uint16_t LinkS88 = 0x0040;        ///< Link S88 60883, S88 gateway
    constexpr uint16_t Wireless = 0xFFE0;       ///< wireless devices
    constexpr uint16_t CS2Master = 0xFFFF;      ///< CS2 / CS3 GUI (master)
    /// Railuino ('R', 0). Not a Märklin value: Märklin defines only a few
    /// types (0x0000, 0x0010, 0x0020, 0x0030, 0xFFE0, 0xFFFF).
    /// TrackController::setDeviceType() changes it.
    constexpr uint16_t Railuino = 0x5200;
    /// Railuino nodes, by role (0x52xx, not Märklin values either):
    /// accessory node with solenoid turnouts (example CanTurnouts)...
    constexpr uint16_t RailuinoTurnouts = 0x5210;
    /// ...and with servo turnouts (example CanServos).
    constexpr uint16_t RailuinoServos = 0x5211;
    /// Rocrail CAN nodes (values from the Rocrail sources, given by its
    /// author): CAN-GC2a (16 I/O, Arduino), Pi01CAN, WIO, other Rocrail.
    constexpr uint16_t RocrailGC2a = 0x460C;
    constexpr uint16_t RocrailPi01 = 0x4681;
    constexpr uint16_t RocrailWio = 0x46FE;
    constexpr uint16_t Rocrail = 0x46FF;
  }

  /**
   * Wake-up code sent to the Gleisbox with Cmd::Bootloader (data[4]).
   */
  constexpr uint8_t GleisboxWakeUp = 0x11;

  /**
   * Bit rate of the Märklin CAN bus.
   */
  constexpr uint32_t BitRate = 250000UL;
}

#endif // RAILUINO_MARKLIN_PROTOCOL_H
