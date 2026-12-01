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

#include "TrackReporterS88.h"

constexpr uint8_t TrackReporterS88::MAX_MODULES;
constexpr uint8_t TrackReporterS88::DEFAULT_DATA_PIN;
constexpr uint8_t TrackReporterS88::DEFAULT_CLOCK_PIN;
constexpr uint8_t TrackReporterS88::DEFAULT_LOAD_PIN;
constexpr uint8_t TrackReporterS88::DEFAULT_RESET_PIN;
constexpr uint16_t TrackReporterS88::DEFAULT_BIT_TIME_US;
constexpr uint16_t TrackReporterS88::MIN_BIT_TIME_US;
constexpr uint16_t TrackReporterS88::MAX_BIT_TIME_US;

TrackReporterS88::TrackReporterS88(uint8_t modules, uint8_t dataPin, uint8_t clockPin,
								   uint8_t loadPin, uint8_t resetPin)
	: mSize(modules > MAX_MODULES ? MAX_MODULES : modules),
	  mDataPin(dataPin),
	  mClockPin(clockPin),
	  mLoadPin(loadPin),
	  mResetPin(resetPin),
	  mHalfPeriod(DEFAULT_BIT_TIME_US / 2),
	  mSwitches{}
{
	pinMode(mDataPin, INPUT);
	pinMode(mClockPin, OUTPUT);
	pinMode(mLoadPin, OUTPUT);
	pinMode(mResetPin, OUTPUT);
}

void TrackReporterS88::setBitTime(uint16_t microseconds)
{
	if (microseconds < MIN_BIT_TIME_US)
		microseconds = MIN_BIT_TIME_US;
	if (microseconds > MAX_BIT_TIME_US)
		microseconds = MAX_BIT_TIME_US;
	mHalfPeriod = microseconds / 2;
}

void TrackReporterS88::refresh()
{
	refresh(mSize);
}

void TrackReporterS88::refresh(uint8_t modules)
{
	if (modules > mSize)
		modules = mSize;

	// '<' and not '<=': mSwitches[sizeof(mSwitches)] is out of the array.
	for (uint8_t i = 0; i < sizeof(mSwitches); i++)
		mSwitches[i] = 0;

	if (modules == 0)
		return;

	uint8_t myByte = 0;
	uint8_t myBit = 0;

	digitalWrite(mLoadPin, HIGH);
	delayMicroseconds(mHalfPeriod);
	digitalWrite(mClockPin, HIGH);
	delayMicroseconds(mHalfPeriod);
	digitalWrite(mClockPin, LOW);
	delayMicroseconds(mHalfPeriod);
	digitalWrite(mResetPin, HIGH);
	delayMicroseconds(mHalfPeriod);
	digitalWrite(mResetPin, LOW);
	delayMicroseconds(mHalfPeriod);
	digitalWrite(mLoadPin, LOW);

	delayMicroseconds(mHalfPeriod / 2);
	bitWrite(mSwitches[myByte], myBit++, digitalRead(mDataPin));
	delayMicroseconds(mHalfPeriod / 2);

	// uint16_t: up to 32 modules x 16 bits = 512 bits. With uint8_t the
	// counter overflowed at 255 and the loop never ended from 16 modules.
	const uint16_t bits = 16u * modules;

	for (uint16_t i = 1; i < bits; i++)
	{
		digitalWrite(mClockPin, HIGH);
		delayMicroseconds(mHalfPeriod);
		digitalWrite(mClockPin, LOW);

		delayMicroseconds(mHalfPeriod / 2);
		bitWrite(mSwitches[myByte], myBit++, digitalRead(mDataPin));

		if (myBit == 8)
		{
			myByte++;
			myBit = 0;
		}
		delayMicroseconds(mHalfPeriod / 2);
	}
}

bool TrackReporterS88::getValue(uint16_t index) const
{
	if (index < 1 || index > 8u * sizeof(mSwitches))
		return false;
	index--;
	return bitRead(mSwitches[index / 8], index % 8);
}

uint8_t TrackReporterS88::getByte(uint8_t index) const
{
	if (index >= sizeof(mSwitches))
		return 0;
	return mSwitches[index];
}
