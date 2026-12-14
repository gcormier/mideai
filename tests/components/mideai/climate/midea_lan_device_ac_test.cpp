// Derived from midea-lan tests/devices/ac/device_ac_test.py (MIT), see tests/components/mideai_protocol/midea_lan.md.
//
// The parts of midea-lan's device tests that are the climate entity's: set state for a change (midea-lan's
// set_attribute and set_target_temperature), and the modes, presets and swing modes offered for the capabilities
// (its TestHASupportProperties). mideai offers what midea does (D-006), so where midea-lan differs the test says so.

#include <gtest/gtest.h>

#include "esphome/components/mideai/climate/climate_mapping.h"

namespace esphome::mideai::testing {

using namespace climate;
using mideai_protocol::Capabilities;
using mideai_protocol::SetStateCommand;
using mideai_protocol::State;

static State in_mode(uint8_t mode, uint8_t fan_speed) {
  State state;
  state.power_on = true;
  state.operational_mode = mode;
  state.target_temperature = 24.0f;
  state.fan_speed = fan_speed;
  return state;
}

// test_set_attribute_mode_change_from_dry (midea-local#422): leaving dry mode sends fan auto, so a unit that entered
// it with a manual fan speed takes the new mode (esphome/issues#6003). Smart dry too, and from off.
TEST(MideaLanDeviceAcClimateTest, ModeChangeFromDry) {
  for (uint8_t dry : {MODE_DRY, MODE_SMART_DRY}) {
    for (bool on : {true, false}) {
      State state = in_mode(dry, FAN_SPEED_LOW);
      state.power_on = on;
      Change change;
      change.mode = CLIMATE_MODE_HEAT_COOL;
      const SetStateCommand command = to_command(state, change);
      EXPECT_EQ(command.operational_mode, MODE_AUTO) << int(dry);
      EXPECT_TRUE(command.power_on) << int(dry);
      EXPECT_EQ(command.fan_speed, FAN_SPEED_AUTO) << int(dry) << " " << on;
    }
  }
}

// Fan auto even when the same change asks for another fan: a later change sets it (C-30).
TEST(MideaLanDeviceAcClimateTest, ModeChangeFromDryIgnoresTheFanOfTheChange) {
  Change change;
  change.mode = CLIMATE_MODE_COOL;
  change.fan_mode = CLIMATE_FAN_HIGH;
  EXPECT_EQ(to_command(in_mode(MODE_DRY, FAN_SPEED_LOW), change).fan_speed, FAN_SPEED_AUTO);
}

// The fan stays as it was when the unit stays in dry mode (a target, a fan, dry again), is switched off, or was not
// in dry mode, and a change into dry mode keeps it too.
TEST(MideaLanDeviceAcClimateTest, FanKeptOtherwise) {
  Change target;
  target.target_temperature = 22.0f;
  EXPECT_EQ(to_command(in_mode(MODE_DRY, FAN_SPEED_LOW), target).fan_speed, FAN_SPEED_LOW);
  Change fan;
  fan.fan_mode = CLIMATE_FAN_HIGH;
  EXPECT_EQ(to_command(in_mode(MODE_DRY, FAN_SPEED_LOW), fan).fan_speed, FAN_SPEED_HIGH);
  Change dry;
  dry.mode = CLIMATE_MODE_DRY;
  EXPECT_EQ(to_command(in_mode(MODE_SMART_DRY, FAN_SPEED_LOW), dry).fan_speed, FAN_SPEED_LOW);
  Change off;
  off.mode = CLIMATE_MODE_OFF;
  EXPECT_EQ(to_command(in_mode(MODE_DRY, FAN_SPEED_LOW), off).fan_speed, FAN_SPEED_LOW);
  Change heat;
  heat.mode = CLIMATE_MODE_HEAT;
  EXPECT_EQ(to_command(in_mode(MODE_COOL, FAN_SPEED_LOW), heat).fan_speed, FAN_SPEED_LOW);
  EXPECT_EQ(to_command(in_mode(MODE_COOL, FAN_SPEED_LOW), dry).fan_speed, FAN_SPEED_LOW);
}

// test_set_attribute_mode_change_from_dry also clears the dry flag (set state byte 9 bit 2) on every mode change.
// CONFLICT (C-30): mideai sends it as the unit reported it, as Midea's Lua does.
// CHANGED: midea-lan expects dry False.
TEST(MideaLanDeviceAcClimateTest, DryFlagKept) {
  State state = in_mode(MODE_DRY, FAN_SPEED_AUTO);
  state.dry = true;
  Change change;
  change.mode = CLIMATE_MODE_HEAT_COOL;
  EXPECT_TRUE(to_command(state, change).dry);
}

// test_set_mode_then_temperature_keeps_unit_on (midea-local#495): a target change built on the set state still
// waiting for its answer (Link::set_state_base) keeps the unit on and in its new mode.
TEST(MideaLanDeviceAcClimateTest, TargetBuiltOnTheModeChange) {
  State off = in_mode(MODE_HEAT, FAN_SPEED_AUTO);
  off.power_on = false;
  Change cool;
  cool.mode = CLIMATE_MODE_COOL;
  const SetStateCommand waiting = to_command(off, cool);
  ASSERT_TRUE(waiting.power_on);
  Change target;
  target.target_temperature = 21.0f;
  const SetStateCommand command = to_command(waiting, target);
  EXPECT_TRUE(command.power_on);
  EXPECT_EQ(command.operational_mode, MODE_COOL);
  EXPECT_FLOAT_EQ(command.target_temperature, 21.0f);
}

// test_set_target_temperature: a target and a mode in one change
TEST(MideaLanDeviceAcClimateTest, TargetAndMode) {
  State off = in_mode(MODE_COOL, FAN_SPEED_AUTO);
  off.power_on = false;
  Change change;
  change.target_temperature = 22.5f;
  change.mode = CLIMATE_MODE_HEAT_COOL;
  const SetStateCommand command = to_command(off, change);
  EXPECT_FLOAT_EQ(command.target_temperature, 22.5f);
  EXPECT_EQ(command.operational_mode, MODE_AUTO);
  EXPECT_TRUE(command.power_on);
}

// test_set_attribute_eco_mode_resets_exclusive_modes, test_power_saving_control (boost): a preset ends the others.
// CHANGED: midea-lan also clears comfort mode and power saving. Neither is a preset of the climate entity here (they
// are binary sensors), so mideai sends them as the unit reported them (TODO.md), except power saving when sleep ends:
// some units report it with sleep and stay in sleep while it is sent back (dudanov/MideaUART#59).
TEST(MideaLanDeviceAcClimateTest, PresetEndsTheOthers) {
  State state = in_mode(MODE_COOL, FAN_SPEED_AUTO);
  state.turbo = true;
  state.sleep = true;
  state.freeze_protection = true;
  state.comfort_mode = true;
  state.power_saving = true;
  Change eco;
  eco.preset = CLIMATE_PRESET_ECO;
  SetStateCommand command = to_command(state, eco);
  EXPECT_TRUE(command.eco);
  EXPECT_FALSE(command.turbo);
  EXPECT_FALSE(command.sleep);
  EXPECT_FALSE(command.freeze_protection);
  EXPECT_TRUE(command.comfort_mode);
  EXPECT_FALSE(command.power_saving);

  Change boost;
  boost.preset = CLIMATE_PRESET_BOOST;
  command = to_command(state, boost);
  EXPECT_TRUE(command.turbo);
  EXPECT_FALSE(command.eco);
}

// test_power_saving_control: power saving the unit reports stays on through a target change
TEST(MideaLanDeviceAcClimateTest, PowerSavingKept) {
  State state = in_mode(MODE_COOL, FAN_SPEED_AUTO);
  state.power_saving = true;
  Change target;
  target.target_temperature = 22.5f;
  EXPECT_TRUE(to_command(state, target).power_saving);
}

// TestHASupportProperties.test_supported_hvac_modes_partial_modes, _no_cool: only the modes the unit lists, and fan
// only, which every unit has. Off is the entity's own (mideai_climate.cpp).
TEST(MideaLanDeviceAcClimateTest, PartialModes) {
  Capabilities caps;
  caps.cool_mode = true;
  caps.heat_mode = true;
  ClimateTraits traits;
  add_traits(traits, caps);
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_COOL));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_HEAT));
  EXPECT_FALSE(traits.supports_mode(CLIMATE_MODE_HEAT_COOL));
  EXPECT_FALSE(traits.supports_mode(CLIMATE_MODE_DRY));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_FAN_ONLY));

  Capabilities heat_only;
  heat_only.heat_mode = true;
  heat_only.auto_mode = true;
  ClimateTraits heat_traits;
  add_traits(heat_traits, heat_only);
  EXPECT_TRUE(heat_traits.supports_mode(CLIMATE_MODE_HEAT_COOL));
  EXPECT_TRUE(heat_traits.supports_mode(CLIMATE_MODE_HEAT));
  EXPECT_FALSE(heat_traits.supports_mode(CLIMATE_MODE_COOL));
}

