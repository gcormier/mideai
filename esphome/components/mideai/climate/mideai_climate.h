#pragma once

// The climate entity (layer 3): shows what the unit reports and turns climate calls into set state, through
// the hub. The mapping is in climate_mapping.h.

#include "esphome/components/climate/climate.h"
#include "esphome/components/mideai/mideai.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

namespace esphome::mideai {

class MideaiClimate : public climate::Climate, public Component, public Parented<Mideai> {
 public:
  void setup() override;
  void dump_config() override;

  // Beep on every command sent
  void set_beeper(bool beeper) { this->beeper_ = beeper; }
  // Add the modes, presets, swing modes and custom fan modes the unit reports to the ones configured; all of them
  // when its capabilities are not known at boot (Mideai::capabilities_used)
  void set_autoconf(bool autoconf) { this->autoconf_ = autoconf; }
  void set_supported_modes(climate::ClimateModeMask modes) { this->supported_modes_ = modes; }
  void set_supported_swing_modes(climate::ClimateSwingModeMask modes) { this->supported_swing_modes_ = modes; }
  void set_supported_presets(climate::ClimatePresetMask presets) { this->supported_presets_ = presets; }
  // The room temperature for the unit to use (follow me, C-22): always on while it has a value
  void set_external_sensor(sensor::Sensor *sensor) { this->external_sensor_ = sensor; }

 protected:
  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;
  void on_response_(mideai_protocol::ResponseType type);
  void publish_unit_state_();

  climate::ClimateModeMask supported_modes_{};
  climate::ClimateSwingModeMask supported_swing_modes_{};
  climate::ClimatePresetMask supported_presets_{};
  bool beeper_{false};
  bool autoconf_{true};
  sensor::Sensor *external_sensor_{nullptr};
  // The state comes every second: published the first time, then only when something shown changed
  bool published_{false};
};

}  // namespace esphome::mideai
