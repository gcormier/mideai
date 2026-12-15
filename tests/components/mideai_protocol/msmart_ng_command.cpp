// Derived from msmart-ng msmart/device/AC/test_command.py (MIT), see msmart_ng.md.

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/frame.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::msmart_ng {

static constexpr uint8_t AIR_CONDITIONER = static_cast<uint8_t>(DeviceType::DEVICE_TYPE_AIR_CONDITIONER);
static constexpr uint8_t QUERY = static_cast<uint8_t>(FrameType::FRAME_TYPE_QUERY);

// TestCommand.test_frame
// CONFLICT (C-10, decided): msmart-ng sends 41 81 00 ff 03 ff 00 02, 12 zeros and 03, from Midea's 2018
// plugin. We send what Midea's own Wi-Fi module sends: 41 81 00 ff and 16 zeros. The units answer both.
TEST(MsmartNgCommandTest, FramesGetStateCommand) {
  const std::vector<uint8_t> expected_payload = from_hex("418100ff000000000000000000000000000000001136");

  Frame frame = GetStateCommand{}.to_frame(0x11);

  EXPECT_EQ(validate_frame(frame.data.data(), frame.size, DeviceType::DEVICE_TYPE_AIR_CONDITIONER),
            FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(slice(frame, 10, -1), expected_payload);
  EXPECT_EQ(frame.data[1], expected_payload.size() + FRAME_HEADER_LENGTH);
  EXPECT_EQ(frame.data[2], AIR_CONDITIONER);
  EXPECT_EQ(frame.data[9], QUERY);
}

// TestGetPropertiesCommand.test_payload, not based on a real world sample
TEST(MsmartNgCommandTest, GetPropertiesPayload) {
  GetPropertiesCommand command;
  ASSERT_TRUE(command.add(PropertyId::PROPERTY_ID_INDOOR_HUMIDITY));
  ASSERT_TRUE(command.add(PropertyId::PROPERTY_ID_SWING_UD_ANGLE));

  std::vector<uint8_t> payload = slice(command.to_frame(0), 10, -1);

  ASSERT_GE(payload.size(), 4u);
  EXPECT_EQ(payload[0], 0xB1);
  EXPECT_EQ(payload[1], 2);
  // Ids are little endian
  EXPECT_EQ(payload[2], 0x15);
  EXPECT_EQ(payload[3], 0x00);
}

// TestSetPropertiesCommand.test_encode
struct EncodeCase {
  PropertySetting setting;
  std::vector<uint8_t> expected;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const EncodeCase &c, std::ostream *os) {
  *os << "property 0x" << std::hex << static_cast<uint16_t>(c.setting.id) << " value " << std::dec
      << int(c.setting.value);
}

class MsmartNgEncodePropertyTest : public ::testing::TestWithParam<EncodeCase> {};

TEST_P(MsmartNgEncodePropertyTest, Encodes) {
  const EncodeCase &c = GetParam();
  uint8_t out[MAX_PROPERTY_LENGTH]{};
  size_t length = encode_property(c.setting, out, sizeof(out));
  EXPECT_EQ(std::vector<uint8_t>(out, out + length), c.expected);
}

static std::vector<uint8_t> ieco_bytes(uint8_t number, uint8_t on) {
  std::vector<uint8_t> bytes{0, number, on};
  bytes.resize(13, 0);
  return bytes;
}

INSTANTIATE_TEST_SUITE_P(Properties, MsmartNgEncodePropertyTest,
                         ::testing::Values(
                             // Breeze away: 0x02 on, 0x01 off
                             EncodeCase{{PropertyId::PROPERTY_ID_BREEZE_AWAY, 1}, {0x02}},
                             EncodeCase{{PropertyId::PROPERTY_ID_BREEZE_AWAY, 0}, {0x01}},
                             // Breezeless: flag
                             EncodeCase{{PropertyId::PROPERTY_ID_BREEZELESS, 1}, {0x01}},
                             EncodeCase{{PropertyId::PROPERTY_ID_BREEZELESS, 0}, {0x00}},
                             // Breeze control: passed through
                             EncodeCase{{PropertyId::PROPERTY_ID_BREEZE_CONTROL, 0x04}, {0x04}},
                             EncodeCase{{PropertyId::PROPERTY_ID_BREEZE_CONTROL, 0x00}, {0x00}},
                             // Breeze away direction: passed through
                             EncodeCase{{PropertyId::PROPERTY_ID_BREEZE_AWAY_DIRECTION, 0x02}, {0x02}},
                             EncodeCase{{PropertyId::PROPERTY_ID_BREEZE_AWAY_DIRECTION, 0x03}, {0x03}},
                             // Buzzer and sound: 0x01 on, 0x00 off
                             EncodeCase{{PropertyId::PROPERTY_ID_BUZZER, 1}, {0x01}},
                             EncodeCase{{PropertyId::PROPERTY_ID_BUZZER, 0}, {0x00}},
                             EncodeCase{{PropertyId::PROPERTY_ID_SOUND, 1}, {0x01}},
                             EncodeCase{{PropertyId::PROPERTY_ID_SOUND, 0}, {0x00}},
                             // iECO: 13 bytes: frame, number, switch, then zero
                             EncodeCase{{PropertyId::PROPERTY_ID_IECO, 1, 1}, ieco_bytes(1, 1)},
                             EncodeCase{{PropertyId::PROPERTY_ID_IECO, 0, 1}, ieco_bytes(1, 0)},
                             // Cascade: 2 bytes: wind around, wind around up and down
                             EncodeCase{{PropertyId::PROPERTY_ID_CASCADE, 0}, {0, 0}},
                             EncodeCase{{PropertyId::PROPERTY_ID_CASCADE, 1}, {1, 1}},
                             EncodeCase{{PropertyId::PROPERTY_ID_CASCADE, 2}, {1, 2}},
                             // Fresh air: 3 bytes: power, fan speed, fixed 0xFF
                             EncodeCase{{PropertyId::PROPERTY_ID_FRESH_AIR, 100}, {0x01, 0x64, 0xFF}},
                             EncodeCase{{PropertyId::PROPERTY_ID_FRESH_AIR, 60}, {0x01, 0x3C, 0xFF}},
                             EncodeCase{{PropertyId::PROPERTY_ID_FRESH_AIR, 0}, {0x00, 0x00, 0xFF}},
                             // Outdoor silent: 0x03 on, 0x00 off
                             EncodeCase{{PropertyId::PROPERTY_ID_OUT_SILENT, 1}, {0x03}},
                             EncodeCase{{PropertyId::PROPERTY_ID_OUT_SILENT, 0}, {0x00}},
                             // Not supported: nothing is written
                             EncodeCase{{PropertyId::PROPERTY_ID_ANION, 1}, {}}));

// TestSetPropertiesCommand.test_payload, not based on a real world sample
TEST(MsmartNgCommandTest, SetPropertiesPayload) {
  SetPropertiesCommand command;
  ASSERT_TRUE(command.add({PropertyId::PROPERTY_ID_SWING_UD_ANGLE, 25}));
  ASSERT_TRUE(command.add({PropertyId::PROPERTY_ID_SWING_LR_ANGLE, 75}));

  std::vector<uint8_t> payload = slice(command.to_frame(0), 10, -1);

  ASSERT_GE(payload.size(), 6u);
  EXPECT_EQ(payload[0], 0xB0);
  EXPECT_EQ(payload[1], 2);
  EXPECT_EQ(payload[2], 0x09);
  EXPECT_EQ(payload[3], 0x00);
  EXPECT_EQ(payload[4], 1);   // value length
  EXPECT_EQ(payload[5], 25);  // value
}

// TestSetFollowMeTemperatureCommand.test_payload_layout
// CONFLICT (C-22, decided): msmart-ng sends 41 23 00 ff 01 T and zero padding. We send the state query with
// the temperature, 41 81 00 ff 01 T, as Midea's wall controller. authors_first_dimstal_unit accepts both.
TEST(MsmartNgCommandTest, FollowMePayloadLayout) {
  SetFollowMeTemperatureCommand command;
  command.temperature = 23.0f;
  Frame frame = command.to_frame(0);

  EXPECT_EQ(frame.data[0], FRAME_START);
  EXPECT_EQ(frame.data[2], AIR_CONDITIONER);
  EXPECT_EQ(frame.data[9], QUERY);

  // Without header, message id, CRC and checksum
  std::vector<uint8_t> payload = slice(frame, 10, -3);
  // 23 C is 23 * 2 + 50 = 96 (0x60)
  EXPECT_EQ(payload, from_hex("418100ff0160000200000000000000000000000003"));

  EXPECT_EQ(validate_frame(frame.data.data(), frame.size, DeviceType::DEVICE_TYPE_AIR_CONDITIONER),
            FrameError::FRAME_ERROR_NONE);
}

// TestSetFollowMeTemperatureCommand.test_temperature_encoding
TEST(MsmartNgCommandTest, FollowMeTemperatureEncoding) {
  auto encode = &SetFollowMeTemperatureCommand::encode_temperature;

  // T * 2 + 50
  EXPECT_EQ(encode(0.0f), 50);
  EXPECT_EQ(encode(20.0f), 90);
  EXPECT_EQ(encode(23.5f), 97);
  EXPECT_EQ(encode(37.0f), 124);

  // Rounds to the nearest half degree
  EXPECT_EQ(encode(23.2f), encode(23.0f));
  EXPECT_EQ(encode(23.3f), encode(23.5f));
  EXPECT_EQ(encode(23.7f), encode(23.5f));
  EXPECT_EQ(encode(23.8f), encode(24.0f));

  // No temperature, as msmart-ng sends for None
  EXPECT_EQ(encode(NAN), 0xFF);
}

// TestGetGroupDataCommand.test_group_command_payload
TEST(MsmartNgCommandTest, GroupDataPayload) {
  for (uint8_t group : {1, 2, 4, 5, 7, 11}) {
    GetGroupDataCommand command{group};
    std::vector<uint8_t> payload = slice(command.to_frame(0), 10, -1);

    ASSERT_GE(payload.size(), 4u) << "group " << int(group);
    EXPECT_EQ(payload[3], 0x40 | group) << "group " << int(group);
  }
}

}  // namespace esphome::mideai_protocol::testing::msmart_ng
