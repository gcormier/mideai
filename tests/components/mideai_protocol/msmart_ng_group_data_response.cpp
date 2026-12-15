// Derived from msmart-ng msmart/device/AC/test_command.py (MIT), see msmart_ng.md.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <ostream>
#include <string_view>
#include <vector>

#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::msmart_ng {

// Energy is reported in steps of 0.01 kWh and 0.1 W.
static constexpr float ENERGY_TOLERANCE = 0.005f;

static void expect_value(float actual, float expected, std::string_view source) {
  if (std::isnan(expected)) {
    EXPECT_TRUE(std::isnan(actual)) << source << ": " << actual;
  } else {
    EXPECT_NEAR(actual, expected, ENERGY_TOLERANCE) << source;
  }
}

struct EnergyCase {
  std::string_view source;
  std::string_view hex;
  float total;
  float current;
  float real_time_power;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const EnergyCase &c, std::ostream *os) { *os << c.source; }

// test_energy_usage: BCD values. All zero means the unit has no energy monitoring.
class MsmartNgEnergyBcdTest : public ::testing::TestWithParam<EnergyCase> {};

TEST_P(MsmartNgEnergyBcdTest, Decodes) {
  const EnergyCase &c = GetParam();
  State state;
  ParseResult result = parse_hex(c.hex, state);

  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE) << c.source;
  ASSERT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_4) << c.source;
  expect_value(state.total_energy, c.total, c.source);
  expect_value(state.current_energy, c.current, c.source);
  expect_value(state.real_time_power, c.real_time_power, c.source);
}

INSTANTIATE_TEST_SUITE_P(
    Frames, MsmartNgEnergyBcdTest,
    ::testing::Values(EnergyCase{"https://github.com/mill1000/midea-msmart/pull/116#issuecomment-2181633174",
                                 "aa1fac00000000000303c121014400067920000000000000000000000000aabf", 679.2f, 0, 0},
                      EnergyCase{"https://github.com/mill1000/midea-msmart/pull/116#issuecomment-2191412432",
                                 "aa20ac00000000000203c121014400564a02640000000014ae0000000000041a22", 5650.02f,
                                 1514.0f, 0},
                      EnergyCase{"https://github.com/mill1000/midea-msmart/pull/116#issuecomment-2218753545",
                                 "aa20ac00000000000303c1210144000000000000000000000000000000000843bc", NAN, NAN, NAN}));

// test_binary_energy_usage
class MsmartNgEnergyBinaryTest : public ::testing::TestWithParam<EnergyCase> {};

TEST_P(MsmartNgEnergyBinaryTest, Decodes) {
  const EnergyCase &c = GetParam();
  State state;
  ParseResult result = parse_hex(c.hex, state);

  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE) << c.source;
  ASSERT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_4) << c.source;
  expect_value(state.total_energy_binary, c.total, c.source);
  expect_value(state.current_energy_binary, c.current, c.source);
  expect_value(state.real_time_power_binary, c.real_time_power, c.source);
}

INSTANTIATE_TEST_SUITE_P(
    Frames, MsmartNgEnergyBinaryTest,
    ::testing::Values(EnergyCase{"https://github.com/mill1000/midea-ac-py/issues/204#issuecomment-2314705021",
                                 "aa22ac00000000000803c1210144000005e00000000000000006000aeb000000487a5e", 150.4f, 0.6f,
                                 279.5f},
                      EnergyCase{"https://github.com/mill1000/midea-msmart/pull/116#issuecomment-2218753545",
                                 "aa20ac00000000000303c1210144000000000000000000000000000000000843bc", NAN, NAN, NAN}));

// test_humidity
TEST(MsmartNgGroupDataTest, Humidity) {
  // Unit with a humidity sensor
  // https://github.com/mill1000/midea-msmart/pull/116#issuecomment-2218019069
  State state;
  ParseResult result = parse_hex("aa20ac00000000000303c12101453f546c005d0a000000de1f0000ba9a0004af9c", state);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.indoor_humidity, 63);

  // Unit without one
  // https://github.com/mill1000/midea-msmart/pull/116#issuecomment-2192724566
  state.indoor_humidity = 50;
  result = parse_hex("aa1fac00000000000303c1210145000000000000000000000000000000001aed", state);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.indoor_humidity, 0);
}

