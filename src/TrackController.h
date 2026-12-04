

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

#ifndef TRACKCONTROLLER_H
#define TRACKCONTROLLER_H

#include <Arduino.h>
#include "TrackMessage.h"
#include "Config.h"
#include "CanDriver.h"
#include "MarklinProtocol.h"
#include "DeviceUid.h"

class MfxRegistry;

/**
 * Function called for every message received from the bus that is not
 * the answer to one of our own requests: commands sent by an MS2 or a
 * CS2, feedback events, pings... 'context' is the pointer given to
 * TrackController::onMessage(). Must not call TrackController methods
 * that wait for an answer (it is called from inside them).
 */
typedef void (*TrackMessageHandler)(const TrackMessage &message, void *context);

/**
 * A module that follows the bus through a TrackController (LinkS88...):
 * handle() receives every message that is not an awaited answer, as the
 * onMessage() handler does, and service() is called by poll(). Register
 * it with TrackController::addListener(). handle() must not call the
 * TrackController methods that wait for an answer.
 */
class TrackListener
{
public:
  virtual void handle(const TrackMessage &message) = 0;
  virtual void service() {}

protected:
  // Not virtual on purpose (see CanDriver): listeners are never deleted
  // through a TrackListener pointer.
  ~TrackListener() = default;
};

// ===================================================================
// === TrackController ===============================================
// ===================================================================

/**
 * Controls things on and connected to the track: locomotives,
 * turnouts and other accessories. While there are some low-level
 * methods for dealing with messages, you will normally want to use
 * the high-level methods that wrap most of the the nasty protocol
 * details. When addressing something, you have to tell the system the
 * type of address (or decoder) you are using by adding the proper
 * protocol base address. For instance, DCC locomotive 42 is properly
 * addressed as Marklin::Addr::DCC + 42 (or ADDR_DCC + 42).
 *
 * One task at a time: a TrackController is not protected against calls
 * from several tasks at once. On ESP32, call it from loop() only, or
 * protect it with your own mutex if another task uses it (for instance
 * the handlers of an asynchronous web server, which run in their own
 * task). The ESP32 WebServer library of the core runs in loop() (through
 * handleClient()) and needs nothing.
 */
class TrackController
{

private:
  /**
   * The CAN controller used to talk to the layout.
   */
  CanDriver *mCan;

  /**
   * Stores the hash of our controller. This must not conflict with
   * hashes of other devices in the setup (most likely the MS2 and
   * the connector box). Computed from the UID when the sketch gives
   * none (0), and changed when another device uses it.
   */
  uint16_t mHash;

  /**
   * UID of our controller on the CAN bus (see DeviceUid.h), set by
   * begin(), and where it comes from.
   */
  uint32_t mUid;
  DeviceUid::Source mUidSource;

  /**
   * The hash was computed from the UID (true), or given by the sketch.
   */
  bool mHashFromUid;

  /**
   * Whether a UID made by begin() is stored (EEPROM / Preferences).
   */
  bool mUidStorage;

  /**
   * Answer the pings of the other devices (UID, version, device type).
   */
  bool mAnswerPing;
  uint16_t mDeviceType;

  /**
   * Number of times the hash was changed because another device used it.
   */
  uint8_t mHashChanges;
  /**
   * Hashes of the other devices seen on the bus (ring of
   * RAILUINO_SEEN_HASHES), excluded when a new hash is chosen.
   */
  uint16_t mSeenHashes[RAILUINO_SEEN_HASHES] = {};
  uint8_t mSeenCount = 0;
  uint8_t mSeenNext = 0;
  /**
   * Where traces go (all messages in debug mode, and errors). nullptr:
   * no output. Set to &Serial when debug is true, or with setLog().
   */
  Print *mLog;
  /**
   * Holds the loopback flag. When loopback is on, messages are
   * reflected by the CAN controller. No external communication
   * takes place. This is helpful for some test cases.
   */
  bool mLoopback;

  /**
   * Timeout (in ms) used by exchangeMessage() for ordinary commands.
   * uint32_t matches the type returned by millis().
   */
  uint32_t mTimeout;

  /**
   * Called for every received message that is not an awaited answer.
   */
  TrackMessageHandler mHandler;
  void *mHandlerContext;

