
/*********************************************************************
 * Railuino - Hacking your Märklin
 *
 * Copyright (C) 2012 Joerg Pleumann
 * Copyright (C) 2024 – 2026 christophe bobille
 * Copyright (C) 2024 Uwe Monreal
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

#ifndef CONFIG_H
#define CONFIG_H

// ===================================================================
// === Common definitions ============================================
// ===================================================================

/**
 * Version of the Railuino library: the only place to change it, together
 * with library.properties and library.json (a unit test checks that the
 * three numbers and the string agree).
 */
#define RAILUINO_VERSION_MAJOR 0
#define RAILUINO_VERSION_MINOR 18
#define RAILUINO_VERSION_PATCH 0
#define RAILUINO_VERSION_STRING "0.18.0"

/**
 * Historical numeric version, kept for the sketches that compare it.
 * Computed now: MAJOR * 10000 + MINOR * 100 + PATCH, so 0.16.0 gives
 * 1600 (0x0640). It always grows, and stays above the last hand-written
 * value, 0x03B7 (951, version 0.951 of 05/2026). Former values:
 *   0x005B 0.91  christophe bobille 2024
 *   0x005C 0.92  christophe bobille 17/07/2024
 *   0x005D 0.93  christophe bobille 2024
 *   0x03AD 0.941 for Arduino, christophe bobille 03/2025
 *   0x005F 0.95  for DesktopStation, Uwe Monreal 05/2026
 *   0x03B7 0.951 christophe bobille 05/2026
 */
#define RAILUINO_VERSION \
  (RAILUINO_VERSION_MAJOR * 10000 + RAILUINO_VERSION_MINOR * 100 + RAILUINO_VERSION_PATCH)

/**
 * Oldest Gleisbox (connection box 60113 / 60116) firmware known to work:
 * 1.39 (0x0127). Tested since with 1.47 (0x012F, device type 0x0011).
 * Information only: the library does not refuse another version
 * (getVersion() reads the one of the Gleisbox).
 */
#define TRACKBOX_VERSION 0x0127 // 1.39

// Hashes of the other devices kept by TrackController (2 bytes each),
// excluded when a new hash is chosen after a collision (isHashSeen()).
#ifndef RAILUINO_SEEN_HASHES
#define RAILUINO_SEEN_HASHES 16
#endif

// Requests waiting for their answer (TrackController::request() and the
// requestXxx() functions): about 30 bytes each.
/**
 * Software buffers of the MCP2515 driver (ACAN2515), in frames of 16 bytes,
 * taken from the heap at begin(). ACAN2515 gives 32 + 16 by default
 * (768 bytes): too much on a Uno (2 KB of RAM), where the heap and the stack
 * share what the globals leave. 16 + 8 (384 bytes) on AVR.
 */
#ifndef RAILUINO_MCP2515_RX_BUFFER
#if defined(ARDUINO_ARCH_AVR)
#define RAILUINO_MCP2515_RX_BUFFER 16
#else
#define RAILUINO_MCP2515_RX_BUFFER 32
#endif
#endif
#ifndef RAILUINO_MCP2515_TX_BUFFER
#if defined(ARDUINO_ARCH_AVR)
#define RAILUINO_MCP2515_TX_BUFFER 8
#else
#define RAILUINO_MCP2515_TX_BUFFER 16
#endif
#endif

#ifndef RAILUINO_MAX_REQUESTS
#if defined(ARDUINO_ARCH_AVR)
#define RAILUINO_MAX_REQUESTS 4
#else
#define RAILUINO_MAX_REQUESTS 8
#endif
#endif

// Default CAN pins on ESP32, used by begin() without arguments.
// The examples pass their own pins: ctrl.begin(CAN_RX, CAN_TX).
constexpr uint8_t CAN_RX_PIN = 22;
constexpr uint8_t CAN_TX_PIN = 23;

// Former macros (ADDR_*, DELTA*, DIR_*, ACC_*), kept for the existing
// sketches. New code can use the typed constants of MarklinProtocol.h
// (Marklin::Addr::MFX, Marklin::Direction::Forward, Marklin::Acc::Straight).
// They can be left out when they collide with another library:
//   #define RAILUINO_NO_LEGACY_MACROS   (before #include <Railuino.h>)
#ifndef RAILUINO_NO_LEGACY_MACROS

/**
 * Constants for protocol base addresses.
 */
#define ADDR_MM2 0x0000     // MM2 locomotive
#define ADDR_SX1 0x0800     // Selectrix (old) locomotive
#define ADDR_MFX 0x4000     // MFX locomotive
#define ADDR_SX2 0x8000     // Selectrix (new) locomotive
#define ADDR_DCC 0xC000     // DCC locomotive
#define ADDR_ACC_SX1 0x2000 // Selectrix (old) magnetic accessory
#define ADDR_ACC_MM2 0x2FFF // MM2 magnetic accessory
#define ADDR_ACC_DCC 0x3800 // DCC magnetic accessory

/**
 * Constants for classic MM2 Delta addresses.
 */
#define DELTA1 78
#define DELTA2 72
#define DELTA3 60
#define DELTA4 24

/**
 * Constants for locomotive directions.
 */
#define DIR_CURRENT 0
#define DIR_FORWARD 1
#define DIR_REVERSE 2
#define DIR_CHANGE 3

/**
 * Constants for accessory states including some aliases.
 */
#define ACC_OFF 0
#define ACC_ROUND 0
#define ACC_RED 0
#define ACC_RIGHT 0
#define ACC_HP0 0

#define ACC_ON 1
#define ACC_GREEN 1
#define ACC_STRAIGHT 1
#define ACC_HP1 1

#define ACC_YELLOW 2
#define ACC_LEFT 2
#define ACC_HP2 2

#define ACC_WHITE 3
#define ACC_SH0 3

#endif // RAILUINO_NO_LEGACY_MACROS

#endif // CONFIG_H