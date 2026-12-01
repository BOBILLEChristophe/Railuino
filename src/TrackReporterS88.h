/*********************************************************************
 * Railuino - Hacking your Märklin
 *
 * Copyright (C) 2012 Joerg Pleumann
 * Copyright (C) 2024 – 2026 christophe bobille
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

#ifndef RAILUINO_TRACK_REPORTER_S88_H
#define RAILUINO_TRACK_REPORTER_S88_H

#include <Arduino.h>
#include "Config.h"

// ===================================================================
// === TrackReporterS88 ==============================================
// ===================================================================

/**
 * Reads S88 feedback modules wired DIRECTLY to the board (S88 bus: DATA,
 * CLOCK, LOAD / PS, RESET, GND, supply).
 *
 * Not for a Link S88 (Märklin L88, 60883): the L88 reads its own S88
 * modules and sends their changes on the CAN bus (S88 events, command
 * 0x11), received with TrackController::onMessage(); see the examples
 * 05.S88/L88-Stop and 05.S88/S88_sniffer.
 *
 * S88 is basically a long shift register where each bit corresponds to a
 * single contact on the track. Flip-flops on each S88 board make sure
 * activations are stored, so it is not necessary to query a contact at
 * the exact time it is activated. This implementation reads at most 512
 * bits, i.e. 32 modules of 16 contacts (for comparison, the L88 accepts
 * 31 modules on each of its buses).
 *
 * Voltage levels: the board and the S88 modules must agree.
 *   - Arduino Uno / Mega (5 V) with modules supplied with 5 V: direct.
 *   - ESP32 (3.3 V, inputs not 5 V tolerant) with modules supplied with
 *     5 V: level shifter, at least on DATA (S88 -> ESP32).
 *   - Modules supplied with 12 V (S88-N, possible with the L88 switch):
 *     level shifter in both directions with any board. DATA must not bring
 *     12 V to the board, and a 3.3 V or 5 V CLOCK / LOAD / RESET is too low
 *     for CMOS circuits supplied with 12 V.
 *
 * Speed: one bit every 100 us by default (half period 50 us), plus the
 * time of digitalWrite(). A Link S88 uses 167 us by default. With long S88
 * cables, slow the bus down with setBitTime().
 */

class TrackReporterS88
{

public:
  /**
   * Maximum number of 16 bit modules (512 contacts).
   */
  static constexpr uint8_t MAX_MODULES = 32;

  /**
   * Default pins, as in Railuino 0.9, meant for the Arduino Uno / Mega.
   * On ESP32, always pass other pins to the constructor (the examples use
   * DATA 33, CLOCK 25, LOAD 26, RESET 27): GPIO 3 (LOAD) is the RX input
   * of the serial console (UART0), and GPIO 2 (CLOCK) is read at start-up
   * (strapping pin) and may disturb the flashing.
   */
  static constexpr uint8_t DEFAULT_DATA_PIN = A0;
  static constexpr uint8_t DEFAULT_CLOCK_PIN = 2;
  static constexpr uint8_t DEFAULT_LOAD_PIN = 3;
  static constexpr uint8_t DEFAULT_RESET_PIN = 4;

  /**
   * Time of one bit on the S88 bus, in microseconds: default, and limits
   * of setBitTime().
   */
  static constexpr uint16_t DEFAULT_BIT_TIME_US = 100;
  static constexpr uint16_t MIN_BIT_TIME_US = 20;
  static constexpr uint16_t MAX_BIT_TIME_US = 2000;

private:
  /**
   * The number of 16 bit modules (1 to MAX_MODULES).
   */
  uint8_t mSize;

  /**
   * S88 bus pins.
   */
  uint8_t mDataPin;
  uint8_t mClockPin;
  uint8_t mLoadPin;
  uint8_t mResetPin;

  /**
   * Half of the time of one bit, in microseconds.
   */
  uint16_t mHalfPeriod;

  /**
   * The most recent contact values we know.
   */
  uint8_t mSwitches[MAX_MODULES * 2];

public:
  /**
   * Creates a new TrackReporter with the given number of modules
   * being attached. While this value can be safely set to the
   * maximum of 32, it makes sense to specify the actual number,
   * since this speeds up reporting. The method assumes 16 bit
   * modules. If you use 8 bit modules instead (or both) you need
   * to do the math yourself. Values above 32 are limited to 32.
   */
  explicit TrackReporterS88(uint8_t modules,
                            uint8_t dataPin = DEFAULT_DATA_PIN,
                            uint8_t clockPin = DEFAULT_CLOCK_PIN,
                            uint8_t loadPin = DEFAULT_LOAD_PIN,
                            uint8_t resetPin = DEFAULT_RESET_PIN);

  /**
   * Reads the current state of all contacts into the TrackReporter
   * and clears the flip-flops on all S88 boards. Call this method
   * periodically to have up-to-date values.
   */
  void refresh();

  /**
   * Same as refresh(), but reads only the first 'modules' modules.
   */
  void refresh(uint8_t modules);

  /**
   * Returns the state of an individual contact. Valid index values
   * are 1 to 512. Returns false for an index out of range.
   */
  bool getValue(uint16_t index) const;

  /**
   * Sets the time of one bit on the S88 bus, in microseconds (default
   * DEFAULT_BIT_TIME_US = 100). Larger values slow the bus down, for long
   * cables or slow modules. Limited to MIN_BIT_TIME_US..MAX_BIT_TIME_US
   * (20 to 2000). Reading 32 modules takes about 512 x the bit time:
   * 51 ms at 100 us, 1 s at 2000 us.
   */
  void setBitTime(uint16_t microseconds);

  /**
   * Time of one bit on the S88 bus, in microseconds.
   */
  uint16_t getBitTime() const { return static_cast<uint16_t>(mHalfPeriod * 2); }

  /**
   * Returns the state of 8 contacts. Valid index values
   * are 0 to 63. Returns 0 for an index out of range.
   */
  uint8_t getByte(uint8_t index) const;
};

#endif // RAILUINO_TRACK_REPORTER_S88_H
