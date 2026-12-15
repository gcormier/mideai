#include "mideai_binary_sensors.h"

#include "esphome/core/log.h"

namespace esphome::mideai_binary_sensors {

static const char *const TAG = "mideai_binary_sensors";

using mideai_protocol::ResponseType;

static constexpr size_t COUNT = static_cast<size_t>(BinarySensorType::BINARY_SENSOR_TYPE_COUNT);

void MideaiBinarySensors::set_binary_sensor(BinarySensorType type, binary_sensor::BinarySensor *binary_sensor) {
  const auto index = static_cast<size_t>(type);
  if (index >= COUNT)
    return;
  this->binary_sensors_[index] = binary_sensor;
  // Before the hub's setup, which hands its config to the link: the generated code sets the parent first
  const uint8_t group = binary_sensor_group(type);
  const uint16_t property = binary_sensor_property(type);
  if (this->parent_ == nullptr)
    return;
  if (group != 0)
    this->parent_->add_poll_group(group);
  if (property != 0)
    this->parent_->add_poll_property(static_cast<mideai_protocol::PropertyId>(property));
  if (binary_sensor_has_capability(type)) {
    auto offered = [type](const mideai_protocol::Capabilities &c) { return binary_sensor_offered(type, c); };
    // The compiler checks for null when it moves the pointer to its EntityBase, behind the vtable: a branch the
    // generated code never takes, as it passes every binary sensor it made (D-019)
    this->parent_->add_entity_condition(binary_sensor, offered);  // GCOVR_EXCL_BR_LINE
  }
}

void MideaiBinarySensors::setup() {
  this->parent_->add_on_response_callback([this](ResponseType type) { this->on_response_(type); });
}

// gcc puts a branch here from ESP_LOGCONFIG without arguments: whether its text holds a %, fixed at compile time
// (D-019)
void MideaiBinarySensors::dump_config() {  // GCOVR_EXCL_BR_LINE
  ESP_LOGCONFIG(TAG, "Midea binary sensors:");
  for (binary_sensor::BinarySensor *binary_sensor : this->binary_sensors_)
    LOG_BINARY_SENSOR("  ", "Binary sensor", binary_sensor);
}

void MideaiBinarySensors::on_response_(ResponseType type) {
  const mideai_protocol::State &state = this->parent_->link().state();
  for (size_t i = 0; i < COUNT; i++) {
    binary_sensor::BinarySensor *binary_sensor = this->binary_sensors_[i];
    const auto binary_sensor_type = static_cast<BinarySensorType>(i);
    if (binary_sensor == nullptr || !binary_sensor_updated_by(binary_sensor_type, type))
      continue;
    // A binary sensor sends only what changed by itself: the state poll every second costs nothing
    binary_sensor->publish_state(binary_sensor_value(binary_sensor_type, state));
  }
}

}  // namespace esphome::mideai_binary_sensors
