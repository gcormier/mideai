#include "mideai.h"

#include <algorithm>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::mideai {

static const char *const TAG = "mideai";

// Bytes read from the UART at a time; a whole frame is at most 256.
static constexpr size_t READ_CHUNK = 64;

void Mideai::setup() {
  this->setup_at_ = App.get_loop_component_start_time();
  this->link_.configure(this->config_);
  if (this->start_on_boot_)
    this->start();
}

void Mideai::start() { this->link_.start(App.get_loop_component_start_time()); }

void Mideai::loop() {
  const uint32_t now = App.get_loop_component_start_time();
  uint8_t buf[READ_CHUNK];
  size_t available = this->available();
  while (available != 0) {
    const size_t length = std::min(available, READ_CHUNK);
    if (!this->read_array(buf, length))
      break;
    this->link_.receive(buf, length, now);
    available -= length;
  }
  this->link_.loop(now);
}

void Mideai::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Midea air conditioner:\n"
                "  Timeout: %" PRIu32 " ms\n"
                "  Frame gap: %" PRIu32 " ms\n"
                "  Attempts: %u\n"
                "  Update interval: %" PRIu32 " ms\n"
                "  Power polling: %s\n"
                "  Log frames: %s\n"
                "  Start on boot: %s",
                this->config_.timeout_ms, this->config_.frame_gap_ms, this->config_.num_attempts,
                this->config_.update_interval_ms, YESNO(this->config_.poll_power), YESNO(this->log_frames_),
                YESNO(this->start_on_boot_));
  if (this->config_.poll_groups != 0)
    ESP_LOGCONFIG(TAG, "  Group polling: 0x%04X", this->config_.poll_groups);
  if (this->config_.poll_properties.count != 0)
    ESP_LOGCONFIG(TAG, "  Properties polled: %u", this->config_.poll_properties.count);
  if (this->entities_hidden_ != 0)
    ESP_LOGCONFIG(TAG, "  Entities hidden (not offered by the unit): %u", this->entities_hidden_);
}

float Mideai::get_setup_priority() const { return setup_priority::DATA; }

bool Mideai::can_proceed() {
  if (this->entities_decided_)
    return true;
  const uint32_t waited = App.get_loop_component_start_time() - this->setup_at_;
  if (this->start_on_boot_ && !this->link_.started() && waited < CAPABILITIES_WAIT_MS)
    return false;
  this->entities_decided_ = true;
  const mideai_protocol::Capabilities &capabilities = this->link_.capabilities();
  this->capabilities_used_ = this->link_.started() && capabilities.reported_count != 0;
  if (!this->capabilities_used_) {
    ESP_LOGI(TAG, "Capabilities not known%s: every entity shown, with everything",
             this->start_on_boot_ ? "" : " (start_on_boot: false)");
  } else if (!this->entity_conditions_.empty()) {
    for (auto &[entity, supported] : this->entity_conditions_) {
      if (supported(capabilities))
        continue;
      entity->set_internal(true);
      this->entities_hidden_++;
      ESP_LOGD(TAG, "'%s' hidden: the unit does not offer it", LOG_STR_ARG(entity->get_log_name()));
    }
    ESP_LOGI(TAG, "%u of %u entities hidden: the unit does not offer them", this->entities_hidden_,
             static_cast<unsigned>(this->entity_conditions_.size()));
  }
  this->entity_conditions_.clear();
  this->entity_conditions_.shrink_to_fit();
  return true;
}

void Mideai::add_entity_condition(EntityBase *entity,
                                  std::function<bool(const mideai_protocol::Capabilities &)> supported) {
  this->entity_conditions_.emplace_back(entity, std::move(supported));
}