  /**
   * MFX table fed with the received messages (nullptr: none).
   */
  MfxRegistry *mMfx;

  /**
   * Modules fed with the received messages (addListener()).
   */
  static const uint8_t MAX_LISTENERS = 4;
  TrackListener *mListeners[MAX_LISTENERS];

  /**
   * Whether setPower(true) sends the MFX re-registration counter.
   */
  bool mMfxCounterOnPowerOn;

  /**
   * Non-blocking accessories (setAccessoryAsync): switch-off messages
   * waiting to be sent by poll().
   */
#if defined(ARDUINO_ARCH_AVR)
  static const uint8_t MAX_PENDING_ACC = 4;
#else
  static const uint8_t MAX_PENDING_ACC = 8;
#endif
  struct PendingAccessory
  {
    uint32_t address;
    uint32_t dueMs;
    uint8_t position;
    uint8_t tries; // switch-off attempts not acknowledged
    bool used;
  };
  PendingAccessory mPendingAcc[MAX_PENDING_ACC];

  // Requests sent by request(), waiting for their answer (dispatch())
  // or their timeout (poll()).
  struct PendingRequest
  {
    TrackMessage out;
    uint32_t startMs;
    uint32_t timeout;
    void (*handler)(bool, const TrackMessage &, void *);
    void *context;
    bool used;
  };
  PendingRequest mRequests[RAILUINO_MAX_REQUESTS] = {};
  void answerRequests(const TrackMessage &in);
  void serviceRequests();
  bool mAccAsync;
  uint16_t mTurnoutPulseMs;

  bool switchAccessoryOff(const uint32_t address, uint8_t position);
  bool switchAccessoryOffWithRetries(const uint32_t address, uint8_t position);
  void serviceAccessories(bool all);

  void logFrame(const char *direction, const CanFrame &frame);
  void dispatch(const TrackMessage &message);
  void setupUid();
  void checkHashCollision(const TrackMessage &message);
  void changeHash(uint8_t command);
  void rememberHash(const TrackMessage &message);
  void answerPing();

public:
  /**
   * Default timeout (in ms) for ordinary commands.
   */
  static constexpr uint32_t DEFAULT_TIMEOUT = 1000;

  /**
   * Timeout (in ms) for reading and writing decoder CVs, which can
   * take several seconds on the programming track.
   */
  static constexpr uint32_t CV_TIMEOUT = 10000;

  /**
   * Creates a new TrackController with default values.
   */
  TrackController();

  /**
   * Creates a new TrackController with the given hash, debugging flag,
   * exchangeMessage timeout (in ms) and loopback flag. A zero hash
   * will result in a unique hash being generated.
   *
   * The first parameter is ALWAYS the hash, as in Railuino 0.9:
   *   TrackController ctrl(0xDF24);              // hash
   *   TrackController ctrl(0xDF24, true);        // hash, debug
   *   TrackController ctrl(0xDF24, true, 500);   // hash, debug, timeout
   *
   * Versions 0.95/0.951 also had TrackController(timeOut) and
   * TrackController(timeOut, debug). They were removed because
   * TrackController(0xDF24) silently selected the timeout constructor.
   * Use setTimeout() to change only the timeout.
   */
  explicit TrackController(uint16_t hash, bool debug = false,
                           uint32_t timeOut = DEFAULT_TIMEOUT,
                           bool loopback = false);

  /**
   * Same, with an explicit CAN driver, for instance an MCP2515 on an
   * ESP32 or a driver of your own:
   *   Mcp2515Driver can(5, 4, 8000000UL);  // CS, INT, quartz
   *   TrackController ctrl(can, 0xDF24);
   * Without a driver, TrackController uses the ESP32 TWAI controller
   * on ESP32 and an MCP2515 (RAILUINO_MCP2515_*) on AVR.
   */
  explicit TrackController(CanDriver &can, uint16_t hash = 0, bool debug = false,
                           uint32_t timeOut = DEFAULT_TIMEOUT,
                           bool loopback = false);
  /**
   * Is called when a TrackController is being destroyed. Does the
   * necessary cleanup. No need to call this manually.
   */
  ~TrackController();

  /**
   * Initializes the TrackController with the given values. This
   * should be called before begin, otherwise it will not take
   * effect. A zero hash will result in a unique hash begin
   * generated.
   */
  void init(uint16_t hash, bool debug, bool loopback, uint32_t timeOut = DEFAULT_TIMEOUT);

