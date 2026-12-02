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

#if defined(ARDUINO_ARCH_ESP32)

#include "Esp32IdfTwaiDriver.h"
#include <driver/twai.h> // ESP-IDF, part of the ESP32 Arduino core

Esp32IdfTwaiDriver::Esp32IdfTwaiDriver(uint8_t rxPin, uint8_t txPin, uint16_t rxQueue, uint8_t txQueue)
    : mRxPin(rxPin), mTxPin(txPin), mRxQueue(rxQueue), mTxQueue(txQueue)
{
}

void Esp32IdfTwaiDriver::setPins(uint8_t rxPin, uint8_t txPin)
{
  mRxPin = rxPin;
  mTxPin = txPin;
}

bool Esp32IdfTwaiDriver::begin(Print *log)
{
  if (mStarted)
  {
    twai_stop();
    twai_driver_uninstall();
    mStarted = false;
  }

  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(static_cast<gpio_num_t>(mTxPin),
                                                        static_cast<gpio_num_t>(mRxPin), TWAI_MODE_NORMAL);
  g.rx_queue_len = mRxQueue;
  g.tx_queue_len = mTxQueue;
  // Alerts read by checkAlerts(): bus-off and its recovery
  g.alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_250KBITS(); // Märklin: 250 kbit/s
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();

  esp_err_t err = twai_driver_install(&g, &t, &f);
  if (err == ESP_OK)
  {
    err = twai_start();
    if (err != ESP_OK)
      twai_driver_uninstall();
  }
  if (err != ESP_OK)
  {
    if (log != nullptr)
    {
      log->print(F("!!! ESP32 CAN (ESP-IDF TWAI) error: "));
      log->println(esp_err_to_name(err));
    }
    return false;
  }
  mStarted = true;
  mBusOff = 0;
  mDropped = 0;

  if (log != nullptr)
  {
    log->print(F("ESP32 CAN (ESP-IDF TWAI driver), Rx "));
    log->print(mRxPin);
    log->print(F(", Tx "));
    log->print(mTxPin);
    log->print(F(", 250 kbit/s, queues Rx "));
    log->print(mRxQueue);
    log->print(F(" / Tx "));
    log->println(mTxQueue);
  }
  return true;
}

// Bus-off: start the recovery (128 x 11 recessive bits); recovered:
// start again. Read without waiting, at each send() and receive().
void Esp32IdfTwaiDriver::checkAlerts()
{
  uint32_t alerts = 0;
  if (twai_read_alerts(&alerts, 0) != ESP_OK)
    return;
  if (alerts & TWAI_ALERT_BUS_OFF)
  {
    mBusOff++;
    twai_initiate_recovery();
  }
  if (alerts & TWAI_ALERT_BUS_RECOVERED)
    twai_start();
}

bool Esp32IdfTwaiDriver::send(const CanFrame &frame)
{
  if (!mStarted)
    return false;
  checkAlerts();

  if (mDropWhenAlone)
  {
    twai_status_info_t s;
    // Error passive because of transmit errors (TEC >= 128): our frames
    // are not acknowledged, nobody else is on the bus
    if (twai_get_status_info(&s) == ESP_OK && s.state == TWAI_STATE_RUNNING && s.tx_error_counter >= 128)
    {
      if (s.msgs_to_tx > 0)
      {
        mDropped += s.msgs_to_tx;
        twai_clear_transmit_queue();
      }
      mDropped++;
      return false;
    }
  }

  twai_message_t m = {};
  m.extd = frame.ext ? 1 : 0;
  m.identifier = frame.id;
  m.data_length_code = frame.len > 8 ? 8 : frame.len;
  for (uint8_t i = 0; i < m.data_length_code; i++)
    m.data[i] = frame.data[i];
  return twai_transmit(&m, 0) == ESP_OK;
}

bool Esp32IdfTwaiDriver::receive(CanFrame &frame)
{
  if (!mStarted)
    return false;
  checkAlerts();

  twai_message_t m;
  if (twai_receive(&m, 0) != ESP_OK)
    return false;
  if (m.rtr)
    return false; // remote frames are not used by Märklin
  frame.id = m.identifier;
  frame.ext = m.extd != 0;
  frame.len = m.data_length_code > 8 ? 8 : m.data_length_code;
  for (uint8_t i = 0; i < frame.len; i++)
    frame.data[i] = m.data[i];
  return true;
}

Esp32IdfTwaiDriver::Status Esp32IdfTwaiDriver::status()
{
  Status out;
  out.busOff = mBusOff;
  out.dropped = mDropped;
  twai_status_info_t s;
  if (!mStarted || twai_get_status_info(&s) != ESP_OK)
    return out;
  switch (s.state)
  {
  case TWAI_STATE_RUNNING:
    out.state = 1;
    break;
  case TWAI_STATE_BUS_OFF:
    out.state = 2;
    break;
  case TWAI_STATE_RECOVERING:
    out.state = 3;
    break;
  default:
    out.state = 0;
  }
  out.txErrors = s.tx_error_counter;
  out.rxErrors = s.rx_error_counter;
  out.txFailed = s.tx_failed_count;
  out.rxMissed = s.rx_missed_count;
#if defined(ESP_IDF_VERSION_MAJOR) && ESP_IDF_VERSION_MAJOR >= 5
  out.rxOverrun = s.rx_overrun_count; // ESP-IDF 5 (core 3.x)
#endif
  out.busErrors = s.bus_error_count;
  return out;
}

void Esp32IdfTwaiDriver::printStatus(Print &out)
{
  static const char *const STATES[] = {"stopped", "running", "bus-off", "recovering"};
  const Status s = status();
  out.print(F("CAN "));
  out.print(STATES[s.state & 3]);
  out.print(F(", TEC "));
  out.print(s.txErrors);
  out.print(F(", REC "));
  out.print(s.rxErrors);
  out.print(F(", bus errors "));
  out.print(s.busErrors);
  out.print(F(", Rx lost "));
  out.print(s.rxMissed);
  out.print(F(" (queue) "));
  out.print(s.rxOverrun);
  out.print(F(" (FIFO), Tx failed "));
  out.print(s.txFailed);
  out.print(F(", bus-off "));
  out.print(s.busOff);
  out.print(F(", dropped "));
  out.println(s.dropped);
}

#endif // ARDUINO_ARCH_ESP32
