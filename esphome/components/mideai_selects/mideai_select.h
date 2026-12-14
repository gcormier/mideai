#pragma once

// The selects (layer 3): the louver positions, created by the hub. Each moves a louver to one of five fixed
// positions, the swing angle properties (0x0009 vertical, 0x000A horizontal) of set properties (0xB0), which stops
// its swing. Shown only on units whose capabilities list the property, or always when the YAML says so
// (supported_selects).

#include <array>
#include <cstddef>
#include <cstdint>

#include "esphome/components/mideai/mideai.h"
#include "esphome/components/mideai_protocol/capabilities.h"
#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/response.h"
#include "esphome/components/mideai_protocol/state.h"
#include "esphome/components/select/select.h"
#include "esphome/core/helpers.h"

namespace esphome::mideai_selects {

enum class LouverAxis : uint8_t {
  // Up and down (0x0009, msmart-ng's SWING_UD_ANGLE, midea-lan's wind_ud_angle)
  LOUVER_AXIS_VERTICAL = 0,
  // Left and right (0x000A, msmart-ng's SWING_LR_ANGLE, midea-lan's wind_lr_angle)
  LOUVER_AXIS_HORIZONTAL,
};

// The values of the five positions, the select's options in order: msmart-ng's SwingAngle POS_1 to POS_5, midea-lan's
// up (left) to down (right). 0, msmart-ng's OFF, is what a unit reports while the louver swings, or when it does not
// know.
static constexpr std::array<uint8_t, 5> LOUVER_ANGLES{1, 25, 50, 75, 100};
static constexpr size_t NO_LOUVER_POSITION = LOUVER_ANGLES.size();

// The position nearest to the value a unit reports; NO_LOUVER_POSITION for 0
size_t louver_position(uint8_t angle);
// The property of the axis
mideai_protocol::PropertyId louver_property(LouverAxis axis);
// What the unit last reported for the axis
uint8_t louver_angle(LouverAxis axis, const mideai_protocol::State &state);
// Whether the unit lists the axis's property in its capabilities (0x0009, 0x000A)
bool louver_supported(LouverAxis axis, const mideai_protocol::Capabilities &capabilities);

class MideaiLouverSelect : public select::Select, public Parented<mideai::Mideai> {
 public:
  void set_axis(LouverAxis axis) { this->axis_ = axis; }
  // Has the hub show this select only when the unit's capabilities offer it (Mideai::add_entity_condition), unless
  // `always_shown` (the YAML's supported_selects), and poll its property. Listens to the unit's answers. After
  // set_parent and set_axis, before the hub's setup.
  void attach(bool always_shown);

 protected:
  void control(size_t index) override;
  void on_response_(mideai_protocol::ResponseType type);

  LouverAxis axis_{LouverAxis::LOUVER_AXIS_VERTICAL};
};

}  // namespace esphome::mideai_selects
