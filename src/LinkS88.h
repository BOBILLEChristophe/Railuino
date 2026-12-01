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

#ifndef RAILUINO_LINK_S88_H
#define RAILUINO_LINK_S88_H

#include <Arduino.h>
#include "TrackController.h"

// Texts of the settings (names, units, choices) kept in RAM: on ESP32 by
// default, not on AVR (about 1.5 KB). Override with -D RAILUINO_LINKS88_TEXTS=0/1.
#ifndef RAILUINO_LINKS88_TEXTS
#if defined(ARDUINO_ARCH_AVR)
#define RAILUINO_LINKS88_TEXTS 0
#else
#define RAILUINO_LINKS88_TEXTS 1
#endif
#endif

/**
 * Link S88 (Märklin L88, 60883) on the CAN bus, without a Central Station:
 * finds it, wakes it up, reads the description of its settings, changes
 * them, and decodes its contact events.
 *
 * What the L88 does (checked on a real L88, firmware 1.0):
 *   - It answers the ping (device type 0x0040, UID 0x5338xxxx). A sleeping
 *     L88 answers only the bootloader query (0x1B): it is then woken up
 *     by three frames (0x1B UID E4, 0x1B UID 11, system 0x0C "identifier"),
 *     as a Central Station does.
 *   - Its identifier (2 bytes, given at wake-up) is the "device" of its
 *     contact events. By default the last byte of its UID (L88 53388A8A ->
 *     0x8A = 138), as the MFX-Track-Station command station does: it stays
 *     the same from one start to the other. setIdentifier() changes it, for
 *     instance to keep the number of a replaced L88.
 *   - It describes its settings itself (command 0x1D, descriptions 1 to
 *     12 on firmware 1.0): name, list or slider, limits, unit, current
 *     value. They are read automatically once it is found, SETTLE_MS (5 s)
 *     after its first answer: just after being powered, the L88 answers
 *     the ping but sends its descriptions late, several times (one per
 *     request repeated), and once sent a wrong value. Each description is
 *     read twice and kept only when both copies match (setVerify()); its
 *     packets are put in place by their number, and a description with a
 *     missing packet is read again.
 *   - A setting is changed by the system command 0x0B (channel, 16-bit
 *     value); the L88 answers 1 (accepted) or 0 (refused) and keeps it
 *     after a power cut.
 *   - Contact numbers: 1-16 its own inputs (101-164 in keyboard matrix
 *     mode), 1001-1496 bus 1 (RJ45-1), 2001-2496 bus 2 (RJ45-2), 3001-3496
 *     bus 3 (6-pin), 16 per module in the order of the chain (1017 = bus
 *     1, module 2, input 1).
 *
 * Settings of firmware 1.0 (channel numbers, see the constants below):
 *   1 mode of inputs 1-16 (0 single, 1 keyboard matrix), 2-4 modules on
 *   bus 1-3 (0-31), 5-7 cycle of bus 1-3 (10-1000 ms), 8 S88 bit time
 *   (100-1000 us), 9 cycle of inputs 1-16 (10-1000 ms), 10 keyboard cycle
 *   (10-100 ms), 11-12 keyboard columns (0-8) and rows (0-15).
 *
 * One L88 is followed: the first one found, or the one given by
 * setUid(). Everything runs in ctrl.poll(): nothing blocks.
 *
 *   TrackController ctrl;
 *   LinkS88 l88(ctrl);
 *   setup(): ctrl.begin(...); l88.begin(); l88.onContact(onContact);
 *   loop():  ctrl.poll();
 *            if (l88.described() && !done) { l88.setChannel(LinkS88::BUS1_LENGTH, 2); done = true; }
 */
class LinkS88 : public TrackListener
{
public:
  /**
   * Channels of the L88, firmware 1.0.
   */
  static const uint8_t INPUT_MODE = 1;     ///< 0 single inputs, 1 keyboard matrix
  static const uint8_t BUS1_LENGTH = 2;    ///< modules on bus 1 (RJ45-1), 0-31
  static const uint8_t BUS2_LENGTH = 3;    ///< modules on bus 2 (RJ45-2), 0-31
  static const uint8_t BUS3_LENGTH = 4;    ///< modules on bus 3 (6-pin), 0-31
  static const uint8_t BUS1_CYCLE = 5;     ///< cycle of bus 1, 10-1000 ms
  static const uint8_t BUS2_CYCLE = 6;     ///< cycle of bus 2, 10-1000 ms
  static const uint8_t BUS3_CYCLE = 7;     ///< cycle of bus 3, 10-1000 ms
  static const uint8_t BIT_TIME = 8;       ///< S88 bit time, 100-1000 us
  static const uint8_t INPUTS_CYCLE = 9;   ///< cycle of inputs 1-16, 10-1000 ms
  static const uint8_t KEYBOARD_CYCLE = 10; ///< keyboard cycle, 10-100 ms
  static const uint8_t KEYBOARD_COLUMNS = 11; ///< 0-8
  static const uint8_t KEYBOARD_ROWS = 12; ///< 0-15

