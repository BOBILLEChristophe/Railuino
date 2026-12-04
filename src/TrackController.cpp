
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

#include "TrackController.h"
#include "CommandParser.h"
#include "MfxRegistry.h"
#include "Config.h" // RAILUINO_VERSION_MAJOR / MINOR, answered to the pings

#include "Esp32TwaiDriver.h"
#include "Esp32IdfTwaiDriver.h"
#include "Mcp2515Driver.h"

/* -------------------------------------------------------------------
   Default CAN driver, used when no driver is given to the constructor:
   the built-in TWAI controller on ESP32, an MCP2515 on AVR
   (pins and quartz: RAILUINO_MCP2515_* in Mcp2515Driver.h).
-------------------------------------------------------------------  */

#if defined(ARDUINO_ARCH_ESP32)
// Built on first use only: a sketch that passes its own driver does not
// pay for an unused one (RAM, and a second ACAN object).
// -DRAILUINO_ESP32_IDF_TWAI: the TWAI driver of the ESP-IDF instead of
// ACAN_ESP32 (see Esp32IdfTwaiDriver.h).
static CanDriver *defaultDriver()
{
#if defined(RAILUINO_ESP32_IDF_TWAI)
    static Esp32IdfTwaiDriver driver;
#else
    static Esp32TwaiDriver driver;
#endif
    return &driver;
}
#elif defined(ARDUINO_ARCH_AVR)
// Built on first use only (see above).
static CanDriver *defaultDriver()
{
    static Mcp2515Driver driver;
    return &driver;
}
#else
// Other platforms (e.g. native unit tests): a driver must be given.
static CanDriver *defaultDriver() { return nullptr; }
#endif

/* -------------------------------------------------------------------
   TrackController (constructor / destructor)
-------------------------------------------------------------------  */

using namespace Marklin;

// Out-of-class definitions, required in C++11 if the constants are ODR-used.
constexpr uint32_t TrackController::DEFAULT_TIMEOUT;
constexpr uint32_t TrackController::CV_TIMEOUT;

// Default trace output in debug mode. The only place where the library
// refers to Serial; setLog() chooses another output.
static Print *defaultLog(bool debug) { return debug ? static_cast<Print *>(&Serial) : nullptr; }

static const char SEPARATOR[] = "------------------------------------------------------------------";

TrackController::TrackController()
    : mCan(defaultDriver()),
      mHash(0),
      mUid(0),
      mUidSource(DeviceUid::Source::None),
      mHashFromUid(false),
      mUidStorage(true),
      mAnswerPing(true),
      mDeviceType(Device::Railuino),
      mHashChanges(0),
      mLog(nullptr),
      mLoopback(false),
      mTimeout(DEFAULT_TIMEOUT),
      mHandler(nullptr),
      mHandlerContext(nullptr),
      mMfx(nullptr),
      mListeners(),
      mMfxCounterOnPowerOn(false),
      mPendingAcc(),
      mAccAsync(false),
      mTurnoutPulseMs(1000)
{
}

// Note: no output here. Global objects are constructed before setup()
// runs, i.e. before Serial.begin() has been called.
TrackController::TrackController(uint16_t hash, bool debug, uint32_t timeOut, bool loopback)
    : mCan(defaultDriver()),
      mHash(hash),
      mUid(0),
      mUidSource(DeviceUid::Source::None),
      mHashFromUid(false),
      mUidStorage(true),
      mAnswerPing(true),
      mDeviceType(Device::Railuino),
      mHashChanges(0),
      mLog(defaultLog(debug)),
      mLoopback(loopback),
      mTimeout(timeOut),
      mHandler(nullptr),
      mHandlerContext(nullptr),
      mMfx(nullptr),
      mListeners(),
      mMfxCounterOnPowerOn(false),
      mPendingAcc(),
      mAccAsync(false),
      mTurnoutPulseMs(1000)
{
}

TrackController::TrackController(CanDriver &can, uint16_t hash, bool debug, uint32_t timeOut, bool loopback)
    : mCan(&can),
      mHash(hash),
      mUid(0),
      mUidSource(DeviceUid::Source::None),
      mHashFromUid(false),
      mUidStorage(true),
      mAnswerPing(true),
      mDeviceType(Device::Railuino),
      mHashChanges(0),
      mLog(defaultLog(debug)),
      mLoopback(loopback),
      mTimeout(timeOut),
      mHandler(nullptr),
      mHandlerContext(nullptr),
      mMfx(nullptr),
      mListeners(),
      mMfxCounterOnPowerOn(false),
      mPendingAcc(),
      mAccAsync(false),
      mTurnoutPulseMs(1000)
{
}

TrackController::~TrackController()
{
}

/* -------------------------------------------------------------------
   Settings
-------------------------------------------------------------------  */

