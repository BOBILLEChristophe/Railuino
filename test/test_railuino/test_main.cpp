// Unit tests of Railuino, run on the PC without any board:
//   pio test -e native
// The CAN bus is simulated by MockCanDriver; the clock by g_millis.
// Each test refers to the audit finding it covers (#1, #2...).

#include <unity.h>
#include <Railuino.h>
#include "MockCanDriver.h"

// Definitions required by the Arduino stubs (test/stubs/Arduino.h).
uint32_t g_millis = 0;
uint32_t g_millisStep = 1;
int g_digitalReads = 0;
unsigned long g_delayMicros = 0;
Print Serial;

static MockCanDriver *bus;

void setUp()
{
    bus = new MockCanDriver();
    g_millis = 0;
    g_millisStep = 1;
}

void tearDown()
{
    delete bus;
}

// ---------------------------------------------------------------- #1

void test_constructors_take_the_hash_first()
{
    TrackController a(0xDF24);
    TEST_ASSERT_EQUAL_HEX16(0xDF24, a.getHash());
    TEST_ASSERT_EQUAL_UINT32(TrackController::DEFAULT_TIMEOUT, a.getTimeout());

    TrackController b(0xDF24, true);
    TEST_ASSERT_EQUAL_HEX16(0xDF24, b.getHash());
    TEST_ASSERT_TRUE(b.isDebug());

    const uint64_t TIMEOUT = 500; // as in the examples
    TrackController c(0xDF24, false, TIMEOUT, true);
    TEST_ASSERT_EQUAL_UINT32(500, c.getTimeout());
    TEST_ASSERT_TRUE(c.isLoopback());

    TrackController d;
    d.setTimeout(250);
    TEST_ASSERT_EQUAL_HEX16(0, d.getHash());
    TEST_ASSERT_EQUAL_UINT32(250, d.getTimeout());

    TrackController e(*bus, 0xDF24, true, 300);
    TEST_ASSERT_EQUAL_HEX16(0xDF24, e.getHash());
    TEST_ASSERT_EQUAL_UINT32(300, e.getTimeout());
}

// ---------------------------------------------------------------- drivers

void test_without_driver_on_native_begin_fails()
{
    TrackController ctrl(0xDF24); // no default driver on the PC
    TEST_ASSERT_FALSE(ctrl.begin());
    TEST_ASSERT_FALSE(ctrl.setPower(true));
}

void test_begin_passes_pins_to_the_driver()
{
    TrackController ctrl(*bus, 0xDF24);
    TEST_ASSERT_TRUE(ctrl.begin(22, 23));
    TEST_ASSERT_EQUAL_UINT8(22, bus->rxPin);
    TEST_ASSERT_EQUAL_UINT8(23, bus->txPin);
    TEST_ASSERT_EQUAL_INT(1, bus->beginCount);
}

void test_begin_reports_a_driver_error()
{
    bus->failBegin = true;
    TrackController ctrl(*bus, 0xDF24);
    TEST_ASSERT_FALSE(ctrl.begin());
    TEST_ASSERT_TRUE(bus->sent.empty());
}

void test_frames_are_encoded_as_marklin_ids()
{
    TrackController ctrl(*bus, 0xDF24, false, 10);
    ctrl.setLocoSpeed(0x4005, 0x1C);
    TEST_ASSERT_EQUAL_size_t(1, bus->sent.size());
    const CanFrame &f = bus->sent[0];
    TEST_ASSERT_EQUAL_HEX32(0x8DF24, f.id); // seen on the layout: speed, hash DF24
    TEST_ASSERT_TRUE(f.ext);
    TEST_ASSERT_EQUAL_UINT8(6, f.len);
    const uint8_t expected[6] = {0x00, 0x00, 0x40, 0x05, 0x00, 0x1C};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, f.data, 6);
}

void test_standard_frames_are_ignored()
{
    TrackController ctrl(*bus, 0xDF24);
    CanFrame standard = answer(0x04, {0, 0, 0x40, 0x07, 0, 1});
    standard.ext = false;
    bus->rx.push_back(standard);
    TrackMessage m;
    TEST_ASSERT_FALSE(ctrl.receiveMessage(m));
}

// ---------------------------------------------------------------- #3

void test_answer_for_another_loco_is_ignored()
{
    TrackController ctrl(*bus, 0xDF24);
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x04)
        {
            bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x08, 0x01, 0x11}));
            bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x07, 0x02, 0x22}));
        }
    };
    uint16_t speed = 0;
    TEST_ASSERT_TRUE(ctrl.getLocoSpeed(0x4007, &speed));
    TEST_ASSERT_EQUAL_HEX16(0x0222, speed);
}

void test_answer_must_match_function_cv_and_length()
{
    TrackController ctrl(*bus, 0xDF24, false, 50);

    // The MS2 switches F1 of the same loco while we read F0: its answer
    // comes first and must not be taken as ours.
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x06)
        {
            bus->rx.push_back(answer(0x06, {0, 0, 0x40, 0x07, 1, 1}));
            bus->rx.push_back(answer(0x06, {0, 0, 0x40, 0x07, 0, 0}));
        }
    };
    uint8_t power = 9;
    TEST_ASSERT_TRUE(ctrl.getLocoFunction(0x4007, 0, &power));
    TEST_ASSERT_EQUAL_UINT8(0, power);

    // Speed answer of 5 bytes: incomplete, refused.
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x04)
            bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x07, 0x02}));
    };
    uint16_t speed = 0;
    TEST_ASSERT_FALSE(ctrl.getLocoSpeed(0x4007, &speed));

    // CV read: the answer for CV 2 is not the one for CV 1.
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x07)
        {
            bus->rx.push_back(answer(0x07, {0, 0, 0x40, 0x07, 0, 2, 55}));
            bus->rx.push_back(answer(0x07, {0, 0, 0x40, 0x07, 0, 1, 7}));
        }
    };
    uint8_t value = 0;
    TEST_ASSERT_TRUE(ctrl.readConfig(0x4007, 1, &value));
    TEST_ASSERT_EQUAL_UINT8(7, value);
}

void test_read_config_refused_at_once()
{
    TrackController ctrl(*bus, 0xDF24);
    // The Gleisbox could not read the CV: answer without a value (DLC 6).
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x07)
            bus->rx.push_back(answer(0x07, {0, 0, 0x40, 0x07, 0, 1}));
    };
    uint8_t value = 99;
    const uint32_t start = g_millis;
    TEST_ASSERT_FALSE(ctrl.readConfig(0x4007, 1, &value));
    TEST_ASSERT_EQUAL_UINT8(99, value);
    TEST_ASSERT_TRUE(g_millis - start < 1000); // not the 10 s timeout
}

void test_config_cv_number_and_index()
{
    TrackController ctrl(*bus, 0xDF24);
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x07)
            bus->rx.push_back(answer(0x07, {0, 0, 0x40, 0x07, f.data[4], f.data[5], 42}));
    };
    uint8_t value = 0;
    // CV 0x123, index 5: data[4] = 5 << 2 | 0x01, data[5] = 0x23.
    TEST_ASSERT_TRUE(ctrl.readConfig(0x4007, 0x123, &value, 5));
    TEST_ASSERT_EQUAL_UINT8(42, value);
    const CanFrame &sent = bus->sent.back();
    TEST_ASSERT_EQUAL_UINT8(7, sent.len);
    TEST_ASSERT_EQUAL_HEX8(0x15, sent.data[4]);
    TEST_ASSERT_EQUAL_HEX8(0x23, sent.data[5]);
    TEST_ASSERT_EQUAL_HEX8(0x01, sent.data[6]);
}

void test_write_config_main_track_and_result()
{
    TrackController ctrl(*bus, 0xDF24);
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x08)
            bus->rx.push_back(answer(0x08, {0, 0, 0xC0, 0x03, 0, 3, 12, 0xC0}));
    };
    uint8_t result = 0;
    TEST_ASSERT_TRUE(ctrl.writeConfig(0xC003, 3, 12, 0, true, &result));
    const CanFrame &sent = bus->sent.back();
    TEST_ASSERT_EQUAL_UINT8(8, sent.len);
    TEST_ASSERT_EQUAL_HEX8(0x00, sent.data[4]);
    TEST_ASSERT_EQUAL_HEX8(0x03, sent.data[5]);
    TEST_ASSERT_EQUAL_HEX8(12, sent.data[6]);
    TEST_ASSERT_EQUAL_HEX8(0x80, sent.data[7]); // main track (POM)
    TEST_ASSERT_EQUAL_HEX8(0xC0, result);       // written and verified

    // Default call: programming track (issue #30); main track on request.
    TEST_ASSERT_TRUE(ctrl.writeConfig(0xC003, 3, 12));
    TEST_ASSERT_EQUAL_HEX8(0x00, bus->sent.back().data[7]);
    TEST_ASSERT_TRUE(ctrl.writeConfig(0xC003, 3, 12, 0, false));
    TEST_ASSERT_EQUAL_HEX8(0x00, bus->sent.back().data[7]);
}

void test_system_sub_command_must_match()
{
    TrackController ctrl(*bus, 0xDF24);
    bus->onSend = [](const CanFrame &) {
        bus->rx.push_back(answer(0x00, {0, 0, 0x40, 0x07, 0x01})); // Go, not ours
    };
    TEST_ASSERT_FALSE(ctrl.emergency(0x4007));

    bus->onSend = [](const CanFrame &) {
        bus->rx.push_back(answer(0x00, {0, 0, 0x40, 0x07, 0x03}));
    };
    TEST_ASSERT_TRUE(ctrl.emergency(0x4007));
}

void test_ms2_ping_between_request_and_answer()
{
    // Sequence seen on the layout: an MS2 ping and the Gleisbox answer
    // arrive between our function command and its answer.
    TrackController ctrl(*bus, 0xDF24);
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) != 0x06)
            return;
        CanFrame ping;
        ping.id = (0x18UL << 17) | 0x8B23;
        bus->rx.push_back(ping);
        bus->rx.push_back(answer(0x18, {0x47, 0x46, 0xA4, 0x75, 0x01, 0x2F, 0x00, 0x11}));
        bus->rx.push_back(answer(0x06, {0, 0, 0x40, 0x05, 0x02, 0x01}));
    };
    TEST_ASSERT_TRUE(ctrl.setLocoFunction(0x4005, 2, 1));
}

// ---------------------------------------------------------------- #2 #4

void test_timeout_across_millis_wrap_around()
{
    TrackController ctrl(*bus, 0xDF24, false, 1000);
    g_millis = 0xFFFFFF00u; // 256 ms before the wrap
    uint16_t speed;
    TEST_ASSERT_FALSE(ctrl.getLocoSpeed(0x4007, &speed));
    const uint32_t elapsed = g_millis - 0xFFFFFF00u;
    TEST_ASSERT_TRUE(elapsed >= 1000 && elapsed < 1100);
}

void test_send_error_returns_false()
{
    TrackController ctrl(*bus, 0xDF24, true);
    bus->failSend = true;
    TEST_ASSERT_FALSE(ctrl.setLocoSpeed(0x4007, 100));
}

// ---------------------------------------------------------------- #7 #8