  /**
   * Changes the timeout (in ms) used by exchangeMessage() for
   * ordinary commands.
   */
  void setTimeout(uint32_t timeOut);

  /**
   * Queries the timeout (in ms) used for ordinary commands.
   */
  uint32_t getTimeout() const;

  /**
   * Queries the hash used by the TrackController.
   */
  uint16_t getHash() const;

  /**
   * UID of the controller on the CAN bus (see DeviceUid.h and
   * extras/UID_et_hash.md). Without setUid(), begin() reads the stored
   * UID, or makes one (MAC address on ESP32, serial number of the chip
   * or noise on AVR) and stores it. 0 before begin().
   */
  uint32_t getUid() const { return mUid; }
  DeviceUid::Source getUidSource() const { return mUidSource; }

  /**
   * Gives the UID, for instance to replace a board and keep the UID of
   * the old one. Call before begin(); after begin(), the hash is computed
   * again (if the sketch gave none). store = true also stores it, so
   * that the next starts use it without setUid(). Returns false if the
   * UID cannot be used (0x0000 0000 to 0x0000 FFFF, or 0xFFFF FFFF).
   */
  bool setUid(uint32_t uid, bool store = false);

  /**
   * false: a UID made by begin() is not stored (EEPROM used by the
   * sketch, for instance). It is then made again at every start, the
   * same on ESP32 and on an AVR with a serial number. Default true.
   */
  void setUidStorage(bool on) { mUidStorage = on; }

  /**
   * Answer the pings of the other devices (MS2, CS2, another Railuino):
   * UID, library version and device type (Device::Railuino by default).
   * Without it, two Railuino on the same bus cannot see each other's
   * hash. Default true.
   */
  void setAnswerPing(bool on) { mAnswerPing = on; }
  void setDeviceType(uint16_t type) { mDeviceType = type; }
  uint16_t getDeviceType() const { return mDeviceType; }

  /**
   * Number of times the hash was changed because another device sent a
   * message with it (cs2CAN-Protokoll-2_0.pdf, 1.2.4).
   */
  uint8_t getHashChanges() const { return mHashChanges; }

  /**
   * Whether 'hash' was seen in a frame of another device. The last
   * RAILUINO_SEEN_HASHES hashes are kept (Config.h, 16 by default); a new
   * hash after a collision is never one of them, so that it does not
   * collide at once with another device.
   */
  bool isHashSeen(uint16_t hash) const;

  /**
   * Number of hashes of other devices kept (at most RAILUINO_SEEN_HASHES).
   */
  uint8_t getSeenHashCount() const { return mSeenCount; }

  /**
   * Reflects whether the TrackController is in debug mode,
   * where all messages are dumped to the log (Serial by default).
   */
  bool isDebug() const;

  /**
   * Sends the traces (all messages and errors) to 'log' instead of
   * Serial, e.g. Serial1 or a TCP client; nullptr disables them.
   * Same as debug mode on, but with another output.
   */
  void setLog(Print *log);
  Print *getLog() const;

  /**
   * Registers a function called for every received message that is not
   * the answer to one of our requests (MS2 commands, feedback events...).
   * Messages are processed by poll() and while waiting for answers.
   *   void onCan(const TrackMessage &m, void *) { Serial.println(m); }
   *   ctrl.onMessage(onCan);
   */
  void onMessage(TrackMessageHandler handler, void *context = nullptr);

  /**
   * Reads every message waiting in the CAN driver and passes it to the
   * onMessage() handler, and sends the accessory switch-offs that are
   * due (see setAccessoryAsync()). Call it often from loop().
   */
  void poll();

  /**
   * Non-blocking accessories. false (default): setAccessory() and
   * setTurnout() wait for the end of the pulse (delay), as before.
   * true: they switch the coil on and return at once; the switch-off is
   * sent by poll() when the time is over, so loop() keeps running (web
   * server, other commands) during the pulse. poll() must then be called
   * often, or the coil stays on. Switching an accessory again while its
   * pulse runs switches the previous position off first. If more than
   * 8 pulses (4 on AVR) run at the same time, the call blocks as before.
   */
  void setAccessoryAsync(bool on);
  bool isAccessoryAsync() const { return mAccAsync; }