// Kept for compatibility with older versions.
void TrackController::init(uint16_t hash, bool debug, bool loopback, uint32_t timeOut)
{
    mHash = hash;
    mLog = defaultLog(debug);
    mLoopback = loopback;
    mTimeout = timeOut;
}

void TrackController::setTimeout(uint32_t timeOut) { mTimeout = timeOut; }
uint32_t TrackController::getTimeout() const { return mTimeout; }
uint16_t TrackController::getHash() const { return mHash; }
bool TrackController::isDebug() const { return mLog != nullptr; }
bool TrackController::isLoopback() const { return mLoopback; }
void TrackController::setLog(Print *log) { mLog = log; }
Print *TrackController::getLog() const { return mLog; }

void TrackController::onMessage(TrackMessageHandler handler, void *context)
{
    mHandler = handler;
    mHandlerContext = context;
}

void TrackController::setMfxRegistry(MfxRegistry *registry) { mMfx = registry; }

bool TrackController::addListener(TrackListener *listener)
{
    if (listener == nullptr)
        return false;
    for (TrackListener *l : mListeners)
        if (l == listener)
            return true;
    for (TrackListener *&l : mListeners)
        if (l == nullptr)
        {
            l = listener;
            return true;
        }
    return false;
}

void TrackController::removeListener(TrackListener *listener)
{
    for (TrackListener *&l : mListeners)
        if (l == listener)
            l = nullptr;
}
void TrackController::setMfxCounterOnPowerOn(bool on) { mMfxCounterOnPowerOn = on; }

void TrackController::dispatch(const TrackMessage &message)
{
    answerRequests(message);

    // A ping from another device (MS2, CS2, another Railuino): every
    // device answers with its UID (cs2CAN-Protokoll-2_0.pdf, 6.1).
    if (mAnswerPing && !mLoopback && message.command == Cmd::Ping && !message.response &&
        message.length == 0 && mUid != 0)
        answerPing();

    if (mMfx != nullptr)
        mMfx->handle(message);
    for (TrackListener *l : mListeners)
        if (l != nullptr)
            l->handle(message);
    if (mHandler != nullptr)
        mHandler(message, mHandlerContext);
}

void TrackController::poll()
{
    TrackMessage message;
    while (receiveMessage(message))
        dispatch(message);
    if (mMfx != nullptr)
        mMfx->service();
    for (TrackListener *l : mListeners)
        if (l != nullptr)
            l->service();
    serviceAccessories(false);
    serviceRequests();
}

/* -------------------------------------------------------------------
   Non-blocking requests
-------------------------------------------------------------------  */

bool TrackController::request(const TrackMessage &message, AnswerHandler handler, void *context,
                              uint32_t timeout)
{
    if (handler == nullptr)
    {
        // Answer not followed: sent, no request taken
        TrackMessage out = message;
        return sendMessage(out);
    }
    PendingRequest *slot = nullptr;
    for (PendingRequest &r : mRequests)
        if (!r.used)
        {
            slot = &r;
            break;
        }
    if (slot == nullptr)
    {
        if (mLog)
            mLog->println(F("!!! No free request (RAILUINO_MAX_REQUESTS)"));
        return false;
    }
    TrackMessage out = message;
    if (!sendMessage(out))
        return false;
    slot->out = out;
    slot->startMs = millis();
    slot->timeout = timeout != 0 ? timeout : mTimeout;
    slot->handler = handler;
    slot->context = context;
    slot->used = true;
    return true;
}

// An answer: the request is freed first, so that its handler can send
// another one (or call a blocking function).
void TrackController::answerRequests(const TrackMessage &in)
{
    if (!in.response)
        return;
    for (PendingRequest &r : mRequests)
    {
        if (!r.used || !isResponseTo(r.out, in))
            continue;
        r.used = false;
        r.handler(true, in, r.context);
        return; // one answer for one request
    }
}

void TrackController::serviceRequests()
{
    const uint32_t now = millis();
    for (PendingRequest &r : mRequests)
    {
        if (!r.used || now - r.startMs < r.timeout)
            continue;
        r.used = false;
        const TrackMessage out = r.out;
        r.handler(false, out, r.context);
    }
}

uint8_t TrackController::pendingRequests() const
{
    uint8_t n = 0;
    for (const PendingRequest &r : mRequests)
        if (r.used)
            n++;
    return n;
}

void TrackController::cancelRequests()
{
    for (PendingRequest &r : mRequests)
        r.used = false;
}

bool TrackController::requestLocoSpeed(const uint32_t address, AnswerHandler handler, void *context)
{
    return request(TrackMessage::make(Cmd::Speed, address, 4), handler, context);
}