void test_get_version_reads_the_gleisbox()
{
    TrackController ctrl(*bus, 0xDF24);
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x18)
        {
            bus->rx.push_back(answer(0x18, {0x4D, 0x54, 0, 0, 0x03, 0x14, 0x00, 0x32}, 0x8B23)); // MS2
            bus->rx.push_back(answer(0x18, {0x47, 0x46, 0xA4, 0x75, 0x01, 0x2F, 0x00, 0x11}));   // Gleisbox
        }
    };
    uint8_t hi = 0, lo = 0;
    TEST_ASSERT_TRUE(ctrl.getVersion(&hi, &lo));
    TEST_ASSERT_EQUAL_HEX8(0x01, hi);
    TEST_ASSERT_EQUAL_HEX8(0x2F, lo);
}

void test_begin_sends_the_wake_up_once_without_waiting()
{
    TrackController ctrl(*bus, 0xDF24);
    TEST_ASSERT_TRUE(ctrl.begin());
    TEST_ASSERT_EQUAL_INT(1, bus->countSent(0x1B));
    TEST_ASSERT_TRUE(g_millis < 600); // only the 500 ms settle delay
}

// ---------------------------------------------------------------- #6 #15

void test_track_message_print_parse_round_trip()
{
    TrackMessage m;
    m.clear();
    m.hash = 0xDF24;
    m.response = true;
    m.command = 0x04;
    m.length = 6;
    const uint8_t d[6] = {0, 0, 0x40, 0x07, 0x01, 0xF4};
    memcpy(m.data, d, 6);

    Print p;
    p.print(m); // Printable
    TEST_ASSERT_EQUAL_STRING("df24 R 04 6 00 00 40 07 01 f4", p.out.c_str());

    String s(p.out);
    TrackMessage n;
    TEST_ASSERT_TRUE(n.parseFrom(s));
    TEST_ASSERT_EQUAL_HEX16(0xDF24, n.hash);
    TEST_ASSERT_TRUE(n.response);
    TEST_ASSERT_EQUAL_HEX8(0x04, n.command);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(d, n.data, 6);

    String bad("dg24 R 04 0");
    TEST_ASSERT_FALSE(n.parseFrom(bad));
}

// ---------------------------------------------------------------- #12 #13

void test_accessory_returns_the_real_result()
{
    TrackController ctrl(*bus, 0xDF24, false, 50);
    TEST_ASSERT_FALSE(ctrl.setAccessory(0x3000, 1, 1, 0)); // nobody answers

    bus->onSend = [](const CanFrame &f) {
        CanFrame a = f;
        a.id |= (1UL << 16);
        bus->rx.push_back(a); // Gleisbox echo
    };
    TEST_ASSERT_TRUE(ctrl.setAccessory(0x3000, 1, 1, 20));
    TEST_ASSERT_EQUAL_size_t(3, bus->sent.size()); // failed try + on + off
    TEST_ASSERT_EQUAL_HEX8(0, bus->sent.back().data[5]);
}

static void echoAccessories()
{
    bus->onSend = [](const CanFrame &f) {
        CanFrame a = f;
        a.id |= (1UL << 16);
        bus->rx.push_back(a); // Gleisbox echo
    };
}

void test_async_accessory_switches_off_in_poll()
{
    TrackController ctrl(*bus, 0xDF24, false, 50);
    echoAccessories();
    ctrl.setAccessoryAsync(true);

    const uint32_t start = g_millis;
    TEST_ASSERT_TRUE(ctrl.setTurnout(0x3000, true));
    TEST_ASSERT_EQUAL_size_t(1, bus->sent.size());   // on only
    TEST_ASSERT_EQUAL_HEX8(1, bus->sent[0].data[5]);
    TEST_ASSERT_TRUE(g_millis - start < 100);          // did not wait
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.pendingAccessories());

    ctrl.poll(); // too early
    TEST_ASSERT_EQUAL_size_t(1, bus->sent.size());

    g_millis = start + 1100; // 1000 ms pulse, plus the time of the exchange
    ctrl.poll();
    TEST_ASSERT_EQUAL_size_t(2, bus->sent.size());
    TEST_ASSERT_EQUAL_HEX8(ACC_STRAIGHT, bus->sent[1].data[4]);
    TEST_ASSERT_EQUAL_HEX8(0, bus->sent[1].data[5]);   // off
    TEST_ASSERT_EQUAL_UINT8(0, ctrl.pendingAccessories());
}

void test_async_accessory_switched_again_turns_previous_coil_off()
{
    TrackController ctrl(*bus, 0xDF24, false, 50);
    echoAccessories();
    ctrl.setAccessoryAsync(true);
    g_millis = 0xFFFFFF00UL; // pulse across the millis() wrap-around

    ctrl.setTurnout(0x3000, true);
    ctrl.setTurnout(0x3001, true);
    ctrl.setTurnout(0x3000, false); // straight coil off first, then round on
    TEST_ASSERT_EQUAL_size_t(4, bus->sent.size());
    TEST_ASSERT_EQUAL_HEX8(ACC_STRAIGHT, bus->sent[2].data[4]);
    TEST_ASSERT_EQUAL_HEX8(0, bus->sent[2].data[5]);
    TEST_ASSERT_EQUAL_HEX8(ACC_ROUND, bus->sent[3].data[4]);
    TEST_ASSERT_EQUAL_HEX8(1, bus->sent[3].data[5]);
    TEST_ASSERT_EQUAL_UINT8(2, ctrl.pendingAccessories());

    g_millis += 2000; // wraps
    ctrl.poll();
    TEST_ASSERT_EQUAL_UINT8(0, ctrl.pendingAccessories());
    TEST_ASSERT_EQUAL_size_t(6, bus->sent.size());

    // Back to blocking: waits, and end() leaves no coil on.
    ctrl.setTurnout(0x3002, true);
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.pendingAccessories());
    ctrl.end();
    TEST_ASSERT_EQUAL_UINT8(0, ctrl.pendingAccessories());
    ctrl.setAccessoryAsync(false);
    const size_t before = bus->sent.size();
    ctrl.setTurnout(0x3002, false);
    TEST_ASSERT_EQUAL_size_t(before + 2, bus->sent.size()); // on + off
}

static int offAnswersToSkip = 0;

static size_t offFrames()
{
    size_t n = 0;
    for (const CanFrame &f : bus->sent)
        if (commandOf(f) == 0x0B && f.data[5] == 0)
            n++;
    return n;
}

void test_switch_off_is_retried_then_given_up()
{
    TrackController ctrl(*bus, 0xDF24, false, 20);
    // On is acknowledged; the first switch-off is not.
    offAnswersToSkip = 1;
    bus->onSend = [](const CanFrame &f) {
        if (f.data[5] == 0 && offAnswersToSkip > 0)
        {
            offAnswersToSkip--;
            return;
        }
        CanFrame a = f;
        a.id |= (1UL << 16);
        bus->rx.push_back(a);
    };
    ctrl.setAccessoryAsync(true);
    ctrl.setTurnoutPulse(200);
    TEST_ASSERT_EQUAL_UINT16(200, ctrl.getTurnoutPulse());

    const uint32_t start = g_millis;
    ctrl.setTurnout(0x3000, true);
    g_millis = start + 300;
    ctrl.poll(); // not acknowledged: kept for a retry
    TEST_ASSERT_EQUAL_size_t(1, offFrames());
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.pendingAccessories());
    g_millis += 100;
    ctrl.poll(); // acknowledged
    TEST_ASSERT_EQUAL_size_t(2, offFrames());
    TEST_ASSERT_EQUAL_UINT8(0, ctrl.pendingAccessories());

    // Never acknowledged: 3 attempts, then given up.
    offAnswersToSkip = 100;
    ctrl.setTurnout(0x3001, true);
    for (int i = 0; i < 5; i++)
    {
        g_millis += 300;
        ctrl.poll();
    }
    TEST_ASSERT_EQUAL_size_t(5, offFrames());
    TEST_ASSERT_EQUAL_UINT8(0, ctrl.pendingAccessories());

    // Blocking mode retries too.
    ctrl.setAccessoryAsync(false);
    offAnswersToSkip = 2;
    TEST_ASSERT_TRUE(ctrl.setTurnout(0x3002, false));
    TEST_ASSERT_EQUAL_size_t(8, offFrames());
}

void test_accessory_command_line_reads_the_power()
{
    TrackController ctrl(*bus, 0xDF24, false, 10);
    ctrl.handleUserCommands("accessory 12288 1 1 20");
    TEST_ASSERT_FALSE(bus->sent.empty());
    const CanFrame &f = bus->sent.front();
    const uint8_t expected[4] = {0x30, 0x00, 1, 1};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, &f.data[2], 4);
}

// ---------------------------------------------------------------- #5

void test_s88_with_32_modules()
{
    TrackReporterS88 s88(40); // limited to 32
    g_digitalReads = 0;
    s88.refresh();
    TEST_ASSERT_EQUAL_INT(512, g_digitalReads);
    TEST_ASSERT_TRUE(s88.getValue(1)); // read #0 -> 1
    TEST_ASSERT_FALSE(s88.getValue(2));
    TEST_ASSERT_FALSE(s88.getValue(0));
    TEST_ASSERT_FALSE(s88.getValue(513));
    TEST_ASSERT_EQUAL_UINT8(0, s88.getByte(64));
    g_digitalReads = 0;
    s88.refresh(2);
    TEST_ASSERT_EQUAL_INT(32, g_digitalReads);
}


// ---------------------------------------------------------------- phase 4

void test_message_builder_and_uid()
{
    TrackMessage m = TrackMessage::make(Marklin::Cmd::Speed, 0x4007, 6);
    TEST_ASSERT_EQUAL_HEX8(0x04, m.command);
    TEST_ASSERT_EQUAL_UINT8(6, m.length);
    const uint8_t uid[4] = {0x00, 0x00, 0x40, 0x07};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(uid, m.data, 4);
    TEST_ASSERT_EQUAL_HEX32(0x4007, m.uid());

    m.setUid(0xFFE9B194UL); // MFX UID seen on the layout
    TEST_ASSERT_EQUAL_HEX32(0xFFE9B194UL, m.uid());

    TrackMessage s = TrackMessage::makeSystem(Marklin::SysCmd::Go);
    TEST_ASSERT_EQUAL_HEX8(0x00, s.command);
    TEST_ASSERT_EQUAL_UINT8(5, s.length);
    TEST_ASSERT_EQUAL_HEX8(0x01, s.data[4]);

    TrackMessage c;
    c.clear();
    c.setCanId(0x93363); // speed answer from the Gleisbox
    TEST_ASSERT_EQUAL_HEX8(0x04, c.command);
    TEST_ASSERT_TRUE(c.response);
    TEST_ASSERT_EQUAL_HEX16(0x3363, c.hash);
    TEST_ASSERT_EQUAL_HEX32(0x93363, c.canId());
}

static int handled = 0;
static TrackMessage lastHandled;
static void handler(const TrackMessage &m, void *context)
{
    handled++;
    lastHandled = m;
    if (context != nullptr)
        (*static_cast<int *>(context))++;
}