// test_defrost
TEST(MsmartNgGroupDataTest, Defrost) {
  // Defrosting
  // https://github.com/mill1000/midea-msmart/issues/248#issue-4000765033
  std::vector<uint8_t> defrosting = from_hex("c12101451e4f2b5e003c01000000692900cf7e0001bb38");
  State state;
  EXPECT_EQ(parse_group_data(defrosting.data(), defrosting.size(), state), ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_TRUE(state.defrost);
  // C-09: byte 8 is the outdoor fan target, read only from the 21-byte layout. This string carries the
  // CRC-8 and the checksum after it (23 bytes), so the first 21 bytes are the payload.
  EXPECT_EQ(parse_group_data(defrosting.data(), 21, state), ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.outdoor_fan_target_speed, 0);  // the outdoor fan stops while defrosting

  // Not defrosting
  // https://github.com/mill1000/midea-msmart/issues/248#issuecomment-3982072261
  std::vector<uint8_t> not_defrosting = from_hex("c12101451e4dcf5e611f00000052ad2900cf7e0002");
  EXPECT_EQ(parse_group_data(not_defrosting.data(), not_defrosting.size(), state), ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_FALSE(state.defrost);
  EXPECT_EQ(state.outdoor_fan_target_speed, 776);  // 0x61 * 8
}

// test_group1_response, made-up payload
TEST(MsmartNgGroupDataTest, Group1OutdoorUnit) {
  std::vector<uint8_t> payload = from_hex("c10000411c1d0001e800472666582d0000000000");
  State state;

  EXPECT_EQ(parse_group_data(payload.data(), payload.size(), state), ResponseType::RESPONSE_TYPE_GROUP_1);
  EXPECT_EQ(state.compressor_frequency, 28);
  EXPECT_EQ(state.target_compressor_frequency, 29);
  EXPECT_EQ(state.compressor_current, 1);
  EXPECT_EQ(state.compressor_voltage, 232);
  EXPECT_FLOAT_EQ(state.indoor_ambient_temperature, 20.5f);   // T1: (71 - 30) / 2
  EXPECT_FLOAT_EQ(state.indoor_coil_temperature, 4.0f);       // T2: (38 - 30) / 2
  EXPECT_FLOAT_EQ(state.outdoor_coil_temperature, 26.0f);     // T3: (102 - 50) / 2
  EXPECT_FLOAT_EQ(state.outdoor_ambient_temperature, 19.0f);  // T4: (88 - 50) / 2
  EXPECT_EQ(state.discharge_pipe_temperature, 45);
}

// test_group2_response, made-up payload
TEST(MsmartNgGroupDataTest, Group2IndoorFan) {
  std::vector<uint8_t> payload = from_hex("c100004234350000100000000000000000000000");
  State state;

  EXPECT_EQ(parse_group_data(payload.data(), payload.size(), state), ResponseType::RESPONSE_TYPE_GROUP_2);
  EXPECT_EQ(state.indoor_fan_target_speed, 416);
  EXPECT_EQ(state.indoor_fan_actual_speed, 424);
  EXPECT_TRUE(state.water_pump_running);
}

// test_group7_response, made-up payload
TEST(MsmartNgGroupDataTest, Group7OutdoorUnitPower) {
  std::vector<uint8_t> payload = from_hex("c10000470000000000000d010000000000000000");
  State state;

  EXPECT_EQ(parse_group_data(payload.data(), payload.size(), state), ResponseType::RESPONSE_TYPE_GROUP_7);
  EXPECT_EQ(state.outdoor_unit_power, 269);  // 13 + 256 * 1, little endian
}

// test_group11_response, made-up payload
TEST(MsmartNgGroupDataTest, Group11LouverAngles) {
  std::vector<uint8_t> payload = from_hex("c100004b0064006400486400f000000000000000");
  State state;

  EXPECT_EQ(parse_group_data(payload.data(), payload.size(), state), ResponseType::RESPONSE_TYPE_GROUP_11);
  EXPECT_EQ(state.horizontal_louvers_angle, 72);
  EXPECT_EQ(state.vertical_louvers_angle, 240);
}

}  // namespace esphome::mideai_protocol::testing::msmart_ng