  static const uint8_t MAX_CHANNELS = 16;
#if RAILUINO_LINKS88_TEXTS
  static const uint8_t MAX_CHOICES = 4;
#endif

  /**
   * A setting, as described by the L88.
   */
  struct Channel
  {
    uint8_t index = 0;   ///< number of its description (command 0x1D)
    uint8_t number = 0;  ///< channel number, used by setChannel()
    uint8_t type = 0;    ///< 1 list of choices, 2 slider
    uint8_t choices = 0; ///< number of choices (list)
    uint16_t low = 0;    ///< smallest value
    uint16_t high = 0;   ///< largest value
    uint16_t value = 0;  ///< current value
#if RAILUINO_LINKS88_TEXTS
    char label[32] = {0};             ///< name, in German ("Länge Bus 1 (RJ45-1)")
    char unit[8] = {0};               ///< unit of a slider ("ms", "µs")
    char choice[MAX_CHOICES][16] = {}; ///< names of the choices of a list
#endif
  };

  /**
   * Called for each contact change: identifier of the L88, contact number,
   * new state, and duration of the former state in 10 ms (0xFFFF: unknown).
   */
  typedef void (*ContactHandler)(uint16_t device, uint16_t contact, bool occupied,
                                 uint16_t duration, void *context);

  /**
   * Called with the answer of the L88 to setChannel().
   */
  typedef void (*ChannelHandler)(uint8_t channel, uint16_t value, bool accepted, void *context);

  explicit LinkS88(TrackController &controller);

  /**
   * Registers the L88 with the controller (call after ctrl.begin()); the
   * search starts at the next ctrl.poll().
   */
  bool begin();

  /**
   * Follows only this L88 (its UID, 0x5338xxxx); 0: the first one found.
   */
  void setUid(uint32_t uid) { mWantedUid = uid; }

  /**
   * Identifier given to the L88 when it is woken up (device of its contact
   * events). 0 (default): the last byte of its UID. Used at the next
   * wake-up: an L88 already awake keeps the identifier it has.
   */
  void setIdentifier(uint16_t identifier) { mIdentifier = identifier; }

  /**
   * Reads the descriptions as soon as the L88 is found (default true),
   * SETTLE_MS after its first answer.
   */
  void setAutoDescribe(bool on) { mAutoDescribe = on; }

  /**
   * Reads each description twice and keeps it only when both copies are
   * identical (default true). Costs about one second more at start-up,
   * and protects the settings from a frame damaged on the bus (seen once
   * on an ESP32 just after the L88 was plugged in).
   */
  void setVerify(bool on) { mVerify = on; }

  void onContact(ContactHandler handler, void *context = nullptr);
  void onChannelResult(ChannelHandler handler, void *context = nullptr);

  /**
   * State.
   */
  bool present() const { return mPresent; }
  bool described() const { return mDescribed; }
  uint32_t uid() const { return mUid; }
  uint8_t versionMajor() const { return mVersionMajor; }
  uint8_t versionMinor() const { return mVersionMinor; }
  /** Identifier of the contact events (known once an event arrived or after a wake-up). */
  uint16_t identifier() const { return mDeviceId; }
  /** Serial number and article ("60883"), from description 0. */
  uint32_t serialNumber() const { return mSerial; }
  const char *article() const { return mArticle; }

  /**
   * Settings read from the L88 (0 .. channelCount() - 1), and the one
   * that has this channel number (nullptr if unknown).
   */
  uint8_t channelCount() const { return mChannelCount; }
  const Channel &channel(uint8_t i) const { return mChannels[i]; }
  const Channel *findChannel(uint8_t number) const;

  /**
   * Changes a setting. Does not block: the answer of the L88 arrives in
   * ctrl.poll() (onChannelResult(), channelResult()); an accepted value
   * also updates channel().value. Refused at once (false) if the L88 is not
   * present, or if the value is out of the described limits.
   */
  bool setChannel(uint8_t number, uint16_t value);

