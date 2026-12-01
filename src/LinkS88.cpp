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

#include "LinkS88.h"

using namespace Marklin;

namespace
{
  bool isL88Uid(uint32_t uid) { return (uid >> 16) == 0x5338; }

  uint32_t be32(const uint8_t *p)
  {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | p[3];
  }

  uint16_t be16(const uint8_t *p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }

  // Wake-up codes of the bootloader command (as a Central Station does)
  const uint8_t WAKE_E4 = 0xE4;
  const uint8_t WAKE_11 = 0x11;

  // FNV-1a, to compare the two copies of a description
  uint32_t checksum(const uint8_t *p, uint16_t n)
  {
    uint32_t h = 2166136261UL;
    for (uint16_t i = 0; i < n; i++)
      h = (h ^ p[i]) * 16777619UL;
    return h;
  }
}

LinkS88::LinkS88(TrackController &controller) : mCtrl(controller)
{
  for (uint8_t i = 0; i <= MAX_CHANNELS; i++)
  {
    mResults[i] = -1;
    mPending[i] = 0;
  }
}

bool LinkS88::begin()
{
  mStarted = mCtrl.addListener(this);
  // Search at the first ctrl.poll()
  mLastSearchMs = millis() - SEARCH_MS;
  return mStarted;
}

void LinkS88::onContact(ContactHandler handler, void *context)
{
  mContactHandler = handler;
  mContactContext = context;
}

void LinkS88::onChannelResult(ChannelHandler handler, void *context)
{
  mChannelHandler = handler;
  mChannelContext = context;
}

const LinkS88::Channel *LinkS88::findChannel(uint8_t number) const
{
  for (uint8_t i = 0; i < mChannelCount; i++)
    if (mChannels[i].number == number)
      return &mChannels[i];
  return nullptr;
}

int8_t LinkS88::channelResult(uint8_t number) const
{
  return number <= MAX_CHANNELS ? mResults[number] : -1;
}

/* -------------------------------------------------------------------
   Sending
-------------------------------------------------------------------  */

void LinkS88::send(uint8_t command, bool response, uint32_t uid, const uint8_t *rest, uint8_t n)
{
  // A frame without UID (bootloader query, ping) has no data at all.
  TrackMessage m = TrackMessage::make(command, uid, (uid == 0 && n == 0) ? 0 : 4 + n);
  m.response = response;
  for (uint8_t i = 0; i < n; i++)
    m.data[4 + i] = rest[i];
  mCtrl.sendMessage(m);
}

void LinkS88::startWakeUp(uint32_t uid)
{
  mWakeUid = uid;
  mWakeStep = 1;
  mWakeNextMs = millis();
}

void LinkS88::ask(uint8_t index)
{
  mReadIndex = index;
  mReadAskedMs = millis();
  mBufLen = 0;
  mPackets = 0;
  send(Cmd::StatusData, false, mUid, &index, 1);
}

bool LinkS88::setChannel(uint8_t number, uint16_t value)
{
  if (!mPresent || number == 0 || number > MAX_CHANNELS)
    return false;
  const Channel *c = findChannel(number);
  if (c != nullptr && (value < c->low || value > c->high))
    return false;
  mResults[number] = -1;
  mPending[number] = value;
  const uint8_t rest[4] = {SysCmd::Status, number, highByte(value), lowByte(value)};
  send(Cmd::System, false, mUid, rest, 4);
  return true;
}

void LinkS88::describe()
{
  mDescribed = false;
  mReading = false;
  mReadTries = 0;
}

