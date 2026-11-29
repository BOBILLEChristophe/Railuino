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

#ifndef RAILUINO_DEVICE_UID_H
#define RAILUINO_DEVICE_UID_H

#include <Arduino.h>

/**
 * UID of the Railuino device on the Märklin CAN bus, and the hash of its
 * CAN identifiers (cs2CAN-Protokoll-2_0.pdf, 1.2.4 and 1.3.1).
 *
 * Order of priority, applied by TrackController::begin():
 *   1. the UID given by the sketch (TrackController::setUid());
 *   2. the UID stored by a previous start (ESP32: Preferences, namespace
 *      "railuino", key "uid"; AVR: 8 bytes of EEPROM at
 *      RAILUINO_UID_EEPROM_ADDRESS, by default the last 8 bytes);
 *   3. a new UID, made once and then stored:
 *      - ESP32: the last 3 bytes of the MAC address;
 *      - AVR: the serial number of the chip (signature row) when it has
 *        one, otherwise a mix of noise (analog input, timing) and of the
 *        build date and time.
 * The UID is 0x52 ('R') followed by 24 bits: it never falls in the range
 * of the locomotive and accessory identifiers (0x0000 0000 to
 * 0x0000 FFFF, Loc-ID, 1.3.1.2) and is never 0 (broadcast) nor
 * 0xFFFF FFFF (not initialised, 1.3.1.1).
 *
 * The hash is computed from the UID as the Märklin devices do (16 high
 * bits XOR 16 low bits, bits 7..9 = 0b110); see hashOf().
 */
namespace DeviceUid
{
  /**
   * Where the UID comes from.
   */
  enum class Source : uint8_t
  {
    None = 0,   ///< not set yet (before begin())
    User,       ///< given by the sketch (setUid())
    Stored,     ///< read from EEPROM / Preferences
    ChipSerial, ///< made from the serial number of the AVR chip
    Mac,        ///< made from the MAC address of the ESP32
    Random      ///< made from noise (AVR without serial number, other boards)
  };

  /**
   * First byte of the UIDs made by Railuino ('R').
   */
  constexpr uint8_t PREFIX = 0x52;

  /**
   * A device UID can be used: outside the Loc-ID range (0..0xFFFF) and
   * not 0xFFFFFFFF.
   */
  bool isValid(uint32_t uid);

  /**
   * Hash of the CAN identifiers for 'uid': 16 high bits XOR 16 low bits,
   * then bits 7..9 set to 0b110 (CS1 compatibility), keeping 13 bits of
   * the XOR. Same result as the Link S88 60883 and the S88 gateway on a
   * real bus (UID 0x53385727 -> hash 0x231F, 0x43420000 -> 0x1B42).
   */
  uint16_t hashOf(uint32_t uid);

  /**
   * Gives the shape of a hash (bits 7..9 = 0b110) to any 16-bit value,
   * keeping 13 of its bits. Used for a new hash after a collision.
   */
  uint16_t shapeHash(uint16_t value);

  /**
   * Makes a new UID for this board (MAC, chip serial or noise) and tells
   * where it comes from. Does not store it.
   */
  uint32_t generate(Source *source);

  /**
   * Reads the stored UID. Returns false if none is stored, or if the
   * stored record is damaged.
   */
  bool load(uint32_t *uid);

  /**
   * Stores the UID (written only if it changed: no EEPROM wear).
   */
  bool save(uint32_t uid);

  /**
   * Erases the stored UID: a new one is made at the next start.
   */
  void forget();

  /**
   * Name of a source, for the log ("EEPROM", "MAC"...).
   */
  const char *sourceName(Source source);
}

#endif // RAILUINO_DEVICE_UID_H
