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

#include "DeviceUid.h"

#if defined(ARDUINO_ARCH_ESP32)
#include <Preferences.h>
#elif defined(ARDUINO_ARCH_AVR)
#include <EEPROM.h>
#include <avr/boot.h>
/**
 * Address of the 8 bytes of the UID record in EEPROM. Default: the last
 * 8 bytes, far from the MFX table of MfxRegistry (address 0).
 */
#ifndef RAILUINO_UID_EEPROM_ADDRESS
#define RAILUINO_UID_EEPROM_ADDRESS (E2END + 1 - 8)
#endif
/**
 * Analog input read for noise when the chip has no serial number. Left
 * unconnected, its last bits change at random. Only read (the pin mode
 * is not changed).
 */
#ifndef RAILUINO_UID_ANALOG_PIN
#define RAILUINO_UID_ANALOG_PIN A0
#endif
#endif

namespace
{
  // FNV-1a, 32 bits: mixes bytes into a well spread value.
  struct Mixer
  {
    uint32_t h = 2166136261UL;
    void add(uint8_t b)
    {
      h ^= b;
      h *= 16777619UL;
    }
    void add(const char *s)
    {
      while (*s)
        add(static_cast<uint8_t>(*s++));
    }
    // 'R' followed by 24 bits of the mix.
    uint32_t uid() const
    {
      const uint32_t low = ((h >> 24) ^ h) & 0x00FFFFFFUL;
      return (static_cast<uint32_t>(DeviceUid::PREFIX) << 24) | low;
    }
  };

#if defined(ARDUINO_ARCH_AVR)
  // Record of 8 bytes: 'R' 'L' UID (big endian) version check.
  const uint8_t MAGIC0 = 'R';
  const uint8_t MAGIC1 = 'L';
  const uint8_t RECORD_VERSION = 1;

  uint8_t checkOf(const uint8_t *r)
  {
    uint8_t c = 0xA5;
    for (uint8_t i = 0; i < 7; i++)
      c ^= r[i];
    return c;
  }
#elif !defined(ARDUINO_ARCH_ESP32)
  // Other platforms (unit tests on the PC): kept in RAM.
  uint32_t gStored = 0;
#endif
}

namespace DeviceUid
{
  bool isValid(uint32_t uid)
  {
    return uid > 0xFFFFUL && uid != 0xFFFFFFFFUL;
  }

  uint16_t shapeHash(uint16_t h)
  {
    return static_cast<uint16_t>(((h << 3) & 0xFC00) | 0x0300 | (h & 0x007F));
  }

  uint16_t hashOf(uint32_t uid)
  {
    return shapeHash(static_cast<uint16_t>((uid >> 16) ^ (uid & 0xFFFF)));
  }

  uint32_t generate(Source *source)
  {
    Mixer m;
    Source s = Source::Random;

#if defined(ARDUINO_ARCH_ESP32)
    // The 3 first bytes of the MAC are those of the maker (Espressif),
    // the same on every board: only the last 3 are used.
    const uint64_t mac = ESP.getEfuseMac(); // byte 0 of the MAC in bits 0..7
    if (mac != 0)
    {
      const uint32_t low = (static_cast<uint32_t>((mac >> 24) & 0xFF) << 16) |
                           (static_cast<uint32_t>((mac >> 32) & 0xFF) << 8) |
                           static_cast<uint32_t>((mac >> 40) & 0xFF);
      if (source != nullptr)
        *source = Source::Mac;
      return (static_cast<uint32_t>(PREFIX) << 24) | low;
    }
    // No MAC read: random() uses the hardware generator of the ESP32.
    const long r = random(0x7FFFFFFFL);
    for (uint8_t i = 0; i < 4; i++)
      m.add(static_cast<uint8_t>(r >> (8 * i)));

#elif defined(ARDUINO_ARCH_AVR)
#if defined(SIGRD)
    // Signature row, bytes 0x0E..0x17: serial number on the ATmega328PB
    // (documented), lot / wafer / position on the ATmega328P (not
    // documented, but different from one chip to the other).
    uint8_t serial[10];
    bool differ = false;
    for (uint8_t i = 0; i < 10; i++)
    {
      serial[i] = boot_signature_byte_get(0x0E + i);
      if (serial[i] != serial[0])
        differ = true;
    }
    if (differ) // all 0x00 or all 0xFF: no serial number
    {
      for (uint8_t i = 0; i < 10; i++)
        m.add(serial[i]);
      if (source != nullptr)
        *source = Source::ChipSerial;
      return m.uid();
    }
#endif
    // No serial number: noise of an unconnected analog input, timing,
    // and the build date and time (alone, they would be the same on
    // every board loaded with the same build).
    m.add(__DATE__);
    m.add(__TIME__);
    for (uint8_t i = 0; i < 64; i++)
    {
      const uint32_t t0 = micros();
      const int v = analogRead(RAILUINO_UID_ANALOG_PIN);
      m.add(static_cast<uint8_t>(v));
      m.add(static_cast<uint8_t>(micros() - t0));
    }
    const uint32_t t = micros();
    for (uint8_t i = 0; i < 4; i++)
      m.add(static_cast<uint8_t>(t >> (8 * i)));

#else
    const long r = random(0x7FFFFFFFL);
    for (uint8_t i = 0; i < 4; i++)
      m.add(static_cast<uint8_t>(r >> (8 * i)));
#endif

    if (source != nullptr)
      *source = s;
    return m.uid();
  }

#if defined(ARDUINO_ARCH_ESP32)