bool TrackController::requestLocoDirection(const uint32_t address, AnswerHandler handler, void *context)
{
    return request(TrackMessage::make(Cmd::Direction, address, 4), handler, context);
}

bool TrackController::requestLocoFunction(const uint32_t address, uint8_t function, AnswerHandler handler,
                                          void *context)
{
    TrackMessage message = TrackMessage::make(Cmd::Function, address, 5);
    message.data[4] = function;
    return request(message, handler, context);
}

bool TrackController::requestAccessory(const uint32_t address, AnswerHandler handler, void *context)
{
    return request(TrackMessage::make(Cmd::Accessory, address, 4), handler, context);
}

// putCv(): below, with readConfig()
static void putCv(TrackMessage &message, uint16_t number, uint8_t index);

bool TrackController::requestConfig(const uint32_t address, uint16_t number, AnswerHandler handler,
                                    void *context, uint8_t index)
{
    TrackMessage message = TrackMessage::make(Cmd::ReadConfig, address, 7);
    putCv(message, number, index);
    message.data[6] = 0x01; // number of bytes to read
    return request(message, handler, context, CV_TIMEOUT);
}

bool TrackController::setLocoSpeedAsync(const uint32_t address, uint16_t speed, AnswerHandler handler,
                                        void *context)
{
    TrackMessage message = TrackMessage::make(Cmd::Speed, address, 6);
    message.data[4] = highByte(speed);
    message.data[5] = lowByte(speed);
    return request(message, handler, context);
}

bool TrackController::setLocoDirectionAsync(const uint32_t address, uint8_t direction,
                                            AnswerHandler handler, void *context)
{
    TrackMessage message = TrackMessage::make(Cmd::Direction, address, 5);
    message.data[4] = direction;
    return request(message, handler, context);
}

bool TrackController::setLocoFunctionAsync(const uint32_t address, uint8_t function, uint8_t power,
                                           AnswerHandler handler, void *context)
{
    TrackMessage message = TrackMessage::make(Cmd::Function, address, 6);
    message.data[4] = function;
    message.data[5] = power;
    return request(message, handler, context);
}

/* -------------------------------------------------------------------
   TrackController::begin / end
-------------------------------------------------------------------  */

bool TrackController::begin(const uint8_t can_rx_pin, const uint8_t can_tx_pin)
{
    if (mCan == nullptr)
        return false;
    // Only meaningful for the ESP32 TWAI driver; ignored by the others.
    mCan->setPins(can_rx_pin, can_tx_pin);
    return begin();
}

bool TrackController::begin()
{
    if (mCan == nullptr)
    {
        if (mLog)
            mLog->println(F("!!! No CAN driver"));
        return false;
    }

    // The driver prints its configuration, or its error, to the log.
    if (!mCan->begin(mLog))
        return false;

    if (mLog)
        mLog->println(F("Configuration CAN OK"));

    // UID: given by the sketch, stored, or made now (DeviceUid.h). The
    // hash is computed from it, unless the sketch gave one.
    setupUid();
    const bool checkHash = (mHash == 0);
    if (checkHash)
    {
        mHash = DeviceUid::hashOf(mUid);
        mHashFromUid = true;
    }
    if (mLog)
    {
        mLog->print(F("UID 0x"));
        TrackMessage::printHex(*mLog, mUid >> 16, 4);
        TrackMessage::printHex(*mLog, mUid & 0xFFFF, 4);
        mLog->print(F(" ("));
        mLog->print(DeviceUid::sourceName(mUidSource));
        mLog->print(F("), hash 0x"));
        TrackMessage::printHex(*mLog, mHash, 4);
        mLog->println(mHashFromUid ? F("") : F(" (given by the sketch)"));
    }

    delay(500);

    if (!mLoopback)
    {
        // Wakes up the Gleisbox when no MS2/CS is present. Sent once and
        // without waiting for an answer, as in Railuino 0.9: on a real
        // layout (Gleisbox 0x0011, firmware 1.47, with an MS2) the
        // Gleisbox does not answer this message.
        TrackMessage message = TrackMessage::make(Cmd::Bootloader, 0, 5);
        message.data[4] = GleisboxWakeUp;

        if (!sendMessage(message))
        {
            if (mLog)
                mLog->println(F("!!! Cannot send the Gleisbox wake-up message (0x1B 0x11)"));
            return false;
        }
    }

    // Checks by a ping that no other device uses the hash.
    if (checkHash)
        generateHash();

    return true;
}

/* -------------------------------------------------------------------
   TrackController: UID and hash (cs2CAN-Protokoll-2_0.pdf, 1.2.4)
-------------------------------------------------------------------  */

