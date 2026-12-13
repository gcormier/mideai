// The binary sensors' mapping: which flag, from which responses, and which group each needs.

#include <gtest/gtest.h>

#include "esphome/components/mideai_binary_sensors/binary_sensor_mapping.h"

namespace esphome::mideai_binary_sensors::testing {

using mideai_protocol::ResponseType;
using mideai_protocol::State;

static constexpr size_t COUNT = static_cast<size_t>(BinarySensorType::BINARY_SENSOR_TYPE_COUNT);

// The state's flags need no extra poll; the others name their group.
TEST(BinarySensorMappingTest, Groups) {
  EXPECT_EQ(binary_sensor_group(BinarySensorType::BINARY_SENSOR_TYPE_ERROR), 0);
  EXPECT_EQ(binary_sensor_group(BinarySensorType::BINARY_SENSOR_TYPE_FILTER_ALERT), 0);
  EXPECT_EQ(binary_sensor_group(BinarySensorType::BINARY_SENSOR_TYPE_COMFORT_MODE), 0);
  EXPECT_EQ(binary_sensor_group(BinarySensorType::BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING), 1);
  EXPECT_EQ(binary_sensor_group(BinarySensorType::BINARY_SENSOR_TYPE_WATER_PUMP), 2);
  EXPECT_EQ(binary_sensor_group(BinarySensorType::BINARY_SENSOR_TYPE_DEFROST), 5);
  EXPECT_EQ(binary_sensor_group(BinarySensorType::BINARY_SENSOR_TYPE_COUNT), 0);
}

// Every binary sensor is updated by the response of its group (the state for group 0), or the properties response
// for a property, and by nothing unrelated.
TEST(BinarySensorMappingTest, EachBinarySensorHasItsSource) {
  const ResponseType group_response[] = {
      ResponseType::RESPONSE_TYPE_STATE,   ResponseType::RESPONSE_TYPE_GROUP_1, ResponseType::RESPONSE_TYPE_GROUP_2,
      ResponseType::RESPONSE_TYPE_GROUP_3, ResponseType::RESPONSE_TYPE_GROUP_4, ResponseType::RESPONSE_TYPE_GROUP_5,
  };
  for (size_t i = 0; i < COUNT; i++) {
    const auto type = static_cast<BinarySensorType>(i);
    const uint8_t group = binary_sensor_group(type);
    ASSERT_LT(group, sizeof(group_response) / sizeof(group_response[0])) << i;
    const bool property = binary_sensor_property(type) != 0;
    EXPECT_TRUE(
        binary_sensor_updated_by(type, property ? ResponseType::RESPONSE_TYPE_PROPERTIES : group_response[group]))
        << i;
    EXPECT_FALSE(binary_sensor_updated_by(type, ResponseType::RESPONSE_TYPE_CAPABILITIES)) << i;
    EXPECT_FALSE(binary_sensor_updated_by(type, ResponseType::RESPONSE_TYPE_OTHER)) << i;
    if (!property)
      EXPECT_FALSE(binary_sensor_updated_by(type, ResponseType::RESPONSE_TYPE_PROPERTIES)) << i;
    EXPECT_FALSE(binary_sensor_updated_by(type, ResponseType::RESPONSE_TYPE_SENSOR_REPORT)) << i;
  }
  EXPECT_FALSE(binary_sensor_updated_by(BinarySensorType::BINARY_SENSOR_TYPE_COUNT, ResponseType::RESPONSE_TYPE_STATE));
}

// A group flag is not published from the state, where its field is only the default; the compressor frequency
// also comes in the outdoor unit report.
TEST(BinarySensorMappingTest, GroupFlagsIgnoreTheState) {
  const auto state = ResponseType::RESPONSE_TYPE_STATE;
  EXPECT_FALSE(binary_sensor_updated_by(BinarySensorType::BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING, state));
  EXPECT_FALSE(binary_sensor_updated_by(BinarySensorType::BINARY_SENSOR_TYPE_WATER_PUMP, state));
  EXPECT_FALSE(binary_sensor_updated_by(BinarySensorType::BINARY_SENSOR_TYPE_DEFROST, state));
  EXPECT_FALSE(
      binary_sensor_updated_by(BinarySensorType::BINARY_SENSOR_TYPE_FILTER_ALERT, ResponseType::RESPONSE_TYPE_GROUP_1));
  EXPECT_TRUE(binary_sensor_updated_by(BinarySensorType::BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING,
                                       ResponseType::RESPONSE_TYPE_OUTDOOR_UNIT_REPORT));
}

// Each binary sensor shows its own flag: off with a default state, and on with only its own field set.
TEST(BinarySensorMappingTest, Values) {
  using Setter = void (*)(State &);
  const std::pair<BinarySensorType, Setter> cases[] = {
      {BinarySensorType::BINARY_SENSOR_TYPE_ERROR, [](State &s) { s.error_code = 5; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_FILTER_ALERT, [](State &s) { s.filter_alert = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_FRESH_FILTER_ALERT, [](State &s) { s.fresh_filter_timeout = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_DISPLAY, [](State &s) { s.display_on = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_FOLLOW_ME, [](State &s) { s.follow_me = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_FAHRENHEIT, [](State &s) { s.fahrenheit = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT, [](State &s) { s.aux_heat = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT_ONLY, [](State &s) { s.independent_aux_heat = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_PURIFIER, [](State &s) { s.purifier = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_POWER_SAVING, [](State &s) { s.power_saving = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_NATURAL_WIND, [](State &s) { s.natural_wind = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_DRY_CLEAN, [](State &s) { s.dry = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_COMFORT_MODE, [](State &s) { s.comfort_mode = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING, [](State &s) { s.compressor_frequency = 26; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_WATER_PUMP, [](State &s) { s.water_pump_running = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_DEFROST, [](State &s) { s.defrost = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_SELF_CLEAN, [](State &s) { s.self_clean = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME, [](State &s) { s.wind_on_me = true; }},
      {BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME, [](State &s) { s.wind_off_me = true; }},
  };
  ASSERT_EQ(sizeof(cases) / sizeof(cases[0]), COUNT);
  for (const auto &[type, set] : cases) {
    State state;
    EXPECT_FALSE(binary_sensor_value(type, state)) << static_cast<int>(type);
    set(state);
    for (const auto &[other, unused] : cases) {
      EXPECT_EQ(binary_sensor_value(other, state), other == type)
          << static_cast<int>(type) << " " << static_cast<int>(other);
    }
  }
  EXPECT_FALSE(binary_sensor_value(BinarySensorType::BINARY_SENSOR_TYPE_COUNT, State{}));
}

// Self clean is a property: polled with the properties query, published from its answer and the set properties
// acknowledgement (both RESPONSE_TYPE_PROPERTIES), not from the state. Only it and wind on me and off me name a
// property.
TEST(BinarySensorMappingTest, SelfCleanIsAProperty) {
  const auto self_clean = BinarySensorType::BINARY_SENSOR_TYPE_SELF_CLEAN;
  EXPECT_EQ(binary_sensor_property(self_clean), 0x0039);
  EXPECT_EQ(binary_sensor_group(self_clean), 0);
  EXPECT_TRUE(binary_sensor_updated_by(self_clean, ResponseType::RESPONSE_TYPE_PROPERTIES));
  EXPECT_FALSE(binary_sensor_updated_by(self_clean, ResponseType::RESPONSE_TYPE_STATE));
  State state;
  EXPECT_FALSE(binary_sensor_value(self_clean, state));
  state.self_clean = true;
  EXPECT_TRUE(binary_sensor_value(self_clean, state));
  for (size_t i = 0; i < COUNT; i++) {
    const auto type = static_cast<BinarySensorType>(i);
    if (type != self_clean && type != BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME &&
        type != BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME)
      EXPECT_EQ(binary_sensor_property(type), 0) << i;
  }
  EXPECT_EQ(binary_sensor_property(BinarySensorType::BINARY_SENSOR_TYPE_COUNT), 0);
}

// Aux heat, aux heat only, purifier, self clean and wind on me and off me have capabilities; every other binary sensor
// is always shown.
TEST(BinarySensorMappingTest, Capabilities) {
  using mideai_protocol::Capabilities;
  Capabilities reported_none_offered;
  for (uint16_t id : {0x0219, 0x0214, 0x021E, 0x0039, 0x0032, 0x0033})
    reported_none_offered.add_reported(id);
  for (size_t i = 0; i <= COUNT; i++) {
    const auto type = static_cast<BinarySensorType>(i);
    const bool has = type == BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT ||
                     type == BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT_ONLY ||
                     type == BinarySensorType::BINARY_SENSOR_TYPE_PURIFIER ||
                     type == BinarySensorType::BINARY_SENSOR_TYPE_SELF_CLEAN ||
                     type == BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME ||
                     type == BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME;
    EXPECT_EQ(binary_sensor_has_capability(type), has) << i;
    // Not mentioned: shown
    EXPECT_TRUE(binary_sensor_offered(type, Capabilities{})) << i;
    // Reported, not offered: hidden
    EXPECT_EQ(binary_sensor_offered(type, reported_none_offered), !has) << i;
  }
}

// Aux heat is hidden only when both the electric heater (0x0219) and the modes (0x0214) are reported, and none
// offers it.
TEST(BinarySensorMappingTest, AuxHeatCapabilities) {
  using mideai_protocol::Capabilities;
  for (auto type :
       {BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT, BinarySensorType::BINARY_SENSOR_TYPE_AUX_HEAT_ONLY}) {
    Capabilities c;
    c.add_reported(0x0219);
    EXPECT_TRUE(binary_sensor_offered(type, c));  // the modes not mentioned
    c.add_reported(0x0214);
    EXPECT_FALSE(binary_sensor_offered(type, c));
    c.aux_electric_heat = true;
    EXPECT_TRUE(binary_sensor_offered(type, c));
    c.aux_electric_heat = false;
    c.aux_heat_mode = true;
    EXPECT_TRUE(binary_sensor_offered(type, c));
    c.aux_heat_mode = false;
    c.aux_mode = true;
    EXPECT_TRUE(binary_sensor_offered(type, c));
    Capabilities modes_only;
    modes_only.add_reported(0x0214);
    EXPECT_TRUE(binary_sensor_offered(type, modes_only));  // the heater not mentioned
  }
}

// Purifier and self clean are shown when the unit offers them.
TEST(BinarySensorMappingTest, PurifierAndSelfCleanOffered) {
  mideai_protocol::Capabilities c;
  c.add_reported(0x021E);
  c.add_reported(0x0039);
  c.anion = true;
  c.self_clean = true;
  EXPECT_TRUE(binary_sensor_offered(BinarySensorType::BINARY_SENSOR_TYPE_PURIFIER, c));
  EXPECT_TRUE(binary_sensor_offered(BinarySensorType::BINARY_SENSOR_TYPE_SELF_CLEAN, c));
}

// Wind on me (0x0032) and off me (0x0033), from midea-lan's person capabilities (C-29): properties, published from the
// properties answer. Each is hidden only when the unit reports its capability without offering it (D-023).
TEST(BinarySensorMappingTest, WindOnAndOffMe) {
  const auto on_me = BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME;
  const auto off_me = BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME;
  EXPECT_EQ(binary_sensor_property(on_me), 0x0032);
  EXPECT_EQ(binary_sensor_property(off_me), 0x0033);
  for (const auto type : {on_me, off_me}) {
    EXPECT_EQ(binary_sensor_group(type), 0);
    EXPECT_TRUE(binary_sensor_updated_by(type, ResponseType::RESPONSE_TYPE_PROPERTIES));
    EXPECT_FALSE(binary_sensor_updated_by(type, ResponseType::RESPONSE_TYPE_STATE));
  }
  mideai_protocol::Capabilities c;
  c.add_reported(0x0032);
  c.wind_on_me = true;
  EXPECT_TRUE(binary_sensor_offered(on_me, c));
  EXPECT_TRUE(binary_sensor_offered(off_me, c));  // 0x0033 not mentioned
  c.add_reported(0x0033);
  EXPECT_FALSE(binary_sensor_offered(off_me, c));
  c.wind_off_me = true;
  EXPECT_TRUE(binary_sensor_offered(off_me, c));
}

}  // namespace esphome::mideai_binary_sensors::testing