void test_poll_passes_ms2_commands_to_the_handler()
{
    TrackController ctrl(*bus, 0xDF24);
    int calls = 0;
    handled = 0;
    ctrl.onMessage(handler, &calls);
    // The MS2 (hash 8B23) drives loco 0x4007 at speed 100.
    CanFrame f;
    f.id = (0x04UL << 17) | 0x8B23;
    f.len = 6;
    const uint8_t d[6] = {0, 0, 0x40, 0x07, 0x00, 0x64};
    memcpy(f.data, d, 6);
    bus->rx.push_back(f);
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, handled);
    TEST_ASSERT_EQUAL_INT(1, calls);
    TEST_ASSERT_EQUAL_HEX32(0x4007, lastHandled.uid());
    TEST_ASSERT_EQUAL_HEX16(0x8B23, lastHandled.hash);
}

void test_messages_received_while_waiting_are_not_lost()
{
    TrackController ctrl(*bus, 0xDF24);
    handled = 0;
    ctrl.onMessage(handler);
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) != 0x06)
            return;
        CanFrame ping;
        ping.id = (0x18UL << 17) | 0x8B23;
        bus->rx.push_back(ping);
        bus->rx.push_back(answer(0x06, {0, 0, 0x40, 0x05, 0x02, 0x01}));
    };
    TEST_ASSERT_TRUE(ctrl.setLocoFunction(0x4005, 2, 1));
    TEST_ASSERT_EQUAL_INT(1, handled); // the MS2 ping, not our answer
    TEST_ASSERT_EQUAL_HEX8(0x18, lastHandled.command);
}

void test_log_goes_to_the_chosen_output()
{
    Serial.out.clear();
    TrackController quiet(*bus, 0xDF24, false, 10);
    quiet.setLocoSpeed(0x4005, 1);
    TEST_ASSERT_TRUE(Serial.out.empty());
    TEST_ASSERT_FALSE(quiet.isDebug());

    Print other;
    quiet.setLog(&other);
    TEST_ASSERT_TRUE(quiet.isDebug());
    quiet.setLocoSpeed(0x4005, 1);
    TEST_ASSERT_TRUE(Serial.out.empty());
    TEST_ASSERT_TRUE(other.out.find("<== ID : 0x8DF24") != std::string::npos);
}

void test_direction_enum()
{
    TrackController ctrl(*bus, 0xDF24, false, 10);
    ctrl.setLocoDirection(0x4005, Marklin::Direction::Reverse);
    TEST_ASSERT_EQUAL_HEX8(0x05, commandOf(bus->sent.back()));
    TEST_ASSERT_EQUAL_HEX8(2, bus->sent.back().data[4]);
    ctrl.toggleLocoDirection(0x4005);
    TEST_ASSERT_EQUAL_HEX8(3, bus->sent.back().data[4]);
}

void test_command_parser()
{
    TrackController ctrl(*bus, 0xDF24, false, 10);
    bus->onSend = [](const CanFrame &f) {
        CanFrame a = f;
        a.id |= (1UL << 16);
        bus->rx.push_back(a); // Gleisbox echo
    };
    CommandParser parser(ctrl);
    Print out;

    TEST_ASSERT_TRUE(parser.execute("speed 0x4007 300", &out));
    const CanFrame &f = bus->sent.back();
    TEST_ASSERT_EQUAL_HEX8(0x04, commandOf(f));
    const uint8_t speed[6] = {0, 0, 0x40, 0x07, 0x01, 0x2C};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(speed, f.data, 6);
    TEST_ASSERT_EQUAL_STRING("ok\n", out.out.c_str());

    // Old formats still work, with any spacing and case.
    TEST_ASSERT_TRUE(parser.execute("speed 16391 100"));
    TEST_ASSERT_TRUE(parser.execute("  FUNCTION   16391 10 1\r"));
    TEST_ASSERT_EQUAL_HEX8(10, bus->sent.back().data[4]); // function 10 (was limited to 0..9)
    TEST_ASSERT_TRUE(parser.execute("accessory 12289 1 1"));
    TEST_ASSERT_TRUE(parser.execute("direction 16391 3"));
    TEST_ASSERT_TRUE(parser.execute("power 1"));

    out.out.clear();
    TEST_ASSERT_FALSE(parser.execute("speed 16391", &out));
    TEST_ASSERT_EQUAL_STRING("error: usage: speed ADDR SPEED(0..1000)\n", out.out.c_str());
    // Decimal or 0x only: no octal, no sign, no overflow, speed <= 1000.
    TEST_ASSERT_TRUE(parser.execute("speed 16391 0300"));
    TEST_ASSERT_EQUAL_HEX8(0x01, bus->sent.back().data[4]); // 300, not 192
    TEST_ASSERT_EQUAL_HEX8(0x2C, bus->sent.back().data[5]);
    TEST_ASSERT_FALSE(parser.execute("speed -1 100"));
    TEST_ASSERT_FALSE(parser.execute("speed 16391 +5"));
    TEST_ASSERT_FALSE(parser.execute("speed 4294967296 100"));
    TEST_ASSERT_FALSE(parser.execute("speed 0x 100"));
    TEST_ASSERT_FALSE(parser.execute("speed 0x4007 1001"));
    TEST_ASSERT_TRUE(parser.execute("speed 0xFFFFFFFF 1000"));

    out.out.clear();
    TEST_ASSERT_FALSE(parser.execute("fly 1", &out));
    TEST_ASSERT_EQUAL_STRING("error: unknown command (type help)\n", out.out.c_str());
    TEST_ASSERT_FALSE(parser.execute("speed abc 1"));
    TEST_ASSERT_FALSE(parser.execute("power 2"));
    TEST_ASSERT_FALSE(parser.execute(""));
    std::string longLine(100, 'x');
    TEST_ASSERT_FALSE(parser.execute(longLine.c_str()));
}

void test_command_parser_reports_no_answer()
{
    TrackController ctrl(*bus, 0xDF24, false, 10); // nobody answers
    CommandParser parser(ctrl);
    Print out;
    TEST_ASSERT_FALSE(parser.execute("speed 16391 100", &out));
    TEST_ASSERT_EQUAL_STRING("error: no answer from the layout\n", out.out.c_str());
}

// ---------------------------------------------------------------- phase 5: MFX

static CanFrame mfxFrame(uint8_t cmd, bool response, uint16_t hash, uint32_t uid, uint16_t sid, int ask = -1)
{
    CanFrame f;
    f.id = (uint32_t(cmd) << 17) | (response ? (1UL << 16) : 0) | hash;
    f.len = ask < 0 ? 6 : 7;
    f.data[0] = uid >> 24;
    f.data[1] = uid >> 16;
    f.data[2] = uid >> 8;
    f.data[3] = uid;
    f.data[4] = sid >> 8;
    f.data[5] = sid;
    if (ask >= 0)
        f.data[6] = ask;
    return f;
}

static CanFrame discoveryAnswer(uint32_t uid)
{
    CanFrame f;
    f.id = (0x01UL << 17) | (1UL << 16) | 0x3363;
    f.len = 5;
    f.data[0] = uid >> 24;
    f.data[1] = uid >> 16;
    f.data[2] = uid >> 8;
    f.data[3] = uid;
    f.data[4] = 0x20;
    return f;
}

static int changes = 0;
static uint16_t lastLocId = 0;
static void onMfxChange(uint32_t, uint16_t locId, void *)
{
    changes++;
    lastLocId = locId;
}

void test_mfx_observer_learns_from_the_ms2()
{
    TrackController ctrl(*bus, 0xDF24);
    MfxRegistry mfx(ctrl);
    mfx.begin();
    changes = 0;
    mfx.onChange(onMfxChange);

    // The MS2 (8B23) binds UID FFE9B194 to SID 7, the Gleisbox answers.
    bus->rx.push_back(mfxFrame(0x02, false, 0x8B23, 0xFFE9B194UL, 7));
    bus->rx.push_back(mfxFrame(0x02, true, 0x3363, 0xFFE9B194UL, 7));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX16(0x4007, mfx.locIdOf(0xFFE9B194UL));
    TEST_ASSERT_EQUAL_HEX32(0xFFE9B194UL, mfx.uidOf(0x4007));
    TEST_ASSERT_EQUAL_HEX32(0xFFE9B194UL, mfx.uidOf(7));
    TEST_ASSERT_EQUAL_INT(1, changes);
    TEST_ASSERT_EQUAL_HEX16(0x4007, lastLocId);

    // Later the MS2 gives it SID 9: the table follows.
    bus->rx.push_back(mfxFrame(0x02, false, 0x8B23, 0xFFE9B194UL, 9));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX16(0x4009, mfx.locIdOf(0xFFE9B194UL));
    TEST_ASSERT_EQUAL_INT(2, changes);

    // Another loco takes SID 9: the first one is no longer valid.
    bus->rx.push_back(mfxFrame(0x02, false, 0x8B23, 0x11223344UL, 9));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX16(0x4009, mfx.locIdOf(0x11223344UL));
    TEST_ASSERT_EQUAL_HEX16(0, mfx.locIdOf(0xFFE9B194UL));
    TEST_ASSERT_EQUAL_UINT8(2, mfx.size());

    // An observer never sends anything.
    TEST_ASSERT_TRUE(bus->sent.empty());
}

void test_mfx_list_is_sorted_by_sid()
{
    TrackController ctrl(*bus, 0xDF24);
    MfxRegistry mfx(ctrl);
    mfx.begin();
    TEST_ASSERT_TRUE(mfx.assign(0xAAAA0001UL, 13));
    TEST_ASSERT_TRUE(mfx.assign(0xAAAA0002UL, 5));
    TEST_ASSERT_TRUE(mfx.assign(0xAAAA0003UL, 9));
    TEST_ASSERT_TRUE(mfx.assign(0xAAAA0004UL, 6));

    Print out;
    mfx.printTo(out);
    const size_t p5 = out.out.find("SID 5 ");
    const size_t p6 = out.out.find("SID 6 ");
    const size_t p9 = out.out.find("SID 9 ");
    const size_t p13 = out.out.find("SID 13 ");
    TEST_ASSERT_TRUE(p5 != std::string::npos && p6 != std::string::npos);
    TEST_ASSERT_TRUE(p9 != std::string::npos && p13 != std::string::npos);
    TEST_ASSERT_TRUE(p5 < p6 && p6 < p9 && p9 < p13);
    TEST_ASSERT_EQUAL_UINT8(4, mfx.size()); // the table itself is unchanged
    TEST_ASSERT_EQUAL_HEX32(0xAAAA0001UL, mfx.entry(0).uid);
}

void test_mfx_assign_seeds_the_table()
{
    TrackController ctrl(*bus, 0xDF24);
    MfxRegistry mfx(ctrl);
    mfx.begin();

    // From a Loc-ID or a SID; 0 is refused.
    TEST_ASSERT_TRUE(mfx.assign(0xFFE9B194UL, 0x4007));
    TEST_ASSERT_EQUAL_HEX16(0x4007, mfx.locIdOf(0xFFE9B194UL));
    TEST_ASSERT_TRUE(mfx.assign(0x11223344UL, 8));
    TEST_ASSERT_EQUAL_HEX16(0x4008, mfx.locIdOf(0x11223344UL));
    TEST_ASSERT_FALSE(mfx.assign(0, 5));
    TEST_ASSERT_FALSE(mfx.assign(0x55667788UL, 0));
    TEST_ASSERT_FALSE(mfx.assign(0x55667788UL, 0x4000));
    TEST_ASSERT_FALSE(mfx.assign(0x55667788UL, 0x8001)); // SX2 address
    TEST_ASSERT_TRUE(mfx.assign(0x55667788UL, 0x7FFF));  // last MFX Loc-ID
    TEST_ASSERT_EQUAL_HEX16(0x7FFF, mfx.locIdOf(0x55667788UL));
    TEST_ASSERT_FALSE(mfx.setFirstSid(0));
    TEST_ASSERT_FALSE(mfx.setFirstSid(0x4000));
    TEST_ASSERT_TRUE(mfx.setFirstSid(10));
    TEST_ASSERT_EQUAL_UINT8(3, mfx.size());

    // A later Bind of the MS2 wins.
    bus->rx.push_back(mfxFrame(0x02, false, 0x8B23, 0xFFE9B194UL, 9));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX16(0x4009, mfx.locIdOf(0xFFE9B194UL));
    TEST_ASSERT_TRUE(bus->sent.empty());
}

