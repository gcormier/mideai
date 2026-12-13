#include "sensor_mapping.h"

#include "esphome/components/mideai_protocol/command.h"

#include <cmath>

namespace esphome::mideai_sensors {

using mideai_protocol::ResponseType;
using mideai_protocol::State;

static constexpr uint32_t response_bit(ResponseType type) { return 1u << static_cast<uint8_t>(type); }

static constexpr uint32_t FROM_STATE = response_bit(ResponseType::RESPONSE_TYPE_STATE);
// The state temperatures also come in the unrequested sensor report (0xA1)
static constexpr uint32_t FROM_STATE_OR_REPORT = FROM_STATE | response_bit(ResponseType::RESPONSE_TYPE_SENSOR_REPORT);
static constexpr uint32_t FROM_GROUP_1 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_1);
// The compressor frequency, the coil temperatures and TP also come in the outdoor unit report (0xA5)
static constexpr uint32_t FROM_GROUP_1_OR_REPORT =
    FROM_GROUP_1 | response_bit(ResponseType::RESPONSE_TYPE_OUTDOOR_UNIT_REPORT);
static constexpr uint32_t FROM_GROUP_2 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_2);
static constexpr uint32_t FROM_GROUP_3 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_3);
static constexpr uint32_t FROM_GROUP_4 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_4);
static constexpr uint32_t FROM_GROUP_4_OR_REPORT =
    FROM_GROUP_4 | response_bit(ResponseType::RESPONSE_TYPE_OUTDOOR_UNIT_REPORT);
static constexpr uint32_t FROM_GROUP_5 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_5);
static constexpr uint32_t FROM_GROUP_5_OR_REPORT =
    FROM_GROUP_5 | response_bit(ResponseType::RESPONSE_TYPE_SENSOR_REPORT);
static constexpr uint32_t FROM_GROUP_7 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_7);
static constexpr uint32_t FROM_GROUP_11 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_11);

struct SensorInfo {
  uint8_t group;
  uint32_t sources;
};

// By SensorType
static constexpr SensorInfo SENSORS[] = {
    {0, FROM_STATE_OR_REPORT},    // indoor temperature
    {0, FROM_STATE_OR_REPORT},    // outdoor temperature
    {0, FROM_STATE},              // humidity setpoint
    {0, FROM_STATE},              // error code
    {0, FROM_STATE},              // power on timer
    {0, FROM_STATE},              // power off timer
    {1, FROM_GROUP_1_OR_REPORT},  // compressor frequency
    {1, FROM_GROUP_1},            // compressor target frequency
    {1, FROM_GROUP_1},            // compressor current
    {1, FROM_GROUP_1},            // compressor voltage
    {1, FROM_GROUP_1},            // T1
    {1, FROM_GROUP_1_OR_REPORT},  // T2
    {1, FROM_GROUP_1_OR_REPORT},  // T3
    {1, FROM_GROUP_1},            // T4
    {1, FROM_GROUP_1_OR_REPORT},  // TP
    {2, FROM_GROUP_2},            // indoor fan speed
    {2, FROM_GROUP_2},            // indoor fan target speed
    {3, FROM_GROUP_3},            // outdoor fan speed
    {4, FROM_GROUP_4},            // energy
    {4, FROM_GROUP_4},            // current energy
    {4, FROM_GROUP_4_OR_REPORT},  // power
    {5, FROM_GROUP_5_OR_REPORT},  // indoor humidity
    {5, FROM_GROUP_5},            // outdoor fan target speed
    {5, FROM_GROUP_5},            // compressor runtime
    {5, FROM_GROUP_5},            // compressor hours
    {7, FROM_GROUP_7},            // outdoor unit power
    {11, FROM_GROUP_11},          // horizontal louver angle
    {11, FROM_GROUP_11},          // vertical louver angle
};
static_assert(sizeof(SENSORS) / sizeof(SENSORS[0]) == static_cast<size_t>(SensorType::SENSOR_TYPE_COUNT),
              "one entry per sensor type");

// 0 is how the unit says "none" for these
static float zero_is_unknown(uint16_t value) { return value == 0 ? NAN : static_cast<float>(value); }

