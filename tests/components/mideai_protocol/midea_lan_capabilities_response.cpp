// Derived from midea-lan tests/devices/ac/message_ac_test.py (MIT), see midea_lan.md.
//
// Capabilities responses (0xB5). Entries are id (little endian), length, value. Bodies are synthetic
// unless stated; most end in a byte midea-lan strips as the frame checksum, see visible() in
// midea_lan_helpers.h.

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <ostream>
#include <vector>

#include "esphome/components/mideai_protocol/response.h"
#include "midea_lan_helpers.h"

namespace esphome::mideai_protocol::testing::midea_lan {

static constexpr FrameType QUERY = FrameType::FRAME_TYPE_QUERY;
static constexpr FrameType NOTIFY = FrameType::FRAME_TYPE_NOTIFY;

// A query response with the given entries and a trailing checksum byte.
static Capabilities parse_entries(uint8_t count, std::initializer_list<std::vector<uint8_t>> entries) {
  std::vector<uint8_t> body{0xB5, count};
  for (const std::vector<uint8_t> &entry : entries)
    body.insert(body.end(), entry.begin(), entry.end());
  body.push_back(0x00);
  State state;
  Capabilities capabilities;
  parse_body(QUERY, body, state, capabilities);
  return capabilities;
}

static Capabilities parse_one(const std::vector<uint8_t> &entry) { return parse_entries(1, {entry}); }

// test_message_query_b5: a notification (frame type 0x05) carries live property values. midea-lan checks
// that indoor humidity, screen display, breezeless and both louver angles are decoded and breeze away
// (indirect wind) is not.
TEST(MideaLanCapabilitiesTest, NotificationCarriesState) {
  const std::vector<uint8_t> body{0xB5, 0x05,              //
                                  0x15, 0x00, 0x01, 0x00,  // indoor humidity
                                  0x17, 0x00, 0x01, 0x00,  // screen display
                                  0x18, 0x00, 0x01, 0x00,  // breezeless
                                  0x09, 0x00, 0x01, 0x00,  // vertical louver angle
                                  0x0A, 0x00, 0x01, 0x00,  // horizontal louver angle
                                  0x01, 0xD6};
  State state = marked_state();
  state.breezeless = true;
  state.breeze_away = true;
  state.display_on = true;
  parse_body(NOTIFY, body, state);

  EXPECT_NE(state.indoor_humidity, MARK_U8);
  EXPECT_FALSE(state.display_on);
  EXPECT_FALSE(state.breezeless);
  EXPECT_EQ(state.swing_vertical_angle, 0);
  EXPECT_EQ(state.swing_horizontal_angle, 0);
  EXPECT_TRUE(state.breeze_away);
}

// test_message_query_b5_capabilities
TEST(MideaLanCapabilitiesTest, Capabilities) {
  Capabilities c = parse_entries(0x0B, {{0x14, 0x02, 0x01, 7},                          // modes
                                        {0x15, 0x02, 0x01, 1},                          // swing modes
                                        {0x10, 0x02, 0x01, 5},                          // fan speeds
                                        {0x12, 0x02, 0x01, 1},                          // eco
                                        {0x1E, 0x02, 0x01, 1},                          // anion
                                        {0x17, 0x02, 0x01, 1},                          // filter reminder
                                        {0x1A, 0x02, 0x01, 1},                          // turbo
                                        {0x25, 0x02, 0x07, 34, 60, 34, 60, 34, 60, 1},  // temperatures
                                        {0x24, 0x02, 0x01, 1},                          // display control
                                        {0x2C, 0x02, 0x01, 1},                          // sound
                                        {0x1F, 0x02, 0x01, 1}});                        // humidity

  EXPECT_TRUE(c.heat_mode);
  EXPECT_TRUE(c.cool_mode);
  EXPECT_TRUE(c.auto_mode);
  EXPECT_FALSE(c.dry_mode);
  EXPECT_TRUE(c.swing_horizontal);
  EXPECT_TRUE(c.swing_vertical);
  EXPECT_FALSE(c.fan_silent);
  EXPECT_TRUE(c.fan_low);
  EXPECT_TRUE(c.fan_medium);
  EXPECT_TRUE(c.fan_high);
  EXPECT_TRUE(c.fan_auto);
  EXPECT_FALSE(c.fan_custom);
  EXPECT_TRUE(c.eco);
  EXPECT_TRUE(c.anion);
  EXPECT_TRUE(c.turbo_cool);
  EXPECT_TRUE(c.turbo_heat);
  EXPECT_TRUE(c.display_control);
  EXPECT_TRUE(c.sound);
  // Limits in half degrees: 34 / 2 = 17, 60 / 2 = 30. The seventh byte is the decimals flag.
  EXPECT_FLOAT_EQ(c.cool_min_temperature, 17.0f);
  EXPECT_FLOAT_EQ(c.cool_max_temperature, 30.0f);
  EXPECT_FLOAT_EQ(c.auto_min_temperature, 17.0f);
  EXPECT_FLOAT_EQ(c.auto_max_temperature, 30.0f);
  EXPECT_FLOAT_EQ(c.heat_min_temperature, 17.0f);
  EXPECT_FLOAT_EQ(c.heat_max_temperature, 30.0f);
  EXPECT_TRUE(c.decimals);
  // midea-lan keeps the raw values filter_remind 1 and humidity 1
  EXPECT_TRUE(c.filter_notice);
  EXPECT_TRUE(c.humidity_auto_set);
}

// test_message_query_b5_temperature_decimals_short_size: with 6 bytes, the decimals flag is the third
TEST(MideaLanCapabilitiesTest, TemperaturesShort) {
  Capabilities c = parse_one({0x25, 0x02, 0x06, 34, 60, 1, 60, 34, 60});
  EXPECT_TRUE(c.decimals);
  EXPECT_FLOAT_EQ(c.cool_min_temperature, 17.0f);
  EXPECT_FLOAT_EQ(c.cool_max_temperature, 30.0f);
}

// test_message_query_b5_temperature_too_short: 5 bytes are skipped
TEST(MideaLanCapabilitiesTest, TemperaturesTooShort) {
  Capabilities c = parse_one({0x25, 0x02, 0x05, 34, 60, 1, 60, 34});
  Capabilities defaults;
  EXPECT_FLOAT_EQ(c.cool_min_temperature, defaults.cool_min_temperature);
  EXPECT_FLOAT_EQ(c.heat_max_temperature, defaults.heat_max_temperature);
  EXPECT_FALSE(c.decimals);
}

// test_message_query_b5_detects_additional_capabilities: frames captured from a PortaSplit. The first
// ends in a non-zero flag (there is a second response), the second in zero.
TEST(MideaLanCapabilitiesTest, AdditionalCapabilities) {
  State state;
  Capabilities basic;
  ParseResult result = parse_hex("aa3dac00000000000803b50a1202010114020101150201001e020101170201021a"
                                 "02010110020101250207203c203c203c00240201014800010101199831",
                                 state, basic);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_CAPABILITIES);
  EXPECT_TRUE(basic.additional_capabilities);

