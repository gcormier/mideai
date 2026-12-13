#pragma once

// The buttons (layer 3): actions on the unit that have no state of their own, created by the hub. What each does
// is in the hub; a button only calls it. Each is shown only on units whose capabilities offer it.

#include <cstdint>

#include "esphome/components/button/button.h"
#include "esphome/components/mideai/mideai.h"
#include "esphome/components/mideai_protocol/capabilities.h"
#include "esphome/core/helpers.h"

namespace esphome::mideai_buttons {

enum class ButtonType : uint8_t {
  // Starts the unit's self clean; the self clean binary sensor shows whether it runs
  BUTTON_TYPE_SELF_CLEAN = 0,
  // Clears the unit's filter reminder (set state byte 10 bit 7)
  BUTTON_TYPE_FILTER_RESET,
  BUTTON_TYPE_COUNT,
};

// Whether the unit offers what the button does, by its capabilities
bool button_supported(ButtonType type, const mideai_protocol::Capabilities &capabilities);

class MideaiButton : public button::Button, public Parented<mideai::Mideai> {
 public:
  void set_type(ButtonType type) { this->type_ = type; }
  // Has the hub hide this button at boot unless the unit's capabilities offer it (Mideai::add_entity_condition).
  // After set_parent and set_type.
  void show_only_when_supported();

 protected:
  void press_action() override;

  ButtonType type_{ButtonType::BUTTON_TYPE_COUNT};
};

}  // namespace esphome::mideai_buttons