  bool load(uint32_t *uid)
  {
    Preferences prefs;
    if (!prefs.begin("railuino", true)) // no namespace yet: nothing stored
      return false;
    const uint32_t v = prefs.getULong("uid", 0);
    prefs.end();
    if (!isValid(v))
      return false;
    if (uid != nullptr)
      *uid = v;
    return true;
  }

  bool save(uint32_t uid)
  {
    if (!isValid(uid))
      return false;
    Preferences prefs;
    if (!prefs.begin("railuino", false))
      return false;
    bool ok = true;
    if (prefs.getULong("uid", 0) != uid)
      ok = prefs.putULong("uid", uid) == sizeof(uint32_t);
    prefs.end();
    return ok;
  }

  void forget()
  {
    Preferences prefs;
    if (prefs.begin("railuino", false))
    {
      prefs.remove("uid");
      prefs.end();
    }
  }

#elif defined(ARDUINO_ARCH_AVR)

  bool load(uint32_t *uid)
  {
    uint8_t r[8];
    for (uint8_t i = 0; i < 8; i++)
      r[i] = EEPROM.read(RAILUINO_UID_EEPROM_ADDRESS + i);
    // A blank EEPROM reads 0xFF everywhere: no magic, nothing stored.
    if (r[0] != MAGIC0 || r[1] != MAGIC1 || r[6] != RECORD_VERSION || r[7] != checkOf(r))
      return false;
    const uint32_t v = (static_cast<uint32_t>(r[2]) << 24) | (static_cast<uint32_t>(r[3]) << 16) |
                       (static_cast<uint32_t>(r[4]) << 8) | r[5];
    if (!isValid(v))
      return false;
    if (uid != nullptr)
      *uid = v;
    return true;
  }

  bool save(uint32_t uid)
  {
    if (!isValid(uid))
      return false;
    uint8_t r[8] = {MAGIC0, MAGIC1,
                    static_cast<uint8_t>(uid >> 24), static_cast<uint8_t>(uid >> 16),
                    static_cast<uint8_t>(uid >> 8), static_cast<uint8_t>(uid),
                    RECORD_VERSION, 0};
    r[7] = checkOf(r);
    for (uint8_t i = 0; i < 8; i++)
      EEPROM.update(RAILUINO_UID_EEPROM_ADDRESS + i, r[i]); // writes only the changed bytes
    return true;
  }

  void forget()
  {
    for (uint8_t i = 0; i < 8; i++)
      EEPROM.update(RAILUINO_UID_EEPROM_ADDRESS + i, 0xFF);
  }

#else

  bool load(uint32_t *uid)
  {
    if (!isValid(gStored))
      return false;
    if (uid != nullptr)
      *uid = gStored;
    return true;
  }

  bool save(uint32_t uid)
  {
    if (!isValid(uid))
      return false;
    gStored = uid;
    return true;
  }

  void forget() { gStored = 0; }

#endif

  const char *sourceName(Source source)
  {
    switch (source)
    {
    case Source::User:
      return "sketch";
    case Source::Stored:
      return "stored";
    case Source::ChipSerial:
      return "chip serial number";
    case Source::Mac:
      return "MAC address";
    case Source::Random:
      return "noise";
    default:
      return "none";
    }
  }
}