void TrackController::setupUid()
{
    if (mUidSource == DeviceUid::Source::User)
        return; // given by the sketch

    uint32_t uid = 0;
    if (DeviceUid::load(&uid))
    {
        mUid = uid;
        mUidSource = DeviceUid::Source::Stored;
    }
    else
    {
        mUid = DeviceUid::generate(&mUidSource);
        if (mUidStorage && !DeviceUid::save(mUid) && mLog)
            mLog->println(F("!!! The UID could not be stored"));
    }
#if defined(ARDUINO_ARCH_AVR)
    // random() gives the same values on every AVR board when it is not
    // seeded: a new hash after a collision would be the same everywhere.
    randomSeed(mUid ^ micros());
#endif
}

bool TrackController::setUid(uint32_t uid, bool store)
{
    if (!DeviceUid::isValid(uid))
        return false;
    mUid = uid;
    mUidSource = DeviceUid::Source::User;
    if (store && !DeviceUid::save(uid))
        return false;
    // Already started with a hash computed from the old UID.
    if (mHashFromUid)
        mHash = DeviceUid::hashOf(uid);
    return true;
}

// Commands whose hash field is not the hash of the sender: packet numbers
// of the data streams (status data 0x1D, software update 0x1B), hash of
// the receiver in the config data stream answering a request (0x21, 7.2).
static bool hashIsNotTheSender(uint8_t command)
{
    return command == Cmd::Bootloader || command == Cmd::StatusData ||
           command == Cmd::ConfigDataStream;
}

void TrackController::checkHashCollision(const TrackMessage &message)
{
    // A CAN controller does not receive its own frames, except in loopback.
    if (mLoopback || mHash == 0 || message.hash != mHash || hashIsNotTheSender(message.command))
        return;
    changeHash(message.command);
}

// Hash of the sender, shaped as a hash (bits 7..9 = 0b110), not ours:
// kept, once, in a ring of RAILUINO_SEEN_HASHES.
void TrackController::rememberHash(const TrackMessage &message)
{
    const uint16_t h = message.hash;
    if (h == mHash || hashIsNotTheSender(message.command) || (h & 0x0380) != 0x0300 || isHashSeen(h))
        return;
    mSeenHashes[mSeenNext] = h;
    mSeenNext = static_cast<uint8_t>((mSeenNext + 1) % RAILUINO_SEEN_HASHES);
    if (mSeenCount < RAILUINO_SEEN_HASHES)
        mSeenCount++;
}

bool TrackController::isHashSeen(uint16_t hash) const
{
    for (uint8_t i = 0; i < mSeenCount; i++)
        if (mSeenHashes[i] == hash)
            return true;
    return false;
}

void TrackController::changeHash(uint8_t command)
{
    const uint16_t old = mHash;
    // A new hash, neither the old one nor one seen on the bus (8192
    // possible hashes: a few draws at most)
    do
        mHash = DeviceUid::shapeHash(static_cast<uint16_t>(random(0x10000L)));
    while (mHash == old || isHashSeen(mHash));
    if (mHashChanges < 255)
        mHashChanges++;

    if (mLog)
    {
        mLog->print(F("!!! Hash 0x"));
        TrackMessage::printHex(*mLog, old, 4);
        mLog->print(F(" used by another device (command 0x"));
        TrackMessage::printHex(*mLog, command, 2);
        mLog->print(F("), new hash 0x"));
        TrackMessage::printHex(*mLog, mHash, 4);
        mLog->println();
    }
}

void TrackController::answerPing()
{
    TrackMessage answer = TrackMessage::make(Cmd::Ping, mUid, 8);
    answer.response = true;
    answer.data[4] = RAILUINO_VERSION_MAJOR;
    answer.data[5] = RAILUINO_VERSION_MINOR;
    answer.data[6] = highByte(mDeviceType);
    answer.data[7] = lowByte(mDeviceType);
    sendMessage(answer);
}

void TrackController::end()
{
    // No coil left on.
    flushAccessories();

    // Discards the messages waiting in the CAN driver's receive FIFO.
    TrackMessage message;
    while (receiveMessage(message))
        ;
}

/* -------------------------------------------------------------------
   TrackController::sendMessage / receiveMessage
-------------------------------------------------------------------  */

void TrackController::logFrame(const char *direction, const CanFrame &frame)
{
    // Same layout as in the previous versions.
    mLog->print(direction);
    mLog->print(F(" ID : 0x"));
    mLog->println(frame.id, HEX);
    mLog->print(F("EXT : "));
    mLog->println(frame.ext ? F("extended") : F("standard"));
    mLog->print(F("RESP : "));
    mLog->println((frame.id >> 16) & 0x01);
    mLog->print(F("DLC : "));
    mLog->println(frame.len);
    mLog->print(F("COMMAND : 0x"));
    TrackMessage::printHex(*mLog, (frame.id >> 17) & 0xFF, 2);
    mLog->print(F("\nDATA : "));
    for (uint8_t i = 0; i < frame.len; i++)
    {
        mLog->print(F("0x"));
        TrackMessage::printHex(*mLog, frame.data[i], 2);
        if (i + 1 < frame.len)
            mLog->print(F(" - "));
    }
    mLog->println();
    mLog->println(SEPARATOR);
}

