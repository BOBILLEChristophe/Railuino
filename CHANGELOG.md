# Changelog

## Unreleased

### Added
- `Cs2Gateway::setLocoList()`: the gateway answers the request of the file "loks" (command 0x20) as a CS2, with the file lokomotive.cs2 in a config data stream (0x21, zlib with stored blocks, CRC-CCITT), to the program that asked only. iTrain asks for it at start-up; without it, iTrain sends the address of an mfx loco as its Loc-ID (0x0005 instead of 0x4000 + SID). Locos mfx (SID, UID), MM2 and DCC. The example `TCP-CAN_Gateway` has a table `LOCOS`. Tested with iTrain: it creates the loco (name, mfx, UID) and drives it with the Loc-ID 0x4000 + SID. The SID must be the one given by the MS2 (read on the bus when the MS2 drives the loco).

### Changed
- `Cs2Gateway` answers the pings of the programs as the GUI of a CS2 (UID 0, type 0xFFFF, `setAnswerPingAsCs2()`, on by default): iTrain ("Märklin Central Station 2/3") hung up one second after connecting without that answer; with it, it starts (GO, accessories, locos). Tested with iTrain on a sniffer.
- Example `06.Tools/Cs2Gateway` renamed `06.Tools/TCP-CAN_Gateway` (the class `Cs2Gateway` keeps its name). It prints which program connects or disconnects over TCP, and over UDP (no connection) who sends and when it goes quiet; the header gives the Rocrail settings for UDP. New in `Cs2Gateway`: `clientAddress()`, `udpPeer()`, `udpActive()`; `printStatus()` shows the last UDP sender.
- Example `06.Tools/Monitor`: `WAKE_L88 = true` (default) wakes up a Link S88 asleep in its bootloader (`LinkS88` class), so that it sends its contacts with only an MS2 on the bus (the MS2 wakes up the Gleisbox, not the L88); its only frames on the bus. Answers to the bootloader query printed with version and device type; 0x11 named "leave the bootloader". New column: the sender of each frame (MS2, Gleisbox, L88, CS2/CS3…), found from its hash once it answered a ping. `SHOW_PINGS = false` hides the pings and their answers.

## 0.18.1 — 2026-12-08

### Changed
- MCP2515 driver: software buffers of ACAN2515 set by `RAILUINO_MCP2515_RX_BUFFER` / `RAILUINO_MCP2515_TX_BUFFER` (16 + 8 frames on AVR, 32 + 16 elsewhere, as before). With the 768 bytes of the ACAN2515 defaults, taken from the heap at `begin()`, a Uno froze in `ctrl.begin()` once the globals used about 1.4 KB (BusDevices with `LinkS88`).
- `BusDevices`: 8 devices at most on AVR (24 elsewhere).
- Example `06.Tools/BusDevices`: with `WAKE_L88 = true` (default) it first finds and wakes up a Link S88 asleep in its bootloader (`LinkS88` class, up to `WAKE_WAIT_MS` = 10 s), so that the L88 answers the ping and is listed. The frames now go through `ctrl.poll()` and `onMessage()`.

## 0.18.0 — 2026-12-07

