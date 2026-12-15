// Captures from our own `authors_first_dimstal_unit` unit (docs/devices.md), see own_captures.md and
// docs/UART-TESTS.md.
//
// Group data queries sent with the raw_query test action, replies logged by ESPHome's uart debug. The unit
// was off, then switched to heat at 30 C with the room at 21 C and polled every 3 s for 12 minutes
// (2026-12-10). Frames are as received, header to checksum. The follow me tests say how they were taken.

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <utility>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::own_captures {

static ParseResult parse(const char *hex, State &state) {
  std::vector<uint8_t> frame = from_hex(hex);
  Capabilities capabilities;
  return parse_frame(frame.data(), frame.size(), state, capabilities);
}

// Group 5 answered in the 21-byte layout midea-lan calls diagnostic (C-09): header c1 21 01 45, the
// message id last. Off: no fan, no compressor. Byte 4 (humidity) is 0, this unit has no sensor.
// Bytes 14 and 15 (53 0e) read as 3667 compressor hours in midea-lan's model. Unverified: bytes 4 to 14
// of this reply equal the group 4 power reply byte for byte.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, GroupFiveOff) {
  State state;
  ParseResult result = parse("aa20ac00000000000203c12101450042fa2f000000000000530e00be8700c37fb4", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.outdoor_fan_target_speed, 0);
  EXPECT_EQ(state.compressor_current_runtime, 0);
  EXPECT_EQ(state.compressor_cumulative_hours, 3667);
  EXPECT_EQ(state.defrost_phase, DEFROST_PHASE_INACTIVE);
  EXPECT_FALSE(state.defrost);
  EXPECT_EQ(state.indoor_humidity, 0);
}

// About 10 s after switching to heat, byte 8 jumped from 0 to 100 (800 RPM) in one step and stayed there
// for the 12 minutes, while group 3 byte 10 ramped 15, 96, 99 (see GroupThree). A value that is there at
// once and does not move is the target, as midea-lan names it (C-09).
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, GroupFiveHeating) {
  State state;
  ParseResult result = parse("aa20ac00000000000203c1210145005efa2f640000000000530e00be8700ce3573", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.outdoor_fan_target_speed, 800);
  EXPECT_EQ(state.compressor_current_runtime, 0);
  EXPECT_EQ(state.compressor_cumulative_hours, 3667);
  EXPECT_FALSE(state.defrost);
}

// Byte 13 counted up by one about every 64 s while heating, as midea-lan's compressor runtime in 64 s
// steps: 10 after about 11 minutes.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, GroupFiveRuntime) {
  State state;
  ParseResult result = parse("aa20ac00000000000203c1210145005afb2f64000000000a530e00be870041d658", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(state.outdoor_fan_target_speed, 800);
  EXPECT_EQ(state.compressor_current_runtime, 640);
}

// Group 3 answered with a plain 03 as its group byte. Byte 10 is the outdoor fan speed it is running at:
// 0 while off, then 15, 96 and 99 (120, 768, 792 RPM) as the fan spun up, and 99 for the rest of the run,
// just below the target of 100 in group 5.
struct GroupThreeCase {
  const char *name;
  const char *frame;
  uint16_t actual_speed;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const GroupThreeCase &c, std::ostream *os) { *os << c.name; }

class OwnCapturesAuthorsFirstDimstalUnitGroupThreeTest : public ::testing::TestWithParam<GroupThreeCase> {};

TEST_P(OwnCapturesAuthorsFirstDimstalUnitGroupThreeTest, Decodes) {
  const GroupThreeCase &c = GetParam();
  State state;
  ParseResult result = parse(c.frame, state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_3);
  EXPECT_EQ(state.outdoor_fan_actual_speed, c.actual_speed);
}