void test_mfx_observer_ignores_discovery_and_verify_sid_0()
{
    TrackController ctrl(*bus, 0xDF24);
    MfxRegistry mfx(ctrl);
    mfx.begin();
    bus->rx.push_back(discoveryAnswer(0xFFE9B194UL));
    bus->rx.push_back(mfxFrame(0x03, true, 0x3363, 0xFFE9B194UL, 0, 1));
    ctrl.poll();
    TEST_ASSERT_EQUAL_UINT8(0, mfx.size());
    TEST_ASSERT_TRUE(bus->sent.empty());
    TEST_ASSERT_FALSE(mfx.startDiscovery());
}

void test_mfx_master_discovery_bind_verify()
{
    TrackController ctrl(*bus, 0xDF24);
    MfxRegistry mfx(ctrl, MfxRegistry::Mode::Master);
    mfx.begin(); // start sequence: Stop, wake-up, counter, Verify, Go, Discovery
    TEST_ASSERT_EQUAL_size_t(6, bus->sent.size());
    TEST_ASSERT_EQUAL_HEX8(0x00, commandOf(bus->sent[0]));
    TEST_ASSERT_EQUAL_HEX8(0x1B, commandOf(bus->sent[1]));
    TEST_ASSERT_EQUAL_HEX8(0x09, bus->sent[2].data[4]);
    TEST_ASSERT_EQUAL_HEX8(0x03, commandOf(bus->sent[3]));
    TEST_ASSERT_EQUAL_HEX8(0x01, bus->sent[4].data[4]);
    TEST_ASSERT_EQUAL_HEX8(0x01, commandOf(bus->sent[5]));
    bus->sent.clear();

    // The Gleisbox finds the loco: Bind with SID 5.
    bus->rx.push_back(discoveryAnswer(0xFFE9B194UL));
    ctrl.poll();
    TEST_ASSERT_EQUAL_size_t(1, bus->sent.size());
    TEST_ASSERT_EQUAL_HEX8(0x02, commandOf(bus->sent[0]));
    const uint8_t bind[6] = {0xFF, 0xE9, 0xB1, 0x94, 0x00, 0x05};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bind, bus->sent[0].data, 6);
    TEST_ASSERT_EQUAL_HEX16(0, mfx.locIdOf(0xFFE9B194UL)); // not confirmed yet

    // Echo of our Bind, then Verify after 20 ms.
    bus->rx.push_back(mfxFrame(0x02, true, 0x3363, 0xFFE9B194UL, 5));
    g_millis += 25;
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX8(0x03, commandOf(bus->sent.back()));

    // Verify answer with SID 0 (seen on the layout): ignored.
    bus->rx.push_back(mfxFrame(0x03, true, 0x3363, 0xFFE9B194UL, 0, 1));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX16(0, mfx.locIdOf(0xFFE9B194UL));

    // Verify answer with SID 5: confirmed.
    bus->rx.push_back(mfxFrame(0x03, true, 0x3363, 0xFFE9B194UL, 5, 1));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX16(0x4005, mfx.locIdOf(0xFFE9B194UL));

    // The loco announces itself again: same SID.
    bus->sent.clear();
    bus->rx.push_back(discoveryAnswer(0xFFE9B194UL));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX8(0x02, commandOf(bus->sent.back()));
    TEST_ASSERT_EQUAL_HEX8(0x05, bus->sent.back().data[5]);

    // A second loco gets SID 6.
    bus->rx.push_back(discoveryAnswer(0x11223344UL));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX8(0x06, bus->sent.back().data[5]);
}

void test_mfx_master_checks_known_locos_without_bind()
{
    TrackController ctrl(*bus, 0xDF24);
    MfxRegistry mfx(ctrl, MfxRegistry::Mode::Master);
    ctrl.setMfxRegistry(&mfx); // without the start sequence
    TEST_ASSERT_TRUE(mfx.assign(0xAAAA0001UL, 5));
    TEST_ASSERT_TRUE(mfx.assign(0xAAAA0002UL, 6));
    TEST_ASSERT_FALSE(mfx.busy());

    // As after a restart: both are checked again, one at a time.
    TEST_ASSERT_TRUE(mfx.verifyKnown());
    TEST_ASSERT_TRUE(mfx.busy());
    TEST_ASSERT_EQUAL_HEX16(0, mfx.locIdOf(0xAAAA0001UL));
    bus->sent.clear();
    ctrl.poll();
    TEST_ASSERT_EQUAL_size_t(1, bus->sent.size());
    TEST_ASSERT_EQUAL_HEX8(0x03, commandOf(bus->sent[0])); // Verify, no Bind
    TEST_ASSERT_EQUAL_HEX8(0x05, bus->sent[0].data[5]);

    // The first loco answers: confirmed with its SID.
    bus->rx.push_back(mfxFrame(0x03, true, 0x3363, 0xAAAA0001UL, 5, 1));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX16(0x4005, mfx.locIdOf(0xAAAA0001UL));

    // The second one never answers: 3 Verify, then unconfirmed, then discovery.
    for (int i = 0; i < 10; i++)
    {
        ctrl.poll();
        g_millis += MfxRegistry::VERIFY_TIMEOUT_MS;
    }
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(0, bus->countSent(0x02)); // never a Bind
    TEST_ASSERT_EQUAL_INT(4, bus->countSent(0x03)); // 1 + 3 tries
    TEST_ASSERT_EQUAL_INT(1, bus->countSent(0x01)); // discovery after the checks
    TEST_ASSERT_EQUAL_HEX16(0, mfx.locIdOf(0xAAAA0002UL));
    TEST_ASSERT_EQUAL_STRING("unconfirmed", MfxRegistry::stateName(mfx.entry(1).state));
    TEST_ASSERT_FALSE(mfx.busy());

    // Later the loco is back on the track: it is checked again and answers.
    g_millis += MfxRegistry::RECHECK_INTERVAL_MS;
    bus->sent.clear();
    ctrl.poll();
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, bus->countSent(0x03));
    TEST_ASSERT_EQUAL_HEX8(0x06, bus->sent.back().data[5]);
    bus->rx.push_back(mfxFrame(0x03, true, 0x3363, 0xAAAA0002UL, 6, 1));
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX16(0x4006, mfx.locIdOf(0xAAAA0002UL));
}

void test_mfx_master_reregistration_cuts_power()
{
    TrackController ctrl(*bus, 0xDF24);
    MfxRegistry mfx(ctrl, MfxRegistry::Mode::Master);
    ctrl.setMfxRegistry(&mfx); // without the start sequence
    TEST_ASSERT_TRUE(mfx.assign(0xAAAA0001UL, 5));
    TEST_ASSERT_TRUE(mfx.assign(0xAAAA0002UL, 7));

    // forceReRegistration(): Stop, counter + 1, Go, discovery; the locos
    // of the table keep their entry (found again by the discovery).
    bus->sent.clear();
    TEST_ASSERT_TRUE(mfx.forceReRegistration());
    TEST_ASSERT_EQUAL_size_t(4, bus->sent.size());
    TEST_ASSERT_EQUAL_HEX8(0x00, bus->sent[0].data[4]); // Stop
    TEST_ASSERT_EQUAL_HEX8(0x09, bus->sent[1].data[4]); // counter
    TEST_ASSERT_EQUAL_HEX8(0x02, bus->sent[1].data[6]); // 1 -> 2
    TEST_ASSERT_EQUAL_HEX8(0x01, bus->sent[2].data[4]); // Go
    TEST_ASSERT_EQUAL_HEX8(0x01, commandOf(bus->sent[3])); // discovery
    TEST_ASSERT_EQUAL_UINT8(2, mfx.size());

    // clear(): empty table, then the same sequence with the next counter.
    bus->sent.clear();
    mfx.clear();
    TEST_ASSERT_EQUAL_UINT8(0, mfx.size());
    TEST_ASSERT_EQUAL_size_t(4, bus->sent.size());
    TEST_ASSERT_EQUAL_HEX8(0x03, bus->sent[1].data[6]); // 2 -> 3
    TEST_ASSERT_EQUAL_HEX8(0x01, commandOf(bus->sent[3]));

    // Observer mode: clear() sends nothing.
    MfxRegistry observer(ctrl);
    TEST_ASSERT_TRUE(observer.assign(0xAAAA0003UL, 9));
    bus->sent.clear();
    observer.clear();
    TEST_ASSERT_TRUE(bus->sent.empty());
}

void test_mfx_master_gives_up_after_3_tries()
{
    TrackController ctrl(*bus, 0xDF24);
    MfxRegistry mfx(ctrl, MfxRegistry::Mode::Master);
    ctrl.setMfxRegistry(&mfx); // without the start sequence
    bus->rx.push_back(discoveryAnswer(0xFFE9B194UL));
    for (int i = 0; i < 20; i++)
    {
        ctrl.poll();
        g_millis += 600;
    }
    TEST_ASSERT_EQUAL_INT(3, bus->countSent(0x02));
    TEST_ASSERT_EQUAL_INT(3, bus->countSent(0x03));
    TEST_ASSERT_EQUAL_STRING("FAILED", MfxRegistry::stateName(mfx.entry(0).state));
}

void test_set_power_no_longer_sends_the_mfx_counter()
{
    TrackController ctrl(*bus, 0xDF24, false, 10);
    bus->onSend = [](const CanFrame &f) {
        CanFrame a = f;
        a.id |= (1UL << 16);
        bus->rx.push_back(a);
    };
    TEST_ASSERT_TRUE(ctrl.setPower(true));
    for (const CanFrame &f : bus->sent)
        TEST_ASSERT_FALSE(commandOf(f) == 0x00 && f.data[4] == 0x09);

    bus->sent.clear();
    ctrl.setMfxCounterOnPowerOn(true);
    TEST_ASSERT_TRUE(ctrl.setPower(true));
    bool counter = false;
    for (const CanFrame &f : bus->sent)
        counter = counter || (commandOf(f) == 0x00 && f.data[4] == 0x09 && f.data[6] == 0x03);
    TEST_ASSERT_TRUE(counter);
}