void Mideai::set_timeout(uint32_t timeout_ms) { this->config_.timeout_ms = timeout_ms; }
void Mideai::set_frame_gap(uint32_t frame_gap_ms) { this->config_.frame_gap_ms = frame_gap_ms; }
void Mideai::set_num_attempts(uint8_t num_attempts) { this->config_.num_attempts = num_attempts; }
void Mideai::set_update_interval(uint32_t update_interval_ms) { this->config_.update_interval_ms = update_interval_ms; }
void Mideai::set_poll_power(bool poll_power) { this->config_.poll_power = poll_power; }
void Mideai::add_poll_group(uint8_t group) {
  if (group == 4) {
    this->config_.poll_power = true;
  } else if (group > 0 && group < 16) {
    this->config_.poll_groups |= 1u << group;
  }
}
void Mideai::add_poll_property(mideai_protocol::PropertyId id) {
  mideai_protocol::GetPropertiesCommand &properties = this->config_.poll_properties;
  for (uint8_t i = 0; i < properties.count; i++) {
    if (properties.properties[i] == id)
      return;
  }
  properties.add(id);
}
void Mideai::set_log_frames(bool log_frames) { this->log_frames_ = log_frames; }
void Mideai::set_start_on_boot(bool start_on_boot) { this->start_on_boot_ = start_on_boot; }

bool Mideai::send_raw_frame(const uint8_t *data, size_t length) {
  mideai_protocol::Frame frame;
  if (length == 0 || length > frame.data.size())
    return false;
  std::copy(data, data + length, frame.data.begin());
  frame.size = length;
  // Sent once, as given: the answer, if any, is logged and parsed like any other frame
  return this->link_.request(frame, false);
}

bool Mideai::send_raw_query(const uint8_t *body, size_t length) {
  const mideai_protocol::Frame frame = mideai_protocol::build_command_frame(
      mideai_protocol::FrameType::FRAME_TYPE_QUERY, body, length, this->link_.next_message_id());
  if (frame.size == 0)
    return false;
  return this->link_.request(frame);
}

void Mideai::write(const uint8_t *data, size_t length) { this->write_array(data, length); }

void Mideai::on_frame(mideai_link::Direction direction, const uint8_t *data, size_t length,
                      mideai_protocol::FrameError error) {
  if (!this->log_frames_)
    return;
  const char *arrow = direction == mideai_link::Direction::DIRECTION_SENT ? ">>>" : "<<<";
  char hex[format_hex_pretty_size(mideai_protocol::MAX_FRAME_LENGTH)];
  format_hex_pretty_to(hex, data, length, ' ');
  if (error == mideai_protocol::FrameError::FRAME_ERROR_NONE) {
    ESP_LOGD(TAG, "%s %s", arrow, hex);
  } else {
    ESP_LOGW(TAG, "%s %s (invalid, error %u)", arrow, hex, static_cast<unsigned>(error));
  }
}

void Mideai::on_response(mideai_protocol::ResponseType type) { this->response_callbacks_.call(type); }

bool Mideai::set_state(const mideai_protocol::SetStateCommand &command) {
  return this->link_.request_set_state(command);
}

bool Mideai::start_self_clean() {
  if (!this->link_.capabilities().self_clean) {
    ESP_LOGW(TAG, "Self clean not started: the unit does not list it in its capabilities, or they are not known yet");
    return false;
  }
  mideai_protocol::SetPropertiesCommand command;
  command.add({mideai_protocol::PropertyId::PROPERTY_ID_SELF_CLEAN, 1});
  if (!this->link_.request(command.to_frame(this->link_.next_message_id()))) {
    ESP_LOGW(TAG, "Self clean not started: the request queue is full");
    return false;
  }
  ESP_LOGI(TAG, "Starting self clean");
  return true;
}

bool Mideai::set_display(bool on) {
  if (!this->link_.state_known()) {
    ESP_LOGW(TAG, "Display not switched: the unit's state is not known yet");
    return false;
  }
  // The unit ignores the toggle while off and does not keep it for later: its display is dark then anyway (C-26)
  if (!this->link_.state().power_on && this->link_.display_on_expected() != on) {
    ESP_LOGW(TAG, "Display not switched: the unit is off, and ignores the display toggle then");
    return false;
  }
  if (!this->link_.request_display(on)) {
    ESP_LOGW(TAG, "Display not switched: the request queue is full");
    return false;
  }
  return true;
}