// End frame of a description: keeps it if all its packets arrived (and,
// with verify, if it matches the previous copy), then asks the next one.
void LinkS88::packetsDone(uint8_t index, uint8_t count)
{
  const uint64_t all = count >= 64 ? ~0ULL : ((1ULL << count) - 1);
  if (count == 0 || count > MAX_PACKETS || mPackets != all)
  {
    // Packets lost, or mixed with an answer to an older request: again
    if (++mReadTries >= DESCRIPTION_TRIES)
    {
      mReading = false; // tried again after SEARCH_MS
      mReadAskedMs = millis();
    }
    else
      ask(index);
    return;
  }
  mBufLen = static_cast<uint16_t>(count) * 8;
  if (mVerify)
  {
    const uint32_t sum = checksum(mBuf, mBufLen);
    if (!mHaveCopy || sum != mCopySum)
    {
      if (mHaveCopy && ++mVerifyTries >= VERIFY_TRIES)
      {
        mReading = false; // tried again after SEARCH_MS
        mReadTries = DESCRIPTION_TRIES;
        mReadAskedMs = millis();
        return;
      }
      mHaveCopy = true;
      mCopySum = sum;
      ask(index); // the second copy
      return;
    }
  }
  decode(index);
  mReadTries = 0;
  mVerifyTries = 0;
  mHaveCopy = false;
  const uint8_t next = index + 1;
  if (mDescriptions != 0 && next < mDescriptions)
    ask(next);
  else
  {
    mReading = false;
    mDescribed = mDescriptions != 0;
  }
}

void LinkS88::lost()
{
  mPresent = false;
  mDescribed = false;
  mReading = false;
  mReadTries = 0;
  mChannelCount = 0;
  mDescriptions = 0;
  mWakeStep = 0;
}

/* -------------------------------------------------------------------
   service(): wake-up, search, presence, descriptions
-------------------------------------------------------------------  */

void LinkS88::service()
{
  if (!mStarted)
    return;
  const uint32_t now = millis();

  // Wake-up frames, FRAME_GAP_MS apart
  if (mWakeStep != 0 && static_cast<int32_t>(now - mWakeNextMs) >= 0)
  {
    const uint16_t id = mIdentifier != 0 ? mIdentifier : static_cast<uint16_t>(mWakeUid & 0xFF);
    switch (mWakeStep)
    {
    case 1:
      send(Cmd::Bootloader, false, mWakeUid, &WAKE_E4, 1);
      break;
    case 2:
      send(Cmd::Bootloader, false, mWakeUid, &WAKE_11, 1);
      break;
    case 3:
    {
      // Identifier, with the response bit (as a Central Station sends it)
      const uint8_t rest[3] = {SysCmd::Identifier, highByte(id), lowByte(id)};
      send(Cmd::System, true, mWakeUid, rest, 3);
      mDeviceId = id;
      mDeviceIdSure = true;
      break;
    }
    default:
      send(Cmd::Ping, false, 0, nullptr, 0);
      break;
    }
    mWakeStep = mWakeStep >= 4 ? 0 : mWakeStep + 1;
    mWakeNextMs = now + FRAME_GAP_MS;
  }

  // Search while absent, ping while present
  if (!mPresent)
  {
    if (mWakeStep == 0 && now - mLastSearchMs >= SEARCH_MS)
    {
      mLastSearchMs = now;
      send(Cmd::Bootloader, false, 0, nullptr, 0); // a sleeping L88 answers this
      send(Cmd::Ping, false, 0, nullptr, 0);       // an awake one answers this
    }
  }
  else
  {
    if (now - mLastSearchMs >= PRESENCE_MS)
    {
      mLastSearchMs = now;
      send(Cmd::Ping, false, 0, nullptr, 0);
    }
    if (now - mLastAnswerMs > static_cast<uint32_t>(PRESENCE_MS) * LOST_PINGS + 1000)
      lost();
  }

  // Descriptions
  if (mPresent && !mDescribed && mAutoDescribe && !mReading &&
      now - mPresentSinceMs >= SETTLE_MS &&
      (mReadTries == 0 || now - mReadAskedMs >= SEARCH_MS))
  {
    mReading = true;
    mReadTries = 0;
    mVerifyTries = 0;
    mHaveCopy = false;
    mDescriptions = 0;
    ask(0);
  }
  else if (mReading && now - mReadAskedMs >= DESCRIPTION_MS)
  {
    if (++mReadTries >= DESCRIPTION_TRIES)
    {
      mReading = false; // tried again after SEARCH_MS (mReadTries != 0)
      mReadAskedMs = now;
    }
    else
      ask(mReadIndex);
  }
}