void test_bind_answer_for_another_uid_is_ignored()
{
    TrackController ctrl(*bus, 0xDF24, false, 50);
    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) != 0x02)
            return;
        bus->rx.push_back(mfxFrame(0x02, true, 0x3363, 0x11223344UL, 7)); // other loco
    };
    TrackMessage m = TrackMessage::make(Marklin::Cmd::Bind, 0xFFE9B194UL, 6);
    m.data[5] = 7;
    TEST_ASSERT_FALSE(ctrl.exchangeMessage(m, m, 50));

    bus->onSend = [](const CanFrame &f) {
        if (commandOf(f) == 0x02)
            bus->rx.push_back(mfxFrame(0x02, true, 0x3363, 0xFFE9B194UL, 7));
    };
    m = TrackMessage::make(Marklin::Cmd::Bind, 0xFFE9B194UL, 6);
    m.data[5] = 7;
    TEST_ASSERT_TRUE(ctrl.exchangeMessage(m, m, 50));
}

// ---------------------------------------------------------------- UID and hash

void test_hash_of_uid_matches_real_devices()
{
    // Ping answers seen on a real bus (UID in the data, hash in the ID).
    TEST_ASSERT_EQUAL_HEX16(0x231F, DeviceUid::hashOf(0x53385727UL)); // Link S88
    TEST_ASSERT_EQUAL_HEX16(0x1B42, DeviceUid::hashOf(0x43420000UL)); // S88 gateway
    TEST_ASSERT_EQUAL_HEX16(0xB311, DeviceUid::hashOf(0x43425553UL)); // S88 gateway
    // Bits 7..9 are always 0b110.
    for (uint32_t v = 0; v < 0x10000UL; v += 7)
        TEST_ASSERT_EQUAL_HEX16(0x0300, DeviceUid::shapeHash((uint16_t)v) & 0x0380);
}

void test_uid_validity()
{
    TEST_ASSERT_FALSE(DeviceUid::isValid(0));
    TEST_ASSERT_FALSE(DeviceUid::isValid(0x4007));     // an MFX Loc-ID
    TEST_ASSERT_FALSE(DeviceUid::isValid(0xFFFF));
    TEST_ASSERT_FALSE(DeviceUid::isValid(0xFFFFFFFFUL));
    TEST_ASSERT_TRUE(DeviceUid::isValid(0x10000UL));
    TEST_ASSERT_TRUE(DeviceUid::isValid(0x52123456UL));
}

void test_begin_makes_stores_and_reuses_the_uid()
{
    DeviceUid::forget();
    TrackController a(*bus);
    TEST_ASSERT_EQUAL_HEX32(0, a.getUid());
    TEST_ASSERT_TRUE(a.begin());
    const uint32_t uid = a.getUid();
    TEST_ASSERT_EQUAL_HEX8(0x52, uid >> 24);
    TEST_ASSERT_TRUE(a.getUidSource() == DeviceUid::Source::Random); // native build
    TEST_ASSERT_EQUAL_HEX16(DeviceUid::hashOf(uid), a.getHash());
    TEST_ASSERT_EQUAL_INT(1, bus->countSent(0x18)); // hash checked by a ping

    // Next start: the stored UID, the same hash.
    TrackController b(*bus);
    TEST_ASSERT_TRUE(b.begin());
    TEST_ASSERT_EQUAL_HEX32(uid, b.getUid());
    TEST_ASSERT_TRUE(b.getUidSource() == DeviceUid::Source::Stored);
    TEST_ASSERT_EQUAL_HEX16(a.getHash(), b.getHash());
    DeviceUid::forget();
}

void test_uid_given_by_the_sketch_comes_first()
{
    DeviceUid::save(0x52AAAAAAUL);
    TrackController ctrl(*bus);
    TEST_ASSERT_FALSE(ctrl.setUid(0x4007));        // Loc-ID range
    TEST_ASSERT_FALSE(ctrl.setUid(0xFFFFFFFFUL));
    TEST_ASSERT_TRUE(ctrl.setUid(0x52123456UL));
    TEST_ASSERT_TRUE(ctrl.begin());
    TEST_ASSERT_EQUAL_HEX32(0x52123456UL, ctrl.getUid());
    TEST_ASSERT_TRUE(ctrl.getUidSource() == DeviceUid::Source::User);
    TEST_ASSERT_EQUAL_HEX16(DeviceUid::hashOf(0x52123456UL), ctrl.getHash());
    uint32_t stored = 0;
    TEST_ASSERT_TRUE(DeviceUid::load(&stored));
    TEST_ASSERT_EQUAL_HEX32(0x52AAAAAAUL, stored); // not stored without store = true
    DeviceUid::forget();
}

void test_given_hash_is_kept_and_not_checked_at_begin()
{
    TrackController ctrl(*bus, 0xDF24);
    TEST_ASSERT_TRUE(ctrl.begin());
    TEST_ASSERT_EQUAL_HEX16(0xDF24, ctrl.getHash());
    TEST_ASSERT_EQUAL_INT(0, bus->countSent(0x18));
    TEST_ASSERT_TRUE(DeviceUid::isValid(ctrl.getUid())); // a UID all the same, for the pings
    DeviceUid::forget();
}

void test_collision_found_by_the_ping_at_begin()
{
    TrackController ctrl(*bus);
    TEST_ASSERT_TRUE(ctrl.setUid(0x52123456UL));
    const uint16_t first = DeviceUid::hashOf(0x52123456UL);
    static int pings;
    pings = 0;
    bus->onSend = [first](const CanFrame &f) {
        // The first ping is answered by an MS2 that already uses our hash.
        if (commandOf(f) == 0x18 && f.len == 0 && pings++ == 0)
            bus->rx.push_back(answer(0x18, {0x4D, 0x54, 0, 0, 0x03, 0x14, 0x00, 0x30}, first));
    };
    TEST_ASSERT_TRUE(ctrl.begin());
    TEST_ASSERT_TRUE(ctrl.getHash() != first);
    TEST_ASSERT_EQUAL_HEX16(0x0300, ctrl.getHash() & 0x0380);
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.getHashChanges());
    TEST_ASSERT_EQUAL_INT(2, pings); // the new hash is checked too
    TEST_ASSERT_EQUAL_HEX32(0x52123456UL, ctrl.getUid()); // the UID does not change
}

void test_collision_found_later_except_in_streams()
{
    TrackController ctrl(*bus, 0xDF24);
    TrackMessage m;

    // Config data stream answering one of our requests: hash of the
    // receiver (ours). Status data: packet number. No collision.
    CanFrame stream = answer(0x21, {0, 0, 0, 0, 0, 0}, 0xDF24);
    stream.id &= ~(1UL << 16);
    bus->rx.push_back(stream);
    bus->rx.push_back(answer(0x1D, {1, 2, 3, 4, 5, 6, 7, 8}, 0xDF24));
    TEST_ASSERT_TRUE(ctrl.receiveMessage(m));
    TEST_ASSERT_TRUE(ctrl.receiveMessage(m));
    TEST_ASSERT_EQUAL_HEX16(0xDF24, ctrl.getHash());

    // Any other command with our hash: another device uses it.
    bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x07, 0x01, 0x00}, 0xDF24));
    TEST_ASSERT_TRUE(ctrl.receiveMessage(m));
    TEST_ASSERT_TRUE(ctrl.getHash() != 0xDF24);
    TEST_ASSERT_EQUAL_HEX16(0x0300, ctrl.getHash() & 0x0380);
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.getHashChanges());
}

void test_new_hash_avoids_the_hashes_seen()
{
    TrackController ctrl(*bus, 0xDF24);
    TrackMessage m;

    // The hash that the first draw would give
    std::srand(1234);
    const uint16_t firstDraw = DeviceUid::shapeHash(static_cast<uint16_t>(random(0x10000L)));

    // Seen: an MS2 with that hash, a Gleisbox; not kept: a packet number
    // (0x1D), a CS1-shaped hash (bits 7..9 not 0b110)
    bus->rx.push_back(answer(0x18, {0x4D, 0x54, 0, 0, 0x03, 0x14, 0x00, 0x30}, firstDraw));
    bus->rx.push_back(answer(0x18, {0x47, 0x43, 0x3A, 0x6D, 0x01, 0x2F, 0x00, 0x11}, 0x4711));
    bus->rx.push_back(answer(0x1D, {1, 2, 3, 4, 5, 6, 7, 8}, 0x0301));
    bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x07, 0x01, 0x00}, 0x1234));
    for (int i = 0; i < 4; i++)
        TEST_ASSERT_TRUE(ctrl.receiveMessage(m));
    TEST_ASSERT_EQUAL_UINT8(2, ctrl.getSeenHashCount());
    TEST_ASSERT_TRUE(ctrl.isHashSeen(firstDraw));
    TEST_ASSERT_TRUE(ctrl.isHashSeen(0x4711));
    TEST_ASSERT_FALSE(ctrl.isHashSeen(0x0301));
    TEST_ASSERT_FALSE(ctrl.isHashSeen(0x1234));

    // Collision: the first draw is the hash of the MS2, a second one is made
    std::srand(1234);
    bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x07, 0x01, 0x00}, 0xDF24));
    TEST_ASSERT_TRUE(ctrl.receiveMessage(m));
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.getHashChanges());
    TEST_ASSERT_TRUE(ctrl.getHash() != 0xDF24);
    TEST_ASSERT_TRUE(ctrl.getHash() != firstDraw);
    TEST_ASSERT_TRUE(ctrl.getHash() != 0x4711);
    TEST_ASSERT_EQUAL_HEX16(0x0300, ctrl.getHash() & 0x0380);
    // Our old hash is now the hash of another device: kept, avoided later
    TEST_ASSERT_TRUE(ctrl.isHashSeen(0xDF24));
}

// ---------------------------------------------------------------- non-blocking requests

static int answers = 0, failures = 0;
static uint16_t lastSpeed = 0;
static void *lastContext = nullptr;
static void onSpeed(bool ok, const TrackMessage &answer, void *context)
{
    if (ok)
    {
        answers++;
        lastSpeed = TrackController::speedOf(answer);
    }
    else
        failures++;
    lastContext = context;
}

void test_request_returns_at_once_and_the_answer_comes_from_poll()
{
    answers = failures = 0;
    TrackController ctrl(*bus, 0xDF24, false, 500);
    int context = 0;
    const uint32_t start = g_millis;
    TEST_ASSERT_TRUE(ctrl.requestLocoSpeed(0x4007, onSpeed, &context));
    TEST_ASSERT_TRUE(g_millis - start < 10); // no waiting
    TEST_ASSERT_EQUAL_INT(1, bus->countSent(0x04));
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.pendingRequests());

    // The answer for another locomotive is not ours
    bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x08, 0x01, 0x00}));
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(0, answers);

    bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x07, 0x01, 0xF4}));
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, answers);
    TEST_ASSERT_EQUAL_UINT16(500, lastSpeed);
    TEST_ASSERT_TRUE(lastContext == &context);
    TEST_ASSERT_EQUAL_UINT8(0, ctrl.pendingRequests());

    // A second answer is not taken again
    bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x07, 0x00, 0x00}));
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, answers);
    TEST_ASSERT_EQUAL_INT(0, failures);
}

void test_request_without_answer_ends_after_its_timeout()
{
    answers = failures = 0;
    TrackController ctrl(*bus, 0xDF24, false, 500);
    TEST_ASSERT_TRUE(ctrl.requestLocoSpeed(0x4007, onSpeed));
    g_millis += 400; // (the clock also moves at each millis())
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(0, failures);
    g_millis += 100;
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, failures);
    TEST_ASSERT_EQUAL_UINT8(0, ctrl.pendingRequests());
}

