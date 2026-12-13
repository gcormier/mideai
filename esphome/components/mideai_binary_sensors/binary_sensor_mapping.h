#pragma once

// The binary sensors (layer 3): which flag of the unit's state each one shows, which responses bring it, and
// which group of data has to be asked for. Plain functions over mideai_protocol, tested without ESPHome; the
// entity in mideai_binary_sensors.h only wires them up.

#include <cstdint>

#include "esphome/components/mideai_protocol/capabilities.h"
#include "esphome/components/mideai_protocol/response.h"
#include "esphome/components/mideai_protocol/state.h"

namespace esphome::mideai_binary_sensors {

// The flags the climate entity does not show already (power, turbo, eco, sleep and freeze protection are its mode and
// presets), from the responses the link receives. Left out: smart dry (the humidity setpoint, a sensor), smart eye
// (only in unrequested reports) and the flags of the sub-protocol, which the link does not query. Of the properties:
// self clean, and wind on me and off me.
enum class BinarySensorType : uint8_t {
  // The state, polled every update_interval
  BINARY_SENSOR_TYPE_ERROR = 0,  // the error code is not 0
  BINARY_SENSOR_TYPE_FILTER_ALERT,
  BINARY_SENSOR_TYPE_FRESH_FILTER_ALERT,
  BINARY_SENSOR_TYPE_DISPLAY,
  BINARY_SENSOR_TYPE_FOLLOW_ME,
  BINARY_SENSOR_TYPE_FAHRENHEIT,
  BINARY_SENSOR_TYPE_AUX_HEAT,
  BINARY_SENSOR_TYPE_AUX_HEAT_ONLY,
  BINARY_SENSOR_TYPE_PURIFIER,
  BINARY_SENSOR_TYPE_POWER_SAVING,
  BINARY_SENSOR_TYPE_NATURAL_WIND,
  BINARY_SENSOR_TYPE_DRY_CLEAN,
  BINARY_SENSOR_TYPE_COMFORT_MODE,
  // Group 1: the compressor frequency is not 0
  BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING,
  // Group 2
  BINARY_SENSOR_TYPE_WATER_PUMP,
  // Group 5
  BINARY_SENSOR_TYPE_DEFROST,
  // Properties: self clean (0x0039) runs
  BINARY_SENSOR_TYPE_SELF_CLEAN,
  // Properties: the airflow follows (0x0032) or avoids (0x0033) the person the unit sees. Asked for only
  // on units that list them in their capabilities (midea-lan PR #111: some units reset on ids they lack).
  BINARY_SENSOR_TYPE_WIND_ON_ME,
  BINARY_SENSOR_TYPE_WIND_OFF_ME,
  BINARY_SENSOR_TYPE_COUNT,
};

// The value to publish.
bool binary_sensor_value(BinarySensorType type, const mideai_protocol::State &state);
// The group of data to ask for, 0 for the state, which is polled anyway, and for a property.
uint8_t binary_sensor_group(BinarySensorType type);
// The property to ask for (a mideai_protocol::PropertyId), 0 for none.
uint16_t binary_sensor_property(BinarySensorType type);
// Whether a response of this type carries the flag: only then is it published, so a flag the unit never sent is
// unknown, not off.
bool binary_sensor_updated_by(BinarySensorType type, mideai_protocol::ResponseType response);
// Whether a capability speaks for the binary sensor, so the hub decides at boot whether to show it (D-023).
bool binary_sensor_has_capability(BinarySensorType type);
// False only when the unit reported the capabilities that speak for the binary sensor, and they say the unit lacks
// it. A unit that does not mention them keeps it: better one too many than one too few (D-023).
bool binary_sensor_offered(BinarySensorType type, const mideai_protocol::Capabilities &capabilities);

}  // namespace esphome::mideai_binary_sensors
