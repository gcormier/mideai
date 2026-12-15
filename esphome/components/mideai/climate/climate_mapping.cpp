#include "climate_mapping.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace esphome::mideai {

using namespace climate;
using mideai_protocol::Capabilities;
using mideai_protocol::SetStateCommand;
using mideai_protocol::State;

const char *const FAN_MODE_SILENT = "Silent";
const char *const FAN_MODE_TURBO = "Turbo";
const char *const PRESET_FREEZE_PROTECTION = "Freeze protection";

ClimateMode to_climate_mode(const State &state) {
  if (!state.power_on)
    return CLIMATE_MODE_OFF;
  switch (state.operational_mode) {
    case MODE_AUTO:
      return CLIMATE_MODE_HEAT_COOL;
    case MODE_COOL:
      return CLIMATE_MODE_COOL;
    case MODE_DRY:
    case MODE_SMART_DRY:
      return CLIMATE_MODE_DRY;
    case MODE_HEAT:
      return CLIMATE_MODE_HEAT;
    case MODE_FAN_ONLY:
      return CLIMATE_MODE_FAN_ONLY;
    default:
      return CLIMATE_MODE_OFF;
  }
}

FanMode to_fan_mode(uint8_t speed) {
  FanMode fan;
  // Units report speeds between midea's steps (92 has been seen), so each step covers the range below it
  if (speed == 0 || speed > FAN_SPEED_TURBO) {
    fan.mode = CLIMATE_FAN_AUTO;
  } else if (speed <= FAN_SPEED_SILENT) {
    fan.mode = CLIMATE_FAN_LOW;
    fan.custom = FAN_MODE_SILENT;
  } else if (speed <= FAN_SPEED_LOW) {
    fan.mode = CLIMATE_FAN_LOW;
  } else if (speed <= FAN_SPEED_MEDIUM) {
    fan.mode = CLIMATE_FAN_MEDIUM;
  } else if (speed <= FAN_SPEED_HIGH) {
    fan.mode = CLIMATE_FAN_HIGH;
  } else {
    fan.mode = CLIMATE_FAN_HIGH;
    fan.custom = FAN_MODE_TURBO;
  }
  return fan;
}

ClimateSwingMode to_swing_mode(uint8_t swing) {
  const bool vertical = swing & SWING_VERTICAL;
  const bool horizontal = swing & SWING_HORIZONTAL;
  if (vertical && horizontal)
    return CLIMATE_SWING_BOTH;
  if (vertical)
    return CLIMATE_SWING_VERTICAL;
  if (horizontal)
    return CLIMATE_SWING_HORIZONTAL;
  return CLIMATE_SWING_OFF;
}

Preset to_preset(const State &state) {
  Preset preset;
  if (state.freeze_protection) {
    preset.custom = PRESET_FREEZE_PROTECTION;
  } else if (state.turbo) {
    preset.preset = CLIMATE_PRESET_BOOST;
  } else if (state.eco) {
    preset.preset = CLIMATE_PRESET_ECO;
  } else if (state.sleep) {
    preset.preset = CLIMATE_PRESET_SLEEP;
  }
  return preset;
}

static uint8_t to_raw_mode(ClimateMode mode, uint8_t current) {
  switch (mode) {
    case CLIMATE_MODE_HEAT_COOL:
    case CLIMATE_MODE_AUTO:
      return MODE_AUTO;
    case CLIMATE_MODE_COOL:
      return MODE_COOL;
    case CLIMATE_MODE_DRY:
      return MODE_DRY;
    case CLIMATE_MODE_HEAT:
      return MODE_HEAT;
    case CLIMATE_MODE_FAN_ONLY:
      return MODE_FAN_ONLY;
    default:
      return current;
  }
}

static uint8_t to_raw_fan(ClimateFanMode mode) {
  switch (mode) {
    case CLIMATE_FAN_LOW:
      return FAN_SPEED_LOW;
    case CLIMATE_FAN_MEDIUM:
      return FAN_SPEED_MEDIUM;
    case CLIMATE_FAN_HIGH:
      return FAN_SPEED_HIGH;
    default:
      return FAN_SPEED_AUTO;
  }
}

static uint8_t to_raw_swing(ClimateSwingMode mode) {
  switch (mode) {
    case CLIMATE_SWING_VERTICAL:
      return SWING_VERTICAL;
    case CLIMATE_SWING_HORIZONTAL:
      return SWING_HORIZONTAL;
    case CLIMATE_SWING_BOTH:
      return SWING_BOTH;
    default:
      return SWING_OFF;
  }
}

SetStateCommand to_command(const State &state, const Change &change) {
  return to_command(SetStateCommand::from_state(state), change);
}

static bool is_dry(uint8_t mode) { return mode == MODE_DRY || mode == MODE_SMART_DRY; }

