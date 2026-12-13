#pragma once

// The switches (layer 3): flags of the unit's state that can be set, created by the hub. A switch shows what the
// unit reports and asks the hub for a change; it is not optimistic, the unit's answer moves it. Each is shown only
// on units whose capabilities offer it, or always when the YAML says so (supported_switches).

#include <cstdint>

#include "esphome/components/mideai/mideai.h"
#include "esphome/components/mideai_protocol/capabilities.h"
#include "esphome/components/mideai_protocol/response.h"
#include "esphome/components/mideai_protocol/state.h"
#include "esphome/components/switch/switch.h"
#include "esphome/core/entity_base.h"
#include "esphome/core/helpers.h"

namespace esphome::mideai_switches {

enum class SwitchType : uint8_t {
  // The front display (state byte 14), switched with the display toggle (C-26)
  SWITCH_TYPE_DISPLAY = 0,
  // The ioniser (state and set state byte 9, 0x20), msmart-ng's purifier, midea-lan's anion
  SWITCH_TYPE_PURIFIER,
  SWITCH_TYPE_COUNT,
};

// What the unit reports for the switch
bool switch_value(SwitchType type, const mideai_protocol::State &state);
// Whether the unit lists what the switch does in its capabilities: display control (0x0224) or the ioniser (0x021E)
bool switch_supported(SwitchType type, const mideai_protocol::Capabilities &capabilities);

class MideaiSwitch : public switch_::Switch, public Parented<mideai::Mideai> {
 public:
  void set_type(SwitchType type) { this->type_ = type; }
  // Has the hub show this switch only when the unit's capabilities offer it (Mideai::add_entity_condition), unless
  // `always_shown` (the YAML's supported_switches), and hide `replaced` whenever it shows the switch: the binary
  // sensor of the same flag, which the switch shows too. Listens to the unit's answers. After set_parent and
  // set_type, before the hub's setup.
  void attach(bool always_shown, EntityBase *replaced);

 protected:
  void write_state(bool state) override;
  void on_response_(mideai_protocol::ResponseType type);

  SwitchType type_{SwitchType::SWITCH_TYPE_COUNT};
  // The state comes every second: published the first time, then only when it changed
  bool published_{false};
};

}  // namespace esphome::mideai_switches