void test_requests_are_limited_and_a_handler_can_send_another()
{
    answers = failures = 0;
    TrackController ctrl(*bus, 0xDF24, false, 500);
    for (uint8_t i = 0; i < RAILUINO_MAX_REQUESTS; i++)
        TEST_ASSERT_TRUE(ctrl.requestLocoSpeed(0x4000 + i, onSpeed));
    TEST_ASSERT_FALSE(ctrl.requestLocoSpeed(0x4100, onSpeed)); // all taken
    // Without a handler: sent, no request taken
    TEST_ASSERT_TRUE(ctrl.setLocoSpeedAsync(0x4100, 300));
    TEST_ASSERT_EQUAL_UINT8(RAILUINO_MAX_REQUESTS, ctrl.pendingRequests());
    ctrl.cancelRequests();
    TEST_ASSERT_EQUAL_UINT8(0, ctrl.pendingRequests());

    // A handler that asks the direction once it has the speed
    static TrackController *self;
    static int directions;
    self = &ctrl;
    directions = 0;
    TEST_ASSERT_TRUE(ctrl.requestLocoSpeed(0x4007, [](bool ok, const TrackMessage &, void *) {
        if (ok)
            self->requestLocoDirection(0x4007, [](bool ok2, const TrackMessage &a, void *) {
                if (ok2 && TrackController::directionOf(a) == 1)
                    directions++;
            });
    }));
    bus->rx.push_back(answer(0x04, {0, 0, 0x40, 0x07, 0x00, 0x64}));
    ctrl.poll();
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.pendingRequests());
    bus->rx.push_back(answer(0x05, {0, 0, 0x40, 0x07, 0x01}));
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, directions);
}

void test_request_config_reads_a_cv_without_blocking()
{
    TrackController ctrl(*bus, 0xDF24, false, 500);
    static int got;
    static uint8_t value;
    got = 0;
    value = 0;
    TEST_ASSERT_TRUE(ctrl.requestConfig(0x4007, 1, [](bool ok, const TrackMessage &a, void *) {
        if (ok && TrackController::cvOf(a, &value))
            got++;
    }));
    // 1 s later (a CV can take seconds): still waiting, no timeout
    g_millis += 1000;
    ctrl.poll();
    TEST_ASSERT_EQUAL_UINT8(1, ctrl.pendingRequests());
    bus->rx.push_back(answer(0x07, {0, 0, 0x40, 0x07, 0x00, 0x01, 0x2A}));
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, got);
    TEST_ASSERT_EQUAL_UINT8(42, value);
}

// ---------------------------------------------------------------- CS2 packets (13 bytes)

void test_cs2_packet_of_13_bytes()
{
    // Speed of loco 0x4007 asked by Railuino, hash 0xBB5C
    TrackMessage m = TrackMessage::make(0x04, 0x4007, 4);
    m.hash = 0xBB5C;
    uint8_t p[TrackMessage::CS2_PACKET];
    m.toCs2Packet(p);
    const uint8_t expected[13] = {0x00, 0x08, 0xBB, 0x5C, 0x04, 0x00, 0x00, 0x40, 0x07, 0, 0, 0, 0};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, p, 13);

    // Answer of a Gleisbox (response bit), read back
    const uint8_t answerPacket[13] = {0x00, 0x09, 0x47, 0x11, 0x06, 0x00, 0x00, 0x40, 0x07, 0x01, 0xF4, 0xAA, 0xBB};
    TrackMessage a;
    TEST_ASSERT_TRUE(a.fromCs2Packet(answerPacket, 13));
    TEST_ASSERT_EQUAL_HEX8(0x04, a.command);
    TEST_ASSERT_TRUE(a.response);
    TEST_ASSERT_EQUAL_HEX16(0x4711, a.hash);
    TEST_ASSERT_EQUAL_UINT8(6, a.length);
    TEST_ASSERT_EQUAL_HEX32(0x4007, a.uid());
    TEST_ASSERT_EQUAL_HEX8(0xF4, a.data[5]);

    // As the CS2: another size, or a length above 8, is dropped
    TEST_ASSERT_FALSE(a.fromCs2Packet(answerPacket, 12));
    uint8_t bad[13];
    memcpy(bad, answerPacket, 13);
    bad[4] = 9;
    TEST_ASSERT_FALSE(a.fromCs2Packet(bad, 13));
}

void test_forward_message_keeps_the_hash_of_its_sender()
{
    TrackController ctrl(*bus, 0xDF24);
    TrackMessage m = TrackMessage::make(0x04, 0x4007, 6);
    m.hash = 0x7337; // hash of Rocrail
    m.data[5] = 100;
    TEST_ASSERT_TRUE(ctrl.forwardMessage(m));
    TEST_ASSERT_EQUAL_HEX32(0x00087337UL, bus->sent.back().id);
    TEST_ASSERT_EQUAL_HEX16(0xDF24, ctrl.getHash()); // ours unchanged
}

void test_ping_is_answered_with_the_uid()
{
    TrackController ctrl(*bus);
    ctrl.setUid(0x52123456UL);
    TEST_ASSERT_TRUE(ctrl.begin());
    bus->sent.clear();

    CanFrame ping;
    ping.id = (0x18UL << 17) | 0x4711;
    ping.ext = true;
    ping.len = 0;
    bus->rx.push_back(ping);
    ctrl.poll();

    TEST_ASSERT_EQUAL_size_t(1, bus->sent.size());
    const CanFrame &f = bus->sent[0];
    TEST_ASSERT_EQUAL_HEX32((0x18UL << 17) | (1UL << 16) | ctrl.getHash(), f.id);
    TEST_ASSERT_EQUAL_UINT8(8, f.len);
    const uint8_t expected[8] = {0x52, 0x12, 0x34, 0x56, RAILUINO_VERSION_MAJOR, RAILUINO_VERSION_MINOR,
                                 0x52, 0x00};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, f.data, 8);

    // Ping answers of other devices, and setAnswerPing(false): no answer.
    bus->sent.clear();
    bus->rx.push_back(answer(0x18, {0x4D, 0x54, 0, 0, 0x03, 0x14, 0x00, 0x30}, 0x8B23));
    ctrl.poll();
    ctrl.setAnswerPing(false);
    bus->rx.push_back(ping);
    ctrl.poll();
    TEST_ASSERT_EQUAL_size_t(0, bus->sent.size());
}

void test_version_macros_agree()
{
    char text[16];
    snprintf(text, sizeof(text), "%d.%d.%d", RAILUINO_VERSION_MAJOR, RAILUINO_VERSION_MINOR,
             RAILUINO_VERSION_PATCH);
    TEST_ASSERT_EQUAL_STRING(RAILUINO_VERSION_STRING, text);
    TEST_ASSERT_EQUAL_INT(RAILUINO_VERSION_MAJOR * 10000 + RAILUINO_VERSION_MINOR * 100 + RAILUINO_VERSION_PATCH,
                          RAILUINO_VERSION);
    TEST_ASSERT_TRUE(RAILUINO_VERSION > 0x03B7); // above the last hand-written value (0.951)
}

void test_s88_bit_time()
{
    TrackReporterS88 s88(2);
    TEST_ASSERT_EQUAL_UINT16(100, s88.getBitTime()); // default, as before
    g_delayMicros = 0;
    s88.refresh();
    // Load sequence: 5 half periods; first bit: 2 quarters; then 31 bits of
    // a half period + 2 quarters
    TEST_ASSERT_EQUAL_UINT32(5 * 50 + 50 + 31 * 100, g_delayMicros);

    s88.setBitTime(300);
    TEST_ASSERT_EQUAL_UINT16(300, s88.getBitTime());
    g_delayMicros = 0;
    s88.refresh();
    TEST_ASSERT_EQUAL_UINT32(5 * 150 + 150 + 31 * 300, g_delayMicros);

    s88.setBitTime(5); // limits
    TEST_ASSERT_EQUAL_UINT16(20, s88.getBitTime());
    s88.setBitTime(60000);
    TEST_ASSERT_EQUAL_UINT16(1000, s88.getBitTime()); // as the Link S88
}

void test_s88_update_reads_one_module_per_call()
{
    TrackReporterS88 s88(3);
    // Former values: a complete blocking reading
    g_digitalReads = 0;
    s88.refresh();
    const uint8_t before0 = s88.getByte(0);

    // update(): 16 reads per call, true after the third module
    g_digitalReads = 1; // other values than refresh() gave
    TEST_ASSERT_FALSE(s88.update());
    TEST_ASSERT_EQUAL_INT(1 + 16, g_digitalReads);
    TEST_ASSERT_EQUAL_HEX8(before0, s88.getByte(0)); // former values kept meanwhile
    TEST_ASSERT_FALSE(s88.update());
    TEST_ASSERT_EQUAL_INT(1 + 32, g_digitalReads);
    TEST_ASSERT_TRUE(s88.update());
    TEST_ASSERT_EQUAL_INT(1 + 48, g_digitalReads);

    // New values: read #k gives 1 when (k + 1) % 3 == 0 (reads started at 1)
    for (uint16_t c = 1; c <= 48; c++)
        TEST_ASSERT_EQUAL_INT(((c - 1 + 1) % 3) == 0, s88.getValue(c));

    // The next call starts a new reading
    TEST_ASSERT_FALSE(s88.update());
    TEST_ASSERT_EQUAL_INT(1 + 64, g_digitalReads);

    // refresh() in between: update() starts over
    s88.refresh();
    g_digitalReads = 0;
    TEST_ASSERT_FALSE(s88.update());
    TEST_ASSERT_EQUAL_INT(16, g_digitalReads);

    TrackReporterS88 none(0);
    TEST_ASSERT_FALSE(none.update());
}

void test_set_loco_protocol_and_constants()
{
    TrackController ctrl(*bus, 0xDF24);
    bus->onSend = [](const CanFrame &f) { // the Gleisbox echoes the command
        CanFrame a = f;
        a.id |= 1UL << 16;
        bus->rx.push_back(a);
    };
    TEST_ASSERT_TRUE(ctrl.setLocoProtocol(0xC003, 4)); // DCC 3, long address, 126 steps
    const CanFrame &f = bus->sent.front();
    TEST_ASSERT_EQUAL_HEX8(0x00, commandOf(f));
    TEST_ASSERT_EQUAL_UINT8(6, f.len);
    const uint8_t expected[6] = {0x00, 0x00, 0xC0, 0x03, 0x05, 0x04};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, f.data, 6);
    TEST_ASSERT_TRUE(ctrl.LocDataProt(0xC003, 4)); // former name

    // Typed constants = former macros
    TEST_ASSERT_EQUAL_UINT8(ACC_STRAIGHT, Marklin::Acc::Straight);
    TEST_ASSERT_EQUAL_UINT8(ACC_ROUND, Marklin::Acc::Round);
    TEST_ASSERT_EQUAL_UINT8(ACC_YELLOW, Marklin::Acc::Yellow);
    TEST_ASSERT_EQUAL_UINT8(ACC_WHITE, Marklin::Acc::White);
    TEST_ASSERT_EQUAL_HEX16(ADDR_MFX, Marklin::Addr::MFX);
}