INSTANTIATE_TEST_SUITE_P(
    FanRamp, OwnCapturesAuthorsFirstDimstalUnitGroupThreeTest,
    ::testing::Values(
        GroupThreeCase{"off", "aa20ac00000000000203c1210103000000000000000000ad000000000000c49a3e", 0},
        GroupThreeCase{"starting, 11 s", "aa20ac00000000000203c12101030000000000080f0072a8b30000000000cd4454", 120},
        GroupThreeCase{"ramping, 19 s", "aa20ac00000000000203c1210103000000000008600072b2b30041000000d54ca8", 768},
        GroupThreeCase{"running, 28 s", "aa20ac00000000000203c1210103000000000008630072b1b30041000000decf1a", 792}));

// Capabilities, asked for with b5 01 11 (MideaUART at boot) and b5 01 00 (msmart-ng, midea-lan), each
// with a message id; the unit sent the same first reply to both (C-18). It ends with 01: more to come,
// fetched with b5 01 01 00. 2026-12-10, unit off.
static Capabilities parse_capabilities_replies() {
  State state;
  Capabilities capabilities;
  for (const char *hex : {"aa3dac00000000000203b50a12020101180001001402010115020101160201001a020101100201011f020100"
                          "250207203c203c203c00400001000100c83a",
                          "aa2fac00000000000203b5081e0201011302010122020100190201003900010142000101090001010a00010100"
                          "008bc8"}) {
    std::vector<uint8_t> frame = from_hex(hex);
    ParseResult result = parse_frame(frame.data(), frame.size(), state, capabilities);
    EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
    EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_CAPABILITIES);
  }
  return capabilities;
}

// Which ids the unit reported: those it says it lacks can be told from those it does not mention (D-023).
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, ReportedCapabilities) {
  Capabilities c = parse_capabilities_replies();
  EXPECT_EQ(c.reported_count, 18);
  for (uint16_t id : {0x0212, 0x0018, 0x0214, 0x0215, 0x0216, 0x021A, 0x0210, 0x021F, 0x0225,   // first page
                      0x0040, 0x021E, 0x0213, 0x0222, 0x0219, 0x0039, 0x0042, 0x0009, 0x000A})  // second page
    EXPECT_TRUE(c.reported(id)) << id;
  // Reported, and not offered: target humidity, aux electric heat
  EXPECT_FALSE(c.humidity());
  EXPECT_FALSE(c.aux_electric_heat);
  // Not mentioned
  EXPECT_FALSE(c.reported(0x0217));
  EXPECT_FALSE(c.reported(0x004B));
}

TEST(OwnCapturesAuthorsFirstDimstalUnitTest, Capabilities) {
  Capabilities c = parse_capabilities_replies();
  EXPECT_FALSE(c.additional_capabilities);  // the second reply ends with 00

  // 0x0214 = 1
  EXPECT_TRUE(c.cool_mode);
  EXPECT_TRUE(c.heat_mode);
  EXPECT_TRUE(c.dry_mode);
  EXPECT_TRUE(c.auto_mode);
  EXPECT_FALSE(c.aux_electric_heat);  // 0x0219 = 0
  // 0x0210 = 1: every fan speed, as the unit's silent and turbo fan modes show
  EXPECT_TRUE(c.fan_custom);
  EXPECT_TRUE(c.fan_silent);
  // 0x0215 = 1, 0x0009 and 0x000A
  EXPECT_TRUE(c.swing_vertical);
  EXPECT_TRUE(c.swing_horizontal);
  EXPECT_TRUE(c.swing_vertical_angle);
  EXPECT_TRUE(c.swing_horizontal_angle);
  // 0x0212, 0x021A, 0x0213
  EXPECT_TRUE(c.eco);
  EXPECT_TRUE(c.turbo_cool);
  EXPECT_TRUE(c.turbo_heat);
  EXPECT_TRUE(c.freeze_protection);
  // 0x021E, 0x0039, 0x0042 = 1; 0x0018 = 0
  EXPECT_TRUE(c.anion);
  EXPECT_TRUE(c.self_clean);
  EXPECT_TRUE(c.breeze_away);
  EXPECT_FALSE(c.breezeless);
  EXPECT_TRUE(c.fahrenheit);  // 0x0222 = 0: the unit can switch to Fahrenheit
  // Not supported: no energy monitoring (0x0216 = 0), no humidity (0x021F = 0), no iECO (no 0x00E3)
  EXPECT_FALSE(c.energy_stats);
  EXPECT_FALSE(c.humidity());
  EXPECT_FALSE(c.ieco_cool());
  EXPECT_FALSE(c.ieco_heat());
  // 0x0225: 16 to 30 C in every mode
  EXPECT_FLOAT_EQ(c.cool_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.cool_max_temperature, 30.0f);
  EXPECT_FLOAT_EQ(c.auto_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.auto_max_temperature, 30.0f);
  EXPECT_FLOAT_EQ(c.heat_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.heat_max_temperature, 30.0f);
}

