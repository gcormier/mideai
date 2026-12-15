// The climate entity's mapping between the protocol (State, Capabilities, SetStateCommand) and ESPHome's climate
// values. It behaves like midea's (D-006); where midea matches exact values only, ranges are read (fan speed).

#include <gtest/gtest.h>

#include <cstring>

#include "esphome/components/mideai/climate/climate_mapping.h"

namespace esphome::mideai::testing {

using namespace climate;
using mideai_protocol::Capabilities;
using mideai_protocol::SetStateCommand;
using mideai_protocol::State;

static State heating_at(float temperature) {
  State state;
  state.power_on = true;
  state.operational_mode = MODE_HEAT;
  state.target_temperature = temperature;
  state.fan_speed = FAN_SPEED_AUTO;
  return state;
}

// State to climate

TEST(ClimateMappingTest, PowerOffIsModeOff) {
  State state = heating_at(22.0f);
  state.power_on = false;
  EXPECT_EQ(to_climate_mode(state), CLIMATE_MODE_OFF);
}

TEST(ClimateMappingTest, ModesAsMidea) {
  State state = heating_at(22.0f);
  const struct {
    uint8_t raw;
    ClimateMode mode;
  } cases[] = {{MODE_AUTO, CLIMATE_MODE_HEAT_COOL},
               {MODE_COOL, CLIMATE_MODE_COOL},
               {MODE_DRY, CLIMATE_MODE_DRY},
               {MODE_HEAT, CLIMATE_MODE_HEAT},
               {MODE_FAN_ONLY, CLIMATE_MODE_FAN_ONLY}};
  for (const auto &c : cases) {
    state.operational_mode = c.raw;
    EXPECT_EQ(to_climate_mode(state), c.mode) << int(c.raw);
  }
}

// Smart dry (6) is a kind of dry; a mode the protocol does not know is shown as off, as midea does.
TEST(ClimateMappingTest, SmartDryIsDryAndUnknownIsOff) {
  State state = heating_at(22.0f);
  state.operational_mode = MODE_SMART_DRY;
  EXPECT_EQ(to_climate_mode(state), CLIMATE_MODE_DRY);
  state.operational_mode = 7;
  EXPECT_EQ(to_climate_mode(state), CLIMATE_MODE_OFF);
}

// Custom modes are named as Home Assistant writes its own ("Low", "High"), so they look alike in its pickers. The
// YAML writes them upper case (SILENT, TURBO, FREEZE_PROTECTION), as every ESPHome option.
TEST(ClimateMappingTest, CustomModeNames) {
  EXPECT_STREQ(FAN_MODE_SILENT, "Silent");
  EXPECT_STREQ(FAN_MODE_TURBO, "Turbo");
  EXPECT_STREQ(PRESET_FREEZE_PROTECTION, "Freeze protection");
}

TEST(ClimateMappingTest, FanSpeedsByRange) {
  const struct {
    uint8_t speed;
    ClimateFanMode mode;
    const char *custom;
  } cases[] = {
      {1, CLIMATE_FAN_LOW, FAN_MODE_SILENT},   {20, CLIMATE_FAN_LOW, FAN_MODE_SILENT},
      {21, CLIMATE_FAN_LOW, nullptr},          {40, CLIMATE_FAN_LOW, nullptr},
      {41, CLIMATE_FAN_MEDIUM, nullptr},       {60, CLIMATE_FAN_MEDIUM, nullptr},
      {61, CLIMATE_FAN_HIGH, nullptr},         {80, CLIMATE_FAN_HIGH, nullptr},
      {81, CLIMATE_FAN_HIGH, FAN_MODE_TURBO},  {92, CLIMATE_FAN_HIGH, FAN_MODE_TURBO},
      {100, CLIMATE_FAN_HIGH, FAN_MODE_TURBO}, {101, CLIMATE_FAN_AUTO, nullptr},
      {102, CLIMATE_FAN_AUTO, nullptr},        {0, CLIMATE_FAN_AUTO, nullptr},
  };
  for (const auto &c : cases) {
    FanMode fan = to_fan_mode(c.speed);
    // A custom speed also has the closest standard one, shown when the YAML does not list the custom one
    EXPECT_EQ(fan.mode, c.mode) << int(c.speed);
    if (c.custom != nullptr) {
      ASSERT_NE(fan.custom, nullptr) << int(c.speed);
      EXPECT_STREQ(fan.custom, c.custom) << int(c.speed);
    } else {
      EXPECT_EQ(fan.custom, nullptr) << int(c.speed);
    }
  }
}

TEST(ClimateMappingTest, SwingModes) {
  EXPECT_EQ(to_swing_mode(SWING_OFF), CLIMATE_SWING_OFF);
  EXPECT_EQ(to_swing_mode(SWING_VERTICAL), CLIMATE_SWING_VERTICAL);
  EXPECT_EQ(to_swing_mode(SWING_HORIZONTAL), CLIMATE_SWING_HORIZONTAL);
  EXPECT_EQ(to_swing_mode(SWING_BOTH), CLIMATE_SWING_BOTH);
  // One bit of a pair is read as that direction swinging
  EXPECT_EQ(to_swing_mode(0x04), CLIMATE_SWING_VERTICAL);
  EXPECT_EQ(to_swing_mode(0x01), CLIMATE_SWING_HORIZONTAL);
}

TEST(ClimateMappingTest, Presets) {
  State state = heating_at(22.0f);
  EXPECT_EQ(to_preset(state).preset, CLIMATE_PRESET_NONE);
  EXPECT_EQ(to_preset(state).custom, nullptr);
  state.eco = true;
  EXPECT_EQ(to_preset(state).preset, CLIMATE_PRESET_ECO);
  state.eco = false;
  state.turbo = true;
  EXPECT_EQ(to_preset(state).preset, CLIMATE_PRESET_BOOST);
  state.turbo = false;
  state.sleep = true;
  EXPECT_EQ(to_preset(state).preset, CLIMATE_PRESET_SLEEP);
  state.sleep = false;
  state.freeze_protection = true;
  ASSERT_NE(to_preset(state).custom, nullptr);
  EXPECT_STREQ(to_preset(state).custom, PRESET_FREEZE_PROTECTION);
}

// Freeze protection wins over the others: the unit then heats to 8 C (C-03).
TEST(ClimateMappingTest, FreezeProtectionWins) {
  State state = heating_at(22.0f);
  state.freeze_protection = true;
  state.eco = true;
  ASSERT_NE(to_preset(state).custom, nullptr);
}

// Climate to set state

// A change starts from the unit's last state, so nothing else changes.
TEST(ClimateMappingTest, CommandKeepsTheState) {
  State state = heating_at(22.0f);
  state.fan_speed = 60;
  state.swing_mode = SWING_VERTICAL;
  state.sleep = true;
  state.ioniser = true;
  state.target_humidity = 55;
  SetStateCommand command = to_command(state, Change{});
  EXPECT_TRUE(command.power_on);
  EXPECT_EQ(command.operational_mode, MODE_HEAT);
  EXPECT_FLOAT_EQ(command.target_temperature, 22.0f);
  EXPECT_EQ(command.fan_speed, 60);
  EXPECT_EQ(command.swing_mode, SWING_VERTICAL);
  EXPECT_TRUE(command.sleep);
  EXPECT_FALSE(command.eco);
  EXPECT_FALSE(command.turbo);
  EXPECT_FALSE(command.fahrenheit);
  EXPECT_TRUE(command.ioniser);
  EXPECT_EQ(command.target_humidity, 55);
}

TEST(ClimateMappingTest, BeeperFromTheChange) {
  Change change;
  EXPECT_FALSE(to_command(heating_at(22.0f), change).beep_on);
  change.beeper = true;
  EXPECT_TRUE(to_command(heating_at(22.0f), change).beep_on);
}

TEST(ClimateMappingTest, ModeOffSwitchesOffAndKeepsTheMode) {
  Change change;
  change.mode = CLIMATE_MODE_OFF;
  SetStateCommand command = to_command(heating_at(22.0f), change);
  EXPECT_FALSE(command.power_on);
  EXPECT_EQ(command.operational_mode, MODE_HEAT);
}

TEST(ClimateMappingTest, ModeSwitchesOn) {
  State state = heating_at(22.0f);
  state.power_on = false;
  Change change;
  change.mode = CLIMATE_MODE_COOL;
  SetStateCommand command = to_command(state, change);
  EXPECT_TRUE(command.power_on);
  EXPECT_EQ(command.operational_mode, MODE_COOL);
}

// A mode change ends the preset: freeze protection, eco and boost belong to a mode.
TEST(ClimateMappingTest, ModeChangeEndsThePreset) {
  State state = heating_at(22.0f);
  state.freeze_protection = true;
  Change change;
  change.mode = CLIMATE_MODE_COOL;
  SetStateCommand command = to_command(state, change);
  EXPECT_FALSE(command.freeze_protection);
  // The same mode again keeps it
  change.mode = CLIMATE_MODE_HEAT;
  EXPECT_TRUE(to_command(state, change).freeze_protection);
}

TEST(ClimateMappingTest, TargetTemperature) {
  Change change;
  change.target_temperature = 23.5f;
  EXPECT_FLOAT_EQ(to_command(heating_at(22.0f), change).target_temperature, 23.5f);
}

// A unit that has not reported yet has no target: set state sends a sane one, not NaN.
TEST(ClimateMappingTest, TargetTemperatureUnknown) {
  State state = heating_at(NAN);
  EXPECT_FLOAT_EQ(to_command(state, Change{}).target_temperature, 24.0f);
}

TEST(ClimateMappingTest, FanModes) {
  const struct {
    ClimateFanMode mode;
    uint8_t speed;
  } cases[] = {{CLIMATE_FAN_AUTO, FAN_SPEED_AUTO},
               {CLIMATE_FAN_LOW, FAN_SPEED_LOW},
               {CLIMATE_FAN_MEDIUM, FAN_SPEED_MEDIUM},
               {CLIMATE_FAN_HIGH, FAN_SPEED_HIGH}};
  for (const auto &c : cases) {
    Change change;
    change.fan_mode = c.mode;
    EXPECT_EQ(to_command(heating_at(22.0f), change).fan_speed, c.speed) << int(c.mode);
  }
  Change change;
  change.custom_fan_mode = FAN_MODE_SILENT;
  EXPECT_EQ(to_command(heating_at(22.0f), change).fan_speed, FAN_SPEED_SILENT);
  change.custom_fan_mode = FAN_MODE_TURBO;
  EXPECT_EQ(to_command(heating_at(22.0f), change).fan_speed, FAN_SPEED_TURBO);
}

TEST(ClimateMappingTest, SwingToCommand) {
  Change change;
  change.swing_mode = CLIMATE_SWING_BOTH;
  EXPECT_EQ(to_command(heating_at(22.0f), change).swing_mode, SWING_BOTH);
  change.swing_mode = CLIMATE_SWING_OFF;
  EXPECT_EQ(to_command(heating_at(22.0f), change).swing_mode, SWING_OFF);
}

// A preset replaces the one before; none clears them all.
TEST(ClimateMappingTest, PresetsToCommand) {
  State state = heating_at(22.0f);
  state.sleep = true;
  Change change;
  change.preset = CLIMATE_PRESET_BOOST;
  SetStateCommand command = to_command(state, change);
  EXPECT_TRUE(command.turbo);
  EXPECT_FALSE(command.sleep);
  change.preset = CLIMATE_PRESET_ECO;
  EXPECT_TRUE(to_command(state, change).eco);
  change.preset = CLIMATE_PRESET_NONE;
  command = to_command(state, change);
  EXPECT_FALSE(command.sleep || command.eco || command.turbo || command.freeze_protection);
  Change custom;
  custom.custom_preset = PRESET_FREEZE_PROTECTION;
  command = to_command(state, custom);
  EXPECT_TRUE(command.freeze_protection);
  EXPECT_FALSE(command.sleep);
}

// Some units report power saving with sleep (dudanov/MideaUART#59): leaving sleep, by a preset or a mode change,
// clears it too, or the unit stays in sleep. Switching off keeps sleep, so it keeps it too; without sleep it is kept as
// reported.
TEST(ClimateMappingTest, LeavingSleepClearsPowerSaving) {
  State state = heating_at(22.0f);
  state.sleep = true;
  state.power_saving = true;
  Change none;
  none.preset = CLIMATE_PRESET_NONE;
  EXPECT_FALSE(to_command(state, none).power_saving);
  Change mode;
  mode.mode = CLIMATE_MODE_COOL;
  EXPECT_FALSE(to_command(state, mode).power_saving);
  Change sleep;
  sleep.preset = CLIMATE_PRESET_SLEEP;
  EXPECT_TRUE(to_command(state, sleep).power_saving);
  EXPECT_TRUE(to_command(state, Change{}).power_saving);
  Change off;
  off.mode = CLIMATE_MODE_OFF;
  EXPECT_TRUE(to_command(state, off).power_saving);
  state.sleep = false;
  EXPECT_TRUE(to_command(state, none).power_saving);
}

// Traits from the capabilities (autoconf), as midea: fan auto, low, medium, high always; the rest as reported, and
// fan only always (below).
TEST(ClimateMappingTest, TraitsFromCapabilities) {
  Capabilities caps;
  caps.cool_mode = true;
  caps.heat_mode = true;
  caps.dry_mode = true;
  caps.auto_mode = true;
  caps.eco = true;
  caps.turbo_heat = true;
  caps.swing_vertical = true;
  ClimateTraits traits;
  add_traits(traits, caps);
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_HEAT_COOL));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_COOL));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_HEAT));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_DRY));
  EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_ECO));
  EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_BOOST));
  EXPECT_TRUE(traits.supports_swing_mode(CLIMATE_SWING_VERTICAL));
  EXPECT_FALSE(traits.supports_swing_mode(CLIMATE_SWING_HORIZONTAL));
  EXPECT_FALSE(traits.supports_swing_mode(CLIMATE_SWING_BOTH));
}