/* -------------------------------------------------------------------
   handle(): answers and events
-------------------------------------------------------------------  */

void LinkS88::handle(const TrackMessage &m)
{
  if (!mStarted)
    return;
  const uint32_t uid = m.length >= 4 ? m.uid() : 0;

  switch (m.command)
  {
  case Cmd::Bootloader:
    // A sleeping L88 answers the bootloader query: wake it up
    if (m.response && m.length == 8 && isL88Uid(uid) && mWakeStep == 0 && !mPresent &&
        (mWantedUid == 0 || uid == mWantedUid))
      startWakeUp(uid);
    break;

  case Cmd::Ping:
    if (m.response && m.length == 8 && isL88Uid(uid) && be16(m.data + 6) == Device::LinkS88 &&
        (mWantedUid == 0 || uid == mWantedUid) && (!mPresent || uid == mUid))
    {
      if (!mPresent || uid != mUid)
      {
        mUid = uid;
        if (!mDeviceIdSure)
          mDeviceId = mIdentifier != 0 ? mIdentifier : static_cast<uint16_t>(uid & 0xFF);
      }
      if (!mPresent)
        mPresentSinceMs = millis(); // just found, or back: let it settle
      mPresent = true;
      mVersionMajor = m.data[4];
      mVersionMinor = m.data[5];
      mLastAnswerMs = millis();
    }
    break;

  case Cmd::System:
    // Answer to setChannel(): UID, 0x0B, channel, 1 accepted / 0 refused
    if (m.response && m.length == 7 && mPresent && uid == mUid && m.data[4] == SysCmd::Status)
    {
      const uint8_t ch = m.data[5];
      const bool accepted = m.data[6] != 0;
      if (ch <= MAX_CHANNELS)
      {
        mResults[ch] = accepted ? 1 : 0;
        if (accepted)
          for (uint8_t i = 0; i < mChannelCount; i++)
            if (mChannels[i].number == ch)
              mChannels[i].value = mPending[ch];
        if (mChannelHandler != nullptr)
          mChannelHandler(ch, mPending[ch], accepted, mChannelContext);
      }
    }
    break;

  case Cmd::StatusData:
    if (!mReading || !m.response)
      break;
    if (m.length == 8)
    {
      // A packet of the description: its number (1, 2...) is in the hash
      // field (0x0301, 0x0302...). Put at its place, whatever the order.
      const uint16_t n = static_cast<uint16_t>(m.hash - 0x0300);
      if (n >= 1 && n <= MAX_PACKETS)
      {
        for (uint8_t i = 0; i < 8; i++)
          mBuf[(n - 1) * 8 + i] = m.data[i];
        mPackets |= 1ULL << (n - 1);
      }
    }
    else if (m.length >= 5 && uid == mUid)
    {
      // End of a description: UID, index, number of packets
      if (m.data[4] == mReadIndex && m.length >= 6)
        packetsDone(mReadIndex, m.data[5]);
      else
        mPackets = 0; // end of an answer to an older request: forget its packets
    }
    break;

  case Cmd::S88Event:
    if (m.length == 8)
    {
      const uint16_t device = be16(m.data);
      // Before any event or wake-up, the identifier is a guess (last byte
      // of the UID): the first event of an L88 that we follow sets it.
      if (mPresent && !mDeviceIdSure)
      {
        mDeviceId = device;
        mDeviceIdSure = true;
      }
      if (mDeviceIdSure && device != mDeviceId)
        break; // another L88 or S88 gateway
      if (mContactHandler != nullptr)
        mContactHandler(device, be16(m.data + 2), m.data[5] != 0, be16(m.data + 6), mContactContext);
    }
    break;

  default:
    break;
  }
}

/* -------------------------------------------------------------------
   Descriptions (CS2 CAN protocol 2.0, command 0x1D)
-------------------------------------------------------------------  */

