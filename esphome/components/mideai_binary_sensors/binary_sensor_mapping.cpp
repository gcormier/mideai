#include "binary_sensor_mapping.h"

#include "esphome/components/mideai_protocol/command.h"

namespace esphome::mideai_binary_sensors {

using mideai_protocol::ResponseType;
using mideai_protocol::State;

static constexpr uint32_t response_bit(ResponseType type) { return 1u << static_cast<uint8_t>(type); }

// The state response, and the unrequested state report (0xA0), which the parser reports as the state
static constexpr uint32_t FROM_STATE = response_bit(ResponseType::RESPONSE_TYPE_STATE);
// The compressor frequency also comes in the outdoor unit report (0xA5)
static constexpr uint32_t FROM_GROUP_1_OR_REPORT =
    response_bit(ResponseType::RESPONSE_TYPE_GROUP_1) | response_bit(ResponseType::RESPONSE_TYPE_OUTDOOR_UNIT_REPORT);
static constexpr uint32_t FROM_GROUP_2 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_2);
static constexpr uint32_t FROM_GROUP_5 = response_bit(ResponseType::RESPONSE_TYPE_GROUP_5);
// The properties response, and the acknowledgement of set properties, which the parser reports as the same
static constexpr uint32_t FROM_PROPERTIES = response_bit(ResponseType::RESPONSE_TYPE_PROPERTIES);
static constexpr auto SELF_CLEAN = static_cast<uint16_t>(mideai_protocol::PropertyId::PROPERTY_ID_SELF_CLEAN);
static constexpr auto WIND_ON_ME = static_cast<uint16_t>(mideai_protocol::PropertyId::PROPERTY_ID_WIND_ON_ME);
static constexpr auto WIND_OFF_ME = static_cast<uint16_t>(mideai_protocol::PropertyId::PROPERTY_ID_WIND_OFF_ME);

struct BinarySensorInfo {
  uint32_t sources;
  uint8_t group;
  uint16_t property{0};
};

// By BinarySensorType
static constexpr BinarySensorInfo BINARY_SENSORS[] = {
    {FROM_STATE, 0},                    // error
    {FROM_STATE, 0},                    // filter alert
    {FROM_STATE, 0},                    // fresh air filter alert
    {FROM_STATE, 0},                    // display
    {FROM_STATE, 0},                    // follow me
    {FROM_STATE, 0},                    // fahrenheit
    {FROM_STATE, 0},                    // aux heat
    {FROM_STATE, 0},                    // aux heat only
    {FROM_STATE, 0},                    // purifier
    {FROM_STATE, 0},                    // power saving
    {FROM_STATE, 0},                    // natural wind
    {FROM_STATE, 0},                    // dry clean
    {FROM_STATE, 0},                    // comfort mode
    {FROM_GROUP_1_OR_REPORT, 1},        // compressor running
    {FROM_GROUP_2, 2},                  // water pump
    {FROM_GROUP_5, 5},                  // defrost
    {FROM_PROPERTIES, 0, SELF_CLEAN},   // self clean
    {FROM_PROPERTIES, 0, WIND_ON_ME},   // wind on me
    {FROM_PROPERTIES, 0, WIND_OFF_ME},  // wind off me
};
static_assert(sizeof(BINARY_SENSORS) / sizeof(BINARY_SENSORS[0]) ==
                  static_cast<size_t>(BinarySensorType::BINARY_SENSOR_TYPE_COUNT),
              "one entry per binary sensor type");

