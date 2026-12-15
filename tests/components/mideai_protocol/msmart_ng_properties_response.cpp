// Derived from msmart-ng msmart/device/AC/test_command.py (MIT), see msmart_ng.md.

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <optional>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::msmart_ng {

// TestPropertiesResponse.test_decode
struct DecodeCase {
  PropertyId id;
  std::vector<uint8_t> data;
  std::optional<uint8_t> expected;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const DecodeCase &c, std::ostream *os) {
  *os << "property 0x" << std::hex << static_cast<uint16_t>(c.id) << " data";
  for (uint8_t b : c.data)
    *os << " " << int(b);
}

class MsmartNgDecodePropertyTest : public ::testing::TestWithParam<DecodeCase> {};

TEST_P(MsmartNgDecodePropertyTest, Decodes) {
  const DecodeCase &c = GetParam();
  EXPECT_EQ(decode_property(c.id, c.data.data(), c.data.size()), c.expected)
      << "property 0x" << std::hex << static_cast<uint16_t>(c.id);
}

INSTANTIATE_TEST_SUITE_P(Properties, MsmartNgDecodePropertyTest,
                         ::testing::Values(
                             // Breeze away: 0x02 on, 0x01 off
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZE_AWAY, {0x02}, 1},
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZE_AWAY, {0x01}, 0},
                             // Breezeless: any non-zero value is on
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZELESS, {0x01}, 1},
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZELESS, {0x00}, 0},
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZELESS, {0x02}, 1},
                             // Breeze control: passed through
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZE_CONTROL, {0x04}, 0x04},
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZE_CONTROL, {0x00}, 0x00},
                             // Breeze away direction: passed through
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZE_AWAY_DIRECTION, {0x02}, 0x02},
                             DecodeCase{PropertyId::PROPERTY_ID_BREEZE_AWAY_DIRECTION, {0x03}, 0x03},
                             // Sound: 0x01 on, 0x00 off
                             DecodeCase{PropertyId::PROPERTY_ID_SOUND, {0x01}, 1},
                             DecodeCase{PropertyId::PROPERTY_ID_SOUND, {0x00}, 0},
                             // iECO: 2 bytes: number, switch
                             DecodeCase{PropertyId::PROPERTY_ID_IECO, {0x00, 0x00}, 0},
                             DecodeCase{PropertyId::PROPERTY_ID_IECO, {0x00, 0x01}, 1},
                             // Cascade: 2 bytes: wind around, wind around up and down
                             DecodeCase{PropertyId::PROPERTY_ID_CASCADE, {0x00, 0x00}, 0},
                             DecodeCase{PropertyId::PROPERTY_ID_CASCADE, {0x01, 0x01}, 1},
                             DecodeCase{PropertyId::PROPERTY_ID_CASCADE, {0x01, 0x02}, 2},
                             // Fresh air: 3 bytes: power, fan speed, fixed 0xFF
                             DecodeCase{PropertyId::PROPERTY_ID_FRESH_AIR, {0x01, 0x64, 0xFF}, 100},
                             DecodeCase{PropertyId::PROPERTY_ID_FRESH_AIR, {0x01, 0x3C, 0xFF}, 60},
                             DecodeCase{PropertyId::PROPERTY_ID_FRESH_AIR, {0x00, 0x28, 0xFF}, 0},
                             // Outdoor silent: 0x03 on, 0x00 off
                             DecodeCase{PropertyId::PROPERTY_ID_OUT_SILENT, {0x03}, 1},
                             DecodeCase{PropertyId::PROPERTY_ID_OUT_SILENT, {0x00}, 0},
                             // Not decoded
                             DecodeCase{PropertyId::PROPERTY_ID_INDOOR_HUMIDITY, {0x01}, std::nullopt},
                             DecodeCase{PropertyId::PROPERTY_ID_BUZZER, {0x01}, std::nullopt}));

// Values no response here sends, so a test can tell a written field from an untouched one.
static State unset_angles() {
  State state;
  state.swing_horizontal_angle = 0xFF;
  state.swing_vertical_angle = 0xFF;
  state.breeze_control = 0xFF;
  return state;
}

static ParseResult parse(const std::vector<uint8_t> &frame, State &state) {
  Capabilities capabilities;
  return parse_frame(frame.data(), frame.size(), state, capabilities);
}

// test_properties_parsing. Includes INDOOR_HUMIDITY, which is not decoded.
// https://github.com/mill1000/midea-ac-py/issues/60#issuecomment-1936976587
TEST(MsmartNgPropertiesTest, Parses) {
  State state = unset_angles();
  ParseResult result = parse(from_hex("aa21ac00000000000303b10409000001000a00000100150000012b1e020000005fa3"), state);

  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_PROPERTIES);
  EXPECT_EQ(state.swing_horizontal_angle, 0);
  EXPECT_EQ(state.swing_vertical_angle, 0);
  // msmart-ng does not decode 0x0015; the frame carries 43 % (C-07)
  EXPECT_EQ(state.indoor_humidity, 43);
}

// test_properties_ack: answer to a set properties command. The unit did not support SWING_UD_ANGLE
// (result 0x11); msmart-ng still stores the value it sent back.
// https://github.com/mill1000/midea-msmart/issues/97#issuecomment-1949495900
TEST(MsmartNgPropertiesTest, Acknowledgement) {
  State state = unset_angles();
  ParseResult result = parse(from_hex("aa18ac00000000000302b0020a0000013209001101000089a4"), state);

  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_PROPERTIES);
  EXPECT_EQ(state.swing_horizontal_angle, 50);
  EXPECT_EQ(state.swing_vertical_angle, 0);
}

// test_properties_notify: an unrequested 0xB5 with frame type 0x05 is not decoded
// https://github.com/mill1000/midea-msmart/issues/122
TEST(MsmartNgPropertiesTest, NotificationIsIgnored) {
  State state;
  Capabilities capabilities;
  std::vector<uint8_t> frame = from_hex("aa1aac00000000000205b50310060101090001010a000101dcbcb4");

  ParseResult result = parse_frame(frame.data(), frame.size(), state, capabilities);

  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_OTHER);
  EXPECT_FALSE(capabilities.swing_vertical_angle);
  EXPECT_FALSE(capabilities.swing_horizontal_angle);
}

// test_properties_unknown_and_invalid: unknown id 0x001E and BUZZER, which is not decoded
// https://github.com/mill1000/midea-ac-py/issues/128#issuecomment-2098342003
TEST(MsmartNgPropertiesTest, UnknownAndNotDecoded) {
  State state;
  ParseResult result = parse(from_hex("aa1bac00000000000202b0021e001004001000001a00000100000e18"), state);

  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_PROPERTIES);
}

// test_properties_execution_failed: BREEZE_CONTROL reports result 0x11
// https://github.com/mill1000/midea-msmart/issues/161#issuecomment-2282839178
TEST(MsmartNgPropertiesTest, ExecutionFailed) {
  State state;
  ParseResult result = parse(from_hex("aa18ac00000000000302b00243001101041a00000100002ce5"), state);

  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_PROPERTIES);
}

}  // namespace esphome::mideai_protocol::testing::msmart_ng