// Copies the string that starts at 'pos' (ends with 0), returns the
// position after it.
uint16_t LinkS88::takeString(uint16_t pos, char *out, uint8_t size) const
{
  uint8_t n = 0;
  while (pos < mBufLen && mBuf[pos] != 0)
  {
    if (out != nullptr && n + 1 < size)
      out[n++] = static_cast<char>(mBuf[pos]);
    pos++;
  }
  if (out != nullptr && size > 0)
    out[n] = 0;
  return pos < mBufLen ? pos + 1 : pos;
}

void LinkS88::decode(uint8_t index)
{
  if (index == 0)
  {
    // Measurement channels, settings, 2 free bytes, serial number,
    // article (8 characters), name
    if (mBufLen < 16)
      return;
    mMeasures = mBuf[0];
    mDescriptions = static_cast<uint8_t>(1 + mBuf[0] + mBuf[1]);
    mSerial = be32(mBuf + 4);
    for (uint8_t i = 0; i < 8; i++)
      mArticle[i] = static_cast<char>(mBuf[8 + i]);
    mArticle[8] = 0;
    return;
  }
  if (index <= mMeasures || mBufLen < 8)
    return; // measurement channels: not used by the L88

  Channel c;
  c.index = index;
  c.number = mBuf[0];
  c.type = mBuf[1];
  if (c.type == 1)
  {
    // List: number of choices, current choice, 4 free bytes, then the
    // name and the choices
    c.choices = mBuf[2];
    c.value = mBuf[3];
    c.low = 0;
    c.high = c.choices > 0 ? c.choices - 1 : 0;
#if RAILUINO_LINKS88_TEXTS
    uint16_t pos = takeString(8, c.label, sizeof(c.label));
    for (uint8_t k = 0; k < c.choices; k++)
      pos = takeString(pos, k < MAX_CHOICES ? c.choice[k] : nullptr, sizeof(c.choice[0]));
#endif
  }
  else if (c.type == 2)
  {
    // Slider: low, high, current value, then the name, the texts of both
    // ends and the unit
    c.low = be16(mBuf + 2);
    c.high = be16(mBuf + 4);
    c.value = be16(mBuf + 6);
#if RAILUINO_LINKS88_TEXTS
    uint16_t pos = takeString(8, c.label, sizeof(c.label));
    pos = takeString(pos, nullptr, 0); // text of the low end
    pos = takeString(pos, nullptr, 0); // text of the high end
    takeString(pos, c.unit, sizeof(c.unit));
#endif
  }
  else
    return;

  for (uint8_t i = 0; i < mChannelCount; i++)
    if (mChannels[i].number == c.number)
    {
      mChannels[i] = c;
      return;
    }
  if (mChannelCount < MAX_CHANNELS)
    mChannels[mChannelCount++] = c;
}

/* -------------------------------------------------------------------
   printTo
-------------------------------------------------------------------  */

void LinkS88::printTo(Print &out) const
{
  if (!mPresent)
  {
    out.println(F("Link S88: absent"));
    return;
  }
  out.print(F("Link S88 0x"));
  TrackMessage::printHex(out, mUid >> 16, 4);
  TrackMessage::printHex(out, mUid & 0xFFFF, 4);
  out.print(F(", version "));
  out.print(mVersionMajor);
  out.print('.');
  out.print(mVersionMinor);
  out.print(F(", identifier "));
  out.print(mDeviceId);
  if (mSerial != 0)
  {
    out.print(F(", article "));
    out.print(mArticle);
    out.print(F(", serial "));
    out.print(mSerial);
  }
  out.println();
  for (uint8_t i = 0; i < mChannelCount; i++)
  {
    const Channel &c = mChannels[i];
    out.print(F("  "));
    out.print(c.number);
    out.print(F(": "));
    out.print(c.value);
    out.print(F(" ("));
    out.print(c.low);
    out.print(F(".."));
    out.print(c.high);
    out.print(')');
#if RAILUINO_LINKS88_TEXTS
    out.print(' ');
    out.print(c.label);
    if (c.type == 2 && c.unit[0] != 0)
    {
      out.print(F(", "));
      out.print(c.unit);
    }
    if (c.type == 1 && c.value < MAX_CHOICES)
    {
      out.print(F(" = "));
      out.print(c.choice[c.value]);
    }
#endif
    out.println();
  }
}
