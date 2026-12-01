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
	  mNextBit(0),
	  mSwitches{},
	  mScan{}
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

// Start of a reading: LOAD + one clock pulse copy the contacts into the
// shift registers, RESET clears the flip-flops, then the first bit is on
// DATA. The buffer is cleared first.
void TrackReporterS88::startReading(uint8_t *buffer)
{
	// '<' and not '<=': buffer[MAX_MODULES * 2] is out of the array.
	for (uint8_t i = 0; i < MAX_MODULES * 2; i++)
		buffer[i] = 0;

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
	bitWrite(buffer[0], 0, digitalRead(mDataPin));
	delayMicroseconds(mHalfPeriod / 2);
}

// Bit 'index' (1 to 511): one clock pulse shifts it onto DATA.
void TrackReporterS88::readBit(uint8_t *buffer, uint16_t index)
{
	digitalWrite(mClockPin, HIGH);
	delayMicroseconds(mHalfPeriod);
	digitalWrite(mClockPin, LOW);

	delayMicroseconds(mHalfPeriod / 2);
	bitWrite(buffer[index / 8], index % 8, digitalRead(mDataPin));
	delayMicroseconds(mHalfPeriod / 2);
}

void TrackReporterS88::refresh(uint8_t modules)
{
	if (modules > mSize)
		modules = mSize;

	// The chain is loaded again: a reading in progress with update() starts
	// over at its next call.
	mNextBit = 0;

	if (modules == 0)
	{
		for (uint8_t i = 0; i < sizeof(mSwitches); i++)
			mSwitches[i] = 0;
		return;
	}

	startReading(mSwitches);

	// uint16_t: up to 32 modules x 16 bits = 512 bits. With uint8_t the
	// counter overflowed at 255 and the loop never ended from 16 modules.
	const uint16_t bits = 16u * modules;
	for (uint16_t i = 1; i < bits; i++)
		readBit(mSwitches, i);
}

bool TrackReporterS88::update()
{
	const uint16_t bits = 16u * mSize;
	if (bits == 0)
		return false;

	// At most one module (16 bits) per call
	uint16_t i = mNextBit;
	uint16_t end = i + 16;
	if (end > bits)
		end = bits;

	if (i == 0)
	{
		startReading(mScan);
		i = 1;
	}
	for (; i < end; i++)
		readBit(mScan, i);

	if (end < bits)
	{
		mNextBit = end;
		return false;
	}

	// Whole chain read: the new values replace the former ones at once, so
	// getValue() / getByte() never see a half-read chain.
	for (uint8_t k = 0; k < sizeof(mSwitches); k++)
		mSwitches[k] = mScan[k];
	mNextBit = 0;
	return true;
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