SetStateCommand to_command(const SetStateCommand &base, const Change &change) {
  // Everything as the unit last reported it, or as the set state before this one asks
  SetStateCommand command = base;
  command.beep_on = change.beeper;

  // Then the change
  if (change.mode.has_value()) {
    if (*change.mode == CLIMATE_MODE_OFF) {
      command.power_on = false;
    } else {
      const uint8_t mode = to_raw_mode(*change.mode, base.operational_mode);
      // A preset belongs to a mode: a change of mode ends it
      if (mode != base.operational_mode || !base.power_on)
        command.eco = command.turbo = command.sleep = command.freeze_protection = false;
      command.power_on = true;
      command.operational_mode = mode;
    }
  }
  if (change.target_temperature.has_value())
    command.target_temperature = *change.target_temperature;
  if (change.custom_fan_mode != nullptr) {
    command.fan_speed = std::strcmp(change.custom_fan_mode, FAN_MODE_SILENT) == 0 ? FAN_SPEED_SILENT : FAN_SPEED_TURBO;
  } else if (change.fan_mode.has_value()) {
    command.fan_speed = to_raw_fan(*change.fan_mode);
  }
  // Units that entered dry mode with a manual fan speed stay in it when they are sent one on the way out (C-30,
  // esphome/issues#6003): leaving it sends fan auto, whatever fan this change asks for
  if (command.power_on && is_dry(base.operational_mode) && !is_dry(command.operational_mode))
    command.fan_speed = FAN_SPEED_AUTO;
  if (change.swing_mode.has_value())
    command.swing_mode = to_raw_swing(*change.swing_mode);
  if (change.custom_preset != nullptr || change.preset.has_value()) {
    command.eco = command.turbo = command.sleep = command.freeze_protection = false;
    if (change.custom_preset != nullptr) {
      command.freeze_protection = true;
    } else {
      ClimatePreset preset = change.preset.value_or(CLIMATE_PRESET_NONE);
      command.eco = preset == CLIMATE_PRESET_ECO;
      command.turbo = preset == CLIMATE_PRESET_BOOST;
      command.sleep = preset == CLIMATE_PRESET_SLEEP;
    }
  }
  // Some units report the power saving bit (byte 8, 0x08) with sleep. Sent back, it keeps the unit in sleep, so it
  // goes when sleep does (dudanov/MideaUART#59).
  if (base.sleep && !command.sleep)
    command.power_saving = false;
  return command;
}

void add_traits(ClimateTraits &traits, const Capabilities &capabilities) {
  if (capabilities.auto_mode)
    traits.add_supported_mode(CLIMATE_MODE_HEAT_COOL);
  if (capabilities.cool_mode)
    traits.add_supported_mode(CLIMATE_MODE_COOL);
  if (capabilities.heat_mode)
    traits.add_supported_mode(CLIMATE_MODE_HEAT);
  if (capabilities.dry_mode)
    traits.add_supported_mode(CLIMATE_MODE_DRY);
  // No capability says so, and every unit has them: msmart-ng and midea-lan always offer fan only, midea-lan
  // sleep (D-006)
  traits.add_supported_mode(CLIMATE_MODE_FAN_ONLY);
  traits.add_supported_preset(CLIMATE_PRESET_SLEEP);
  if (capabilities.turbo_cool || capabilities.turbo_heat)
    traits.add_supported_preset(CLIMATE_PRESET_BOOST);
  if (capabilities.eco)
    traits.add_supported_preset(CLIMATE_PRESET_ECO);
  if (capabilities.swing_vertical)
    traits.add_supported_swing_mode(CLIMATE_SWING_VERTICAL);
  if (capabilities.swing_horizontal)
    traits.add_supported_swing_mode(CLIMATE_SWING_HORIZONTAL);
  if (capabilities.swing_vertical && capabilities.swing_horizontal)
    traits.add_supported_swing_mode(CLIMATE_SWING_BOTH);
}

void add_all_traits(ClimateTraits &traits) {
  for (ClimateMode mode :
       {CLIMATE_MODE_HEAT_COOL, CLIMATE_MODE_COOL, CLIMATE_MODE_HEAT, CLIMATE_MODE_DRY, CLIMATE_MODE_FAN_ONLY})
    traits.add_supported_mode(mode);
  for (ClimatePreset preset : {CLIMATE_PRESET_ECO, CLIMATE_PRESET_BOOST, CLIMATE_PRESET_SLEEP})
    traits.add_supported_preset(preset);
  for (ClimateSwingMode swing : {CLIMATE_SWING_VERTICAL, CLIMATE_SWING_HORIZONTAL, CLIMATE_SWING_BOTH})
    traits.add_supported_swing_mode(swing);
}

float min_temperature(const Capabilities &capabilities) {
  return std::min(
      {capabilities.cool_min_temperature, capabilities.auto_min_temperature, capabilities.heat_min_temperature});
}

float max_temperature(const Capabilities &capabilities) {
  return std::max(
      {capabilities.cool_max_temperature, capabilities.auto_max_temperature, capabilities.heat_max_temperature});
}

}  // namespace esphome::mideai