### Added
- `Cs2Gateway` (ESP32, `#include <Cs2Gateway.h>`): the CAN <-> Ethernet gateway of a CS2 (cs2CAN-Protokoll-2_0, 1.2.7). Packets of 13 bytes over TCP port 15731 (up to 4 clients, the stream cut in packets) and UDP (received on 15731, sent to port 15730 of the broadcast address, `setUdpTarget()`). Bus -> network: every frame received (it is a `TrackListener`); network -> bus: sent as it is, and to the other TCP clients. Counters and `printStatus()`. Example `06.Tools/Cs2Gateway`: Rocrail (MBUS, TCP), iTrain or JMRI drive a Gleisbox over WiFi.
- Example `05.S88/L88-WiFiConfig` (ESP32): sets a Link S88 from the browser, with the `LinkS88` class. The page is in `Page.h`: in the `.ino`, the preprocessor of the `.ino` files took the JavaScript functions for C++ prototypes. Web page built from the descriptions of the L88 (settings translated into French, limits, answer accepted / refused, state of the contacts, last S88 events), on the WiFi network (`secrets.h`) or on the access point `Railuino-L88`; no Internet connection needed.
- Example `06.Tools/CanSelfTest` (ESP32): diagnosis of the CAN bus without a multimeter (RX pin at rest, self test of the ESP32 and the transceiver in "no acknowledge" mode, frame acknowledged by another device).
- `TrackController::forwardMessage()`: sends a message as it is, its hash kept (`sendMessage()` puts ours).
- `TrackMessage::toCs2Packet()` / `fromCs2Packet()`: packet of 13 bytes of the CS2 gateway.
- Non-blocking commands in `TrackController`: `request()` (any message), `requestLocoSpeed()`, `requestLocoDirection()`, `requestLocoFunction()`, `requestAccessory()`, `requestConfig()` (CV, 10 s), `setLocoSpeedAsync()`, `setLocoDirectionAsync()`, `setLocoFunctionAsync()`. They send and return at once; `poll()` calls the `AnswerHandler` of the sketch with the answer (recognised as by the blocking functions: same command, locomotive or accessory, function or CV), or with `ok = false` after the timeout. Up to `RAILUINO_MAX_REQUESTS` at the same time (4 on AVR, 8 elsewhere); a handler can send another request. `pendingRequests()`, `cancelRequests()`; values with `speedOf()`, `directionOf()`, `functionOf()`, `positionOf()`, `powerOf()`, `cvOf()`. Example `01.Controller/NonBlocking`.
- New folder of examples `06.Tools` (tools to run and check a layout). First one, `BusDevices`: sends a ping and lists the devices that answer, one line each (UID, hash, software version, device type named: track format processor, Gleisbox, Connect 6021, MS2, Link S88, wireless, CS2/CS3, Railuino). `p` for a new inventory, `SCAN_EVERY_MS` for an automatic one.
- `TrackController` keeps the hashes of the other devices seen on the bus (the last `RAILUINO_SEEN_HASHES`, 16 by default, 2 bytes each) and never takes one of them as its new hash after a collision: before, the new hash was drawn at random, checked by a ping at start-up only. `isHashSeen()`, `getSeenHashCount()`. Hashes that are not those of the sender (packet numbers of 0x1D and 0x1B, stream 0x21) and CS1-shaped ones (bits 7..9 not 0b110) are not kept.
- `Esp32IdfTwaiDriver`: the TWAI controller of the ESP32 through the TWAI driver of the ESP-IDF (`driver/twai.h`, part of the ESP32 core) instead of ACAN_ESP32. It applies the workarounds of the ESP32 TWAI errata set in the core, starts the recovery after a bus-off and restarts once recovered, gives counters (`status()`, `printStatus()`: TEC, REC, bus errors, frames lost in the queue or the FIFO, frames not sent, bus-off), and with `setDropWhenAlone(true)` drops the frames sent while nobody acknowledges them. `-DRAILUINO_ESP32_IDF_TWAI` makes it the default driver on ESP32. Example `L88-Monitor` (formerly `L88-Config`): `USE_IDF_TWAI`, command `c` for the counters.

### Changed
- Example `05.S88/L88-Config` renamed `L88-Monitor` (it mostly prints the contacts of the L88); new command `s<channel>=<value>` to change a setting from the Serial Monitor, numbers of the 12 settings at the top of the sketch.
- Example `06.Tools/Monitor` becomes a sniffer of the whole bus: every frame translated (system sub-commands, locomotives, CV, accessories, S88 events and polling, ping with version and device type, bootloader, descriptions 0x1D, config data), answers too. `CSV = true`: S88 events only, `S88;<device>;<contact>;<state>`.
- Examples `Monitor` and `TestAddressLoco` moved from `01.Controller` to `06.Tools` (diagnostic and running tools); CI and README follow.
- `L88-Monitor` (formerly `L88-Config`) and README: the Link S88 gets 18 to 19 V DC on pin 1 of its mini-DIN socket (the voltage of the layout), not 12 V; its 5 V / 12 V switch only sets the supply of its S88 modules.

