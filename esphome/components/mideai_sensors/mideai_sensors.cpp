#include "mideai_sensors.h"

#include <cmath>

#include "esphome/core/log.h"

namespace esphome::mideai_sensors {

static const char *const TAG = "mideai_sensors";

using mideai_protocol::ResponseType;

static constexpr size_t COUNT = static_cast<size_t>(SensorType::SENSOR_TYPE_COUNT);

void MideaiSensors::set_sensor(SensorType type, sensor::Sensor *sensor) {
  const auto index = static_cast<size_t>(type);
  if (index >= COUNT)
    return;
  this->sensors_[index] = sensor;
  // Before the hub's setup, which hands its config to the link: the generated code sets the parent first
  if (this->parent_ == nullptr)
    return;
  const uint8_t group = sensor_group(type);
  if (group != 0)
    this->parent_->add_poll_group(group);
  if (sensor_has_capability(type)) {
    this->parent_->add_entity_condition(sensor, [type](const mideai_protocol::Capabilities &capabilities) {
      return sensor_offered(type, capabilities);
    });
  }
}

void MideaiSensors::setup() {
  this->parent_->add_on_response_callback([this](ResponseType type) { this->on_response_(type); });
}

// gcc puts a branch here from ESP_LOGCONFIG without arguments: whether its text holds a %, fixed at compile time
// (D-019)
void MideaiSensors::dump_config() {  // GCOVR_EXCL_BR_LINE
  ESP_LOGCONFIG(TAG, "Midea sensors:");
  for (sensor::Sensor *sensor : this->sensors_)
    LOG_SENSOR("  ", "Sensor", sensor);
}

void MideaiSensors::on_response_(ResponseType type) {
  const mideai_protocol::State &state = this->parent_->link().state();
  for (size_t i = 0; i < COUNT; i++) {
    sensor::Sensor *sensor = this->sensors_[i];
    const auto sensor_type = static_cast<SensorType>(i);
    if (sensor == nullptr || !sensor_updated_by(sensor_type, type))
      continue;
    // Only what changed: the state poll comes every second, with the same values most of the time. Home
    // Assistant is sent every state anyway when it connects.
    const float value = sensor_value(sensor_type, state);
    const float last = sensor->get_raw_state();
    if (sensor->has_state() && (value == last || (std::isnan(value) && std::isnan(last))))
      continue;
    sensor->publish_state(value);
  }
}

}  // namespace esphome::mideai_sensors