// Follow me, sent the official way (C-22), 2026-12-10, unit in heat at 21 C with the room at 24.5 C. Set
// state with the follow me flag (byte 8 bit 7), then the state query with the temperature. The set state
// reply (frame type 02) still shows follow me off, as fabcoded saw from the stick and the wall controller.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, FollowMeFlagAlone) {
  State state;
  ParseResult result = parse("aa23ac00000000000202c00185667f7f000000000063410900950000000000000000b28f", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_FALSE(state.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 24.5f);
}

// The temperature as we send it: the state query with byte 4 = 1 and byte 5 = 28 C (0x6a). The unit
// accepted it from the raw_query test action, which adds the message id and CRC.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, FollowMeCommand) {
  SetFollowMeTemperatureCommand command;
  command.temperature = 28.0f;
  EXPECT_EQ(slice(command.to_frame(1), 10, -3), from_hex("418100ff016a000200000000000000000000000003"));
}

// The next state reply, within 1 s: follow me active, the indoor temperature is the one sent. Byte 9 stays
// 0 (C-23: the Bosch Climate 7000i sets its bit 7 with follow me, this unit does not). 41 21 00 ff 01 T
// (MideaUART) and 41 23 00 ff 01 T (msmart-ng) gave the same, with 29 and 30 C.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, FollowMeActive) {
  const char *hex = "aa23ac00000000000203c00185667f7f00008000006a42090010000000000000008913a1";
  State state;
  ParseResult result = parse(hex, state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_TRUE(state.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 28.0f);
  EXPECT_EQ(from_hex(hex)[10 + 9], 0x00);
}

// 41 21 00 ff 01 T alone, without the set state flag, as MideaUART sends it: follow me active at 28 C within
// 1 s, as on the Bosch Climate 7000i, but byte 9 stays 0 where the Bosch set its bit 7 (C-23).
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, FollowMeWithoutFlag) {
  const char *hex = "aa23ac00000000000203c00185667f7f00008000006a40090000000000000000003c749f";
  State state;
  ParseResult result = parse(hex, state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_TRUE(state.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 28.0f);
  EXPECT_EQ(from_hex(hex)[10 + 9], 0x00);
}

// Set state without the flag ends follow me: its reply shows it off at once but still the temperature
// sent; the next state reply, about 1 s later, the unit's own sensor.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, FollowMeOff) {
  State state;
  parse("aa23ac00000000000202c00185667f7f00000000006a43090090000000000000000086b7", state);
  EXPECT_FALSE(state.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 28.0f);
  parse("aa23ac00000000000203c00185667f7f0000000000634309009500000000000000a95144", state);
  EXPECT_FALSE(state.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 24.5f);
}