  Capabilities additional;
  result = parse_hex("aa2fac00000000000803b5081f0201002c020101160201043900010151000101e3"
                     "00010113020101cd000103001a6910",
                     state, additional);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_FALSE(additional.additional_capabilities);
}

// test_message_query_b5_self_clean_reports_support
TEST(MideaLanCapabilitiesTest, SelfClean) {
  EXPECT_TRUE(parse_one({0x39, 0x00, 0x01, 1}).self_clean);
  EXPECT_FALSE(parse_one({0x39, 0x00, 0x01, 0}).self_clean);
}

// test_message_query_b5_custom_fan_supports_named_speeds
TEST(MideaLanCapabilitiesTest, CustomFanSpeeds) {
  Capabilities c = parse_one({0x10, 0x02, 0x01, 1});
  EXPECT_TRUE(c.fan_silent);
  EXPECT_TRUE(c.fan_low);
  EXPECT_TRUE(c.fan_medium);
  EXPECT_TRUE(c.fan_high);
  EXPECT_TRUE(c.fan_auto);
  EXPECT_TRUE(c.fan_custom);
}

// test_message_query_b5_value_9_fan_supports_silent_low_high_auto
TEST(MideaLanCapabilitiesTest, FanSpeedsValue9) {
  Capabilities c = parse_one({0x10, 0x02, 0x01, 9});
  EXPECT_TRUE(c.fan_silent);
  EXPECT_TRUE(c.fan_low);
  EXPECT_FALSE(c.fan_medium);
  EXPECT_TRUE(c.fan_high);
  EXPECT_TRUE(c.fan_auto);
  EXPECT_FALSE(c.fan_custom);
}

// test_message_query_b5_warns_unknown_tag: midea-lan logs the unknown id 0x0299; the protocol layer does
// not log, but the known entry is still read
TEST(MideaLanCapabilitiesTest, UnknownId) {
  Capabilities c = parse_entries(2, {{0x14, 0x02, 0x01, 7}, {0x99, 0x02, 0x01, 0x42}});
  EXPECT_TRUE(c.heat_mode);
  EXPECT_TRUE(c.cool_mode);
  EXPECT_TRUE(c.auto_mode);
}

// test_message_query_b5_mode_excludes_unsupported_modes, _mode_excludes_cool_when_in_no_cool_values
TEST(MideaLanCapabilitiesTest, Modes) {
  Capabilities c = parse_one({0x14, 0x02, 0x01, 3});
  EXPECT_TRUE(c.cool_mode);
  EXPECT_FALSE(c.heat_mode);
  EXPECT_FALSE(c.dry_mode);
  EXPECT_FALSE(c.auto_mode);

  c = parse_one({0x14, 0x02, 0x01, 10});
  EXPECT_FALSE(c.cool_mode);
  EXPECT_TRUE(c.heat_mode);
  EXPECT_FALSE(c.dry_mode);
  EXPECT_FALSE(c.auto_mode);
}

