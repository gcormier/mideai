#pragma once

// The sensors (layer 3): publishes what the unit reports to the sensors the hub created, each when a response
// that carries its value comes in and the value changed. Which value, from which response and which group is in
// sensor_mapping.h.

#include "esphome/components/mideai/mideai.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "sensor_mapping.h"

namespace esphome::mideai_sensors {

class MideaiSensors : public Component, public Parented<mideai::Mideai> {
 public:
  void setup() override;
  void dump_config() override;

  // Call after set_parent: a sensor that needs a group of data makes the hub ask for it, and one a capability
  // speaks for is shown only if the unit offers it (D-023).
  void set_sensor(SensorType type, sensor::Sensor *sensor);

 protected:
  void on_response_(mideai_protocol::ResponseType type);

  sensor::Sensor *sensors_[static_cast<size_t>(SensorType::SENSOR_TYPE_COUNT)]{};
};

}  // namespace esphome::mideai_sensors
