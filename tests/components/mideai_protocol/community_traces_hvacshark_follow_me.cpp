// Traces from fabcoded/blaueis-hvacshark protocols/midea/analysis/analysis_follow_me_serial.md (MIT), see
// community_traces.md.
//
// Midea XtremeSave Blue, logic analyzer captures of the R/T bus between the wall controller's bus adapter
// (KJR-120M on an MFB-X board) and the display board. The R/T bus frames its messages differently (an
// address byte after the start byte, and 0x55 as the start byte of replies), but its payloads are the
// ones the UART carries. The analysis shows the start of each payload; the rest is not known.

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::community_traces {

// §4.1: set state from the bus adapter, Session 7 at 468.15 s (follow me on) and 469.05 s (off):
// 40 01 69 66 00 00 00 30 80 00 00 00 ...
// CONFLICT (C-12 and C-13, decided): the bus adapter sends byte 1 without the control source bit 0x02 and
// bytes 4 to 6 as 00 00 00. We send 0x02 and 7f 7f 00, as Midea's Wi-Fi module and msmart-ng; the timer
// flag is clear either way, so the unit ignores bytes 4 to 6.
TEST(CommunityTracesHvacsharkTest, SetStateFollowMeFlag) {
  for (bool follow_me : {true, false}) {
    SetStateCommand command;
    command.power_on = true;
    command.beep_on = false;
    command.operational_mode = 3;
    command.target_temperature = 25.0f;
    command.fan_speed = 102;
    command.swing_mode = 0;
    command.eco = false;
    command.fahrenheit = false;
    command.follow_me = follow_me;
    Frame frame = command.to_frame(1);
    EXPECT_EQ(slice(frame, 10, 22), from_hex(follow_me ? "400369667f7f003080000000" : "400369667f7f003000000000"))
        << (follow_me ? "on" : "off");
  }
}

// A state response with only the bytes the analysis shows; the others are 0.
static State parse_state(const char *start) {
  std::vector<uint8_t> payload = from_hex(start);
  payload.resize(23, 0);
  State state;
  Capabilities capabilities;
  EXPECT_EQ(parse_payload(FrameType::FRAME_TYPE_QUERY, payload.data(), payload.size(), state, capabilities),
            ResponseType::RESPONSE_TYPE_STATE);
  return state;
}

// §4.2: state response, Session 7 at 465.67 s, follow me active: c0 01 49 66 7f 7f 00 00 80 00 00 62 3b ...
// Byte 11 is the wall controller's temperature while follow me is active.
TEST(CommunityTracesHvacsharkTest, StateFollowMeActive) {
  State state = parse_state("c00149667f7f000080000062"
                            "3b");
  EXPECT_TRUE(state.power_on);
  EXPECT_EQ(state.operational_mode, 2);
  EXPECT_FLOAT_EQ(state.target_temperature, 25.0f);
  EXPECT_EQ(state.fan_speed, 102);
  EXPECT_TRUE(state.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 24.0f);
  EXPECT_EQ(state.power_on_timer, 0);
  EXPECT_EQ(state.power_off_timer, 0);
}

// §4.2: state response, Session 7 at 468.35 s, follow me off, temperature not yet switched:
// c0 01 69 65 7f 7f 00 00 00 00 00 62 3b ...
TEST(CommunityTracesHvacsharkTest, StateFollowMeOff) {
  State state = parse_state("c00169657f7f000000000062"
                            "3b");
  EXPECT_FALSE(state.follow_me);
  EXPECT_EQ(state.operational_mode, 3);
  EXPECT_EQ(state.fan_speed, 101);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 24.0f);
}

// §4.4: byte 11 of state responses and what it read, with the follow me bit (byte 8 bit 7)
struct IndoorCase {
  const char *source;
  bool follow_me;
  uint8_t value;
  float indoor;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const IndoorCase &c, std::ostream *os) { *os << c.source; }

class CommunityTracesHvacsharkIndoorTest : public ::testing::TestWithParam<IndoorCase> {};

TEST_P(CommunityTracesHvacsharkIndoorTest, Decodes) {
  const IndoorCase &c = GetParam();
  std::vector<uint8_t> payload(23, 0);
  payload[0] = 0xC0;
  payload[8] = c.follow_me ? 0x80 : 0x00;
  payload[11] = c.value;
  State state;
  Capabilities capabilities;
  parse_payload(FrameType::FRAME_TYPE_QUERY, payload.data(), payload.size(), state, capabilities);
  EXPECT_EQ(state.follow_me, c.follow_me);
  EXPECT_FLOAT_EQ(state.indoor_temperature, c.indoor);
}

INSTANTIATE_TEST_SUITE_P(Sessions, CommunityTracesHvacsharkIndoorTest,
                         ::testing::Values(IndoorCase{"session 7 at 469.25 s, own thermistor", false, 0x5D, 21.5f},
                                           IndoorCase{"session 4, wall controller", true, 0x4C, 13.0f},
                                           IndoorCase{"session 5 at 1.52 s, wall controller", true, 0x48, 11.0f},
                                           IndoorCase{"session 5 at 13.78 s, wall controller", true, 0x46, 10.0f}));

// §5: the bus adapter sends the wall controller's temperature in the plain status query, with byte 4 = 1
// and byte 5 = T * 2 + 50. §5.3: 13 C in session 4, 11 and 10 C in session 5, 24 C in session 7.
// The analysis notes that blaueis-libmidea sends this form on the Wi-Fi UART too, and the unit accepts it.
// This is the form we send (C-22).
struct FollowMeQueryCase {
  float temperature;
  uint8_t value;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const FollowMeQueryCase &c, std::ostream *os) { *os << c.temperature << " C"; }

class CommunityTracesHvacsharkFollowMeQueryTest : public ::testing::TestWithParam<FollowMeQueryCase> {};

TEST_P(CommunityTracesHvacsharkFollowMeQueryTest, Encodes) {
  const FollowMeQueryCase &c = GetParam();
  SetFollowMeTemperatureCommand command;
  command.temperature = c.temperature;
  Frame frame = command.to_frame(1);
  std::vector<uint8_t> expected = from_hex("418100ff01");
  expected.push_back(c.value);
  EXPECT_EQ(slice(frame, 10, 16), expected);
  EXPECT_EQ(SetFollowMeTemperatureCommand::encode_temperature(c.temperature), c.value);
}

INSTANTIATE_TEST_SUITE_P(Sessions, CommunityTracesHvacsharkFollowMeQueryTest,
                         ::testing::Values(FollowMeQueryCase{13.0f, 0x4C}, FollowMeQueryCase{11.0f, 0x48},
                                           FollowMeQueryCase{10.0f, 0x46}, FollowMeQueryCase{24.0f, 0x62}));

}  // namespace esphome::mideai_protocol::testing::community_traces