  /**
   * Number of accessory switch-offs waiting to be sent by poll().
   */
  uint8_t pendingAccessories() const;

  /**
   * Sends all the waiting switch-offs now (e.g. before end() or a
   * long blocking operation).
   */
  void flushAccessories();

  /**
   * Called by MfxRegistry::begin(): the registry then receives every
   * message, and poll() also runs its state machine.
   */
  void setMfxRegistry(MfxRegistry *registry);

  /**
   * Adds a module that receives the messages and is serviced by poll()
   * (LinkS88::begin() calls it). At most 4. Returns false if the list is
   * full; adding the same module twice does nothing.
   */
  bool addListener(TrackListener *listener);
  void removeListener(TrackListener *listener);

  /**
   * Since 0.13, setPower(true) no longer sends the MFX re-registration
   * counter (value 3), which made the locomotives register again and
   * could make an MS2 give them new SIDs. true restores the old
   * behaviour.
   */
  void setMfxCounterOnPowerOn(bool on);

  /**
   * Reflects whether the TrackController is in loopback mode,
   * where all messages are reflected by the CAN controller.
   */
  bool isLoopback() const;

  /**
   * Initializes the CAN hardware and starts receiving CAN
   * messages. CAN messages are put into an internal buffer of
   * limited size, so they don't get lost, but you have to take
   * care of them in time. Otherwise the buffer might overflow.
   * The pins are those of the ESP32 TWAI controller; they are ignored
   * by the MCP2515 driver (SPI bus, see RAILUINO_MCP2515_* in
   * Mcp2515Driver.h).
   * Returns false if the CAN controller could not be configured or the
   * Gleisbox wake-up message could not be sent.
   */
  bool begin(const uint8_t can_rx_pin, const uint8_t can_tx_pin);

  /**
   * Same, keeping the pins of the driver (CAN_RX_PIN / CAN_TX_PIN from
   * Config.h for the default ESP32 driver).
   */
  bool begin();

  /**
   * Sets the hash from the UID and makes sure it does not conflict with
   * those of other devices: sends a ping and listens to the answers
   * (mTimeout). If another device uses it, a new hash is chosen and
   * checked again. Called by begin() when the sketch gives no hash.
   * Afterwards, every received message is checked too (receiveMessage()).
   */
  void generateHash();

  /**
   * Stops receiving messages from the CAN hardware. Clears
   * the internal buffer.
   */
  void end();

  /**
   * Starts an MFX discovery. Needs an MfxRegistry in master mode
   * (see MfxRegistry.h); returns false otherwise.
   */
  bool locoDiscovery();

  /**
   * Sends a message and reports true on success. Internal method.
   * Normally you don't want to use this, but the more convenient
   * methods below instead.
   */
  bool sendMessage(TrackMessage &message);

  /**
   * Sends a message as it is: its hash, priority and response bit are
   * kept (sendMessage() puts our hash). For a gateway that passes the
   * frames of another program (Rocrail, iTrain...) to the bus, see
   * Cs2Gateway.
   */
  bool forwardMessage(const TrackMessage &message);

  /**
   * Receives an arbitrary message, if available, and reports true
   * on success. Does not block. Internal method. Normally you
   * don't want to use this, but the more convenient methods below
   * instead.
   */
  bool receiveMessage(TrackMessage &message);

  /**
   * Sends a message and waits for the corresponding response,
   * returning true on success. Blocks until either a message with
   * the same command ID and the response marker arrives or the
   * timeout (in ms) expires. All non-matching messages are
   * skipped. Internal method. Normally you don't want to use this,
   * but the more convenient methods below instead. 'out' and 'in'
   * may be the same object.
   */
  bool exchangeMessage(TrackMessage &out, TrackMessage &in, uint32_t timeout);

  /**
   * Tells whether 'in' is the response to the request 'out': same
   * command, response bit set and, for commands addressed to a
   * device (locomotive, accessory, system sub-command...), same UID
   * in data[0..3] and same sub-command in data[4].
   */
  static bool isResponseTo(const TrackMessage &out, const TrackMessage &in);

  /**
   * Controls power on the track. When passing false, all
   * locomotives will stop, but remember their previous directions
   * and speeds. When passing true, all locomotives will regain
   * their old directions and speeds. The system starts in
   * stopped mode in order to avoid accidents. The return value
   * reflects whether the call was successful.
   */
  bool setPower(bool power);