// TestHASupportProperties.test_supported_hvac_modes_empty_capabilities, _swing_modes_none,
// _preset_modes_empty_capabilities: nothing listed adds nothing but fan only and sleep, which every unit has.
// CHANGED: midea-lan offers every mode, swing and preset then; mideai offers what the YAML lists (D-006).
TEST(MideaLanDeviceAcClimateTest, NothingListedAddsNothing) {
  ClimateTraits traits;
  add_traits(traits, Capabilities{});
  for (ClimateMode mode : {CLIMATE_MODE_HEAT_COOL, CLIMATE_MODE_COOL, CLIMATE_MODE_HEAT, CLIMATE_MODE_DRY})
    EXPECT_FALSE(traits.supports_mode(mode)) << int(mode);
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_FAN_ONLY));
  EXPECT_TRUE(traits.get_supported_swing_modes().empty());
  EXPECT_FALSE(traits.supports_preset(CLIMATE_PRESET_ECO));
  EXPECT_FALSE(traits.supports_preset(CLIMATE_PRESET_BOOST));
  EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_SLEEP));
}

// TestHASupportProperties.test_supported_swing_modes_both_directions, _vertical_only, _horizontal_only: both when
// both are listed
TEST(MideaLanDeviceAcClimateTest, SwingModes) {
  const struct {
    bool vertical;
    bool horizontal;
  } cases[] = {{true, true}, {true, false}, {false, true}};
  for (const auto &c : cases) {
    Capabilities caps;
    caps.swing_vertical = c.vertical;
    caps.swing_horizontal = c.horizontal;
    ClimateTraits traits;
    add_traits(traits, caps);
    EXPECT_EQ(traits.supports_swing_mode(CLIMATE_SWING_VERTICAL), c.vertical);
    EXPECT_EQ(traits.supports_swing_mode(CLIMATE_SWING_HORIZONTAL), c.horizontal);
    EXPECT_EQ(traits.supports_swing_mode(CLIMATE_SWING_BOTH), c.vertical && c.horizontal);
  }
}