### Removed
- Example `05.S88/S88_sniffer`: replaced by `06.Tools/Monitor` with `CSV = true`.

## 0.17.0 — 2026-12-01

### Added
- `LinkS88`: a Link S88 (Märklin L88, 60883) without a Central Station. Finds it (bootloader query and ping), wakes it up if it sleeps (0x1B E4, 0x1B 11, identifier 0x0C, as a Central Station does), reads the descriptions of its settings (command 0x1D: name, list or slider, limits, unit, current value; texts kept on ESP32 only, `RAILUINO_LINKS88_TEXTS`), changes them with `setChannel()` (system 0x0B, answer accepted / refused), decodes its contact events (`onContact()`: identifier, contact, state, duration of the former state in 10 ms) and notices when it disappears. Robust to what the L88 does just after being powered (bench tests): the descriptions are read 5 s after its first answer (`SETTLE_MS`), each one twice and kept only when both copies match (`setVerify()`, default on), packets placed by their number (0x0301…), and answers to older requests or with a missing packet are dropped. Constants for the 12 channels of firmware 1.0; helpers `busOf()`, `moduleOf()`, `inputOf()`. Everything runs in `ctrl.poll()`, without blocking. Checked against frames recorded on a real L88 (unit tests).
- `TrackListener` and `TrackController::addListener()` / `removeListener()`: modules that receive the messages and are serviced by `poll()` (up to 4).
- Example `05.S88/L88-Config` (ESP32, Uno, Mega): finds, sets and reads a Link S88.
- `MarklinProtocol.h`: commands `S88Poll` (0x10) and `ConfigData` (0x20); system sub-commands `LocoCycleEnd`, `LocoProtocol`, `AccessoryTime`, `MfxFastRead`, `Overload`, `Status`, `Identifier`, `MfxSeek`, `Reset`; accessory positions `Marklin::Acc`; device types `TrackFormatProcessor`, `Connect6021`, `MS2`, `Wireless`, `CS2Master` (CS2 CAN protocol 2.0, tables of chapter 1).
- `TrackReporterS88::setBitTime()` / `getBitTime()`: time of one bit on the S88 bus (default 100 us, as before; 20 to 1000 us, as the Link S88), to slow the bus down for long cables.
- `TrackReporterS88::update()`: non-blocking reading, one module (16 bits) per call, `true` when the whole chain has been read; `getValue()` / `getByte()` give the former values until then, then the new ones all at once. `refresh()` stays, blocking (about 55 ms for 32 modules at 100 us per bit, during which `ctrl.poll()` does not run).

### Changed
- `TrackController::setLocoProtocol()`: new name of `LocDataProt()` (system sub-command 0x05), which stays as an alias; `byte` replaced by `uint8_t`.
- `TrackMessage::parseFrom()` and `TrackController::handleUserCommands()` take a `const String &`.
- The former macros of `Config.h` (`ADDR_*`, `DELTA*`, `DIR_*`, `ACC_*`) can be left out with `#define RAILUINO_NO_LEGACY_MACROS`; the library uses the typed constants itself.
- Example `S88-to-CAN-Bridge`: reads the chain with `update()`, so the CAN frames keep being handled between two modules (with 32 modules, `refresh()` blocked `loop()` for about 55 ms).