  /**
   * System Halt (system command 0x00, sub-command 0x02, CS2 CAN protocol
   * 2.3): every locomotive stops (speed 0, with its braking inertia). The
   * digital signal stays on the track and the power stays on, but no other
   * command is sent to the track. 'address': UID of the target device, 0
   * for all.
   */
  bool systemHalt(const uint32_t address);

  /**
   * Locomotive emergency stop (system command 0x00, sub-command 0x03, CS2
   * CAN protocol 2.4): immediate stop of one locomotive, depending on its
   * track protocol. The locomotive must already be in the track cycle
   * (have received a command); otherwise the command has no effect.
   */
  bool emergency(const uint32_t address);

  /**
   * Sets the direction of the given locomotive. Valid directions
   * are those of Marklin::Direction (or the DIR_* macros). The return value
   * reflects whether the call was successful.
   */
  bool setLocoDirection(const uint32_t address, uint8_t direction);
  bool setLocoDirection(const uint32_t address, Marklin::Direction direction);

  /**
   * Toggles the direction of the given locomotive. This normally
   * includes a full stop.
   */
  bool toggleLocoDirection(const uint32_t address);

  /**
   * Sets the speed of the given locomotive. Valid speeds are
   * 0 to 1023 (inclusive), though the connector box will limit
   * all speeds beyond 1000 to 1000. The return value reflects
   * whether the call was successful.
   */
  bool setLocoSpeed(const uint32_t address, uint16_t speed);
  // bool accelerateLoco(uint16_t address);
  // bool decelerateLoco(uint16_t address);

  /**
   * Sets the given function of the given locomotive (or simply a
   * function decoder). Valid functions are 0 to 31, with 0
   * normally denoting the head/backlight. Valid values are, again,
   * 0 ("off") to 31, although not all protocols support values
   * beyond 1 (which then means "on").  The return value reflects
   * whether the call was successful.
   */
  bool setLocoFunction(const uint32_t address, uint8_t function, uint8_t power);

  /**
   * Toggles the given function of the given locomotive. Valid
   * functions are 0 to 31, with 0 normally denoting the
   * head/backlight.
   */
  bool toggleLocoFunction(const uint32_t address, uint8_t function);

  /**
   * Switches the given magnetic accessory. Valid position values
   * are those of Marklin::Acc (or the ACC_* macros). Valid power values
   * are 0 ("off") to 31 (inclusive) although not all protocols
   * support values beyond 1 (which then means "on"). The final
   * parameter specifies the time (in ms) for which the accessory
   * will be active. A time of 0 means the accessory will only be
   * switched on. Some magnetic accessories must not be active for
   * too long, because they might burn out. A good timeout for
   * Marklin turnouts seems to be 20 ms. The return value reflects
   * whether the call was successful. With setAccessoryAsync(true) the
   * call returns after switching on, and poll() switches off; the return
   * value then only covers the switching on.
   */
  bool setAccessory(const uint32_t address, uint8_t position, uint8_t power, uint16_t time);

  /**
   * Switches a turnout. This is actually a convenience function
   * around setAccessory() that uses default values for some
   * parameters. The return value reflects whether the call was
   * successful.
   */
  bool setTurnout(const uint32_t address, bool straight);

  /**
   * Pulse length (ms) used by setTurnout(). Default 1000 ms, as in
   * Railuino 0.9; Märklin central stations use about 200 ms. Too short,
   * the turnout may not switch; too long, the coil heats.
   */
  void setTurnoutPulse(uint16_t ms) { mTurnoutPulseMs = ms; }
  uint16_t getTurnoutPulse() const { return mTurnoutPulseMs; }

  /**
   * Switch-off attempts for an accessory before giving up (the log
   * then reports it). Retries are 50 ms apart.
   */
  static const uint8_t ACC_OFF_TRIES = 3;
  static const uint16_t ACC_OFF_RETRY_MS = 50;

  /**
   * Queries the direction of the given locomotive and writes it
   * into the referenced uint8_t. The return value indicates whether
   * the call was successful and the direction is valid.
   */
  bool getLocoDirection(const uint32_t address, uint8_t *direction);

