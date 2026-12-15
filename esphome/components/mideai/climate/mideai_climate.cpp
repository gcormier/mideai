#include "mideai_climate.h"

#include <cmath>
#include <cstring>
#include <vector>

#include "climate_mapping.h"
#include "esphome/core/log.h"

namespace esphome::mideai {

static const char *const TAG = "mideai.climate";

using namespace climate;
using mideai_protocol::ResponseType;

// The custom modes from the YAML with `name` after them, unless they list it already. As midea, which adds freeze
// protection when the unit reports it.
static std::vector<const char *> with_mode(const ClimateCustomModes &existing, const char *name) {
  std::vector<const char *> modes(existing.begin(), existing.end());
  for (const char *mode : modes) {
    if (std::strcmp(mode, name) == 0)
      return modes;
  }
  modes.push_back(name);
  return modes;
}

void MideaiClimate::setup() {
  // After the hub's can_proceed, so its capabilities are decided (D-023). Not known: all of them.
  if (this->autoconf_) {
    const bool known = this->parent_->capabilities_used();
    const mideai_protocol::Capabilities &capabilities = this->parent_->link().capabilities();
    if (!known || capabilities.freeze_protection) {
      this->set_supported_custom_presets(
          with_mode(this->get_traits().get_supported_custom_presets(), PRESET_FREEZE_PROTECTION));
    }
    // As msmart-ng: silent when reported, turbo (its MAX, 100) with custom speeds
    if (!known || capabilities.fan_silent) {
      this->set_supported_custom_fan_modes(
          with_mode(this->get_traits().get_supported_custom_fan_modes(), FAN_MODE_SILENT));
    }
    if (!known || capabilities.fan_custom) {
      this->set_supported_custom_fan_modes(
          with_mode(this->get_traits().get_supported_custom_fan_modes(), FAN_MODE_TURBO));
    }
  }
  this->parent_->add_on_response_callback([this](ResponseType type) { this->on_response_(type); });
  if (this->external_sensor_ != nullptr) {
    this->parent_->set_follow_me(true);
    this->external_sensor_->add_on_state_callback(
        [this](float temperature) { this->parent_->set_follow_me_temperature(temperature); });
    if (this->external_sensor_->has_state())
      this->parent_->set_follow_me_temperature(this->external_sensor_->state);
  }
}

void MideaiClimate::dump_config() {
  LOG_CLIMATE("", "Midea climate", this);
  ESP_LOGCONFIG(TAG,
                "  Autoconf: %s\n"
                "  Beeper: %s",
                YESNO(this->autoconf_), YESNO(this->beeper_));
  LOG_SENSOR("  ", "External sensor", this->external_sensor_);
}

void MideaiClimate::on_response_(ResponseType type) {
  if (type == ResponseType::RESPONSE_TYPE_STATE)
    this->publish_unit_state_();
}

// The same temperature, NAN (unknown) included.
static bool same_temperature(float a, float b) { return a == b || (std::isnan(a) && std::isnan(b)); }

void MideaiClimate::publish_unit_state_() {
  const mideai_protocol::State &state = this->parent_->link().state();
  bool changed = !this->published_;
  const ClimateMode mode = to_climate_mode(state);
  const ClimateSwingMode swing_mode = to_swing_mode(state.swing_mode);
  changed |= mode != this->mode || swing_mode != this->swing_mode ||
             !same_temperature(state.target_temperature, this->target_temperature) ||
             !same_temperature(state.indoor_temperature, this->current_temperature);
  this->mode = mode;
  this->target_temperature = state.target_temperature;
  this->current_temperature = state.indoor_temperature;
  this->swing_mode = swing_mode;
  // A custom fan mode or preset the YAML does not list cannot be set: the closest standard one is shown, not the
  // one before
  const FanMode fan = to_fan_mode(state.fan_speed);
  if (fan.custom != nullptr && this->find_custom_fan_mode_(fan.custom) != nullptr) {
    changed |= this->set_custom_fan_mode_(fan.custom);
  } else {
    changed |= this->set_fan_mode_(fan.mode);
  }
  const Preset preset = to_preset(state);
  if (preset.custom != nullptr && this->find_custom_preset_(preset.custom) != nullptr) {
    changed |= this->set_custom_preset_(preset.custom);
  } else {
    changed |= this->set_preset_(preset.preset);
  }
  if (!changed)
    return;
  this->published_ = true;
  this->publish_state();
}

ClimateTraits MideaiClimate::traits() {
  ClimateTraits traits;
  traits.add_feature_flags(CLIMATE_SUPPORTS_CURRENT_TEMPERATURE);
  traits.set_visual_temperature_step(0.5f);
  traits.set_supported_modes(this->supported_modes_);
  traits.set_supported_swing_modes(this->supported_swing_modes_);
  traits.set_supported_presets(this->supported_presets_);
  traits.add_supported_fan_mode(CLIMATE_FAN_AUTO);
  traits.add_supported_fan_mode(CLIMATE_FAN_LOW);
  traits.add_supported_fan_mode(CLIMATE_FAN_MEDIUM);
  traits.add_supported_fan_mode(CLIMATE_FAN_HIGH);
  if (this->autoconf_) {
    // Capabilities not known: everything the protocol can send, over the full range of the defaults
    static const mideai_protocol::Capabilities NOT_KNOWN{};
    const bool used = this->parent_->capabilities_used();
    const mideai_protocol::Capabilities &capabilities = used ? this->parent_->link().capabilities() : NOT_KNOWN;
    if (used) {
      add_traits(traits, capabilities);
    } else {
      add_all_traits(traits);
    }
    traits.set_visual_min_temperature(min_temperature(capabilities));
    traits.set_visual_max_temperature(max_temperature(capabilities));
  }
  if (!traits.get_supported_modes().empty())
    traits.add_supported_mode(CLIMATE_MODE_OFF);
  if (!traits.get_supported_swing_modes().empty())
    traits.add_supported_swing_mode(CLIMATE_SWING_OFF);
  if (!traits.get_supported_presets().empty())
    traits.add_supported_preset(CLIMATE_PRESET_NONE);
  return traits;
}

void MideaiClimate::control(const ClimateCall &call) {
  // Set state is built from the unit's state: one it has not reported yet would switch it off
  if (!this->parent_->link().state_known()) {
    ESP_LOGW(TAG, "The unit has not reported its state yet, change not sent");
    return;
  }
  Change change;
  change.beeper = this->beeper_;
  change.mode = call.get_mode();
  change.target_temperature = call.get_target_temperature();
  change.swing_mode = call.get_swing_mode();
  if (call.has_custom_fan_mode()) {
    // Points into the custom fan modes of the traits, which outlive the call
    change.custom_fan_mode = call.get_custom_fan_mode().c_str();
  } else {
    change.fan_mode = call.get_fan_mode();
  }
  if (call.has_custom_preset()) {
    change.custom_preset = call.get_custom_preset().c_str();
  } else {
    change.preset = call.get_preset();
  }
  if (!this->parent_->set_state(to_command(this->parent_->link().set_state_base(), change)))
    ESP_LOGW(TAG, "Request queue full, change not sent");
}

}  // namespace esphome::mideai
