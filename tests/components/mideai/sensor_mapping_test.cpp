// The sensors' mapping: which value, from which responses, and which group each needs.

#include <gtest/gtest.h>

#include <cmath>

#include "esphome/components/mideai_sensors/sensor_mapping.h"

namespace esphome::mideai_sensors::testing {

using mideai_protocol::ResponseType;
using mideai_protocol::State;

static constexpr size_t COUNT = static_cast<size_t>(SensorType::SENSOR_TYPE_COUNT);

// The state's sensors need no extra poll; the others name their group.
TEST(SensorMappingTest, Groups) {
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_INDOOR_TEMPERATURE), 0);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_OUTDOOR_TEMPERATURE), 0);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_HUMIDITY_SETPOINT), 0);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_ERROR_CODE), 0);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_POWER_OFF_TIMER), 0);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_COMPRESSOR_FREQUENCY), 1);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_DISCHARGE_TEMPERATURE), 1);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_INDOOR_FAN_ACTUAL_SPEED), 2);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_OUTDOOR_FAN_ACTUAL_SPEED), 3);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_ENERGY), 4);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_POWER), 4);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_INDOOR_HUMIDITY), 5);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_COMPRESSOR_HOURS), 5);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_OUTDOOR_UNIT_POWER), 7);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_VERTICAL_LOUVER_ANGLE), 11);
  EXPECT_EQ(sensor_group(SensorType::SENSOR_TYPE_COUNT), 0);
}

// Every sensor is updated by the response of its group (the state for group 0), and by nothing unrelated.
TEST(SensorMappingTest, EachSensorHasItsSource) {
  const ResponseType group_response[] = {
      ResponseType::RESPONSE_TYPE_STATE,   ResponseType::RESPONSE_TYPE_GROUP_1, ResponseType::RESPONSE_TYPE_GROUP_2,
      ResponseType::RESPONSE_TYPE_GROUP_3, ResponseType::RESPONSE_TYPE_GROUP_4, ResponseType::RESPONSE_TYPE_GROUP_5,
      ResponseType::RESPONSE_TYPE_NONE,    ResponseType::RESPONSE_TYPE_GROUP_7, ResponseType::RESPONSE_TYPE_NONE,
      ResponseType::RESPONSE_TYPE_NONE,    ResponseType::RESPONSE_TYPE_NONE,    ResponseType::RESPONSE_TYPE_GROUP_11,
  };
  for (size_t i = 0; i < COUNT; i++) {
    const auto type = static_cast<SensorType>(i);
    const uint8_t group = sensor_group(type);
    ASSERT_LT(group, sizeof(group_response) / sizeof(group_response[0])) << i;
    EXPECT_TRUE(sensor_updated_by(type, group_response[group])) << i;
    EXPECT_FALSE(sensor_updated_by(type, ResponseType::RESPONSE_TYPE_CAPABILITIES)) << i;
    EXPECT_FALSE(sensor_updated_by(type, ResponseType::RESPONSE_TYPE_OTHER)) << i;
    EXPECT_FALSE(sensor_updated_by(type, ResponseType::RESPONSE_TYPE_PROPERTIES)) << i;
  }
  EXPECT_FALSE(sensor_updated_by(SensorType::SENSOR_TYPE_COUNT, ResponseType::RESPONSE_TYPE_STATE));
}

// A group sensor is not published from the state, where its field is only the default.
TEST(SensorMappingTest, GroupSensorsIgnoreTheState) {
  EXPECT_FALSE(sensor_updated_by(SensorType::SENSOR_TYPE_OUTDOOR_FAN_ACTUAL_SPEED, ResponseType::RESPONSE_TYPE_STATE));
  EXPECT_FALSE(sensor_updated_by(SensorType::SENSOR_TYPE_ENERGY, ResponseType::RESPONSE_TYPE_STATE));
  EXPECT_FALSE(sensor_updated_by(SensorType::SENSOR_TYPE_INDOOR_TEMPERATURE, ResponseType::RESPONSE_TYPE_GROUP_1));
}