### Fixed
- `TrackController.h`: comments of `systemHalt()` and `emergency()` (French / English duplicates, "v-9.01"), of `getLocoSpeed()` (uint16_t, not uint8_t) and of `setLocoProtocol()`; a TrackController must be used from one task at a time (ESP32).
- Include guard of `TrackMessage.h` renamed `RAILUINO_TRACK_MESSAGE_H` (was `TRACKCMESSAGE_H`).
- `TrackReporterS88.h`: the comment said GPIO 4 is the default CAN Tx pin of the ESP32 (it is 23, RX 22); it now warns that the default S88 pins are meant for the Uno / Mega (on ESP32, GPIO 3 is the RX of the serial console and GPIO 2 a strapping pin). It says that the class reads modules wired directly to the board, not those of a Link S88 (CAN events), and gives the voltage levels, including 12 V S88-N modules. The unsourced "the S88 standard recommends 30 boards" is replaced by the 31 modules per bus of the L88. Include guard renamed `RAILUINO_TRACK_REPORTER_S88_H`.
- `05.S88` README: 12 V S88-N modules, `setBitTime()`, `refresh()` (blocking) and `update()`.

## 0.16.0 — 2026-12-01

First published release with the changes of 0.15.0 (below), which was not published on its own.

### Added
- Example `05.S88/L88-Stop` (ESP32, Uno, Mega): stops a locomotive (`LOCO`, `Marklin::Addr::MFX + 7`) when a contact read by a Link S88 (`CONTACT`, input 3 of the L88) becomes occupied; contact, locomotive and L88 identifier are `constexpr` at the top. Commented in French and English.

### Changed
- Version macros in one place, `Config.h`: `RAILUINO_VERSION_MAJOR / MINOR / PATCH / STRING` (moved from `Railuino.h`) and `RAILUINO_VERSION`, now computed (MAJOR * 10000 + MINOR * 100 + PATCH: 0.16.0 -> 1600 = 0x0640) instead of the hand-written 0x03B7 (0.951), which no longer followed the releases; the former values are kept in a comment. `TRACKBOX_VERSION` (0x0127, Gleisbox 1.39) documented as information only. A unit test checks that the numbers and the string agree.

### Fixed
- `S88_sniffer`: the comment on the contact number said 1 to 512; with a Link S88 it is 1-16, 1001..., 2001..., 3001... (up to 3496).

## 0.15.0 — 2026-11-29 (not published, see 0.16.0)

### Added
- Device UID on the CAN bus (`DeviceUid.h`, `TrackController::getUid()`, `setUid()`, `getUidSource()`, `setUidStorage()`). Order: UID given by the sketch, else the stored UID, else a new one made once and stored. ESP32: 0x52 followed by the last 3 bytes of the MAC address, in Preferences (`railuino` / `uid`). AVR: 0x52 followed by 24 bits made from the serial number of the chip (signature row, bytes 0x0E..0x17), or, when it has none, from noise (unconnected analog input `RAILUINO_UID_ANALOG_PIN`, timing, build date and time), in the last 8 bytes of the EEPROM (`RAILUINO_UID_EEPROM_ADDRESS`). A made UID is never in the Loc-ID range (0..0xFFFF), never 0 or 0xFFFFFFFF. Explained in `extras/UID_et_hash.md`.
- Answer to the pings of the other devices: UID, library version and device type (`Marklin::Device::Railuino` = 0x5200, not a Märklin value; `setDeviceType()`, `setAnswerPing(false)`). Two Railuino on the same bus now see each other's hash.
- `getHashChanges()`: number of hash changes after a collision. New constants `Cmd::StatusData`, `Cmd::ConfigDataStream`, `Device::LinkS88`.

### Changed
- With hash 0, the hash is computed from the UID with the formula of the Märklin devices (16 high bits XOR 16 low bits, bits 7..9 = 0b110), checked against the ping answers of a Link S88 and an S88 gateway. Before, it was random: on Uno and Mega `random()` was never seeded, so every board took the same hash.
- The hash is checked on every received frame, not only at start (cs2CAN-Protokoll-2_0.pdf, 1.2.4): a frame of another device with our hash makes it change (the UID stays). Streams are left out: config data stream 0x21 (hash of the receiver), status data 0x1D and bootloader 0x1B (packet numbers). A hash given by the sketch is kept and not checked at start, as before, but is changed on a collision too.
- `generateHash()` starts from the hash of the UID and checks it by a ping, instead of a random hash.
- `RAILUINO_VERSION_*` in `Railuino.h` said 0.14.1 in release 0.14.2; now 0.15.0, as `library.properties` and `library.json`.