// TestHASupportProperties.test_supported_preset_modes_turbo_cool_only, _turbo_heat_only, _both_turbo, _eco_only:
// turbo in either mode is boost, once. Sleep is always there, as in midea-lan.
// Not taken: comfort and iECO as presets. midea offers comfort not at all, and iECO is open in the device layer
// (TODO.md).
TEST(MideaLanDeviceAcClimateTest, Presets) {
  const struct {
    bool cool;
    bool heat;
  } turbo[] = {{true, false}, {false, true}, {true, true}};
  for (const auto &c : turbo) {
    Capabilities caps;
    caps.turbo_cool = c.cool;
    caps.turbo_heat = c.heat;
    ClimateTraits traits;
    add_traits(traits, caps);
    EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_BOOST));
    EXPECT_FALSE(traits.supports_preset(CLIMATE_PRESET_ECO));
    EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_SLEEP));
  }
  Capabilities eco;
  eco.eco = true;
  ClimateTraits traits;
  add_traits(traits, eco);
  EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_ECO));
  EXPECT_FALSE(traits.supports_preset(CLIMATE_PRESET_BOOST));
}

// test_capability_temperature_limits_missing_range, test_customize_temperature_limits: a unit that sends no
// temperature range has the default 16 to 30 C.
// Not taken: the range of the current mode only, and limits from customization. mideai shows the range over every
// mode (TemperatureRange in climate_mapping_test.cpp).
TEST(MideaLanDeviceAcClimateTest, DefaultTemperatureRange) {
  EXPECT_FLOAT_EQ(min_temperature(Capabilities{}), 16.0f);
  EXPECT_FLOAT_EQ(max_temperature(Capabilities{}), 30.0f);
}

}  // namespace esphome::mideai::testing