// A mode change ends follow me too, as fabcoded saw from the stick: follow me active at 29 C, then set state
// switching heat to auto with the flag still set. The reply shows auto with follow me off; the next state
// reply, 1 s later, the unit's own sensor. No temperature was sent after the change.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, FollowMeModeChange) {
  State state;
  parse("aa23ac00000000000202c00125657f7f00000000006c4009003000000000000000000ef1", state);
  EXPECT_EQ(state.operational_mode, 1);  // auto
  EXPECT_FALSE(state.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 29.0f);
  parse("aa23ac00000000000203c00125657f7f000000000063400900380000000000000042b20b", state);
  EXPECT_FALSE(state.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 24.8f);  // byte 15 adds the tenths
}

// The network status ESPHome's midea component (MideaUART) sent every 2 minutes during the C-09 run: 20 data
// bytes, then a CRC-8 (fe). The unit does not answer it and shows the Wi-Fi symbol. We send it without the
// CRC-8, as the original Midea module does (C-21). Bytes 9 to 11 are 00 (cloud connected, no local client)
// where we send 01 01 01; the symbol shows either way.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, NetworkStatus) {
  std::vector<uint8_t> frame = from_hex("aa1facb300000000020d01010415b2a8c0ff000000000000000000000000fe41");
  EXPECT_EQ(validate_frame(frame.data(), frame.size(), DeviceType::DEVICE_TYPE_AIR_CONDITIONER),
            FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(frame[9], 0x0D);
  EXPECT_EQ(reference_crc8(frame.data() + 10, 20), 0xFE);

  NetworkStatusCommand command;
  command.ip = {192, 168, 178, 21};
  Frame sent = command.to_frame();
  std::vector<uint8_t> expected(frame.begin() + 10, frame.end() - 2);
  expected[9] = expected[10] = expected[11] = 0x01;  // our cloud, LAN and connection bytes
  EXPECT_EQ(slice(sent, 10, -1), expected);
}

// C-10: the state query in the original Wi-Fi module's form, 41 81 00 ff and 16 zeros, sent by the
// dongle with message id e3 (2026-12-11). The unit answered with its full state, as it does for msmart-ng's
// form: heat at 21 C, the room at 21 C.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, GetStateModuleForm) {
  EXPECT_EQ(slice(GetStateCommand{}.to_frame(0xE3), 10, -1), from_hex("418100ff00000000000000000000000000000000e3fe"));
  State state;
  ParseResult result = parse("aa23ac00000000000203c00185667f7f00008000005c4109005000000000000000e31415", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(state.power_on);
  EXPECT_EQ(state.operational_mode, 4);
  EXPECT_FLOAT_EQ(state.target_temperature, 21.0f);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 21.0f);
}

// C-13: a timer survives set state without the timer flag (2026-12-11, heat at 20 C). An off timer of 60
// minutes, set with the flag; then set state without the flag, bytes 4 to 6 as 7f 7f 00 (msmart-ng) and
// 00 00 00 (midea-lan), each changing the target by half a degree. The unit took both targets and kept the
// timer, counting down. Then cancelled with the flag and 7f 7f ff, as Midea's Wi-Fi module sends it.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, TimerSurvivesSetState) {
  State state;
  // The reply to the timer: 60 minutes left
  parse("aa23ac00000000000202c00184667f830000800000583308009000000000000000005f7e", state);
  EXPECT_EQ(state.power_on_timer, 0);
  EXPECT_EQ(state.power_off_timer, 60);
  // The reply to set state with 7f 7f 00: 20.5 C, the timer still there
  parse("aa23ac00000000000202c00194667f8301008000005833080080000000000000000026b6", state);
  EXPECT_FLOAT_EQ(state.target_temperature, 20.5f);
  EXPECT_EQ(state.power_off_timer, 59);
  // After set state with 00 00 00: 20 C, the timer still there
  parse("aa23ac00000000000203c00184667f83010080000058330800800000000000000088c99a", state);
  EXPECT_FLOAT_EQ(state.target_temperature, 20.0f);
  EXPECT_EQ(state.power_off_timer, 59);
  // The next state after the cancel: no timer
  parse("aa23ac00000000000203c00184667f7f000080000058330800800000000000000089ee79", state);
  EXPECT_EQ(state.power_off_timer, 0);
}