## 0.14.2 — 2026-11-20

### Fixed
- #30 `writeConfig()` wrote on the main track (POM) by default since 0.14.1, so writing a CV with a Gleisbox (example DesktopStation) no longer worked. The default is again the programming track (control byte 0), as in Railuino 0.9 and as the MS2 does with a Gleisbox; `mainTrack = true` still writes on the main track. Reported by uwemon.
- Example DesktopStation: Desktop Station sends `setLocoSpeed(address,speed,speedStep)` with three values; the gateway accepted only two and answered `300 Command error`, so the speed did not work. The speed step is now accepted and ignored (the Märklin CAN speed command has none), and speeds above 1000 (Desktop Station sends up to 1023) are limited to 1000. Reported by a user with an ESP32.

### Added
- Examples folder `04.CV`: `MfxReadCV` reads the main settings of an MFX decoder (name, manufacturer, acceleration, braking, start and maximum speed, volume), `MfxWriteName` writes the name of the loco into its decoder. Both find the places in the decoder themselves (block table), whatever the manufacturer; tested on ESU and Märklin decoders.
- `MfxRegistry` (master mode), by Christophe Bobille: the locos saved in memory are checked at start with a Verify, without a new Bind, so they keep their SID. Those that answer are `confirmed`, the others `unconfirmed` (not on the track) and are checked again every 5 s, one at a time. New `verifyKnown()` and `busy()`.

### Changed
- MfxMaster: waits until the locos are checked or registered before printing the list and the menu; new command `v` (check the known locos again).
- `MfxRegistry::forceReRegistration()` (MfxMaster `r`) did nothing: a decoder that receives the track signal only saves a new counter (Krauss 3.2.6, 4.3). It now switches the track power off, changes the counter, switches it on again and starts a discovery: every loco on the track registers again, keeping its SID if it is in the table. `clear()` (MfxMaster `c`) clears the table and does the same, so the locos get new SIDs.

## 0.14.1 — 2026-10-17

### Fixed
- `writeConfig()` sent 0 in the control byte (data[7]), which means "programming track": a DCC write on the main track (POM) could not work with a Gleisbox. It now writes on the main track by default (`mainTrack = false` for a programming track) and can return the result byte (write acknowledged, verify OK). The unexplained priority 1 is removed.
- `readConfig()`: when the Gleisbox answers that it could not read the CV (answer without a value, DLC 6), it returns false at once instead of waiting for the 10 s timeout.
- `readConfig()` / `writeConfig()`: the CV number (10 bits) and the MFX index (6 bits) are placed as in the CS2 CAN protocol; new optional `index` parameter.
- Example CV: the values of an MFX decoder are no longer printed with DCC names (Address, Max. speed...): on MFX, the numbers address the MFX configuration space. The comment says what can be read with a Gleisbox (MFX: yes, DCC: programming track only, MM2: no).
- Arduino IDE, Uno and Mega: the examples did not compile ("'ACAN2515' does not name a type"). The IDE finds libraries only from the includes of the sketch: the examples now include `<ACAN2515.h>` on AVR, and the README says to do so. PlatformIO was not affected.
- The MCP2515 quartz could not be set from the Arduino IDE: a `#define RAILUINO_MCP2515_QUARTZ` in the sketch has no effect on the library. The AVR examples now create their `Mcp2515Driver` with an `MCP2515_QUARTZ` constant (16 MHz, 8 MHz for most cheap modules) and pass it to `TrackController`.
- The default CAN driver is built on first use only, so a sketch that passes its own driver no longer has a second, unused one in RAM.

