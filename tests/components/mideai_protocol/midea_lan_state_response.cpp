// Derived from midea-lan tests/devices/ac/message_ac_test.py (MIT), see midea_lan.md.
//
// State responses (0xC0). The bodies are synthetic, see visible() in midea_lan_helpers.h.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <ostream>
#include <vector>

#include "esphome/components/mideai_protocol/response.h"
#include "midea_lan_helpers.h"

namespace esphome::mideai_protocol::testing::midea_lan {

static constexpr FrameType QUERY = FrameType::FRAME_TYPE_QUERY;
static constexpr float TOLERANCE = 0.001f;

// One byte longer than midea-lan's 24, so the payload is long enough for freeze protection and comfort
// mode once the CRC is counted (midea-lan's own body is too short for both and it only checks they exist).
// CHANGED: midea-lan's body is 24 bytes; 25 here, so Fields can expect freeze protection and comfort mode.
static std::vector<uint8_t> c0_body() {
  return body_of(25, {{0, 0xC0},
                      {1, 0b00000001},     // power on
                      {2, 0b10101110},     // mode 5, target 14 + 16
                      {3, 0b01111111},     // fan speed
                      {7, 0b00001111},     // swing vertical and horizontal
                      {8, 0b01101000},     // turbo, independent aux heat (0x40), power saving
                      {9, 0b00011110},     // natural wind, dry, eco, aux heat
                      {10, 0b01000111},    // sleep, turbo (alternative), Fahrenheit
                      {11, 0x64},          // indoor temperature
                      {12, 0x64},          // outdoor temperature
                      {13, 0b00100000},    // full dust (msmart-ng: filter alert)
                      {14, 0b01110000},    // display off
                      {15, 0b00110010},    // tenths: indoor 2, outdoor 3
                      {21, 0b10000000},    // freeze protection
                      {22, 0b00000001}});  // comfort mode
}

// TestMessageACResponse.test_message_query_c0: the fields. midea-lan checks values for mode, target,
// fan, power saving, independent aux heat, follow me and display, and only that the others are decoded;
// their values here follow the comments on each byte.
TEST(MideaLanStateTest, Fields) {
  State state;
  EXPECT_EQ(parse_body(QUERY, c0_body(), state), ResponseType::RESPONSE_TYPE_STATE);

  EXPECT_TRUE(state.power_on);
  EXPECT_EQ(state.operational_mode, 5);
  EXPECT_FLOAT_EQ(state.target_temperature, 30.0f);
  EXPECT_EQ(state.fan_speed, 127);
  EXPECT_EQ(state.swing_mode, 0x0F);
  EXPECT_TRUE(state.turbo);
  EXPECT_TRUE(state.power_saving);
  // Byte 8 bit 0x40 is independent aux heat (midea-lan: independent_ptc), not smart eye (midea-lan #1127)
  EXPECT_TRUE(state.independent_aux_heat);
  EXPECT_FALSE(state.follow_me);
  EXPECT_TRUE(state.natural_wind);
  EXPECT_TRUE(state.dry);
  EXPECT_TRUE(state.eco);
  EXPECT_TRUE(state.aux_heat);
  EXPECT_TRUE(state.fahrenheit);
  EXPECT_TRUE(state.sleep);
  EXPECT_TRUE(state.filter_alert);
  EXPECT_FALSE(state.display_on);
  EXPECT_TRUE(state.freeze_protection);
  EXPECT_TRUE(state.comfort_mode);
}

// TestMessageACResponse.test_message_query_c0: the temperatures.
// CONFLICT (C-01, decided for midea-lan): the Fahrenheit bit is set in this body, and midea-lan adds the tenths
// anyway (25.2, 25.3). msmart-ng and MideaUART only add tenths in Celsius, and in
// Fahrenheit round to the half degree only when the tenths are 5 or more, giving 25.0 and 25.0 here, and -5.0
// and -5.0 below. The unit sends Celsius with tenths in both
// (OwnCapturesAuthorsFirstDimstalUnitTest.TemperaturesInFahrenheit).
TEST(MideaLanStateTest, Temperatures) {
  std::vector<uint8_t> body = c0_body();
  State state;
  parse_body(QUERY, body, state);
  EXPECT_NEAR(state.indoor_temperature, 25.2f, TOLERANCE);   // (100 - 50) / 2 + 0.2
  EXPECT_NEAR(state.outdoor_temperature, 25.3f, TOLERANCE);  // (100 - 50) / 2 + 0.3

  body[11] = 40;
  body[12] = 40;
  parse_body(QUERY, body, state);
  EXPECT_NEAR(state.indoor_temperature, -5.2f, TOLERANCE);   // (40 - 50) / 2 - 0.2
  EXPECT_NEAR(state.outdoor_temperature, -5.3f, TOLERANCE);  // (40 - 50) / 2 - 0.3

  body[12] = 0xFF;
  parse_body(QUERY, body, state);
  EXPECT_TRUE(std::isnan(state.outdoor_temperature));
}

// test_message_query_c0_independent_ptc_reads_status_bit: byte 22 bit 0x08 is only used by the set
// command; the state is byte 8 bit 0x40
TEST(MideaLanStateTest, IndependentAuxHeatFromByte8) {
  State state;
  parse_body(QUERY, body_of(24, {{0, 0xC0}, {22, 0x08}}), state);
  EXPECT_FALSE(state.independent_aux_heat);

  parse_body(QUERY, body_of(24, {{0, 0xC0}, {8, 0x40}}), state);
  EXPECT_TRUE(state.independent_aux_heat);
}

// test_message_query_c0_follow_me_reads_status_bit
TEST(MideaLanStateTest, FollowMe) {
  for (uint8_t flag : {0x00, 0x80}) {
    State state;
    parse_body(QUERY, body_of(24, {{0, 0xC0}, {8, flag}}), state);
    EXPECT_EQ(state.follow_me, flag != 0);
  }
}

// test_message_query_c0_short_body: midea-lan needs 18 bytes counting the CRC, a payload of 17
// CHANGED: midea-lan's body is 18 bytes, too short only without the CRC; 17 here.
TEST(MideaLanStateTest, ShortBody) {
  State state = marked_state();
  state.power_on = true;
  parse_body(QUERY, body_of(17, {{0, 0xC0}}), state);
  EXPECT_TRUE(state.power_on);
  EXPECT_EQ(state.fan_speed, MARK_U8);
}

// test_message_query_c0_tail_field_boundaries: optional fields at the end and the shortest payload that
// has them. midea-lan's limits count the CRC, so each is one less here (24, 22 and 25 in midea-lan).
// CONFLICT (C-03, decided for midea-lan and Midea's Lua): msmart-ng reads freeze protection once its payload
// has 22 bytes; midea-lan needs 23.
// CHANGED: midea-lan's limits are 24, 22 and 25; one less here, as payload lengths.
struct TailCase {
  const char *name;
  size_t minimum;
  size_t index;
  uint8_t value;
  bool State::*field;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const TailCase &c, std::ostream *os) { *os << c.name; }

class MideaLanStateTailTest : public ::testing::TestWithParam<TailCase> {};

TEST_P(MideaLanStateTailTest, NeedsMinimumLength) {
  const TailCase &c = GetParam();
  for (size_t length : {c.minimum - 1, c.minimum}) {
    std::vector<uint8_t> payload(length, 0);
    payload[0] = 0xC0;
    payload[c.index] = c.value;
    State state;
    Capabilities capabilities;
    parse_payload(QUERY, payload.data(), payload.size(), state, capabilities);
    EXPECT_EQ(state.*c.field, length == c.minimum) << c.name << " length " << length;
  }
}

INSTANTIATE_TEST_SUITE_P(Fields, MideaLanStateTailTest,
                         ::testing::Values(TailCase{"freeze protection", 23, 21, 0x80, &State::freeze_protection},
                                           TailCase{"smart dry", 21, 19, 0x01, &State::smart_dry},
                                           TailCase{"comfort mode", 24, 22, 0x01, &State::comfort_mode}));

// C-27: the payload ends with the message id, so byte 19 of a 20-byte payload is that id, not the target
// humidity. Smart dry, the same byte, already needs 21 in midea-lan.
TEST(MideaLanStateTest, TargetHumidityNeedsMessageId) {
  for (size_t length : {20, 21}) {
    std::vector<uint8_t> payload(length, 0);
    payload[0] = 0xC0;
    payload[19] = 0xC5;  // a message id, or a target of 69 with bit 7
    State state;
    Capabilities capabilities;
    parse_payload(QUERY, payload.data(), payload.size(), state, capabilities);
    EXPECT_EQ(state.target_humidity, length == 21 ? 0x45 : 0) << length;
  }
}

// test_message_query_c0_fresh_filter
TEST(MideaLanStateTest, FreshFilter) {
  State state;
  parse_body(QUERY, body_of(31, {{0, 0xC0}, {13, 0x40}, {24, 0x10}, {25, 0x01}, {26, 0x20}, {27, 0x02}}), state);
  EXPECT_EQ(state.fresh_filter_time_total, 0x0110);
  EXPECT_EQ(state.fresh_filter_time_use, 0x0220);
  EXPECT_TRUE(state.fresh_filter_timeout);
}

// test_message_query_c0_low_temperature: byte 13's low 5 bits are an alternative target, minus 12.
// midea-lan uses it only when the standard target is 17 or 17.5; we whenever it is set (C-02).
struct LowTemperatureCase {
  float standard;
  uint8_t extension;
  float expected;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const LowTemperatureCase &c, std::ostream *os) {
  *os << c.standard << " with extension " << int(c.extension);
}

class MideaLanLowTemperatureTest : public ::testing::TestWithParam<LowTemperatureCase> {};

TEST_P(MideaLanLowTemperatureTest, Decodes) {
  const LowTemperatureCase &c = GetParam();
  uint8_t byte2 = static_cast<uint8_t>(c.standard - 16);
  if (c.standard != std::floor(c.standard))
    byte2 |= 0x10;
  State state;
  parse_body(QUERY, body_of(24, {{0, 0xC0}, {2, byte2}, {13, c.extension}}), state);
  EXPECT_FLOAT_EQ(state.target_temperature, c.expected);
}

INSTANTIATE_TEST_SUITE_P(Cases, MideaLanLowTemperatureTest,
                         ::testing::Values(LowTemperatureCase{17.0f, 0x04, 16.0f},
                                           LowTemperatureCase{17.5f, 0x04, 16.5f},
                                           LowTemperatureCase{17.0f, 0x05, 17.0f},
                                           LowTemperatureCase{17.5f, 0x05, 17.5f},
                                           // CONFLICT (C-02, decided for Midea's Lua): midea-lan gives 18.0
                                           // here. No unit was seen to send byte 2 and 13 disagreeing.
                                           LowTemperatureCase{18.0f, 0x04, 16.0f}));

// C-02: Midea's 2024 Lua plugin reads byte 13's values 26 to 31 as 7 to 12 C.
TEST(MideaLanLowTemperatureTest, LuaRangeBelowThirteen) {
  State state;
  parse_body(QUERY, body_of(24, {{0, 0xC0}, {2, 0x01}, {13, 27}}), state);
  EXPECT_FLOAT_EQ(state.target_temperature, 8.0f);
  parse_body(QUERY, body_of(24, {{0, 0xC0}, {2, 0x01}, {13, 25}}), state);
  EXPECT_FLOAT_EQ(state.target_temperature, 37.0f);
}

// test_message_query_c0_low_temperature_preserves_status_bits: 0x64 is 16 C, full dust and filter timeout
TEST(MideaLanStateTest, LowTemperatureKeepsStatusBits) {
  State state;
  parse_body(QUERY, body_of(31, {{0, 0xC0}, {2, 0x01}, {13, 0x64}}), state);
  EXPECT_FLOAT_EQ(state.target_temperature, 16.0f);
  EXPECT_TRUE(state.filter_alert);
  EXPECT_TRUE(state.fresh_filter_timeout);
}

// test_message_query_c0_anion: midea-lan's anion is msmart-ng's purifier, byte 9 bit 0x20
TEST(MideaLanStateTest, Anion) {
  State state;
  parse_body(QUERY, body_of(24, {{0, 0xC0}, {9, 0x20}}), state);
  EXPECT_TRUE(state.purifier);
  parse_body(QUERY, body_of(24, {{0, 0xC0}}), state);
  EXPECT_FALSE(state.purifier);
}

// test_message_query_c0_pmv: low nibble of byte 14, times 0.5, minus 3.5
TEST(MideaLanStateTest, Pmv) {
  State state;
  parse_body(QUERY, body_of(24, {{0, 0xC0}, {14, 0x07}}), state);
  EXPECT_FLOAT_EQ(state.pmv, 0.0f);
  parse_body(QUERY, body_of(24, {{0, 0xC0}, {14, 0x00}}), state);
  EXPECT_FLOAT_EQ(state.pmv, -3.5f);
}

// TestCountdownTimers.test_c0_countdown_timers: bytes 4 and 5 are quarter hours above 0x7F, byte 6
// holds the minutes to subtract (power on in the high nibble)
TEST(MideaLanStateTest, CountdownTimers) {
  std::vector<uint8_t> body = body_of(24, {{0, 0xC0}, {4, 0x95}, {5, 0x87}, {6, 0x01}});
  State state;
  parse_body(QUERY, body, state);
  EXPECT_EQ(state.power_on_timer, 330);
  EXPECT_EQ(state.power_off_timer, 119);

  body[4] = 0x7F;
  body[5] = 0x7F;
  body[6] = 0xFF;
  parse_body(QUERY, body, state);
  EXPECT_EQ(state.power_on_timer, 0);
  EXPECT_EQ(state.power_off_timer, 0);
}

}  // namespace esphome::mideai_protocol::testing::midea_lan