// C-11, C-15 and C-18: the queries as Midea's own Wi-Fi module and its 2024 plugin send them, header to
// checksum (2026-12-11, sent with raw_frame). The capabilities queries have no message id. Both units
// answered them as they answer the other forms (authors_first_dimstal_unit with its two pages, authors_comfee_unit with
// its one), and answered the group queries, echoing the message id. authors_first_dimstal_unit answered 10 of 12 more
// group queries; the other two collided with the dongle's own state poll on the UART.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, QueriesModuleForm) {
  EXPECT_EQ(to_hex(to_vector(GetCapabilitiesCommand{}.to_frame())), "aa0eac00000000000303b501004d3d");
  EXPECT_EQ(to_hex(to_vector(GetCapabilitiesCommand{true}.to_frame())), "aa0fac00000000000303b50101012166");
  EXPECT_EQ(to_hex(to_vector(GetGroupDataCommand{4}.to_frame(0x5A))),
            "aa20ac0000000000000341210144000000000000000000000000000000005acd63");

  // The reply to group 4 with message id 12
  State state;
  ParseResult result = parse("aa20ac00000000000203c121014400460d306400000000125b000000000012bbe7", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_4);
}

// C-25: the reply to the long appliance info query (frame type 0xA0, 20 zero bytes), 2026-12-11: device type
// 0xAC, sub type 0x0008. The short query (no payload) got no answer. midea-lan's 0x03 "state report" queries
// got a short frame of type 0x00, with no state.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, ApplianceInfo) {
  std::vector<uint8_t> frame =
      from_hex("aa27ac000000000002a000ac08001600000000000000000000000000000000000000000000fde3e1");
  ApplianceInfo info;
  ASSERT_TRUE(parse_appliance_info(frame.data(), frame.size(), info));
  EXPECT_EQ(info.device_type, 0xAC);
  EXPECT_EQ(info.subtype, 0x0008);
}

// C-01: the same temperatures with the display in Celsius and in Fahrenheit, 2026-12-11. Byte 10 has the
// Fahrenheit bit in the second frame only; bytes 11, 12 and 15 stay Celsius with tenths.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, TemperaturesInFahrenheit) {
  for (const char *hex : {"aa23ac00000000000203c00184667f7f00008000005b3308008500000000000000fb5c91",
                          "aa23ac00000000000202c00184667f7f00008000045b3308008500000000000000449f02"}) {
    State state;
    ASSERT_EQ(parse(hex, state).type, ResponseType::RESPONSE_TYPE_STATE) << hex;
    EXPECT_EQ(state.fahrenheit, from_hex(hex)[20] == 0x04) << hex;
    EXPECT_NEAR(state.indoor_temperature, 20.5f, 0.001f) << hex;
    EXPECT_NEAR(state.outdoor_temperature, 0.8f, 0.001f) << hex;
  }
}

// C-22, C-01: the state's indoor temperature after follow me temperatures at the unit's limits, 2026-12-12.
// -10 C (`1e`) is shown as -9.0 C; -9.5 C (`1f`) as byte 32 (-9.0) with tenths 5, so the tenths replace the
// half degree below zero too; 70 C (`be`) as sent; 70.5 C (`bf`) as 70 C.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, FollowMeLimits) {
  const std::pair<const char *, float> cases[] = {
      {"aa23ac00000000000203c00185667f7f00008000002035090090000000000000008dc6c1", -9.0f},
      {"aa23ac00000000000203c00185667f7f00008000002035090085000000000000009e057c", -9.5f},
      {"aa23ac00000000000203c00185667f7f0000800000be3509008000000000000000a0a046", 70.0f},
      {"aa23ac00000000000203c00185667f7f0000800000be3509008000000000000000a21cc8", 70.0f},
  };
  for (const auto &[hex, indoor] : cases) {
    State state;
    ASSERT_EQ(parse(hex, state).type, ResponseType::RESPONSE_TYPE_STATE) << hex;
    EXPECT_TRUE(state.follow_me) << hex;
    EXPECT_NEAR(state.indoor_temperature, indoor, 0.001f) << hex;
  }
}