### Changed
- Examples: the ESP32 CAN pins (`CAN_RX`, `CAN_TX`) are declared and used only on ESP32 (`#if defined(ARDUINO_ARCH_ESP32)`); Uno and Mega call `ctrl.begin()` (MCP2515 on the SPI bus). Before, the pins were passed and silently ignored on AVR. Constants are `constexpr`.
- Examples Speed, Direction, Headlight, Function and CV: the locomotive is set by its MFX `SID` (`LOCO = ADDR_MFX + SID`), with a comment that tells how to find it (example MfxObserver with an MS2, MfxMaster without) and how to use an MM2 or DCC loco instead. MfxObserver and MfxMaster now print the SID of each registered loco.
- `MfxRegistry::printTo()` lists the locos sorted by SID. MfxMaster waits 10 s for the locos on the track before printing its menu.

## 0.14.0 — 2026-10-12 (first published release)

### Added
- Example `DesktopStation`: serial gateway for the Desktop Station software, from Uwe Monreal's pull request #1 (Serial_RS5_ESP32_LED, based on Yaasan's gateway), on the current library. Same commands, answers and events as the original; `reset()` and `getS88()` restored; ESP32, Uno and Mega.
- Non-blocking accessories: `TrackController::setAccessoryAsync(true)` makes `setAccessory()` / `setTurnout()` return after switching the coil on; `poll()` sends the switch-off when the pulse is over, so `loop()` keeps running (web server, other commands). Switching a turnout again during its pulse switches the previous coil off first; `end()` and `flushAccessories()` leave no coil on; `pendingAccessories()`. Off by default (blocking, as before).
- WebControl: turnout buttons (`/setTurnout`, two MM2 turnouts 12288 and 12289 in `index.html`), non-blocking.
- `MfxRegistry::assign(uid, address)`: records a known UID -> address pair (Loc-ID or SID); a later Bind of the MS2 replaces it.
- WebControl: locomotives can be given by their MFX UID (`data-uid` in `index.html`); the sketch follows the addresses given by the MS2 with an `MfxRegistry` (kept in NVS) and uses `data-address` until the UID is known. `GET /locos` returns the table as JSON. Answers give the address used.

### Fixed (review of the 12 October 2026 audit)
- Answers are matched more strictly: same function number (Function), same CV number (Read/WriteConfig), same position (Accessory), and long enough for the values read (a 5-byte speed answer is refused). Before, the answer to an MS2 command on F1 could be taken for our request on F0 of the same loco.
- Received frames longer than 8 bytes (custom driver) are cut to 8.
- Accessory switch-off: tried 3 times, 50 ms apart, before giving up (blocking and non-blocking modes); before, a lost acknowledgement left the switch-off unconfirmed.
- `setTurnoutPulse(ms)`: pulse length of `setTurnout()` (default 1000 ms, as before).
- Command lines (`CommandParser`, `handleUserCommands`): numbers are decimal, or hexadecimal with `0x`; "0300" is 300 (it was read as octal, 192); signs and values beyond 32 bits are refused; speed limited to 1000, as the help says.
- `MfxRegistry`: SIDs checked (1 .. 0x3FFF) in `assign()`, `setFirstSid()` (now returns bool), the Bind messages and the stored table.
- WebControl: the power button changes only when the layout confirms (it was toggled before, and could get out of step), follows Stop / Go of the MS2 (`GET /power`, checked every 3 s by the page), errors answered with HTTP 503; commands answer 503 if the CAN bus did not start; the WiFi wait is limited to 20 s, then retried in the background.
- README: the first program checks the results; TcpCommand and WebControl have no password (local network only).

### Changed
- `exchangeMessage()` also checks the UID of the answers to MFX Bind and Verify.
- TcpCommand no longer blocks in `loop()` while waiting for a client, and calls `poll()`. TcpCommand, SerialCommand and DesktopStation use non-blocking accessories.
- WebControl: the speed slider sends at most one command every 100 ms while it moves, and always the final value when it is released (it sent one per pixel). Errors of the layout are shown in the log (HTTP 503) instead of being ignored.

