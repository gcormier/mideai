#pragma once

#include <array>
#include <cstdint>

namespace esphome::mideai_protocol {

// What the unit says it supports, filled from one or more capabilities responses (0xB5). A response
// only writes the fields for the ids it carries, so parsing the additional response into the same
// struct merges both. Defaults are what units that do not report a capability are assumed to have.
struct Capabilities {
  float cool_min_temperature{16.0f};
  float cool_max_temperature{30.0f};
  float auto_min_temperature{16.0f};
  float auto_max_temperature{30.0f};
  float heat_min_temperature{16.0f};
  float heat_max_temperature{30.0f};

  // Raw iECO values: 1, 3, 8 cool, 3, 4, 8 heat. ieco_end: 1, 2, 8 cool, 2, 3, 8 heat. 8 is ECOMaster.
  uint8_t ieco{0};
  uint8_t ieco_end{0};
  // midea-lan: the raw out silent value; it is the byte to send for on (see PropertySetting::on_value).
  uint8_t out_silent_value{0};

  // Operating modes
  bool cool_mode{false};
  bool heat_mode{false};
  bool dry_mode{false};
  bool auto_mode{false};
  bool aux_heat_mode{false};  // heat with aux heat
  bool aux_mode{false};       // aux heat only
  bool aux_electric_heat{false};
  bool aux_fan_speed{false};
  bool aux_heat_fan_speed{false};

  // Fan speeds. A unit that sends no fan capability has low, medium, high and auto. A unit with
  // custom speeds has every speed.
  bool fan_silent{false};
  bool fan_low{true};
  bool fan_medium{true};
  bool fan_high{true};
  bool fan_auto{true};
  bool fan_custom{false};

  // Swing
  bool swing_horizontal{false};
  bool swing_vertical{false};
  bool swing_horizontal_angle{false};
  bool swing_vertical_angle{false};

  // Presets
  bool eco{false};
  bool freeze_protection{false};
  bool turbo_cool{false};
  bool turbo_heat{false};

  // Features
  bool anion{false};
  bool breeze_away{false};
  bool breeze_away_direction{false};
  bool breeze_control{false};
  bool breezeless{false};
  bool cascade{false};
  bool display_control{false};
  bool fahrenheit{false};
  bool flash{false};
  bool fresh_air{false};
  // The unit has guide strips (louvres of four-way cassette units), which mideai does not support yet: the
  // device layer warns (C-08)
  bool guide_strips{false};
  bool out_silent{false};
  bool self_clean{false};
  bool smart_eye{false};
  bool sound{false};
  bool wind_off_me{false};
  bool wind_on_me{false};

  bool decimals{false};  // target temperature in tenths
  bool energy_stats{false};
  bool energy_setting{false};
  bool energy_bcd{false};
  bool filter_notice{false};
  bool filter_clean{false};
  bool humidity_auto_set{false};
  bool humidity_manual_set{false};
  bool rate_select_2_level{false};
  bool rate_select_5_level{false};

  // Set by each response: the unit has more capabilities to send.
  bool additional_capabilities{false};

  // The ids the unit reported with a value, each once, so a feature it says it lacks (reported, not offered) can
  // be told from one it does not mention. Ids past the size are not kept: reported() is false for them.
  static constexpr uint8_t REPORTED_IDS_SIZE = 48;
  std::array<uint16_t, REPORTED_IDS_SIZE> reported_ids{};
  uint8_t reported_count{0};
  bool reported(uint16_t id) const;
  void add_reported(uint16_t id);

  bool swing_both() const;
  bool ieco_cool() const;
  bool ieco_heat() const;
  uint8_t ieco_number() const;
  bool filter_reminder() const;
  bool humidity() const;
  bool target_humidity() const;
  float min_temperature() const;
  float max_temperature() const;
  // 0 when rate select is not supported.
  uint8_t rate_select_levels() const;
};

}  // namespace esphome::mideai_protocol