  /**
   * Queries the speed of the given locomotive (0 to 1000) and writes it
   * into the referenced uint16_t. The return value indicates whether
   * the call was successful and the speed is valid.
   */
  bool getLocoSpeed(const uint32_t address, uint16_t *speed);

  /**
   * Queries the given function of the given locomotive and writes
   * it into the referenced uint8_t. The return value indicates
   * whether the call was successful and the power is valid. Note
   * that the call will not reflect the original power value sent
   * to the function, but only 0 ("off") or 1 ("on").
   */
  bool getLocoFunction(const uint32_t address, uint8_t function, uint8_t *power);

  /**
   * Queries the given magnetic accessory's state and and writes
   * it into the referenced bytes. The return value indicates
   * whether the call was successful and the bytes are valid. Note
   * that the call will not reflect the original power value sent
   * to the function, but only 0 ("off") or 1 ("on").
   */
  bool getAccessory(const uint32_t address, uint8_t *position, uint8_t *power);

  /* -------------------------------------------------------------------
     TrackController::writeConfig / readConfig

     Commands 0x08 "Write Config" and 0x07 "Read Config" of the CS2 CAN
     protocol (cs2CAN-Protokoll-2_0.pdf, 3.7 and 3.8).
     - number: CV number (1..1023), index: 0..63 (MFX; 0 for DCC).
       They share data[4..5]: index in the 6 high bits of data[4], CV
       number in the 2 low bits of data[4] and in data[5].
     - With a Gleisbox, its track output is used as a programming track
       by default (as the MS2 does): this is how DCC and MM decoders are
       written. mainTrack = true writes on the main track instead (DCC
       POM), for decoders and command stations that support it.
     - MFX: read and write. DCC: read only in programming mode. MM2: no read.
     - On an MFX decoder, the numbers address the MFX configuration
       space, not DCC-like CVs.
     Uses CV_TIMEOUT (10 s). Only one CV command at a time.
     //!\\ First-generation MFX decoders are not designed for this
     //!\\ purpose and could be damaged.
  ------------------------------------------------------------------- */

  /**
   * Writes 'value' to CV 'number'. mainTrack: false (default) for the
   * programming track, true for the main track (DCC POM). Returns true if
   * the Gleisbox answered. 'result', if not nullptr, receives its result
   * byte: bit 7 (0x80) write acknowledged, bit 6 (0x40) verify OK.
   * Depending on the decoder, a write can succeed with a negative result.
   */
  bool writeConfig(const uint32_t address, uint16_t number, uint8_t value,
                   uint8_t index = 0, bool mainTrack = false,
                   uint8_t *result = nullptr);

  /**
   * Reads CV 'number' into 'value'. Returns false if there is no answer
   * or if the Gleisbox answers that it could not read it (at once, without
   * waiting for the timeout).
   */
  bool readConfig(const uint32_t address, uint16_t number, uint8_t *value,
                  uint8_t index = 0);

  /**
   * Queries the software version of the track format processor
   * (Gleisbox, device type 0x0010 or 0x0011). Answers from other devices (MS2...)
   * are ignored. high and low may be nullptr.
   */
  bool getVersion(uint8_t *high, uint8_t *low);

  /* ---------------------------------------------------------------
     Non-blocking commands

     The functions above wait for the answer (up to getTimeout(), 10 s
     for the CVs): loop() stops meanwhile. These send the command and
     return at once; the answer, or its absence, arrives later in a
     function of the sketch, called from poll():

       void onSpeed(bool ok, const TrackMessage &answer, void *context)
       {
         if (ok)
           Serial.println(TrackController::speedOf(answer));
         else
           Serial.println("no answer");
       }
       ...
       ctrl.requestLocoSpeed(Marklin::Addr::MFX + 7, onSpeed);
       ...
       void loop() { ctrl.poll(); ... }   // poll() as often as possible

     Up to RAILUINO_MAX_REQUESTS (Config.h: 4 on AVR, 8 elsewhere) wait
     at the same time; the functions return false when all are taken or
     the frame cannot be sent (the handler is then not called). An answer
     is recognised as by the blocking functions (same command, same
     locomotive or accessory, same function or CV); it is passed to the
     onMessage() handler and to the listeners as well. The handler may
     send other requests. ok = false: no answer within the timeout.
  --------------------------------------------------------------- */

