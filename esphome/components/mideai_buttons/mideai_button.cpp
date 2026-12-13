#include "mideai_button.h"

#include "esphome/core/log.h"

namespace esphome::mideai_buttons {

static const char *const TAG = "mideai_buttons";

bool button_supported(ButtonType type, const mideai_protocol::Capabilities &capabilities) {
  // Every ButtonType has its case; the branch the compiler adds for a value outside them cannot be taken (D-019)
  switch (type) {  // GCOVR_EXCL_BR_LINE
    case ButtonType::BUTTON_TYPE_SELF_CLEAN:
      return capabilities.self_clean;
    case ButtonType::BUTTON_TYPE_FILTER_RESET:
      // Capability 0x0217 as 1, 2 or 4: the unit reminds of the filter, so there is a reminder to clear. No
      // source names a capability for the reset itself.
      return capabilities.filter_reminder();
    case ButtonType::BUTTON_TYPE_COUNT:
      break;
  }
  return false;
}

void MideaiButton::show_only_when_supported() {
  const ButtonType type = this->type_;
  this->parent_->add_entity_condition(
      this, [type](const mideai_protocol::Capabilities &capabilities) { return button_supported(type, capabilities); });
}

void MideaiButton::press_action() {
  // The hub logs why an action was not sent. As in button_supported, the compiler's extra branch cannot be taken.
  switch (this->type_) {  // GCOVR_EXCL_BR_LINE
    case ButtonType::BUTTON_TYPE_SELF_CLEAN:
      this->parent_->start_self_clean();
      break;
    case ButtonType::BUTTON_TYPE_FILTER_RESET:
      this->parent_->reset_filter();
      break;
    case ButtonType::BUTTON_TYPE_COUNT:
      ESP_LOGW(TAG, "Button of unknown type %u pressed", static_cast<unsigned>(this->type_));
      break;
  }
}

}  // namespace esphome::mideai_buttons