bool TrackController::sendMessage(TrackMessage &message)
{
    if (mCan == nullptr || message.length > 8)
        return false;

    message.hash = mHash;

    CanFrame frame;
    frame.id = message.canId();
    frame.ext = true;
    frame.len = message.length;
    for (uint8_t i = 0; i < message.length; i++)
        frame.data[i] = message.data[i];

    if (mLog)
        logFrame("<==", frame);

    return mCan->send(frame);
}

bool TrackController::forwardMessage(const TrackMessage &message)
{
    if (mCan == nullptr || message.length > 8)
        return false;

    CanFrame frame;
    frame.id = message.canId();
    frame.ext = true;
    frame.len = message.length;
    for (uint8_t i = 0; i < message.length; i++)
        frame.data[i] = message.data[i];

    if (mLog)
        logFrame("<==", frame);

    return mCan->send(frame);
}

bool TrackController::receiveMessage(TrackMessage &message)
{
    if (mCan == nullptr)
        return false;

    CanFrame frame;
    bool result = mCan->receive(frame);

    // Märklin only uses extended identifiers: ignore standard frames.
    while (result && !frame.ext)
        result = mCan->receive(frame);

    if (!result)
        return false;

    message.clear();
    message.setCanId(frame.id);
    // A CAN frame carries at most 8 bytes; a custom driver might not
    // check it.
    if (frame.len > 8)
        frame.len = 8;
    message.length = frame.len;
    for (uint8_t i = 0; i < frame.len; i++)
        message.data[i] = frame.data[i];

    if (mLog)
        logFrame("==>", frame);

    // Another device with our hash: choose another one (1.2.4). Other
    // hashes are kept, to be avoided by a new hash.
    checkHashCollision(message);
    rememberHash(message);

    return true;
}

/* -------------------------------------------------------------------
   TrackController::exchangeMessage
-------------------------------------------------------------------  */

// Minimum length of a valid answer: the bytes that the getters read.
static uint8_t minAnswerLength(uint8_t command)
{
    switch (command)
    {
    case Cmd::Direction:
        return 5; // direction in data[4]
    case Cmd::ReadConfig:  // CV number in data[4..5]; value in data[6], absent if not read
    case Cmd::Speed:       // speed in data[4..5]
    case Cmd::Function:    // function, value in data[4..5]
    case Cmd::WriteConfig: // CV number in data[4..5]
    case Cmd::Accessory:   // position, power in data[4..5]
    case Cmd::Bind:        // UID, SID in data[0..5]
        return 6;
    default:
        return 5;
    }
}

bool TrackController::isResponseTo(const TrackMessage &out, const TrackMessage &in)
{
    if (!in.response || in.command != out.command)
        return false;

    // Too short to carry the expected values.
    if (in.length < minAnswerLength(out.command))
        return false;

    switch (out.command)
    {
    case Cmd::System: // UID in data[0..3], sub-command in data[4]
        if (out.length >= 5 && in.data[4] != out.data[4])
            return false;
        break;

    case Cmd::Function: // same function number (another one may be
    case Cmd::Accessory: // switched by the MS2 meanwhile), same position
        if (out.length >= 5 && in.data[4] != out.data[4])
            return false;
        break;

    case Cmd::ReadConfig: // same CV number
    case Cmd::WriteConfig:
        if (in.data[4] != out.data[4] || in.data[5] != out.data[5])
            return false;
        break;

    case Cmd::Bind:
    case Cmd::Verify:
    case Cmd::Speed:
    case Cmd::Direction:
        break;

    default: // Ping, Discovery, Bootloader...
        return true;
    }

    // The response must concern the same locomotive / accessory (or the
    // same MFX UID for Bind and Verify). Without this check, the answer
    // for another locomotive (sent by an MS2 on the same bus) could be
    // taken as ours.
    return in.uid() == out.uid();
}

bool TrackController::exchangeMessage(TrackMessage &out, TrackMessage &in, uint32_t timeout)
{
    // Keep a copy of the request: 'out' and 'in' may be the same object.
    const TrackMessage request = out;

    if (!sendMessage(out))
    {
        if (mLog)
            mLog->println(F("!!! Send error"));
        return false;
    }

    // Unsigned subtraction: stays correct when millis() wraps around.
    const uint32_t start = millis();

    while (millis() - start < timeout)
    {
        in.clear();
        if (receiveMessage(in))
        {
            if (mLog)
            {
                mLog->println(F("=== TRAME CAN RECUE ==="));
                in.printTo(*mLog);
                mLog->println();
            }
            if (isResponseTo(request, in))
                return true;
            // Not our answer: an MS2 command, a ping... it is not lost.
            dispatch(in);
        }
        yield();
    }

    if (mLog)
        mLog->println(F("!!! Receive timeout"));

    return false;
}