float sensor_value(SensorType type, const State &state) {
  switch (type) {
    case SensorType::SENSOR_TYPE_INDOOR_TEMPERATURE:
      return state.indoor_temperature;
    case SensorType::SENSOR_TYPE_OUTDOOR_TEMPERATURE:
      return state.outdoor_temperature;
    case SensorType::SENSOR_TYPE_HUMIDITY_SETPOINT:
      return zero_is_unknown(state.target_humidity);
    case SensorType::SENSOR_TYPE_ERROR_CODE:
      return state.error_code;
    case SensorType::SENSOR_TYPE_POWER_ON_TIMER:
      return state.power_on_timer;
    case SensorType::SENSOR_TYPE_POWER_OFF_TIMER:
      return state.power_off_timer;
    case SensorType::SENSOR_TYPE_COMPRESSOR_FREQUENCY:
      return state.compressor_frequency;
    case SensorType::SENSOR_TYPE_COMPRESSOR_TARGET_FREQUENCY:
      return state.target_compressor_frequency;
    case SensorType::SENSOR_TYPE_COMPRESSOR_CURRENT:
      return state.compressor_current;
    case SensorType::SENSOR_TYPE_COMPRESSOR_VOLTAGE:
      return state.compressor_voltage;
    case SensorType::SENSOR_TYPE_INDOOR_AMBIENT_TEMPERATURE:
      return state.indoor_ambient_temperature;
    case SensorType::SENSOR_TYPE_INDOOR_COIL_TEMPERATURE:
      return state.indoor_coil_temperature;
    case SensorType::SENSOR_TYPE_OUTDOOR_COIL_TEMPERATURE:
      return state.outdoor_coil_temperature;
    case SensorType::SENSOR_TYPE_OUTDOOR_AMBIENT_TEMPERATURE:
      return state.outdoor_ambient_temperature;
    case SensorType::SENSOR_TYPE_DISCHARGE_TEMPERATURE:
      return state.discharge_pipe_temperature;
    case SensorType::SENSOR_TYPE_INDOOR_FAN_ACTUAL_SPEED:
      return state.indoor_fan_actual_speed;
    case SensorType::SENSOR_TYPE_INDOOR_FAN_TARGET_SPEED:
      return state.indoor_fan_target_speed;
    case SensorType::SENSOR_TYPE_OUTDOOR_FAN_ACTUAL_SPEED:
      return state.outdoor_fan_actual_speed;
    case SensorType::SENSOR_TYPE_ENERGY:
      return state.total_energy;
    case SensorType::SENSOR_TYPE_CURRENT_ENERGY:
      return state.current_energy;
    case SensorType::SENSOR_TYPE_POWER:
      return state.real_time_power;
    case SensorType::SENSOR_TYPE_INDOOR_HUMIDITY:
      return zero_is_unknown(state.indoor_humidity);
    case SensorType::SENSOR_TYPE_OUTDOOR_FAN_TARGET_SPEED:
      return state.outdoor_fan_target_speed;
    case SensorType::SENSOR_TYPE_COMPRESSOR_RUNTIME:
      return zero_is_unknown(state.compressor_current_runtime);
    case SensorType::SENSOR_TYPE_COMPRESSOR_HOURS:
      return zero_is_unknown(state.compressor_cumulative_hours);
    case SensorType::SENSOR_TYPE_OUTDOOR_UNIT_POWER:
      return state.outdoor_unit_power;
    case SensorType::SENSOR_TYPE_HORIZONTAL_LOUVER_ANGLE:
      return state.horizontal_louvers_angle;
    case SensorType::SENSOR_TYPE_VERTICAL_LOUVER_ANGLE:
      return state.vertical_louvers_angle;
    default:
      return NAN;
  }
}

uint8_t sensor_group(SensorType type) {
  const auto index = static_cast<size_t>(type);
  return index < static_cast<size_t>(SensorType::SENSOR_TYPE_COUNT) ? SENSORS[index].group : 0;
}

bool sensor_updated_by(SensorType type, ResponseType response) {
  const auto index = static_cast<size_t>(type);
  if (index >= static_cast<size_t>(SensorType::SENSOR_TYPE_COUNT))
    return false;
  return (SENSORS[index].sources & response_bit(response)) != 0;
}

bool sensor_has_capability(SensorType type) { return type == SensorType::SENSOR_TYPE_HUMIDITY_SETPOINT; }

bool sensor_offered(SensorType type, const mideai_protocol::Capabilities &capabilities) {
  // The humidity setpoint: capability 0x021F says whether the target humidity can be set, automatically or by
  // hand (Midea's Lua `b5_humidity`). With 0 the unit has none, as authors_first_dimstal_unit reports.
  if (type != SensorType::SENSOR_TYPE_HUMIDITY_SETPOINT)
    return true;
  const auto humidity = static_cast<uint16_t>(mideai_protocol::CapabilityId::CAPABILITY_ID_HUMIDITY);
  return !capabilities.reported(humidity) || capabilities.humidity();
}

}  // namespace esphome::mideai_sensors