  /**
   * Function called with the answer to a request (ok = true), or when
   * none came within its timeout (ok = false, 'answer' is then the
   * request). 'context': the pointer given to request().
   */
  typedef void (*AnswerHandler)(bool ok, const TrackMessage &answer, void *context);

  /**
   * Sends any message and waits for its answer without blocking.
   * timeout 0: getTimeout().
   */
  bool request(const TrackMessage &message, AnswerHandler handler, void *context = nullptr,
               uint32_t timeout = 0);

  /** Speed of a locomotive: speedOf(answer), 0 to 1000. */
  bool requestLocoSpeed(const uint32_t address, AnswerHandler handler, void *context = nullptr);
  /** Direction of a locomotive: directionOf(answer). */
  bool requestLocoDirection(const uint32_t address, AnswerHandler handler, void *context = nullptr);
  /** State of a function of a locomotive: functionOf(answer). */
  bool requestLocoFunction(const uint32_t address, uint8_t function, AnswerHandler handler,
                           void *context = nullptr);
  /** Position and power of an accessory: positionOf(answer), powerOf(answer). */
  bool requestAccessory(const uint32_t address, AnswerHandler handler, void *context = nullptr);
  /**
   * Reads a CV (CV_TIMEOUT, 10 s): cvOf(answer, &value), false when the
   * decoder gave no value. Only one CV command at a time on the track.
   */
  bool requestConfig(const uint32_t address, uint16_t number, AnswerHandler handler,
                     void *context = nullptr, uint8_t index = 0);

  /**
   * Speed, direction, function: sent without waiting. handler nullptr:
   * the answer is not followed (no request taken).
   */
  bool setLocoSpeedAsync(const uint32_t address, uint16_t speed, AnswerHandler handler = nullptr,
                         void *context = nullptr);
  bool setLocoDirectionAsync(const uint32_t address, uint8_t direction, AnswerHandler handler = nullptr,
                             void *context = nullptr);
  bool setLocoFunctionAsync(const uint32_t address, uint8_t function, uint8_t power,
                            AnswerHandler handler = nullptr, void *context = nullptr);

  /** Requests waiting for their answer. */
  uint8_t pendingRequests() const;
  /** Forgets every request waiting (their handlers are not called). */
  void cancelRequests();

  /** Values in an answer. */
  static uint16_t speedOf(const TrackMessage &answer)
  {
    return (static_cast<uint16_t>(answer.data[4]) << 8) | answer.data[5];
  }
  static uint8_t directionOf(const TrackMessage &answer) { return answer.data[4]; }
  static uint8_t functionOf(const TrackMessage &answer) { return answer.data[5]; }
  static uint8_t positionOf(const TrackMessage &answer) { return answer.data[4]; }
  static uint8_t powerOf(const TrackMessage &answer) { return answer.data[5]; }
  static bool cvOf(const TrackMessage &answer, uint8_t *value)
  {
    if (answer.length < 7) // DLC 6: the CV could not be read
      return false;
    if (value != nullptr)
      *value = answer.data[6];
    return true;
  }

  /**
   * Processes one text command received on the serial or TCP port.
   * Kept for compatibility: see CommandParser for the syntax, the
   * error messages and more commands.
   */
  void handleUserCommands(const String &command);

  /**
   * Sets the track sub-protocol of the given locomotive (system command
   * 0x00, sub-command 0x05 "Lok Datenprotokoll", CS2 CAN protocol 2.6).
   * Values:
   *  MM2:
   *   0: MM2 2040, locomotive at 20 kHz and function decoder at 40 kHz
   *   1: MM2_LOK_20, locomotive only, 20 kHz
   *   2: MM2_FKT_40, function decoder only, 40 kHz
   *  DCC:
   *   0: short address, 28 speed steps (default)
   *   1: short address, 14 speed steps
   *   2: short address, 126 speed steps
   *   3: long address, 28 speed steps
   *   4: long address, 126 speed steps
   * The return value reflects whether the call was successful.
   */
  bool setLocoProtocol(const uint32_t address, uint8_t value);

  /**
   * Former name of setLocoProtocol(), kept for the existing sketches.
   */
  bool LocDataProt(const uint32_t address, uint8_t value);
};

#endif // TRACKCONTROLLER_H