// C-02, C-03: frost protection (8 C heating) switched on with the remote below 16 C, then off and 20 C,
// 2026-12-11. It is byte 21 bit 0x80; the target bytes keep the 16 C it came from (byte 2 says 17, byte 13
// says 16).
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, FrostProtection) {
  State state;
  ASSERT_EQ(parse("aa23ac00000000000203c00181667f7f0000800000593304708500000000008000e89386", state).type,
            ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(state.freeze_protection);
  EXPECT_FLOAT_EQ(state.target_temperature, 16.0f);

  ASSERT_EQ(parse("aa23ac00000000000203c00184667f7f0000800000593308708500000000000000270251", state).type,
            ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_FALSE(state.freeze_protection);
  EXPECT_FLOAT_EQ(state.target_temperature, 20.0f);
}

// The louver positions (0x0009, 0x000A), 2026-12-14, heating at 21 C, swing off, with the louver selects. The
// properties poll first reported both as 0, though the unit did not swing. Set properties with the prompt tone
// off and the vertical angle 50 was taken (result 0 for both) and the answer carried the angle; the next poll
// reported it. Then horizontal 1 and vertical 1, the same. With vertical swing on, the poll reported vertical 0
// and horizontal still 1; with swing off again, vertical stayed 0.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, LouverPositions) {
  SetPropertiesCommand command;
  command.add({PropertyId::PROPERTY_ID_BUZZER, 0});
  command.add({PropertyId::PROPERTY_ID_SWING_UD_ANGLE, 50});
  const Frame sent = command.to_frame(0x64);
  EXPECT_EQ(std::vector<uint8_t>(sent.data.begin(), sent.data.begin() + sent.size),
            from_hex("aa16ac00000000000202b0021a0001000900013264bf0e"));

  const std::pair<const char *, std::pair<uint8_t, uint8_t>> cases[] = {
      // The poll before: both 0
      {"aa1dac00000000000203b103390000010009000001000a00000100002906", {0, 0}},
      // The answer to set properties, vertical 50, and the next poll
      {"aa18ac00000000000202b0021a000001000900000132000926", {50, 0}},
      {"aa1dac00000000000203b103390000010009000001320a000001000047b6", {50, 0}},
      // Horizontal 1, vertical 1: the answers, then the poll
      {"aa18ac00000000000202b0021a000001000a00000101002837", {50, 1}},
      {"aa18ac00000000000202b0021a0000010009000001010071ef", {1, 1}},
      {"aa1dac00000000000203b103390000010009000001010a0000010100d05d", {1, 1}},
      // Vertical swing on, then off again: vertical 0
      {"aa1dac00000000000203b103390000010009000001000a0000010100ed41", {0, 1}},
  };
  State state;
  for (const auto &[hex, angles] : cases) {
    const ParseResult result = parse(hex, state);
    EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE) << hex;
    EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_PROPERTIES) << hex;
    EXPECT_EQ(state.swing_vertical_angle, angles.first) << hex;
    EXPECT_EQ(state.swing_horizontal_angle, angles.second) << hex;
  }
}
// The vertical louver set with the remote, 2026-12-14, heating, fan auto: swing on (both positions 0, the
// horizontal 1 set before cleared), then the remote's five positions from top to bottom. The properties poll
// reported 1, 25, 50, 75 and 100: the values the louver selects send, in the order of their options.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, LouverPositionsFromTheRemote) {
  const std::pair<const char *, uint8_t> cases[] = {
      {"aa1dac00000000000203b103390000010009000001000a00000100002906", 0},
      {"aa1dac00000000000203b103390000010009000001010a0000010000141a", 1},
      {"aa1dac00000000000203b103390000010009000001190a00000100001ef8", 25},
      {"aa1dac00000000000203b103390000010009000001320a000001000047b6", 50},
      {"aa1dac00000000000203b1033900000100090000014b0a0000010000588c", 75},
      {"aa1dac00000000000203b103390000010009000001640a0000010000f5d6", 100},
  };
  State state;
  for (const auto &[hex, angle] : cases) {
    ASSERT_EQ(parse(hex, state).type, ResponseType::RESPONSE_TYPE_PROPERTIES) << hex;
    EXPECT_EQ(state.swing_vertical_angle, angle) << hex;
    EXPECT_EQ(state.swing_horizontal_angle, 0) << hex;
  }
}

