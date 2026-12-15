#pragma once

// The binary sensors (layer 3): publishes the unit's flags to the binary sensors the hub created, each when a
// response that carries it comes in. Which flag, from which response and which group is in
// binary_sensor_mapping.h.

#include "binary_sensor_mapping.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/mideai/mideai.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

namespace esphome::mideai_binary_sensors {

class MideaiBinarySensors : public Component, public Parented<mideai::Mideai> {
 public:
  void setup() override;
  void dump_config() override;

  // Call after set_parent: a binary sensor that needs a group of data or a property makes the hub ask for it, and
  // one a capability speaks for is shown only if the unit offers it (D-023).
  void set_binary_sensor(BinarySensorType type, binary_sensor::BinarySensor *binary_sensor);

 protected:
  void on_response_(mideai_protocol::ResponseType type);

  binary_sensor::BinarySensor *binary_sensors_[static_cast<size_t>(BinarySensorType::BINARY_SENSOR_TYPE_COUNT)]{};
};

}  // namespace esphome::mideai_binary_sensors