// ---------------------------------------------------------------- LinkS88
// Frames recorded on a real Link S88 60883 (UID 53388A8A, firmware 1.0).

static void l88Description0(uint8_t settings)
{
    bus->rx.push_back(answer(0x1D, {0x00, settings, 0, 0, 0, 0, 0x52, 0x8A}, 0x0301));
    bus->rx.push_back(answer(0x1D, {'6', '0', '8', '8', '3', 0, 0, 0}, 0x0302));
    bus->rx.push_back(answer(0x1D, {'L', 'i', 'n', 'k', ' ', 'S', '8', '8'}, 0x0303));
    bus->rx.push_back(answer(0x1D, {0, 0, 0, 0, 0, 0, 0, 0}, 0x0304));
    bus->rx.push_back(answer(0x1D, {0x53, 0x38, 0x8A, 0x8A, 0x00, 0x04}, 0xCF32));
}

static void l88Description1()
{
    bus->rx.push_back(answer(0x1D, {0x01, 0x01, 0x02, 0x00, 0, 0, 0, 0}, 0x0301));
    bus->rx.push_back(answer(0x1D, {0x41, 0x75, 0x73, 0x77, 0x65, 0x72, 0x74, 0x75}, 0x0302));
    bus->rx.push_back(answer(0x1D, {0x6E, 0x67, 0x20, 0x31, 0x20, 0x2D, 0x20, 0x31}, 0x0303));
    bus->rx.push_back(answer(0x1D, {0x36, 0x00, 0x45, 0x69, 0x6E, 0x7A, 0x65, 0x6C}, 0x0304));
    bus->rx.push_back(answer(0x1D, {0x6E, 0x00, 0x54, 0x61, 0x73, 0x74, 0x61, 0x74}, 0x0305));
    bus->rx.push_back(answer(0x1D, {0x75, 0x72, 0x6D, 0x61, 0x74, 0x72, 0x69, 0x78}, 0x0306));
    bus->rx.push_back(answer(0x1D, {0, 0, 0, 0, 0, 0, 0, 0}, 0x0307));
    bus->rx.push_back(answer(0x1D, {0x53, 0x38, 0x8A, 0x8A, 0x01, 0x07}, 0xCF32));
}

static void l88Description2() // "Zykluszeit Bus 1 (RJ45-1)" given as index 2
{
    bus->rx.push_back(answer(0x1D, {0x05, 0x02, 0x00, 0x0A, 0x03, 0xE8, 0x00, 0x64}, 0x0301));
    bus->rx.push_back(answer(0x1D, {0x5A, 0x79, 0x6B, 0x6C, 0x75, 0x73, 0x7A, 0x65}, 0x0302));
    bus->rx.push_back(answer(0x1D, {0x69, 0x74, 0x20, 0x42, 0x75, 0x73, 0x20, 0x31}, 0x0303));
    bus->rx.push_back(answer(0x1D, {0x20, 0x28, 0x52, 0x4A, 0x34, 0x35, 0x2D, 0x31}, 0x0304));
    bus->rx.push_back(answer(0x1D, {0x29, 0x00, 0x31, 0x30, 0x00, 0x31, 0x30, 0x30}, 0x0305));
    bus->rx.push_back(answer(0x1D, {0x30, 0x00, 0x6D, 0x73, 0x00, 0x00, 0x00, 0x00}, 0x0306));
    bus->rx.push_back(answer(0x1D, {0x53, 0x38, 0x8A, 0x8A, 0x02, 0x06}, 0xCF32));
}

static const CanFrame *lastSent(uint8_t cmd)
{
    for (size_t i = bus->sent.size(); i > 0; i--)
        if (commandOf(bus->sent[i - 1]) == cmd)
            return &bus->sent[i - 1];
    return nullptr;
}

static uint16_t g_contact;
static bool g_occupied;
static uint16_t g_duration;
static uint16_t g_device;
static int g_contacts;

static void onL88Contact(uint16_t device, uint16_t contact, bool occupied, uint16_t duration, void *)
{
    g_device = device;
    g_contact = contact;
    g_occupied = occupied;
    g_duration = duration;
    g_contacts++;
}