/* -------------------------------------------------------------------
   TrackController::generateHash
-------------------------------------------------------------------  */

void TrackController::generateHash()
{
    if (mUidSource == DeviceUid::Source::None)
        setupUid();
    if (mHash == 0)
    {
        mHash = DeviceUid::hashOf(mUid);
        mHashFromUid = true;
    }

    // Every received message is checked by receiveMessage(): a device
    // that answers the ping with our hash makes it change. The new hash
    // is then checked by a new ping.
    for (uint8_t round = 0; round < 8; round++)
    {
        const uint8_t changes = mHashChanges;

        if (mLog)
        {
            mLog->print(F("### Checking hash 0x"));
            TrackMessage::printHex(*mLog, mHash, 4);
            mLog->println();
            mLog->println(SEPARATOR);
        }

        // Ping: every device answers with its own hash.
        TrackMessage message = TrackMessage::make(Cmd::Ping, 0, 0);
        sendMessage(message);

        delay(mTimeout);

        while (receiveMessage(message))
            dispatch(message);

        if (mHashChanges == changes)
        {
            if (mLog)
            {
                mLog->println(F("### Hash looks good"));
                mLog->println(SEPARATOR);
            }
            return;
        }
    }
    if (mLog)
        mLog->println(F("!!! Hash still in use after 8 tries"));
}

/* -------------------------------------------------------------------
   TrackController::locoDiscovery
-------------------------------------------------------------------  */

bool TrackController::locoDiscovery()
{
    return mMfx != nullptr && mMfx->startDiscovery();
}

/* -------------------------------------------------------------------
   Power and system commands
-------------------------------------------------------------------  */

bool TrackController::setPower(bool power)
{
    TrackMessage message = TrackMessage::makeSystem(power ? SysCmd::Go : SysCmd::Stop);

    if (!exchangeMessage(message, message, mTimeout))
    {
        if (mLog)
            mLog->println(F("Failed to send Power"));
        return false;
    }

    if (mLog)
    {
        mLog->println(power ? F("Power on") : F("Power off"));
        mLog->println(SEPARATOR);
    }

    if (power)
    {
        // MFX re-registration counter = 3, as in Railuino 0.9, only on
        // request: changing it makes the locomotives register again.
        if (mMfxCounterOnPowerOn)
        {
            message = TrackMessage::makeSystem(SysCmd::MfxRegCounter, 0, 7);
            message.data[6] = 0x03;
            if (!exchangeMessage(message, message, mTimeout))
            {
                if (mLog)
                    mLog->println(F("Failed to reset re-registration counter"));
                return false;
            }
        }

        // Enable MM2, MFX and DCC on the track.
        message = TrackMessage::makeSystem(SysCmd::TrackProtocol, 0, 6);
        message.data[5] = TrackProtocol::All;
        if (!exchangeMessage(message, message, mTimeout))
        {
            if (mLog)
                mLog->println(F("Failed to activate track protocol"));
            return false;
        }
    }
    return true;
}

bool TrackController::systemHalt(const uint32_t address)
{
    TrackMessage message = TrackMessage::makeSystem(SysCmd::Halt, address);
    return exchangeMessage(message, message, mTimeout);
}

bool TrackController::emergency(const uint32_t address)
{
    TrackMessage message = TrackMessage::makeSystem(SysCmd::LocoEmergency, address);
    return exchangeMessage(message, message, mTimeout);
}

/* -------------------------------------------------------------------
   Locomotives
-------------------------------------------------------------------  */

bool TrackController::setLocoDirection(const uint32_t address, uint8_t direction)
{
    TrackMessage message = TrackMessage::make(Cmd::Direction, address, 5);
    message.data[4] = direction;
    return exchangeMessage(message, message, mTimeout);
}

bool TrackController::setLocoDirection(const uint32_t address, Direction direction)
{
    return setLocoDirection(address, static_cast<uint8_t>(direction));
}

bool TrackController::toggleLocoDirection(const uint32_t address)
{
    return setLocoDirection(address, Direction::Toggle);
}

bool TrackController::getLocoDirection(const uint32_t address, uint8_t *direction)
{
    TrackMessage message = TrackMessage::make(Cmd::Direction, address, 4);
    if (!exchangeMessage(message, message, mTimeout))
        return false;
    if (direction != nullptr)
        *direction = message.data[4];
    return true;
}