  /**
   * Answer to the last setChannel() of this channel: 1 accepted, 0
   * refused, -1 none yet.
   */
  int8_t channelResult(uint8_t number) const;

  /**
   * Reads the descriptions again (after a change made by another device).
   */
  void describe();

  /**
   * Helpers on contact numbers: bus (0 for the inputs of the L88, 1-3),
   * module (1-31, 0 for the inputs of the L88) and input (1-16).
   */
  static uint8_t busOf(uint16_t contact) { return contact >= 1000 ? contact / 1000 : 0; }
  static uint8_t moduleOf(uint16_t contact)
  {
    return contact >= 1000 ? (contact % 1000 - 1) / 16 + 1 : 0;
  }
  static uint8_t inputOf(uint16_t contact)
  {
    return contact >= 1000 ? (contact % 1000 - 1) % 16 + 1 : static_cast<uint8_t>(contact);
  }

  /**
   * Prints the state and the settings (with their texts on ESP32).
   */
  void printTo(Print &out) const;

  // TrackListener
  void handle(const TrackMessage &message) override;
  void service() override;

  /**
   * Timing (ms).
   */
  static const uint16_t SEARCH_MS = 3000;     ///< search while absent
  static const uint16_t PRESENCE_MS = 10000;  ///< ping while present
  static const uint8_t LOST_PINGS = 3;        ///< unanswered pings: absent
  static const uint16_t SETTLE_MS = 5000;     ///< after the first answer, before the descriptions
  static const uint16_t DESCRIPTION_MS = 500; ///< answer to a description request
  static const uint8_t DESCRIPTION_TRIES = 3; ///< requests without a valid answer
  static const uint8_t VERIFY_TRIES = 4;      ///< valid copies that did not match
  static const uint8_t FRAME_GAP_MS = 10;     ///< between the frames of the wake-up

private:
  TrackController &mCtrl;
  uint32_t mWantedUid = 0;
  uint16_t mIdentifier = 0;
  bool mAutoDescribe = true;
  bool mVerify = true;

  bool mPresent = false;
  bool mDescribed = false;
  uint32_t mUid = 0;
  uint8_t mVersionMajor = 0, mVersionMinor = 0;
  uint16_t mDeviceId = 0;
  uint32_t mSerial = 0;
  char mArticle[9] = {0};

  Channel mChannels[MAX_CHANNELS];
  uint8_t mChannelCount = 0;
  uint8_t mDescriptions = 0; ///< number of descriptions (1 + measures + settings), 0: unknown
  uint8_t mMeasures = 0;     ///< measurement channels (descriptions 1 .. mMeasures, not decoded)
  int8_t mResults[MAX_CHANNELS + 1];
  uint16_t mPending[MAX_CHANNELS + 1];
  bool mDeviceIdSure = false; ///< identifier given by us at wake-up, or seen in an event

  // Search and presence
  uint32_t mLastSearchMs = 0;
  uint32_t mLastAnswerMs = 0;
  uint32_t mPresentSinceMs = 0;
  bool mStarted = false;

  // Wake-up: frames sent FRAME_GAP_MS apart by service()
  uint8_t mWakeStep = 0; ///< 0: none, 1..4: next frame
  uint32_t mWakeUid = 0;
  uint32_t mWakeNextMs = 0;

  // Description being read
  bool mReading = false;
  uint8_t mReadIndex = 0;
  uint8_t mReadTries = 0;
  uint8_t mVerifyTries = 0;
  uint32_t mReadAskedMs = 0;
  uint32_t mCopySum = 0;   ///< checksum of the first valid copy (verify)
  bool mHaveCopy = false;
#if defined(ARDUINO_ARCH_AVR)
  uint8_t mBuf[128];
#else
  uint8_t mBuf[512];
#endif
  uint16_t mBufLen = 0;
  static const uint8_t MAX_PACKETS = sizeof(mBuf) / 8;
  uint64_t mPackets = 0; ///< packets received (bit n-1 for packet n)

  ContactHandler mContactHandler = nullptr;
  void *mContactContext = nullptr;
  ChannelHandler mChannelHandler = nullptr;
  void *mChannelContext = nullptr;

  void send(uint8_t command, bool response, uint32_t uid, const uint8_t *rest, uint8_t n);
  void startWakeUp(uint32_t uid);
  void ask(uint8_t index);
  void packetsDone(uint8_t index, uint8_t count);
  void decode(uint8_t index);
  void lost();
  uint16_t takeString(uint16_t pos, char *out, uint8_t size) const;
};

#endif // RAILUINO_LINK_S88_H
