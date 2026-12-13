#include "mideai_switch.h"

#include "esphome/core/log.h"

namespace esphome::mideai_switches {

static const char *const TAG = "mideai_switches";

using mideai_protocol::Capabilities;
using mideai_protocol::ResponseType;

bool switch_value(SwitchType type, const mideai_protocol::State &state) {
  // Every SwitchType has its case; the branch the compiler adds for a value outside them cannot be taken (D-019)
  switch (type) {  // GCOVR_EXCL_BR_LINE
    case SwitchType::SWITCH_TYPE_DISPLAY:
      return state.display_on;
    case SwitchType::SWITCH_TYPE_PURIFIER:
      return state.purifier;
    case SwitchType::SWITCH_TYPE_COUNT:
      break;
  }
  return false;
}

bool switch_supported(SwitchType type, const Capabilities &capabilities) {
  // As in switch_value, the compiler's extra branch cannot be taken
  switch (type) {  // GCOVR_EXCL_BR_LINE
    case SwitchType::SWITCH_TYPE_DISPLAY:
      // 0x0224 as 1, 2 or 100, as msmart-ng. Units switch the display without listing it (authors_first_dimstal_unit,
      // C-26): their owners add it with supported_switches.
      return capabilities.display_control;
    case SwitchType::SWITCH_TYPE_PURIFIER:
      return capabilities.anion;
    case SwitchType::SWITCH_TYPE_COUNT:
      break;
  }
  return false;
}

void MideaiSwitch::attach(bool always_shown, EntityBase *replaced) {
  this->parent_->add_on_response_callback([this](ResponseType type) { this->on_response_(type); });
  const SwitchType type = this->type_;
  if (!always_shown) {
    this->parent_->add_entity_condition(
        this, [type](const Capabilities &capabilities) { return switch_supported(type, capabilities); });
  }
  if (replaced != nullptr) {
    this->parent_->add_entity_condition(replaced, [type, always_shown](const Capabilities &capabilities) {
      return !always_shown && !switch_supported(type, capabilities);
    });
  }
}

void MideaiSwitch::on_response_(ResponseType type) {
  if (type != ResponseType::RESPONSE_TYPE_STATE)
    return;
  const bool value = switch_value(this->type_, this->parent_->link().state());
  if (this->published_ && value == this->state)
    return;
  this->published_ = true;
  this->publish_state(value);
}

void MideaiSwitch::write_state(bool state) {
  // The hub logs why a change was not sent. As in switch_value, the compiler's extra branch cannot be taken.
  switch (this->type_) {  // GCOVR_EXCL_BR_LINE
    case SwitchType::SWITCH_TYPE_DISPLAY:
      this->parent_->set_display(state);
      break;
    case SwitchType::SWITCH_TYPE_PURIFIER:
      this->parent_->set_purifier(state);
      break;
    case SwitchType::SWITCH_TYPE_COUNT:
      ESP_LOGW(TAG, "Switch of unknown type %u switched", static_cast<unsigned>(this->type_));
      break;
  }
}

}  // namespace esphome::mideai_switches