// Fan only and sleep have no capability, and every unit has them: msmart-ng and midea-lan always offer fan only,
// midea-lan sleep. midea offers them only when the YAML lists them.
// CHANGED: from midea, which is a floor (D-006).
TEST(ClimateMappingTest, FanOnlyAndSleepAlways) {
  ClimateTraits traits;
  add_traits(traits, Capabilities{});
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_FAN_ONLY));
  EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_SLEEP));
}

TEST(ClimateMappingTest, BothSwingsWhenBothAreReported) {
  Capabilities caps;
  caps.swing_vertical = true;
  caps.swing_horizontal = true;
  ClimateTraits traits;
  add_traits(traits, caps);
  EXPECT_TRUE(traits.supports_swing_mode(CLIMATE_SWING_BOTH));
  EXPECT_FALSE(traits.supports_mode(CLIMATE_MODE_COOL));
}

// The target range covers every mode the unit reports.
TEST(ClimateMappingTest, TemperatureRange) {
  Capabilities caps;
  caps.cool_min_temperature = 17.0f;
  caps.heat_min_temperature = 8.0f;
  caps.heat_max_temperature = 31.0f;
  EXPECT_FLOAT_EQ(min_temperature(caps), 8.0f);
  EXPECT_FLOAT_EQ(max_temperature(caps), 31.0f);
}