// The unrequested reports carry some of the same values.
TEST(SensorMappingTest, Reports) {
  const auto sensor_report = ResponseType::RESPONSE_TYPE_SENSOR_REPORT;
  const auto outdoor_report = ResponseType::RESPONSE_TYPE_OUTDOOR_UNIT_REPORT;
  EXPECT_TRUE(sensor_updated_by(SensorType::SENSOR_TYPE_INDOOR_TEMPERATURE, sensor_report));
  EXPECT_TRUE(sensor_updated_by(SensorType::SENSOR_TYPE_OUTDOOR_TEMPERATURE, sensor_report));
  EXPECT_TRUE(sensor_updated_by(SensorType::SENSOR_TYPE_INDOOR_HUMIDITY, sensor_report));
  EXPECT_TRUE(sensor_updated_by(SensorType::SENSOR_TYPE_COMPRESSOR_FREQUENCY, outdoor_report));
  EXPECT_TRUE(sensor_updated_by(SensorType::SENSOR_TYPE_INDOOR_COIL_TEMPERATURE, outdoor_report));
  EXPECT_TRUE(sensor_updated_by(SensorType::SENSOR_TYPE_OUTDOOR_COIL_TEMPERATURE, outdoor_report));
  EXPECT_TRUE(sensor_updated_by(SensorType::SENSOR_TYPE_DISCHARGE_TEMPERATURE, outdoor_report));
  EXPECT_TRUE(sensor_updated_by(SensorType::SENSOR_TYPE_POWER, outdoor_report));
  EXPECT_FALSE(sensor_updated_by(SensorType::SENSOR_TYPE_OUTDOOR_AMBIENT_TEMPERATURE, outdoor_report));
  EXPECT_FALSE(sensor_updated_by(SensorType::SENSOR_TYPE_ENERGY, outdoor_report));
  EXPECT_FALSE(sensor_updated_by(SensorType::SENSOR_TYPE_ERROR_CODE, sensor_report));
}

// Each sensor shows its own field.
TEST(SensorMappingTest, Values) {
  State state;
  state.indoor_temperature = 21.4f;
  state.outdoor_temperature = -3.2f;
  state.target_humidity = 55;
  state.error_code = 7;
  state.power_on_timer = 90;
  state.power_off_timer = 30;
  state.compressor_frequency = 48;
  state.target_compressor_frequency = 52;
  state.compressor_current = 4;
  state.compressor_voltage = 230;
  state.indoor_ambient_temperature = 20.5f;
  state.indoor_coil_temperature = 38.0f;
  state.outdoor_coil_temperature = -6.5f;
  state.outdoor_ambient_temperature = -2.0f;
  state.discharge_pipe_temperature = 71;
  state.indoor_fan_actual_speed = 800;
  state.indoor_fan_target_speed = 880;
  state.outdoor_fan_actual_speed = 792;
  state.total_energy = 2587.14f;
  state.current_energy = 1.25f;
  state.real_time_power = 612.5f;
  state.indoor_humidity = 41;
  state.outdoor_fan_target_speed = 800;
  state.compressor_current_runtime = 640;
  state.compressor_cumulative_hours = 3667;
  state.outdoor_unit_power = 540;
  state.horizontal_louvers_angle = 45;
  state.vertical_louvers_angle = 30;
  const std::pair<SensorType, float> expected[] = {
      {SensorType::SENSOR_TYPE_INDOOR_TEMPERATURE, 21.4f},
      {SensorType::SENSOR_TYPE_OUTDOOR_TEMPERATURE, -3.2f},
      {SensorType::SENSOR_TYPE_HUMIDITY_SETPOINT, 55},
      {SensorType::SENSOR_TYPE_ERROR_CODE, 7},
      {SensorType::SENSOR_TYPE_POWER_ON_TIMER, 90},
      {SensorType::SENSOR_TYPE_POWER_OFF_TIMER, 30},
      {SensorType::SENSOR_TYPE_COMPRESSOR_FREQUENCY, 48},
      {SensorType::SENSOR_TYPE_COMPRESSOR_TARGET_FREQUENCY, 52},
      {SensorType::SENSOR_TYPE_COMPRESSOR_CURRENT, 4},
      {SensorType::SENSOR_TYPE_COMPRESSOR_VOLTAGE, 230},
      {SensorType::SENSOR_TYPE_INDOOR_AMBIENT_TEMPERATURE, 20.5f},
      {SensorType::SENSOR_TYPE_INDOOR_COIL_TEMPERATURE, 38.0f},
      {SensorType::SENSOR_TYPE_OUTDOOR_COIL_TEMPERATURE, -6.5f},
      {SensorType::SENSOR_TYPE_OUTDOOR_AMBIENT_TEMPERATURE, -2.0f},
      {SensorType::SENSOR_TYPE_DISCHARGE_TEMPERATURE, 71},
      {SensorType::SENSOR_TYPE_INDOOR_FAN_ACTUAL_SPEED, 800},
      {SensorType::SENSOR_TYPE_INDOOR_FAN_TARGET_SPEED, 880},
      {SensorType::SENSOR_TYPE_OUTDOOR_FAN_ACTUAL_SPEED, 792},
      {SensorType::SENSOR_TYPE_ENERGY, 2587.14f},
      {SensorType::SENSOR_TYPE_CURRENT_ENERGY, 1.25f},
      {SensorType::SENSOR_TYPE_POWER, 612.5f},
      {SensorType::SENSOR_TYPE_INDOOR_HUMIDITY, 41},
      {SensorType::SENSOR_TYPE_OUTDOOR_FAN_TARGET_SPEED, 800},
      {SensorType::SENSOR_TYPE_COMPRESSOR_RUNTIME, 640},
      {SensorType::SENSOR_TYPE_COMPRESSOR_HOURS, 3667},
      {SensorType::SENSOR_TYPE_OUTDOOR_UNIT_POWER, 540},
      {SensorType::SENSOR_TYPE_HORIZONTAL_LOUVER_ANGLE, 45},
      {SensorType::SENSOR_TYPE_VERTICAL_LOUVER_ANGLE, 30},
  };
  static_assert(sizeof(expected) / sizeof(expected[0]) == COUNT, "every sensor");
  for (const auto &[type, value] : expected)
    EXPECT_FLOAT_EQ(sensor_value(type, state), value) << static_cast<int>(type);
  EXPECT_TRUE(std::isnan(sensor_value(SensorType::SENSOR_TYPE_COUNT, state)));
}