// C-02 and #3: set state byte 18 below 13 C (2026-12-15, heat at 21 C, follow me on, fan auto). Targets sent
// through the climate entity by the firmware before #3, which put the target minus 12 in byte 18 for anything
// outside 17 to 30 C, wrapping in five bits. The unit read 25 (37 C) and 26 to 31 alike as too hot and set its
// maximum, 30 C: it takes byte 18 as the value plus 12 throughout, not as Midea's Lua (26 to 31 are 7 to 12 C).
// 1 (13 C) and 0 (byte 2 alone, 16 C) set its minimum, 16 C. Each pair: set state as sent, the unit's reply.
TEST(OwnCapturesAuthorsFirstDimstalUnitTest, SetStateByte18) {
  const struct {
    const char *target;  // what was asked for
    const char *sent;
    const char *reply;
    float reported;
  } cases[] = {
      {"5 C", "aa24ac00000000000002400380667f7f0030800000000000000000001900000000002441d9",
       "aa23ac00000000000202c0018e667f7f00008000005b351200851f00000000000024cec2", 30.0f},
      {"45 C", "aa24ac00000000000002400380667f7f0030800000000000000000000100000000003d4acf",
       "aa23ac00000000000202c00181667f7f00008000005b350400851f0000000000003df49e", 16.0f},
      {"8 C", "aa24ac00000000000002400380667f7f0030800000000000000000001c00000000004fcd1f",
       "aa23ac00000000000202c0018e667f7f00008000005b351200951f0000000000004f3124", 30.0f},
      {"12 C", "aa24ac00000000000002400380667f7f00308000000000000000000000000000000051b155",
       "aa23ac00000000000202c00181667f7f00008000005b350400851f00000000000051324c", 16.0f},
      {"6 C", "aa24ac00000000000002400380667f7f0030800000000000000000001a000000000071e2ea",
       "aa23ac00000000000202c0018e667f7f00008000005b351200750000000000000071244e", 30.0f},
      {"11 C", "aa24ac00000000000002400380667f7f0030800000000000000000001f000000000073972e",
       "aa23ac00000000000202c0018e667f7f00008000005b351200650000000000000073225e", 30.0f},
  };
  for (const auto &c : cases) {
    State state;
    ASSERT_EQ(parse(c.reply, state).type, ResponseType::RESPONSE_TYPE_STATE) << c.target;
    EXPECT_FLOAT_EQ(state.target_temperature, c.reported) << c.target;
  }

  // Since #3 a target below 13 C is clamped: 5 C now goes out as the frame the unit answered with 16 C
  SetStateCommand command;
  command.power_on = true;
  command.beep_on = false;
  command.eco = false;
  command.fahrenheit = false;
  command.operational_mode = 4;
  command.fan_speed = 0x66;
  command.follow_me = true;
  command.target_temperature = 5.0f;
  EXPECT_EQ(to_hex(to_vector(command.to_frame(0x3D))), cases[1].sent);
}

}  // namespace esphome::mideai_protocol::testing::own_captures