// Every mode to the unit's; auto and heat-cool are the same mode, and a mode it does not know keeps the current.
TEST(ClimateMappingTest, ModesToCommand) {
  const struct {
    ClimateMode mode;
    uint8_t raw;
  } cases[] = {{CLIMATE_MODE_HEAT_COOL, MODE_AUTO}, {CLIMATE_MODE_AUTO, MODE_AUTO},
               {CLIMATE_MODE_COOL, MODE_COOL},      {CLIMATE_MODE_DRY, MODE_DRY},
               {CLIMATE_MODE_HEAT, MODE_HEAT},      {CLIMATE_MODE_FAN_ONLY, MODE_FAN_ONLY}};
  for (const auto &c : cases) {
    Change change;
    change.mode = c.mode;
    EXPECT_EQ(to_command(heating_at(22.0f), change).operational_mode, c.raw) << int(c.mode);
  }
  Change change;
  change.mode = static_cast<ClimateMode>(99);
  EXPECT_EQ(to_command(heating_at(22.0f), change).operational_mode, MODE_HEAT);
}

// The same mode again, with the unit on, keeps the preset.
TEST(ClimateMappingTest, SameModeKeepsThePreset) {
  State state = heating_at(22.0f);
  state.sleep = true;
  Change change;
  change.mode = CLIMATE_MODE_HEAT;
  EXPECT_TRUE(to_command(state, change).sleep);
}