// 0 is "none" for the humidities, the compressor's run times; NAN stays NAN.
TEST(SensorMappingTest, Unknown) {
  State state;
  EXPECT_TRUE(std::isnan(sensor_value(SensorType::SENSOR_TYPE_INDOOR_TEMPERATURE, state)));
  EXPECT_TRUE(std::isnan(sensor_value(SensorType::SENSOR_TYPE_ENERGY, state)));
  EXPECT_TRUE(std::isnan(sensor_value(SensorType::SENSOR_TYPE_HUMIDITY_SETPOINT, state)));
  EXPECT_TRUE(std::isnan(sensor_value(SensorType::SENSOR_TYPE_INDOOR_HUMIDITY, state)));
  EXPECT_TRUE(std::isnan(sensor_value(SensorType::SENSOR_TYPE_COMPRESSOR_RUNTIME, state)));
  EXPECT_TRUE(std::isnan(sensor_value(SensorType::SENSOR_TYPE_COMPRESSOR_HOURS, state)));
  // A stopped fan, no timer and no error are real values
  EXPECT_FLOAT_EQ(sensor_value(SensorType::SENSOR_TYPE_OUTDOOR_FAN_ACTUAL_SPEED, state), 0);
  EXPECT_FLOAT_EQ(sensor_value(SensorType::SENSOR_TYPE_POWER_ON_TIMER, state), 0);
  EXPECT_FLOAT_EQ(sensor_value(SensorType::SENSOR_TYPE_ERROR_CODE, state), 0);
}

// Only the humidity setpoint has a capability (0x021F): hidden when the unit reports it with no humidity setting,
// shown when it does not mention it or offers either setting.
TEST(SensorMappingTest, Capabilities) {
  using mideai_protocol::Capabilities;
  for (size_t i = 0; i < static_cast<size_t>(SensorType::SENSOR_TYPE_COUNT); i++) {
    const auto type = static_cast<SensorType>(i);
    EXPECT_EQ(sensor_has_capability(type), type == SensorType::SENSOR_TYPE_HUMIDITY_SETPOINT) << i;
    Capabilities nothing_offered;
    nothing_offered.add_reported(0x021F);
    EXPECT_EQ(sensor_offered(type, nothing_offered), !sensor_has_capability(type)) << i;
    EXPECT_TRUE(sensor_offered(type, Capabilities{})) << i;
  }
  const auto setpoint = SensorType::SENSOR_TYPE_HUMIDITY_SETPOINT;
  Capabilities c;
  c.add_reported(0x021F);
  EXPECT_FALSE(sensor_offered(setpoint, c));
  c.humidity_auto_set = true;
  EXPECT_TRUE(sensor_offered(setpoint, c));
  c.humidity_auto_set = false;
  c.humidity_manual_set = true;
  EXPECT_TRUE(sensor_offered(setpoint, c));
  EXPECT_FALSE(sensor_has_capability(SensorType::SENSOR_TYPE_COUNT));
  EXPECT_TRUE(sensor_offered(SensorType::SENSOR_TYPE_COUNT, Capabilities{}));
}

}  // namespace esphome::mideai_sensors::testing