bool TrackController::setLocoSpeed(const uint32_t address, uint16_t speed)
{
    TrackMessage message = TrackMessage::make(Cmd::Speed, address, 6);
    message.data[4] = highByte(speed);
    message.data[5] = lowByte(speed);
    return exchangeMessage(message, message, mTimeout);
}

bool TrackController::getLocoSpeed(const uint32_t address, uint16_t *speed)
{
    TrackMessage message = TrackMessage::make(Cmd::Speed, address, 4);
    if (!exchangeMessage(message, message, mTimeout))
        return false;
    if (speed != nullptr)
        *speed = (static_cast<uint16_t>(message.data[4]) << 8) | message.data[5];
    return true;
}

bool TrackController::setLocoFunction(const uint32_t address, uint8_t function, uint8_t power)
{
    TrackMessage message = TrackMessage::make(Cmd::Function, address, 6);
    message.data[4] = function;
    message.data[5] = power;
    return exchangeMessage(message, message, mTimeout);
}

bool TrackController::getLocoFunction(const uint32_t address, uint8_t function, uint8_t *power)
{
    TrackMessage message = TrackMessage::make(Cmd::Function, address, 5);
    message.data[4] = function;
    if (!exchangeMessage(message, message, mTimeout))
        return false;
    if (power != nullptr)
        *power = message.data[5];
    return true;
}

bool TrackController::toggleLocoFunction(const uint32_t address, uint8_t function)
{
    uint8_t power;
    if (getLocoFunction(address, function, &power))
        return setLocoFunction(address, function, power ? 0 : 1);
    return false;
}

/* -------------------------------------------------------------------
   Accessories
-------------------------------------------------------------------  */

bool TrackController::switchAccessoryOff(const uint32_t address, uint8_t position)
{
    // Power = 0 switches the coil off.
    TrackMessage message = TrackMessage::make(Cmd::Accessory, address, 6);
    message.data[4] = position;
    return exchangeMessage(message, message, mTimeout);
}

// Blocking: tries ACC_OFF_TRIES times, ACC_OFF_RETRY_MS apart.
bool TrackController::switchAccessoryOffWithRetries(const uint32_t address, uint8_t position)
{
    for (uint8_t i = 0; i < ACC_OFF_TRIES; i++)
    {
        if (i > 0)
            delay(ACC_OFF_RETRY_MS);
        if (switchAccessoryOff(address, position))
            return true;
    }
    if (mLog)
        mLog->println(F("!!! Accessory switch-off not acknowledged"));
    return false;
}

bool TrackController::setAccessory(const uint32_t address, uint8_t position, uint8_t power, uint16_t time)
{
    // A pulse still running on this accessory: switch it off first, so
    // that the two coils of a turnout are never on together.
    for (PendingAccessory &p : mPendingAcc)
    {
        if (p.used && p.address == address)
        {
            p.used = false;
            switchAccessoryOffWithRetries(p.address, p.position);
        }
    }

    TrackMessage message = TrackMessage::make(Cmd::Accessory, address, 6);
    message.data[4] = position;
    message.data[5] = power;

    bool ok = exchangeMessage(message, message, mTimeout);

    if (time == 0)
        return ok;

    if (mAccAsync)
    {
        for (PendingAccessory &p : mPendingAcc)
        {
            if (!p.used)
            {
                p.used = true;
                p.address = address;
                p.position = position;
                p.tries = 0;
                p.dueMs = millis() + time;
                return ok;
            }
        }
        // No free slot: wait, as in blocking mode.
    }

    delay(time);

    // Switch the coil off. Always sent, even if the first message was not
    // acknowledged, so that a coil is never left on.
    return switchAccessoryOffWithRetries(address, position) && ok;
}

void TrackController::serviceAccessories(bool all)
{
    for (PendingAccessory &p : mPendingAcc)
    {
        // all: send now, and retry until done or ACC_OFF_TRIES reached.
        while (p.used && (all || static_cast<int32_t>(millis() - p.dueMs) >= 0))
        {
            if (switchAccessoryOff(p.address, p.position))
            {
                p.used = false;
            }
            else if (++p.tries >= ACC_OFF_TRIES)
            {
                p.used = false;
                if (mLog)
                    mLog->println(F("!!! Accessory switch-off not acknowledged"));
            }
            else if (all)
            {
                delay(ACC_OFF_RETRY_MS);
            }
            else
            {
                // Not acknowledged: try again a little later, from poll().
                p.dueMs = millis() + ACC_OFF_RETRY_MS;
            }
        }
    }
}

void TrackController::setAccessoryAsync(bool on)
{
    if (!on)
        flushAccessories();
    mAccAsync = on;
}