bool Mideai::set_ioniser(bool on) {
  if (!this->link_.state_known()) {
    ESP_LOGW(TAG, "Ioniser not switched: the unit's state is not known yet");
    return false;
  }
  mideai_protocol::SetStateCommand command = this->link_.set_state_base();
  if (command.ioniser == on)
    return true;
  command.ioniser = on;
  if (!this->set_state(command)) {
    ESP_LOGW(TAG, "Ioniser not switched: the request queue is full");
    return false;
  }
  return true;
}

bool Mideai::set_louver(mideai_protocol::PropertyId id, uint8_t angle) {
  mideai_protocol::SetPropertiesCommand command;
  // The prompt tone first, then the angle, as dudanov/MideaUART#42 sends them, which moves the louvers of Greg
  // Cormier's Senville (maiksprenger/mideai#5); off, as the climate entity's beeper is by default. msmart-ng sends it
  // after the angle, midea-lan not at all.
  command.add({mideai_protocol::PropertyId::PROPERTY_ID_BUZZER, 0});
  command.add({id, angle});
  if (!this->link_.request(command.to_frame(this->link_.next_message_id()))) {
    ESP_LOGW(TAG, "Louver not moved: the request queue is full");
    return false;
  }
  return true;
}

bool Mideai::reset_filter() {
  if (!this->link_.capabilities().filter_reminder()) {
    ESP_LOGW(TAG, "Filter not reset: the unit does not list a filter reminder in its capabilities, or they are not "
                  "known yet");
    return false;
  }
  if (!this->link_.state_known()) {
    ESP_LOGW(TAG, "Filter not reset: the unit's state is not known yet");
    return false;
  }
  mideai_protocol::SetStateCommand command = this->link_.set_state_base();
  command.filter_reset = true;
  if (!this->set_state(command)) {
    ESP_LOGW(TAG, "Filter not reset: the request queue is full");
    return false;
  }
  ESP_LOGI(TAG, "Resetting the filter reminder");
  return true;
}

void Mideai::on_request_done(const mideai_protocol::Frame &request, mideai_link::RequestResult result,
                             uint32_t reply_ms) {
  const uint8_t type = request.size > 9 ? request.data[9] : 0;
  // A group poll: a query with body 41 21 01 4n
  const bool group_query = request.size > 13 && type == 0x03 && request.data[10] == 0x41 && request.data[11] == 0x21 &&
                           request.data[12] == 0x01 && (request.data[13] & 0xF0) == 0x40;
  const uint8_t group = group_query ? request.data[13] & 0x0F : 0;
  // The properties poll: a query with body b1 (a frame's buffer is always whole, so byte 10 can be read)
  const bool properties_query = type == 0x03 && request.data[10] == 0xB1;
  // A frame sent without waiting for an answer (REQUEST_RESULT_SENT) is not logged
  if (result == mideai_link::RequestResult::REQUEST_RESULT_ANSWERED) {
    ESP_LOGV(TAG, "Frame type %02X answered in %" PRIu32 " ms", type, reply_ms);
  } else if (result == mideai_link::RequestResult::REQUEST_RESULT_GIVEN_UP) {
    if (group != 0) {
      // Units answer only some groups: expected, and dealt with below
      ESP_LOGD(TAG, "Group %u: no answer after %u attempts", group, this->config_.num_attempts);
    } else if (properties_query) {
      ESP_LOGD(TAG, "Properties: no answer after %u attempts", this->config_.num_attempts);
    } else {
      ESP_LOGW(TAG, "Frame type %02X: no answer after %u attempts", type, this->config_.num_attempts);
    }
  }
  const uint16_t dead = this->link_.dead_groups();
  if (group != 0 && (dead & (1u << group)) != 0 && (this->dead_groups_logged_ & (1u << group)) == 0)
    ESP_LOGI(TAG, "Group %u: not answered, no longer asked for until the next start", group);
  this->dead_groups_logged_ = dead;
  const bool properties_dead = this->link_.properties_dead();
  if (properties_dead && !this->properties_dead_logged_)
    ESP_LOGI(TAG, "Properties: not answered, no longer asked for until the next start");
  this->properties_dead_logged_ = properties_dead;
}

}  // namespace esphome::mideai