bool binary_sensor_value(BinarySensorType type, const State &state) {
  switch (type) {
    case BinarySensorType::BINARY_SENSOR_TYPE_ERROR:
      return state.error_code != 0;
    case BinarySensorType::BINARY_SENSOR_TYPE_FILTER_ALERT:
      return state.filter_alert;
    case BinarySensorType::BINARY_SENSOR_TYPE_FRESH_FILTER_ALERT:
      return state.fresh_filter_timeout;
    case BinarySensorType::BINARY_SENSOR_TYPE_DISPLAY:
      return state.display_on;
    case BinarySensorType::BINARY_SENSOR_TYPE_FOLLOW_ME:
      return state.follow_me;
    case BinarySensorType::BINARY_SENSOR_TYPE_FAHRENHEIT:
      return state.fahrenheit;
    case BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT:
      return state.aux_heat;
    case BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT_ONLY:
      return state.independent_aux_heat;
    case BinarySensorType::BINARY_SENSOR_TYPE_PURIFIER:
      return state.purifier;
    case BinarySensorType::BINARY_SENSOR_TYPE_POWER_SAVING:
      return state.power_saving;
    case BinarySensorType::BINARY_SENSOR_TYPE_NATURAL_WIND:
      return state.natural_wind;
    case BinarySensorType::BINARY_SENSOR_TYPE_DRY_CLEAN:
      return state.dry;
    case BinarySensorType::BINARY_SENSOR_TYPE_COMFORT_MODE:
      return state.comfort_mode;
    case BinarySensorType::BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING:
      return state.compressor_frequency != 0;
    case BinarySensorType::BINARY_SENSOR_TYPE_WATER_PUMP:
      return state.water_pump_running;
    case BinarySensorType::BINARY_SENSOR_TYPE_DEFROST:
      return state.defrost;
    case BinarySensorType::BINARY_SENSOR_TYPE_SELF_CLEAN:
      return state.self_clean;
    case BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME:
      return state.wind_on_me;
    case BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME:
      return state.wind_off_me;
    default:
      return false;
  }
}

uint8_t binary_sensor_group(BinarySensorType type) {
  const auto index = static_cast<size_t>(type);
  return index < static_cast<size_t>(BinarySensorType::BINARY_SENSOR_TYPE_COUNT) ? BINARY_SENSORS[index].group : 0;
}

uint16_t binary_sensor_property(BinarySensorType type) {
  const auto index = static_cast<size_t>(type);
  return index < static_cast<size_t>(BinarySensorType::BINARY_SENSOR_TYPE_COUNT) ? BINARY_SENSORS[index].property : 0;
}

bool binary_sensor_updated_by(BinarySensorType type, ResponseType response) {
  const auto index = static_cast<size_t>(type);
  if (index >= static_cast<size_t>(BinarySensorType::BINARY_SENSOR_TYPE_COUNT))
    return false;
  return (BINARY_SENSORS[index].sources & response_bit(response)) != 0;
}

bool binary_sensor_has_capability(BinarySensorType type) {
  switch (type) {
    case BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT:
    case BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT_ONLY:
    case BinarySensorType::BINARY_SENSOR_TYPE_PURIFIER:
    case BinarySensorType::BINARY_SENSOR_TYPE_SELF_CLEAN:
    case BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME:
    case BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME:
      return true;
    default:
      return false;
  }
}

static bool reported(const mideai_protocol::Capabilities &capabilities, mideai_protocol::CapabilityId id) {
  return capabilities.reported(static_cast<uint16_t>(id));
}

bool binary_sensor_offered(BinarySensorType type, const mideai_protocol::Capabilities &capabilities) {
  using mideai_protocol::CapabilityId;
  switch (type) {
    case BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT:
    case BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT_ONLY:
      // No heater: no electric aux heat (0x0219) and no aux mode among the modes (0x0214), both reported. As
      // msmart-ng, which offers aux heat for either.
      return !reported(capabilities, CapabilityId::CAPABILITY_ID_AUX_ELECTRIC_HEAT) ||
             !reported(capabilities, CapabilityId::CAPABILITY_ID_MODES) || capabilities.aux_electric_heat ||
             capabilities.aux_heat_mode || capabilities.aux_mode;
    case BinarySensorType::BINARY_SENSOR_TYPE_PURIFIER:
      // The ioniser (0x021E), as msmart-ng's purifier
      return !reported(capabilities, CapabilityId::CAPABILITY_ID_ANION) || capabilities.anion;
    case BinarySensorType::BINARY_SENSOR_TYPE_SELF_CLEAN:
      return !reported(capabilities, CapabilityId::CAPABILITY_ID_SELF_CLEAN) || capabilities.self_clean;
    case BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME:
      // Wind on me (0x0032) and off me (0x0033), midea-lan's person capabilities
      return !reported(capabilities, CapabilityId::CAPABILITY_ID_WIND_ON_ME) || capabilities.wind_on_me;
    case BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME:
      return !reported(capabilities, CapabilityId::CAPABILITY_ID_WIND_OFF_ME) || capabilities.wind_off_me;
    default:
      return true;
  }
}

}  // namespace esphome::mideai_binary_sensors