// Switching on in the mode it was in still ends the preset: it belonged to the run before.
TEST(ClimateMappingTest, SwitchingOnEndsThePreset) {
  State state = heating_at(22.0f);
  state.power_on = false;
  state.sleep = true;
  Change change;
  change.mode = CLIMATE_MODE_HEAT;
  SetStateCommand command = to_command(state, change);
  EXPECT_TRUE(command.power_on);
  EXPECT_FALSE(command.sleep);
}

TEST(ClimateMappingTest, SwingDirectionsToCommand) {
  Change change;
  change.swing_mode = CLIMATE_SWING_VERTICAL;
  EXPECT_EQ(to_command(heating_at(22.0f), change).swing_mode, SWING_VERTICAL);
  change.swing_mode = CLIMATE_SWING_HORIZONTAL;
  EXPECT_EQ(to_command(heating_at(22.0f), change).swing_mode, SWING_HORIZONTAL);
}

TEST(ClimateMappingTest, SleepPresetToCommand) {
  State state = heating_at(22.0f);
  state.eco = true;
  Change change;
  change.preset = CLIMATE_PRESET_SLEEP;
  SetStateCommand command = to_command(state, change);
  EXPECT_TRUE(command.sleep);
  EXPECT_FALSE(command.eco);
}

TEST(ClimateMappingTest, HorizontalSwingOnly) {
  Capabilities caps;
  caps.swing_horizontal = true;
  ClimateTraits traits;
  add_traits(traits, caps);
  EXPECT_TRUE(traits.supports_swing_mode(CLIMATE_SWING_HORIZONTAL));
  EXPECT_FALSE(traits.supports_swing_mode(CLIMATE_SWING_VERTICAL));
  EXPECT_FALSE(traits.supports_swing_mode(CLIMATE_SWING_BOTH));
}

}  // namespace esphome::mideai::testing