void test_link_s88_wakes_up_a_sleeping_l88()
{
    TrackController ctrl(*bus, 0xDF24);
    LinkS88 l88(ctrl);
    TEST_ASSERT_TRUE(l88.begin());
    ctrl.poll();
    // Search: empty bootloader query and ping
    TEST_ASSERT_EQUAL_INT(1, bus->countSent(0x1B));
    TEST_ASSERT_EQUAL_INT(1, bus->countSent(0x18));
    TEST_ASSERT_EQUAL_UINT8(0, lastSent(0x1B)->len);

    // Sleeping L88: it answers the bootloader query only
    bus->sent.clear();
    bus->rx.push_back(answer(0x1B, {0x53, 0x38, 0x8A, 0x8A, 0x00, 0x00, 0x00, 0x40}, 0xCF32));
    for (int i = 0; i < 10; i++)
    {
        ctrl.poll();
        g_millis += 10;
    }
    // 0x1B UID E4, 0x1B UID 11, system (response bit) UID 0C 00 8A, ping
    TEST_ASSERT_EQUAL_size_t(4, bus->sent.size());
    const uint8_t e4[5] = {0x53, 0x38, 0x8A, 0x8A, 0xE4};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(e4, bus->sent[0].data, 5);
    const uint8_t x11[5] = {0x53, 0x38, 0x8A, 0x8A, 0x11};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(x11, bus->sent[1].data, 5);
    TEST_ASSERT_EQUAL_HEX32(0x00010000UL | 0xDF24, bus->sent[2].id); // response bit set
    const uint8_t ident[7] = {0x53, 0x38, 0x8A, 0x8A, 0x0C, 0x00, 0x8A};
    TEST_ASSERT_EQUAL_UINT8(7, bus->sent[2].len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(ident, bus->sent[2].data, 7);
    TEST_ASSERT_EQUAL_HEX8(0x18, commandOf(bus->sent[3]));
    TEST_ASSERT_EQUAL_HEX16(0x8A, l88.identifier());
}

void test_link_s88_reads_its_settings_and_changes_one()
{
    TrackController ctrl(*bus, 0xDF24);
    LinkS88 l88(ctrl);
    l88.begin();
    ctrl.poll();

    // Awake L88: answers the ping
    bus->rx.push_back(answer(0x18, {0x53, 0x38, 0x8A, 0x8A, 0x01, 0x00, 0x00, 0x40}, 0xCF32));
    ctrl.poll();
    TEST_ASSERT_TRUE(l88.present());
    TEST_ASSERT_EQUAL_HEX32(0x53388A8AUL, l88.uid());
    TEST_ASSERT_EQUAL_UINT8(1, l88.versionMajor());

    // Nothing asked before SETTLE_MS: the L88 may have just been powered
    ctrl.poll();
    TEST_ASSERT_TRUE(lastSent(0x1D) == nullptr);
    g_millis += LinkS88::SETTLE_MS;

    // Asks description 0 (UID + index 0)
    ctrl.poll();
    const CanFrame *ask = lastSent(0x1D);
    TEST_ASSERT_TRUE(ask != nullptr);
    const uint8_t ask0[5] = {0x53, 0x38, 0x8A, 0x8A, 0x00};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(ask0, ask->data, 5);

    // Each description is read twice (verify): kept when both copies match
    l88Description0(2); // 2 settings instead of 12, to keep the test short
    ctrl.poll();
    TEST_ASSERT_EQUAL_HEX8(0, lastSent(0x1D)->data[4]); // the second copy
    TEST_ASSERT_EQUAL_UINT32(0, l88.serialNumber());
    l88Description0(2);
    ctrl.poll();
    TEST_ASSERT_EQUAL_UINT32(0x528A, l88.serialNumber());
    TEST_ASSERT_EQUAL_STRING("60883", l88.article());
    TEST_ASSERT_EQUAL_HEX8(1, lastSent(0x1D)->data[4]); // then description 1

    l88Description1();
    ctrl.poll();
    l88Description1();
    ctrl.poll();
    l88Description2();
    ctrl.poll();
    l88Description2();
    ctrl.poll();
    TEST_ASSERT_TRUE(l88.described());
    TEST_ASSERT_EQUAL_UINT8(2, l88.channelCount());

    const LinkS88::Channel *mode = l88.findChannel(LinkS88::INPUT_MODE);
    TEST_ASSERT_TRUE(mode != nullptr);
    TEST_ASSERT_EQUAL_UINT8(1, mode->type);
    TEST_ASSERT_EQUAL_UINT16(1, mode->high);
    TEST_ASSERT_EQUAL_STRING("Auswertung 1 - 16", mode->label);
    TEST_ASSERT_EQUAL_STRING("Einzeln", mode->choice[0]);
    TEST_ASSERT_EQUAL_STRING("Tastaturmatrix", mode->choice[1]);

    const LinkS88::Channel *cycle = l88.findChannel(LinkS88::BUS1_CYCLE);
    TEST_ASSERT_TRUE(cycle != nullptr);
    TEST_ASSERT_EQUAL_UINT16(10, cycle->low);
    TEST_ASSERT_EQUAL_UINT16(1000, cycle->high);
    TEST_ASSERT_EQUAL_UINT16(100, cycle->value);
    TEST_ASSERT_EQUAL_STRING("Zykluszeit Bus 1 (RJ45-1)", cycle->label);
    TEST_ASSERT_EQUAL_STRING("ms", cycle->unit);

    // Out of the described limits: refused, nothing sent
    bus->sent.clear();
    TEST_ASSERT_FALSE(l88.setChannel(LinkS88::BUS1_CYCLE, 2000));
    TEST_ASSERT_EQUAL_size_t(0, bus->sent.size());

    // Cycle of bus 1 = 50 ms: system UID 0B 05 00 32, accepted
    TEST_ASSERT_TRUE(l88.setChannel(LinkS88::BUS1_CYCLE, 50));
    const uint8_t set[8] = {0x53, 0x38, 0x8A, 0x8A, 0x0B, 0x05, 0x00, 0x32};
    TEST_ASSERT_EQUAL_UINT8(8, bus->sent[0].len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(set, bus->sent[0].data, 8);
    TEST_ASSERT_EQUAL_INT(-1, l88.channelResult(LinkS88::BUS1_CYCLE));
    bus->rx.push_back(answer(0x00, {0x53, 0x38, 0x8A, 0x8A, 0x0B, 0x05, 0x01}, 0xCF32));
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, l88.channelResult(LinkS88::BUS1_CYCLE));
    TEST_ASSERT_EQUAL_UINT16(50, l88.findChannel(LinkS88::BUS1_CYCLE)->value);
}

// What was seen on the bench, just after the L88 was plugged in again:
// late duplicate answers, packets of one frame shifted by one byte.
void test_link_s88_rejects_damaged_or_mixed_descriptions()
{
    TrackController ctrl(*bus, 0xDF24);
    LinkS88 l88(ctrl);
    l88.begin();
    ctrl.poll();
    bus->rx.push_back(answer(0x18, {0x53, 0x38, 0x8A, 0x8A, 0x01, 0x00, 0x00, 0x40}, 0xCF32));
    ctrl.poll();
    g_millis += LinkS88::SETTLE_MS;
    ctrl.poll(); // asks description 0
    l88Description0(1);
    ctrl.poll();
    l88Description0(1);
    ctrl.poll(); // description 0 kept, asks description 1

    // A late copy of description 0 arrives first: its end frame (index 0)
    // makes its packets forgotten
    l88Description0(1);
    ctrl.poll();
    TEST_ASSERT_EQUAL_UINT8(0, l88.channelCount());

    // Description 1 with packet 3 shifted by one byte ("g 1 - 16" -> "6ng 1 - 1")
    bus->rx.push_back(answer(0x1D, {0x01, 0x01, 0x02, 0x00, 0, 0, 0, 0}, 0x0301));
    bus->rx.push_back(answer(0x1D, {0x41, 0x75, 0x73, 0x77, 0x65, 0x72, 0x74, 0x75}, 0x0302));
    bus->rx.push_back(answer(0x1D, {0x31, 0x6E, 0x67, 0x20, 0x31, 0x20, 0x2D, 0x20}, 0x0303));
    bus->rx.push_back(answer(0x1D, {0x36, 0x00, 0x45, 0x69, 0x6E, 0x7A, 0x65, 0x6C}, 0x0304));
    bus->rx.push_back(answer(0x1D, {0x6E, 0x00, 0x54, 0x61, 0x73, 0x74, 0x61, 0x74}, 0x0305));
    bus->rx.push_back(answer(0x1D, {0x75, 0x72, 0x6D, 0x61, 0x74, 0x72, 0x69, 0x78}, 0x0306));
    bus->rx.push_back(answer(0x1D, {0, 0, 0, 0, 0, 0, 0, 0}, 0x0307));
    bus->rx.push_back(answer(0x1D, {0x53, 0x38, 0x8A, 0x8A, 0x01, 0x07}, 0xCF32));
    ctrl.poll();
    // Then a right copy: different from the damaged one, not kept yet
    l88Description1();
    ctrl.poll();
    TEST_ASSERT_FALSE(l88.described());

    // A packet missing (packet 5): not kept either
    bus->rx.push_back(answer(0x1D, {0x01, 0x01, 0x02, 0x00, 0, 0, 0, 0}, 0x0301));
    bus->rx.push_back(answer(0x1D, {0x41, 0x75, 0x73, 0x77, 0x65, 0x72, 0x74, 0x75}, 0x0302));
    bus->rx.push_back(answer(0x1D, {0x6E, 0x67, 0x20, 0x31, 0x20, 0x2D, 0x20, 0x31}, 0x0303));
    bus->rx.push_back(answer(0x1D, {0x36, 0x00, 0x45, 0x69, 0x6E, 0x7A, 0x65, 0x6C}, 0x0304));
    bus->rx.push_back(answer(0x1D, {0x75, 0x72, 0x6D, 0x61, 0x74, 0x72, 0x69, 0x78}, 0x0306));
    bus->rx.push_back(answer(0x1D, {0, 0, 0, 0, 0, 0, 0, 0}, 0x0307));
    bus->rx.push_back(answer(0x1D, {0x53, 0x38, 0x8A, 0x8A, 0x01, 0x07}, 0xCF32));
    ctrl.poll();
    TEST_ASSERT_FALSE(l88.described());

    // Packets out of order, same content as the right copy: kept
    bus->rx.push_back(answer(0x1D, {0, 0, 0, 0, 0, 0, 0, 0}, 0x0307));
    bus->rx.push_back(answer(0x1D, {0x6E, 0x67, 0x20, 0x31, 0x20, 0x2D, 0x20, 0x31}, 0x0303));
    bus->rx.push_back(answer(0x1D, {0x01, 0x01, 0x02, 0x00, 0, 0, 0, 0}, 0x0301));
    bus->rx.push_back(answer(0x1D, {0x41, 0x75, 0x73, 0x77, 0x65, 0x72, 0x74, 0x75}, 0x0302));
    bus->rx.push_back(answer(0x1D, {0x36, 0x00, 0x45, 0x69, 0x6E, 0x7A, 0x65, 0x6C}, 0x0304));
    bus->rx.push_back(answer(0x1D, {0x6E, 0x00, 0x54, 0x61, 0x73, 0x74, 0x61, 0x74}, 0x0305));
    bus->rx.push_back(answer(0x1D, {0x75, 0x72, 0x6D, 0x61, 0x74, 0x72, 0x69, 0x78}, 0x0306));
    bus->rx.push_back(answer(0x1D, {0x53, 0x38, 0x8A, 0x8A, 0x01, 0x07}, 0xCF32));
    ctrl.poll();
    TEST_ASSERT_TRUE(l88.described());
    const LinkS88::Channel *mode = l88.findChannel(LinkS88::INPUT_MODE);
    TEST_ASSERT_TRUE(mode != nullptr);
    TEST_ASSERT_EQUAL_STRING("Auswertung 1 - 16", mode->label);
}

void test_link_s88_contacts_and_absence()
{
    TrackController ctrl(*bus, 0xDF24);
    LinkS88 l88(ctrl);
    l88.setAutoDescribe(false);
    l88.begin();
    l88.onContact(onL88Contact);
    g_contacts = 0;
    bus->rx.push_back(answer(0x18, {0x53, 0x38, 0x8A, 0x8A, 0x01, 0x00, 0x00, 0x40}, 0xCF32));
    ctrl.poll();

    // Bus 1, module 1, contact 1 occupied, free for 239.2 s before
    bus->rx.push_back(answer(0x11, {0x00, 0x8A, 0x03, 0xE9, 0x00, 0x01, 0x5D, 0x70}, 0xCF32));
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, g_contacts);
    TEST_ASSERT_EQUAL_HEX16(0x8A, g_device);
    TEST_ASSERT_EQUAL_UINT16(1001, g_contact);
    TEST_ASSERT_TRUE(g_occupied);
    TEST_ASSERT_EQUAL_UINT16(23920, g_duration);
    TEST_ASSERT_EQUAL_UINT8(1, LinkS88::busOf(1001));
    TEST_ASSERT_EQUAL_UINT8(2, LinkS88::moduleOf(1017));
    TEST_ASSERT_EQUAL_UINT8(1, LinkS88::inputOf(1017));
    TEST_ASSERT_EQUAL_UINT8(0, LinkS88::busOf(3));
    TEST_ASSERT_EQUAL_UINT8(3, LinkS88::inputOf(3));

    // Event of another device (S88 gateway 0x0011): ignored
    bus->rx.push_back(answer(0x11, {0x00, 0x11, 0x00, 0x01, 0x00, 0x01, 0xFF, 0xFF}, 0x1B42));
    ctrl.poll();
    TEST_ASSERT_EQUAL_INT(1, g_contacts);

    // No answer to the pings for more than 3 periods: absent
    g_millis += 31000;
    ctrl.poll();
    g_millis += 1000;
    ctrl.poll();
    TEST_ASSERT_FALSE(l88.present());
    TEST_ASSERT_FALSE(l88.setChannel(LinkS88::BUS1_LENGTH, 1));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_constructors_take_the_hash_first);
    RUN_TEST(test_without_driver_on_native_begin_fails);
    RUN_TEST(test_begin_passes_pins_to_the_driver);
    RUN_TEST(test_begin_reports_a_driver_error);
    RUN_TEST(test_frames_are_encoded_as_marklin_ids);
    RUN_TEST(test_standard_frames_are_ignored);
    RUN_TEST(test_answer_for_another_loco_is_ignored);
    RUN_TEST(test_answer_must_match_function_cv_and_length);
    RUN_TEST(test_system_sub_command_must_match);
    RUN_TEST(test_ms2_ping_between_request_and_answer);
    RUN_TEST(test_timeout_across_millis_wrap_around);
    RUN_TEST(test_send_error_returns_false);
    RUN_TEST(test_get_version_reads_the_gleisbox);
    RUN_TEST(test_begin_sends_the_wake_up_once_without_waiting);
    RUN_TEST(test_track_message_print_parse_round_trip);
    RUN_TEST(test_accessory_returns_the_real_result);
    RUN_TEST(test_async_accessory_switches_off_in_poll);
    RUN_TEST(test_async_accessory_switched_again_turns_previous_coil_off);
    RUN_TEST(test_switch_off_is_retried_then_given_up);
    RUN_TEST(test_accessory_command_line_reads_the_power);
    RUN_TEST(test_s88_with_32_modules);
    RUN_TEST(test_message_builder_and_uid);
    RUN_TEST(test_poll_passes_ms2_commands_to_the_handler);
    RUN_TEST(test_messages_received_while_waiting_are_not_lost);
    RUN_TEST(test_log_goes_to_the_chosen_output);
    RUN_TEST(test_direction_enum);
    RUN_TEST(test_command_parser);
    RUN_TEST(test_command_parser_reports_no_answer);
    RUN_TEST(test_mfx_observer_learns_from_the_ms2);
    RUN_TEST(test_mfx_assign_seeds_the_table);
    RUN_TEST(test_mfx_observer_ignores_discovery_and_verify_sid_0);
    RUN_TEST(test_mfx_master_discovery_bind_verify);
    RUN_TEST(test_mfx_master_gives_up_after_3_tries);
    RUN_TEST(test_mfx_master_checks_known_locos_without_bind);
    RUN_TEST(test_mfx_master_reregistration_cuts_power);
    RUN_TEST(test_set_power_no_longer_sends_the_mfx_counter);
    RUN_TEST(test_bind_answer_for_another_uid_is_ignored);
    RUN_TEST(test_mfx_list_is_sorted_by_sid);
    RUN_TEST(test_read_config_refused_at_once);
    RUN_TEST(test_config_cv_number_and_index);
    RUN_TEST(test_write_config_main_track_and_result);
    RUN_TEST(test_hash_of_uid_matches_real_devices);
    RUN_TEST(test_uid_validity);
    RUN_TEST(test_begin_makes_stores_and_reuses_the_uid);
    RUN_TEST(test_uid_given_by_the_sketch_comes_first);
    RUN_TEST(test_given_hash_is_kept_and_not_checked_at_begin);
    RUN_TEST(test_collision_found_by_the_ping_at_begin);
    RUN_TEST(test_collision_found_later_except_in_streams);
    RUN_TEST(test_new_hash_avoids_the_hashes_seen);
    RUN_TEST(test_request_returns_at_once_and_the_answer_comes_from_poll);
    RUN_TEST(test_request_without_answer_ends_after_its_timeout);
    RUN_TEST(test_requests_are_limited_and_a_handler_can_send_another);
    RUN_TEST(test_request_config_reads_a_cv_without_blocking);
    RUN_TEST(test_cs2_packet_of_13_bytes);
    RUN_TEST(test_forward_message_keeps_the_hash_of_its_sender);
    RUN_TEST(test_ping_is_answered_with_the_uid);
    RUN_TEST(test_version_macros_agree);
    RUN_TEST(test_s88_bit_time);
    RUN_TEST(test_s88_update_reads_one_module_per_call);
    RUN_TEST(test_set_loco_protocol_and_constants);
    RUN_TEST(test_link_s88_wakes_up_a_sleeping_l88);
    RUN_TEST(test_link_s88_reads_its_settings_and_changes_one);
    RUN_TEST(test_link_s88_rejects_damaged_or_mixed_descriptions);
    RUN_TEST(test_link_s88_contacts_and_absence);
    return UNITY_END();
}