## 0.13.0 — 2026-10-12 (phase 5: MFX registration)

### Added
- `MfxRegistry`: table of the MFX locomotives (UID -> SID -> Loc-ID), kept across restarts (`save()` / `load()` / `setAutoSave(true)`: Preferences on ESP32, EEPROM on AVR).
  - Observer mode (default), with an MS2 or CS2 on the bus: sends nothing, learns the addresses from the Bind messages of the MS2. `locIdOf(uid)` gives the current address of a locomotive even after the MS2 changed its SID.
  - Master mode, without MS2: Discovery -> Bind -> Verify with 3 tries, based on rocrail_mfx_discovery v0.4 by Christophe Bobille; same SID for a known locomotive; `forceReRegistration()`.
- `TrackController::poll()` also runs the registry; `locoDiscovery()` starts a discovery through it.
- Examples `03.Mfx/MfxObserver` and `03.Mfx/MfxMaster`.
- 5 unit tests (29 in total), including the frames seen on the layout.

### Changed
- `setPower(true)` no longer sends the MFX re-registration counter (value 3, inherited from 0.9): changing it made the locomotives register again, and an MS2 could then give them new SIDs. `setMfxCounterOnPowerOn(true)` restores the old behaviour.
- `locoDiscovery()` no longer sends a hard-coded UID and no longer blocks for 60 s.

### Removed
- `extras/archive/MFX_discovery.ino.txt`, replaced by `MfxRegistry`; the v0.4 program is kept in `extras/reference`.

## 0.12.0 — 2026-10-12 (phase 4: modern API)

### Added
- `MarklinProtocol.h`: protocol constants in the `Marklin` namespace (`Cmd::Speed`, `SysCmd::Go`, `Addr::MFX`, `Direction::Toggle`...). The `Config.h` macros stay for existing sketches.
- `TrackMessage::make()`, `makeSystem()`, `uid()` / `setUid()` (32 bit), `canId()` / `setCanId()`.
- `TrackController::onMessage()` and `poll()`: messages from the MS2, feedback events, pings are passed to a handler instead of being dropped, including those received while waiting for an answer.
- `TrackController::setLog(Print*)`: traces to any output (Serial1, TCP...).
- `setLocoDirection(address, Marklin::Direction)`.
- `CommandParser`: text commands with free spacing, hexadecimal addresses (`0x4007`), functions up to 31, `turnout`, `halt`, `version`, `help`, and "ok" / "error: ..." answers.
- Example `Monitor`: prints and decodes the MS2 commands, e.g. to read the current address of a locomotive.

### Changed
- Addresses are `uint32_t` (Loc-ID or MFX UID); existing calls are unchanged.
- No bare command bytes and no direct `Serial` output left in `TrackController`: traces go to the log (Serial in debug mode). Errors are only printed when a log is set; `begin()` still returns false.
- `handleUserCommands()` uses `CommandParser`; `SerialCommand` answers "ok" / "error".
- Getters accept `nullptr` outputs.

## 0.11.0 — 2026-10-12 (phase 3: CAN drivers, tests, CI)

### Added
- `CanDriver` interface (`src/CanDriver.h`) with two drivers: `Esp32TwaiDriver` (ESP32 built-in controller, ACAN_ESP32) and `Mcp2515Driver` (MCP2515 on SPI, ACAN2515), which now also works on ESP32.
- `TrackController(CanDriver&, hash, debug, timeout, loopback)` to choose the driver; `begin()` without pins.
- Example `02.Drivers/Mcp2515OnEsp32`.
- Unit tests with PlatformIO and Unity: `pio test -e native` (17 tests, simulated CAN bus).
- GitHub Actions: unit tests and every example on every push and pull request.