uint8_t TrackController::pendingAccessories() const
{
    uint8_t n = 0;
    for (const PendingAccessory &p : mPendingAcc)
        if (p.used)
            n++;
    return n;
}

void TrackController::flushAccessories()
{
    serviceAccessories(true);
}

bool TrackController::setTurnout(const uint32_t address, bool straight)
{
    return setAccessory(address, straight ? Acc::Straight : Acc::Round, 1, mTurnoutPulseMs);
}

bool TrackController::getAccessory(const uint32_t address, uint8_t *position, uint8_t *power)
{
    TrackMessage message = TrackMessage::make(Cmd::Accessory, address, 4);
    if (!exchangeMessage(message, message, mTimeout))
        return false;
    if (position != nullptr)
        *position = message.data[4];
    if (power != nullptr)
        *power = message.data[5];
    return true;
}

/* -------------------------------------------------------------------
   Decoder configuration (CV)
-------------------------------------------------------------------  */

// CV number and index in data[4..5] (CS2 CAN protocol 3.7 and 3.8):
// index in the 6 high bits of data[4], CV number (10 bits) in the
// 2 low bits of data[4] and in data[5].
static void putCv(TrackMessage &message, uint16_t number, uint8_t index)
{
    message.data[4] = static_cast<uint8_t>(((index & 0x3F) << 2) | ((number >> 8) & 0x03));
    message.data[5] = static_cast<uint8_t>(number & 0xFF);
}

bool TrackController::readConfig(const uint32_t address, uint16_t number, uint8_t *value,
                                 uint8_t index)
{
    TrackMessage message = TrackMessage::make(Cmd::ReadConfig, address, 7);
    putCv(message, number, index);
    message.data[6] = 0x01; // number of bytes to read

    if (!exchangeMessage(message, message, CV_TIMEOUT))
        return false;
    // Answer without a value (DLC 6): the CV could not be read.
    if (message.length < 7)
        return false;
    if (value != nullptr)
        *value = message.data[6];
    return true;
}

bool TrackController::writeConfig(const uint32_t address, uint16_t number, uint8_t value,
                                  uint8_t index, bool mainTrack, uint8_t *result)
{
    TrackMessage message = TrackMessage::make(Cmd::WriteConfig, address, 8);
    putCv(message, number, index);
    message.data[6] = value;
    // Ctrl, bit 8 (0x80): main track (1) or programming track (0), as in
    // the CS2 CAN protocol. A Gleisbox writes DCC and MM decoders in
    // programming mode (0), like the MS2: this is the default.
    message.data[7] = mainTrack ? 0x80 : 0x00;

    // CV_TIMEOUT (10 s), as in Railuino 0.9: a write can take seconds.
    if (!exchangeMessage(message, message, CV_TIMEOUT))
        return false;
    // Rslt, bit 8: write acknowledged, bit 7: verify OK.
    if (result != nullptr)
        *result = message.length >= 8 ? message.data[7] : 0;
    return true;
}

/* -------------------------------------------------------------------
   TrackController::getVersion
-------------------------------------------------------------------  */

bool TrackController::getVersion(uint8_t *high, uint8_t *low)
{
    // Ping: every device on the bus answers with its software version in
    // data[4..5] and its device type in data[6..7]. The MS2 often answers
    // first, so we keep listening until a Gleisbox has answered or the
    // timeout expires.
    TrackMessage message = TrackMessage::make(Cmd::Ping, 0, 0);

    if (!sendMessage(message))
        return false;

    const uint32_t start = millis();
    while (millis() - start < mTimeout)
    {
        if (receiveMessage(message))
        {
            const uint16_t device = (static_cast<uint16_t>(message.data[6]) << 8) | message.data[7];
            if (message.command == Cmd::Ping && message.response && message.length == 8 &&
                (device == Device::Gleisbox || device == Device::GleisboxNew))
            {
                if (high != nullptr)
                    *high = message.data[4];
                if (low != nullptr)
                    *low = message.data[5];
                return true;
            }
            dispatch(message);
        }
        yield();
    }
    return false;
}

/* -------------------------------------------------------------------
   TrackController::handleUserCommands
-------------------------------------------------------------------  */

void TrackController::handleUserCommands(const String &command)
{
    CommandParser parser(*this);
    parser.execute(command.c_str(), mLog);
}

/* -------------------------------------------------------------------
   TrackController::setLocoProtocol
-------------------------------------------------------------------  */

bool TrackController::setLocoProtocol(const uint32_t address, uint8_t value)
{
    TrackMessage message = TrackMessage::makeSystem(SysCmd::LocoProtocol, address, 6);
    message.data[5] = value;
    return exchangeMessage(message, message, mTimeout);
}

bool TrackController::LocDataProt(const uint32_t address, uint8_t value)
{
    return setLocoProtocol(address, value);
}
