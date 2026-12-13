#include "capabilities.h"

#include <algorithm>
#include <initializer_list>

namespace esphome::mideai_protocol {

static bool is_one_of(uint8_t value, std::initializer_list<uint8_t> values) {
  for (uint8_t v : values) {
    if (v == value)
      return true;
  }
  return false;
}

bool Capabilities::swing_both() const { return this->swing_horizontal && this->swing_vertical; }

bool Capabilities::ieco_cool() const {
  return is_one_of(this->ieco, {1, 3, 8}) || is_one_of(this->ieco_end, {1, 2, 8});
}

bool Capabilities::ieco_heat() const {
  return is_one_of(this->ieco, {3, 4, 8}) || is_one_of(this->ieco_end, {2, 3, 8});
}

// The number sent with an iECO command follows the end value: 8 is ECOMaster, 1 to 3 gives 3.
uint8_t Capabilities::ieco_number() const {
  if (this->ieco_end == 8)
    return 8;
  if (this->ieco_end >= 1 && this->ieco_end <= 3)
    return 3;
  return 1;
}

// msmart-ng: unsure of the difference between the notice and the clean value
bool Capabilities::filter_reminder() const { return this->filter_notice; }

bool Capabilities::reported(uint16_t id) const {
  for (uint8_t i = 0; i < this->reported_count; i++) {
    if (this->reported_ids[i] == id)
      return true;
  }
  return false;
}

void Capabilities::add_reported(uint16_t id) {
  if (this->reported_count < REPORTED_IDS_SIZE && !this->reported(id))
    this->reported_ids[this->reported_count++] = id;
}

bool Capabilities::humidity() const { return this->humidity_auto_set || this->humidity_manual_set; }

bool Capabilities::target_humidity() const { return this->humidity_manual_set; }

float Capabilities::min_temperature() const {
  return std::min({this->cool_min_temperature, this->auto_min_temperature, this->heat_min_temperature});
}

float Capabilities::max_temperature() const {
  return std::max({this->cool_max_temperature, this->auto_max_temperature, this->heat_max_temperature});
}

uint8_t Capabilities::rate_select_levels() const {
  if (this->rate_select_5_level)
    return 5;
  if (this->rate_select_2_level)
    return 2;
  return 0;
}

}  // namespace esphome::mideai_protocol