// test_message_query_b5_swing_excludes_unsupported_directions
TEST(MideaLanCapabilitiesTest, NoSwing) {
  Capabilities c = parse_one({0x15, 0x02, 0x01, 2});
  EXPECT_FALSE(c.swing_horizontal);
  EXPECT_FALSE(c.swing_vertical);
}

// test_message_query_b5_fan_speed_excludes_unsupported_speeds
TEST(MideaLanCapabilitiesTest, NoFanSpeeds) {
  Capabilities c = parse_one({0x10, 0x02, 0x01, 8});
  EXPECT_FALSE(c.fan_silent);
  EXPECT_FALSE(c.fan_low);
  EXPECT_FALSE(c.fan_medium);
  EXPECT_FALSE(c.fan_high);
  EXPECT_FALSE(c.fan_auto);
  EXPECT_FALSE(c.fan_custom);
}

// TestCapabilityBodyParsing.test_b5_out_silent_preserves_activation_value: the raw value is what the unit
// wants to receive for on (see MideaLanSetPropertiesTest)
class MideaLanOutSilentValueTest : public ::testing::TestWithParam<uint8_t> {};

TEST_P(MideaLanOutSilentValueTest, KeepsRawValue) {
  const std::vector<uint8_t> payload{0xB5, 0x01, 0xCD, 0x00, 0x01, GetParam()};
  Capabilities c;
  parse_capabilities(payload.data(), payload.size(), c);
  EXPECT_EQ(c.out_silent_value, GetParam());
}

INSTANTIATE_TEST_SUITE_P(Values, MideaLanOutSilentValueTest, ::testing::Values(0x00, 0x01, 0x02, 0x03));

// C-06: Midea's app offers out silent for 1 (indoor unit), 2 (outdoor unit) and 3 (both); msmart-ng only for
// 1 and 3.
TEST(MideaLanCapabilitiesTest, OutSilentSupported) {
  for (uint8_t value : {0x00, 0x01, 0x02, 0x03, 0x04}) {
    const std::vector<uint8_t> payload{0xB5, 0x01, 0xCD, 0x00, 0x01, value};
    Capabilities c;
    parse_capabilities(payload.data(), payload.size(), c);
    EXPECT_EQ(c.out_silent, value >= 1 && value <= 3) << int(value);
  }
}

// TestCapabilityBodyParsing.test_b5_sound_presence_yields_true_capability: the entry being there is
// enough.
// CONFLICT (C-05, decided for Midea's app): msmart-ng and Midea's app plugins support sound only for the
// value 1, so the value 0 here is not supported.
TEST(MideaLanCapabilitiesTest, SoundByPresence) {
  const std::vector<uint8_t> payload{0xB5, 0x01, 0x2C, 0x02, 0x01, 0x00};
  Capabilities c;
  parse_capabilities(payload.data(), payload.size(), c);
  EXPECT_FALSE(c.sound);

  const std::vector<uint8_t> supported{0xB5, 0x01, 0x2C, 0x02, 0x01, 0x01};
  parse_capabilities(supported.data(), supported.size(), c);
  EXPECT_TRUE(c.sound);
}

// test_message_query_b5_ieco_reports_support: start and end bytes, 8 is ECOMaster
struct IecoCase {
  uint8_t start;
  uint8_t end;
  bool supported;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const IecoCase &c, std::ostream *os) { *os << int(c.start) << ", " << int(c.end); }

class MideaLanIecoTest : public ::testing::TestWithParam<IecoCase> {};

TEST_P(MideaLanIecoTest, Support) {
  const IecoCase &c = GetParam();
  Capabilities capabilities = parse_one({0xE3, 0x00, 0x02, c.start, c.end});
  EXPECT_EQ(capabilities.ieco_cool() || capabilities.ieco_heat(), c.supported);
}

INSTANTIATE_TEST_SUITE_P(Values, MideaLanIecoTest,
                         ::testing::Values(IecoCase{1, 0, true}, IecoCase{0, 2, true}, IecoCase{8, 8, true},
                                           IecoCase{0, 0, false}));

// test_message_query_b5_ieco_single_byte
TEST(MideaLanCapabilitiesTest, IecoStartOnly) {
  Capabilities c = parse_one({0xE3, 0x00, 0x01, 0x03});
  EXPECT_TRUE(c.ieco_cool() || c.ieco_heat());
}

// test_message_notify2_b5_self_clean_is_capability_only, test_message_notify2_b5_ieco_is_capability_only:
// in a notification, these ids say what is supported, not what is running
TEST(MideaLanCapabilitiesTest, NotificationSupportIsNotState) {
  State state;
  parse_body(NOTIFY, {0xB5, 0x01, 0x39, 0x00, 0x01, 0x01, 0x00}, state);
  EXPECT_FALSE(state.self_clean);

  parse_body(NOTIFY, {0xB5, 0x01, 0xE3, 0x00, 0x02, 0x01, 0x01, 0x00}, state);
  EXPECT_FALSE(state.ieco);
}

}  // namespace esphome::mideai_protocol::testing::midea_lan
