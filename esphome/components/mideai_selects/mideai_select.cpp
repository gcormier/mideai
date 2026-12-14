#include "mideai_select.h"

#include <cstdlib>

namespace esphome::mideai_selects {

using mideai_protocol::Capabilities;
using mideai_protocol::PropertyId;
using mideai_protocol::ResponseType;
using mideai_protocol::State;

size_t louver_position(uint8_t angle) {
  if (angle == 0)
    return NO_LOUVER_POSITION;
  // A unit set by its remote can report any value from 1 to 100; halfway between two goes to the first
  size_t nearest = 0;
  for (size_t i = 1; i < LOUVER_ANGLES.size(); i++) {
    if (std::abs(angle - LOUVER_ANGLES[i]) < std::abs(angle - LOUVER_ANGLES[nearest]))
      nearest = i;
  }
  return nearest;
}

PropertyId louver_property(LouverAxis axis) {
  return axis == LouverAxis::LOUVER_AXIS_VERTICAL ? PropertyId::PROPERTY_ID_SWING_UD_ANGLE
                                                  : PropertyId::PROPERTY_ID_SWING_LR_ANGLE;
}

uint8_t louver_angle(LouverAxis axis, const State &state) {
  return axis == LouverAxis::LOUVER_AXIS_VERTICAL ? state.swing_vertical_angle : state.swing_horizontal_angle;
}

bool louver_supported(LouverAxis axis, const Capabilities &capabilities) {
  return axis == LouverAxis::LOUVER_AXIS_VERTICAL ? capabilities.swing_vertical_angle
                                                  : capabilities.swing_horizontal_angle;
}

void MideaiLouverSelect::attach(bool always_shown) {
  this->parent_->add_on_response_callback([this](ResponseType type) { this->on_response_(type); });
  // Asked for every 30 s, with the other properties; the link leaves it out on a unit that does not list it
  this->parent_->add_poll_property(louver_property(this->axis_));
  if (!always_shown) {
    const LouverAxis axis = this->axis_;
    this->parent_->add_entity_condition(
        this, [axis](const Capabilities &capabilities) { return louver_supported(axis, capabilities); });
  }
}

// The properties carry the louver values: the answer to set properties, the properties poll, and the status payload
// (0x7E) in them. A unit that reports a position moves the select; 0 (swinging, or not known) leaves it.
void MideaiLouverSelect::on_response_(ResponseType type) {
  if (type != ResponseType::RESPONSE_TYPE_PROPERTIES)
    return;
  const size_t position = louver_position(louver_angle(this->axis_, this->parent_->link().state()));
  if (position == NO_LOUVER_POSITION || this->active_index() == position)
    return;
  this->publish_state(position);
}

// Shown at once, as sent: not every unit reports the position (Greg Cormier's Senville, maiksprenger/mideai#5). A
// unit that does corrects it with its answer. The hub logs why a position was not sent.
void MideaiLouverSelect::control(size_t index) {
  if (this->parent_->set_louver(louver_property(this->axis_), LOUVER_ANGLES[index]))
    this->publish_state(index);
}

}  // namespace esphome::mideai_selects
