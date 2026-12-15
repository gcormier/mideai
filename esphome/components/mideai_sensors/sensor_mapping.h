#pragma once

// The sensors (layer 3): which value of the unit's state each one shows, which responses bring that value, and
// which group of data has to be asked for. Plain functions over mideai_protocol, tested without ESPHome; the
// entity in mideai_sensor.h only wires them up.

#include <cstdint>

#include "esphome/components/mideai_protocol/capabilities.h"
#include "esphome/components/mideai_protocol/response.h"
#include "esphome/components/mideai_protocol/state.h"

namespace esphome::mideai_sensors {

enum class SensorType : uint8_t {
  // The state, polled every update_interval
  SENSOR_TYPE_INDOOR_TEMPERATURE = 0,
  SENSOR_TYPE_OUTDOOR_TEMPERATURE,
  SENSOR_TYPE_HUMIDITY_SETPOINT,
  SENSOR_TYPE_ERROR_CODE,
  SENSOR_TYPE_POWER_ON_TIMER,
  SENSOR_TYPE_POWER_OFF_TIMER,
  // Group 1: outdoor unit and refrigerant circuit
  SENSOR_TYPE_COMPRESSOR_FREQUENCY,
  SENSOR_TYPE_COMPRESSOR_TARGET_FREQUENCY,
  SENSOR_TYPE_COMPRESSOR_CURRENT,
  SENSOR_TYPE_COMPRESSOR_VOLTAGE,
  SENSOR_TYPE_INDOOR_AMBIENT_TEMPERATURE,
  SENSOR_TYPE_INDOOR_COIL_TEMPERATURE,
  SENSOR_TYPE_OUTDOOR_COIL_TEMPERATURE,
  SENSOR_TYPE_OUTDOOR_AMBIENT_TEMPERATURE,
  SENSOR_TYPE_DISCHARGE_TEMPERATURE,
  // Group 2: indoor fan
  SENSOR_TYPE_INDOOR_FAN_ACTUAL_SPEED,
  SENSOR_TYPE_INDOOR_FAN_TARGET_SPEED,
  // Group 3: outdoor fan
  SENSOR_TYPE_OUTDOOR_FAN_ACTUAL_SPEED,
  // Group 4: energy and power
  SENSOR_TYPE_ENERGY,
  SENSOR_TYPE_CURRENT_ENERGY,
  SENSOR_TYPE_POWER,
  // Group 5: humidity, and in its diagnostic layout the outdoor fan target and the compressor's run times
  SENSOR_TYPE_INDOOR_HUMIDITY,
  SENSOR_TYPE_OUTDOOR_FAN_TARGET_SPEED,
  SENSOR_TYPE_COMPRESSOR_RUNTIME,
  SENSOR_TYPE_COMPRESSOR_HOURS,
  // Group 7: outdoor unit power
  SENSOR_TYPE_OUTDOOR_UNIT_POWER,
  // Group 11: louver angles
  SENSOR_TYPE_HORIZONTAL_LOUVER_ANGLE,
  SENSOR_TYPE_VERTICAL_LOUVER_ANGLE,
  SENSOR_TYPE_COUNT,
};

// The value to publish, NAN when the unit reported it as unknown or absent.
float sensor_value(SensorType type, const mideai_protocol::State &state);
// The group of data to ask for, 0 for the state, which is polled anyway.
uint8_t sensor_group(SensorType type);
// Whether a response of this type carries the sensor's value: only then is it published, so a field the
// unit never sent is not shown as 0.
bool sensor_updated_by(SensorType type, mideai_protocol::ResponseType response);
// Whether a capability speaks for the sensor, so the hub decides at boot whether to show it (D-023).
bool sensor_has_capability(SensorType type);
// False only when the unit reported the capability that speaks for the sensor, and it says the unit lacks it. A
// unit that does not mention it keeps the sensor: better a sensor too many than one too few (D-023).
bool sensor_offered(SensorType type, const mideai_protocol::Capabilities &capabilities);

}  // namespace esphome::mideai_sensors
