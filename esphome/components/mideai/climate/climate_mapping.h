#pragma once

// The climate entity's mapping between the protocol and ESPHome's climate values, as midea's (D-006). Plain
// functions, so they are tested without an entity.

#include <cstdint>

#include "esphome/components/climate/climate_mode.h"
#include "esphome/components/climate/climate_traits.h"
#include "esphome/components/mideai_protocol/capabilities.h"
#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/state.h"
#include "esphome/core/optional.h"

namespace esphome::mideai {

// Operational mode, as in the state response and set state
static constexpr uint8_t MODE_AUTO = 1;
static constexpr uint8_t MODE_COOL = 2;
static constexpr uint8_t MODE_DRY = 3;
static constexpr uint8_t MODE_HEAT = 4;
static constexpr uint8_t MODE_FAN_ONLY = 5;
static constexpr uint8_t MODE_SMART_DRY = 6;

// Fan speed, 0 to 100, as midea sends them; 101 and 102 are auto
static constexpr uint8_t FAN_SPEED_SILENT = 20;
static constexpr uint8_t FAN_SPEED_LOW = 40;
static constexpr uint8_t FAN_SPEED_MEDIUM = 60;
static constexpr uint8_t FAN_SPEED_HIGH = 80;
static constexpr uint8_t FAN_SPEED_TURBO = 100;
static constexpr uint8_t FAN_SPEED_AUTO = 102;

// Swing: bits 2-3 vertical, bits 0-1 horizontal
static constexpr uint8_t SWING_OFF = 0x00;
static constexpr uint8_t SWING_VERTICAL = 0x0C;
static constexpr uint8_t SWING_HORIZONTAL = 0x03;
static constexpr uint8_t SWING_BOTH = 0x0F;

// The custom fan modes and preset, named as Home Assistant writes its own modes ("Low"), so they look alike in its
// pickers. The YAML writes them upper case (__init__.py).
extern const char *const FAN_MODE_SILENT;
extern const char *const FAN_MODE_TURBO;
extern const char *const PRESET_FREEZE_PROTECTION;

// Target when the unit has not reported one yet
static constexpr float DEFAULT_TARGET_TEMPERATURE = mideai_protocol::SetStateCommand::DEFAULT_TARGET_TEMPERATURE;

struct FanMode {
  climate::ClimateFanMode mode{climate::CLIMATE_FAN_AUTO};
  // Set for a custom fan mode. `mode` is then the closest standard one, shown when the YAML does not list it.
  const char *custom{nullptr};
};

struct Preset {
  climate::ClimatePreset preset{climate::CLIMATE_PRESET_NONE};
  // Set for a custom preset. `preset` is then none, shown when the YAML does not list it.
  const char *custom{nullptr};
};

// What a climate call changes; anything not set stays as the unit last reported it.
struct Change {
  optional<climate::ClimateMode> mode;
  optional<float> target_temperature;
  optional<climate::ClimateFanMode> fan_mode;
  const char *custom_fan_mode{nullptr};
  optional<climate::ClimateSwingMode> swing_mode;
  optional<climate::ClimatePreset> preset;
  const char *custom_preset{nullptr};
  bool beeper{false};
};

climate::ClimateMode to_climate_mode(const mideai_protocol::State &state);
FanMode to_fan_mode(uint8_t speed);
climate::ClimateSwingMode to_swing_mode(uint8_t swing);
Preset to_preset(const mideai_protocol::State &state);

// Set state for a change, built on `base`: what the next set state starts from (Link::set_state_base), the state as the
// unit reported it unless a set state still waits for its answer. Leaving dry mode sends fan auto (C-30).
mideai_protocol::SetStateCommand to_command(const mideai_protocol::SetStateCommand &base, const Change &change);
// The same, built on the state as the unit reported it.
mideai_protocol::SetStateCommand to_command(const mideai_protocol::State &state, const Change &change);

// The modes, presets and swing modes the unit reports (autoconf), and fan only and sleep, which every unit has. Fan
// auto, low, medium and high are always there, as in midea; custom fan modes and presets are the entity's.
void add_traits(climate::ClimateTraits &traits, const mideai_protocol::Capabilities &capabilities);
// Every mode, preset and swing mode the protocol can send: for a unit whose capabilities are not known.
void add_all_traits(climate::ClimateTraits &traits);
float min_temperature(const mideai_protocol::Capabilities &capabilities);
float max_temperature(const mideai_protocol::Capabilities &capabilities);

}  // namespace esphome::mideai