### Changed
- Existing sketches are unchanged: without a driver, `TrackController` uses the TWAI controller on ESP32 and an MCP2515 on AVR.
- The `RAILUINO_MCP2515_*` defaults moved to `Mcp2515Driver.h`.
- Standard (11 bit) CAN frames are ignored.

### Removed
- `extras/host_tests` (replaced by `pio test -e native`).

## 0.10.0 — 2026-10-12 (phase 2: library layout)

### Breaking changes
- Sketches include `<Railuino.h>` instead of `"Config.h"` and `"TrackController.h"` copied next to them.
- `src/main.cpp` and `data/` moved to the `WebControl` example; its `secrets.h` now lives in the example folder.
- `TrackReporterIOX.cpp` (empty) removed.

### Added
- `library.properties` and `library.json`: the repository installs as a library (Arduino IDE, PlatformIO `lib_deps`).
- `src/Railuino.h`, `RAILUINO_VERSION_STRING`.
- Examples `Speed` and `Turnout` (ported from 0.9); every example builds for ESP32, Uno and Mega, except `WebControl` and `TcpCommand` (ESP32).
- `extras/build_examples.sh`: builds every example with PlatformIO. Host tests also compile the examples.
- `platformio.ini` builds an example against `src/`; ESP32 platform pinned to pioarduino 55.03.312.

### Removed
- Library copies in `Test_address_loco/` and `Test_address_loco.zip`, `WebCommand`, PlatformIO `include/` template.
- `MFX_discovery.ino` moved to `extras/archive/` (kept for the MFX work).

## 0.9.6 — 2026-10-12 (phase 1: fixes)

Fixes from the code audit, without changing the architecture. Numbers refer to the audit findings.

### Breaking changes
- `TrackController(timeOut)` and `TrackController(timeOut, debug)` are removed (#1). The first parameter is always the hash, as in Railuino 0.9: `TrackController(hash, debug = false, timeOut = 1000, loopback = false)`. Use `setTimeout()` to change only the timeout.
- `begin()` returns `bool` (existing calls that ignore the result still compile).
- `TrackReporterS88(modules)` takes optional pin parameters; `refresh(modules)` now honours its parameter.

### Fixed
- #1 `TrackController ctrl(0xDF24)` and `ctrl(0xDF24, true)` set the timeout instead of the hash.
- #2 `exchangeMessage()` looped forever after `millis()` wrapped around (49.7 days).
- #3 `exchangeMessage()` accepted the answer for another locomotive or another system sub-command.
- #4 A send error froze the controller in debug mode.
- #5 `TrackReporterS88::refresh()` never returned from 16 modules on, and wrote past its buffer.
- #6 `TrackMessage::parseFrom()` truncated the hash to 8 bits.
- #7 `getVersion()` did not fill `high`/`low` when the MS2 answered first.
- #8 `begin()` sent the Gleisbox wake-up message twice and reported success after a CAN error.
- #9 Only Uno and Mega compiled among AVR boards; unsupported architectures now get an `#error`.
- #12 `setAccessory()` always returned `true`; `writeConfig()` used the short timeout.
- #13 `accessory` serial/TCP command always sent power 0.
- #15 `TrackMessage` is `Printable` again (`Serial.println(message)`).
- #21 Library files are LGPL 2.1 again (they carried the CC0 header of the examples); `LICENSE` added.

### Added
- WiFi credentials of `main.cpp` read from `src/secrets.h` (ignored by Git); template in `src/secrets.h.example`.
- `CAN_RX_PIN` / `CAN_TX_PIN` in `Config.h`, default pins of `begin()` on ESP32.
- `setTimeout()`, `getTimeout()`, `DEFAULT_TIMEOUT`, `CV_TIMEOUT`.
- `RAILUINO_MCP2515_QUARTZ`, `RAILUINO_MCP2515_CS`, `RAILUINO_MCP2515_INT` build flags for AVR (#10).
- Host tests in `extras/host_tests` (`sh extras/host_tests/run.sh`).

### Removed
- Unused receive ring buffer (`_buffer`, `dequeue`) (#17).
