#pragma once

#include <cmath>
#include <cstdint>

namespace esphome::mideai_protocol {

static constexpr uint8_t DEFROST_PHASE_INACTIVE = 0;
static constexpr uint8_t DEFROST_PHASE_STARTING = 1;
static constexpr uint8_t DEFROST_PHASE_ACTIVE = 2;
static constexpr uint8_t DEFROST_PHASE_ENDING = 3;
static constexpr uint8_t DEFROST_PHASE_UNKNOWN = 0xFF;

// Everything the unit reports about itself, filled from state, properties, group data, unrequested
// reports and the sub-protocol. A response only writes the fields it carries. An unknown float is NAN.
// Fields marked midea-lan come from its tests (https://github.com/wuwentao/midea-lan, MIT).
struct State {
  // State response (0xC0)
  float target_temperature{NAN};
  float indoor_temperature{NAN};
  float outdoor_temperature{NAN};
  float pmv{NAN};  // midea-lan: predicted mean vote, -3.5 to 4.0 in steps of 0.5

  // Group 1: outdoor unit and refrigerant circuit
  float indoor_ambient_temperature{NAN};   // T1
  float indoor_coil_temperature{NAN};      // T2
  float outdoor_coil_temperature{NAN};     // T3
  float outdoor_ambient_temperature{NAN};  // T4

  // Group 4: energy, in kWh and W. The unit uses BCD or binary; which one is not known in advance.
  float total_energy{NAN};
  float current_energy{NAN};
  float real_time_power{NAN};
  float total_energy_binary{NAN};
  float current_energy_binary{NAN};
  float real_time_power_binary{NAN};

  // Fan speeds in RPM. Target is the speed the unit asks for, actual the speed the fan runs at; while the
  // fan spins up, actual lags behind target. Indoor: group 2. Outdoor: target from group 5 (only in its
  // 21-byte layout), actual from group 3 (C-09).
  uint16_t indoor_fan_target_speed{0};
  uint16_t indoor_fan_actual_speed{0};
  uint16_t outdoor_fan_target_speed{0};
  uint16_t outdoor_fan_actual_speed{0};
  // Group 7: outdoor unit power in W.
  uint16_t outdoor_unit_power{0};
  // midea-lan, diagnostic layout of group 5: seconds since the compressor started (64 s steps), and
  // hours it has run in total. 0 is unknown.
  uint16_t compressor_current_runtime{0};
  uint16_t compressor_cumulative_hours{0};

  // midea-lan: countdowns in minutes, 0 when not set
  uint16_t power_on_timer{0};
  uint16_t power_off_timer{0};

  // midea-lan: fresh air filter, in hours
  uint16_t fresh_filter_time_total{0};
  uint16_t fresh_filter_time_use{0};

  // State response
  uint8_t operational_mode{0};
  uint8_t fan_speed{0};  // 0 to 100, or 102 for auto
  uint8_t swing_mode{0};
  uint8_t target_humidity{0};
  uint8_t error_code{0};

  // Group 1
  uint8_t compressor_frequency{0};
  uint8_t target_compressor_frequency{0};
  uint8_t compressor_current{0};
  uint8_t compressor_voltage{0};
  uint8_t discharge_pipe_temperature{0};  // TP

  // Group 5: 0 when the unit has no humidity sensor
  uint8_t indoor_humidity{0};

  // Group 11: louver angles in degrees
  uint8_t horizontal_louvers_angle{0};
  uint8_t vertical_louvers_angle{0};

  // Properties
  uint8_t swing_horizontal_angle{0};
  uint8_t swing_vertical_angle{0};
  uint8_t breeze_control{0};
  uint8_t breeze_away_direction{0};
  uint8_t cascade{0};
  uint8_t fresh_air{0};  // fan speed 0 to 100, 0 is off
  uint8_t rate_select{0};
  uint8_t ieco_number{0};
  uint8_t fresh_air_exhaust_speed{0};  // midea-lan, sub-protocol

  // midea-lan, diagnostic layout of group 5
  uint8_t defrost_phase{DEFROST_PHASE_UNKNOWN};

  // State response
  bool power_on{false};
  bool turbo{false};
  bool eco{false};
  bool sleep{false};
  bool fahrenheit{false};
  bool filter_alert{false};
  bool display_on{false};
  bool freeze_protection{false};
  bool follow_me{false};
  bool purifier{false};
  bool aux_heat{false};
  bool independent_aux_heat{false};
  // midea-lan, state response and state report
  bool power_saving{false};
  bool smart_eye{false};
  bool dry{false};
  bool natural_wind{false};
  bool comfort_mode{false};
  bool smart_dry{false};
  bool fresh_filter_timeout{false};

  // Group 2 and 5
  bool water_pump_running{false};
  bool defrost{false};

  // Properties
  bool breeze_away{false};
  bool breezeless{false};
  bool flash{false};
  bool self_clean{false};
  bool ieco{false};
  bool out_silent{false};
  bool sound{false};
  // The airflow follows (on me) or avoids (off me) the person the unit sees (C-29)
  bool wind_on_me{false};
  bool wind_off_me{false};
  // The unit reported guide strips (louvres of four-way cassette units), which mideai does not support yet: the device
  // layer warns (C-08)
  bool guide_strips{false};
  // midea-lan
  bool degerming{false};
  bool light_sensitive{false};
  bool fresh_air_power{false};
  bool fresh_air_exhaust{false};

  // midea-lan, sub-protocol
  bool humidify{false};
  bool sn8_flag{false};
  bool timer{false};

  // midea-lan: the status payload (0x7E) gave the temperatures, with ParseOptions::new_protocol_temperature
  bool has_new_protocol_temperature{false};
};

}  // namespace esphome::mideai_protocol
