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

#ifndef RAILUINO_ESP32_IDF_TWAI_DRIVER_H
#define RAILUINO_ESP32_IDF_TWAI_DRIVER_H

#if defined(ARDUINO_ARCH_ESP32)

#include "CanDriver.h"
#include "Config.h"

/**
 * CAN driver for the controller built into the ESP32 (TWAI), through the
 * TWAI driver of the ESP-IDF (driver/twai.h), part of the ESP32 Arduino
 * core: no other library needed. Same use as Esp32TwaiDriver (ACAN_ESP32):
 *
 *   Esp32IdfTwaiDriver can(22, 23);     // Rx, Tx
 *   TrackController ctrl(can, 0xDF24);
 *
 * Why a second ESP32 driver:
 * - the ESP-IDF driver applies the workarounds of the hardware errata of
 *   the ESP32 TWAI controller (frame received after an error, RX FIFO
 *   overrun, bus-off recovery...), set in the sdkconfig of the core
 *   (CONFIG_TWAI_ERRATA_FIX_*). A byte of a received frame came shifted
 *   once on the bench with ACAN_ESP32, just after a device was plugged in
 *   (Link S88, 1 December 2026): this driver is the way to compare;
 * - after a bus-off (wiring fault, short circuit on CANH/CANL), it starts
 *   the recovery by itself, and restarts the controller once recovered;
 * - its counters (status()) tell what happens on the bus: frames lost
 *   (RX queue full, FIFO overrun), errors, a frame sent that nobody
 *   acknowledges (alone on the bus);
 * - setDropWhenAlone(): the frames sent while no other device
 *   acknowledges them are dropped instead of being sent all at once when
 *   a device comes back (seen on the bench with a Link S88 unplugged).
 *
 * The ESP32 has one TWAI controller: create one driver only, this one or
 * Esp32TwaiDriver. Esp32TwaiDriver stays the default driver of
 * TrackController (no driver given); build with
 * -DRAILUINO_ESP32_IDF_TWAI to make this one the default.
 */
class Esp32IdfTwaiDriver : public CanDriver
{
public:
  /** What the controller and the driver have seen, since begin(). */
  struct Status
  {
    uint8_t state = 0;          ///< 0 stopped, 1 running, 2 bus-off, 3 recovering
    uint32_t txErrors = 0;      ///< transmit error counter (TEC) now
    uint32_t rxErrors = 0;      ///< receive error counter (REC) now
    uint32_t txFailed = 0;      ///< frames not sent (since begin())
    uint32_t rxMissed = 0;      ///< frames lost, RX queue of the driver full
    uint32_t rxOverrun = 0;     ///< frames lost, FIFO of the controller full
    uint32_t busErrors = 0;     ///< bit, stuff, CRC, form, ACK errors
    uint32_t busOff = 0;        ///< times the controller went bus-off
    uint32_t dropped = 0;       ///< frames dropped by setDropWhenAlone()
  };

  explicit Esp32IdfTwaiDriver(uint8_t rxPin = CAN_RX_PIN, uint8_t txPin = CAN_TX_PIN,
                              uint16_t rxQueue = 64, uint8_t txQueue = 16);

  bool begin(Print *log) override;
  bool send(const CanFrame &frame) override;
  bool receive(CanFrame &frame) override;
  void setPins(uint8_t rxPin, uint8_t txPin) override;

  /**
   * true: while no other device acknowledges our frames (the controller
   * is "error passive" because of transmit errors, i.e. alone on the
   * bus), the frames to send are dropped and the transmit queue emptied,
   * so that they do not all go out at once when a device comes back.
   * Default false (as ACAN_ESP32 and as a CS2).
   */
  void setDropWhenAlone(bool on) { mDropWhenAlone = on; }

  /** Counters and state, for a diagnostic (see Status). */
  Status status();

  /** Prints status() on one line. */
  void printStatus(Print &out);

private:
  uint8_t mRxPin;
  uint8_t mTxPin;
  uint16_t mRxQueue;
  uint8_t mTxQueue;
  bool mStarted = false;
  bool mDropWhenAlone = false;
  uint32_t mBusOff = 0;
  uint32_t mDropped = 0;

  void checkAlerts();
};

#endif // ARDUINO_ARCH_ESP32
#endif // RAILUINO_ESP32_IDF_TWAI_DRIVER_H
