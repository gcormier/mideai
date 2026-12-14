#include "link.h"

namespace esphome::mideai_link {

using mideai_protocol::FrameType;
using mideai_protocol::ParseResult;

static constexpr size_t FRAME_TYPE_INDEX = 9;

Link::Link(LinkListener *listener, const LinkConfig &config) : listener_(listener), config_(config) {}

void Link::configure(const LinkConfig &config) { this->config_ = config; }

void Link::start(uint32_t now) {
  this->running_ = true;
  this->step_ = Step::STEP_ELECTRONIC_ID;
  this->waiting_ = false;
  this->state_polled_ = false;
  this->groups_polled_ = 0;
  this->dead_groups_ = 0;
  for (uint8_t &failures : this->group_failures_)
    failures = 0;
  this->properties_polled_ = false;
  this->properties_failures_ = 0;
  this->properties_dead_ = false;
  this->follow_me_flag_sent_ = false;
  this->follow_me_confirmed_ = false;
  this->follow_me_sent_value_ = SetFollowMeTemperatureCommand::NO_TEMPERATURE;
  this->follow_me_due_ = false;
  // The request that was waiting is dropped, and finish_ never counts it: only the queued set states and display
  // toggles are still on their way. Else a restart during one would leave set_state_base on it, or the display
  // flipped, for good.
  this->set_states_pending_ = 0;
  this->display_toggles_pending_ = 0;
  for (size_t i = 0; i < this->queue_count_; i++) {
    const Tracked tracked = this->queue_[(this->queue_head_ + i) % REQUEST_QUEUE_SIZE].tracked;
    this->set_states_pending_ += tracked == Tracked::TRACKED_SET_STATE;
    this->display_toggles_pending_ += tracked == Tracked::TRACKED_DISPLAY_TOGGLE;
  }
  this->reader_.reset();
  this->loop(now);
}

void Link::receive(const uint8_t *data, size_t length, uint32_t now) {
  if (length == 0)
    return;
  this->last_byte_at_ = now;
  for (size_t i = 0; i < length; i++) {
    this->reader_.feed(data[i],
                       [this, now](const uint8_t *frame, size_t len) { return this->handle_frame_(frame, len, now); });
  }
}

void Link::loop(uint32_t now) {
  if (this->reader_.length() != 0 && passed(now, this->last_byte_at_, this->config_.line_quiet_ms))
    this->give_up_partial_frame_(now);
  // Until start() the link only listens
  if (!this->running_)
    return;

  if (this->waiting_) {
    // The timeout counts from the end of the frame, and waits on while an answer is coming in
    const uint32_t wait = wire_time_ms(this->current_.frame.size) + this->config_.timeout_ms;
    if (this->reader_.length() != 0 || !passed(now, this->current_sent_at_, wait))
      return;
    if (this->attempts_ >= this->config_.num_attempts) {
      this->finish_(RequestResult::REQUEST_RESULT_GIVEN_UP, 0);
    } else if (passed(now, this->last_write_at_, wire_time_ms(this->last_write_length_) + this->config_.frame_gap_ms)) {
      this->send_(this->current_, now);
      return;
    } else {
      return;
    }
  }

  if (this->sent_any_ &&
      !passed(now, this->last_write_at_, wire_time_ms(this->last_write_length_) + this->config_.frame_gap_ms))
    return;
  Request request;
  if (this->next_request_(now, request)) {
    this->attempts_ = 0;
    this->send_(request, now);
  }
}

bool Link::next_request_(uint32_t now, Request &request) {
  if (this->queue_count_ != 0) {
    request = this->queue_[this->queue_head_];
    this->queue_head_ = (this->queue_head_ + 1) % REQUEST_QUEUE_SIZE;
    this->queue_count_--;
    return true;
  }
  request.purpose = Purpose::PURPOSE_START_UP;
  request.expects_answer = true;
  // Every Step has its case; the branch the compiler adds for a value outside them cannot be taken (D-019)
  switch (this->step_) {  // GCOVR_EXCL_BR_LINE
    case Step::STEP_ELECTRONIC_ID:
      request.frame = mideai_protocol::GetElectronicIdCommand{}.to_frame();
      request.expects_answer = false;
      return true;
    case Step::STEP_RAC_SERIAL:
      request.frame = mideai_protocol::GetRacSerialCommand{}.to_frame();
      return true;
    case Step::STEP_APPLIANCE_INFO:
      request.frame = mideai_protocol::GetApplianceInfoCommand{}.to_frame();
      return true;
    case Step::STEP_NETWORK_STATUS:
      request.frame = this->network_status_(false).to_frame();
      request.expects_answer = false;
      this->last_network_status_at_ = now;
      return true;
    case Step::STEP_CAPABILITIES:
      request.frame = mideai_protocol::GetCapabilitiesCommand{}.to_frame();
      return true;
    case Step::STEP_CAPABILITIES_2: {
      mideai_protocol::GetCapabilitiesCommand command;
      command.additional = true;
      request.frame = command.to_frame();
      return true;
    }
    case Step::STEP_IDLE:  // not reached: loop() sends nothing until start(), which sets the first step
    case Step::STEP_DONE:
      break;
  }

  request.purpose = Purpose::PURPOSE_POLL;
  if (passed(now, this->last_network_status_at_, this->config_.network_status_interval_ms)) {
    request.frame = this->network_status_(false).to_frame();
    request.expects_answer = false;
    this->last_network_status_at_ = now;
    return true;
  }
  if (this->next_follow_me_request_(now, request))
    return true;
  if (!this->state_polled_ || passed(now, this->last_state_poll_at_, this->config_.update_interval_ms)) {
    request.frame = mideai_protocol::GetStateCommand{}.to_frame(this->next_message_id());
    this->state_polled_ = true;
    this->last_state_poll_at_ = now;
    return true;
  }
  // Group 4 (power) has its own switch and interval, the others share theirs; dead groups are skipped
  const uint16_t groups = (this->config_.poll_groups | (this->config_.poll_power ? 1u << 4 : 0)) & ~this->dead_groups_;
  for (uint8_t group = 1; group < 16; group++) {
    const uint16_t bit = 1u << group;
    if ((groups & bit) == 0)
      continue;
    const uint32_t interval = group == 4 ? this->config_.power_interval_ms : this->config_.group_interval_ms;
    if ((this->groups_polled_ & bit) != 0 && !passed(now, this->last_group_poll_at_[group], interval))
      continue;
    mideai_protocol::GetGroupDataCommand command;
    command.group = group;
    request.frame = command.to_frame(this->next_message_id());
    request.group = group;
    this->groups_polled_ |= bit;
    this->last_group_poll_at_[group] = now;
    return true;
  }
  const mideai_protocol::GetPropertiesCommand properties = this->properties_to_poll_();
  if (properties.count != 0 && !this->properties_dead_ &&
      (!this->properties_polled_ || passed(now, this->last_properties_poll_at_, this->config_.group_interval_ms))) {
    request.frame = properties.to_frame(this->next_message_id());
    request.properties = true;
    this->properties_polled_ = true;
    this->last_properties_poll_at_ = now;
    return true;
  }
  return false;
}

void Link::send_(const Request &request, uint32_t now) {
  this->current_ = request;
  this->attempts_++;
  this->current_sent_at_ = now;
  this->waiting_ = request.expects_answer;
  this->write_(request.frame.data.data(), request.frame.size, now);
  if (!request.expects_answer)
    this->finish_(RequestResult::REQUEST_RESULT_SENT, 0);
}

void Link::write_(const uint8_t *data, size_t length, uint32_t now) {
  this->sent_any_ = true;
  this->last_write_at_ = now;
  this->last_write_length_ = length;
  this->listener_->write(data, length);
  this->listener_->on_frame(Direction::DIRECTION_SENT, data, length, FrameError::FRAME_ERROR_NONE);
}

void Link::finish_(RequestResult result, uint32_t reply_ms) {
  this->waiting_ = false;
  // Only request_set_state and request_display count them, and each is finished once
  if (this->current_.tracked == Tracked::TRACKED_SET_STATE)
    this->set_states_pending_--;
  if (this->current_.tracked == Tracked::TRACKED_DISPLAY_TOGGLE)
    this->display_toggles_pending_--;
  if (this->current_.purpose == Purpose::PURPOSE_START_UP) {
    switch (this->step_) {
      case Step::STEP_CAPABILITIES:
        this->step_ = result == RequestResult::REQUEST_RESULT_ANSWERED && this->capabilities_.additional_capabilities
                          ? Step::STEP_CAPABILITIES_2
                          : Step::STEP_DONE;
        break;
      case Step::STEP_CAPABILITIES_2:
        this->step_ = Step::STEP_DONE;
        break;
      default:
        this->step_ = static_cast<Step>(static_cast<uint8_t>(this->step_) + 1);
        break;
    }
  }
  const uint8_t group = this->current_.group;
  if (group != 0) {
    if (result == RequestResult::REQUEST_RESULT_ANSWERED) {
      this->group_failures_[group] = 0;
    } else if (++this->group_failures_[group] >= this->config_.dead_group_polls) {
      this->dead_groups_ |= 1u << group;
    }
  }
  if (this->current_.properties) {
    if (result == RequestResult::REQUEST_RESULT_ANSWERED) {
      this->properties_failures_ = 0;
    } else if (++this->properties_failures_ >= this->config_.dead_group_polls) {
      this->properties_dead_ = true;
    }
  }
  this->listener_->on_request_done(this->current_.frame, result, reply_ms);
}

bool Link::handle_frame_(const uint8_t *frame, size_t length, uint32_t now) {
  const float power_before = this->state_.real_time_power;
  ParseResult result =
      mideai_protocol::parse_frame(frame, length, this->state_, this->capabilities_, this->config_.parse_options);
  if (result.type == ResponseType::RESPONSE_TYPE_OUTDOOR_UNIT_REPORT) {
    this->outdoor_unit_power_seen_ = true;
  } else if (this->outdoor_unit_power_seen_ && result.type == ResponseType::RESPONSE_TYPE_GROUP_4) {
    this->state_.real_time_power = power_before;
  } else if (this->outdoor_unit_power_seen_ && result.type == ResponseType::RESPONSE_TYPE_GROUP_1 &&
             this->state_.compressor_frequency == 0) {
    this->state_.real_time_power = 0;
  }
  this->listener_->on_frame(Direction::DIRECTION_RECEIVED, frame, length, result.error);
  if (result.error != FrameError::FRAME_ERROR_NONE)
    return false;

  const auto type = static_cast<FrameType>(frame[FRAME_TYPE_INDEX]);
  // What the unit sends unasked is answered at once, outside the queue and without frame_gap (D-018), once
  // started
  if (type == FrameType::FRAME_TYPE_NETWORK_STATUS_QUERY && this->running_) {
    mideai_protocol::Frame answer = this->network_status_(true).to_frame();
    this->write_(answer.data.data(), answer.size, now);
  } else if (type == FrameType::FRAME_TYPE_NOTIFY && this->running_) {
    this->write_(frame, length, now);
  } else if (type == FrameType::FRAME_TYPE_QUERY_APPLIANCE) {
    mideai_protocol::parse_appliance_info(frame, length, this->appliance_info_);
  }

  if (result.type == ResponseType::RESPONSE_TYPE_STATE) {
    // Only the whole state (C0) is known; the unrequested report (A0) lacks Fahrenheit, follow me and more
    if (frame[mideai_protocol::FRAME_HEADER_LENGTH] ==
        static_cast<uint8_t>(mideai_protocol::ResponseId::RESPONSE_ID_STATE))
      this->state_known_ = true;
    if (this->state_.follow_me && this->follow_me_wanted())
      this->follow_me_confirmed_ = true;
  }

  // A valid frame is never RESPONSE_TYPE_NONE
  if (result.type != ResponseType::RESPONSE_TYPE_OTHER)
    this->listener_->on_response(result.type);

  if (this->waiting_ && this->answers_current_(frame, length)) {
    const uint32_t end = this->current_sent_at_ + wire_time_ms(this->current_.frame.size);
    this->finish_(RequestResult::REQUEST_RESULT_ANSWERED, now - end);
  }
  return true;
}

bool Link::answers_current_(const uint8_t *frame, size_t length) const {
  const uint8_t *request = this->current_.frame.data.data();
  const uint8_t type = request[FRAME_TYPE_INDEX];
  if (frame[FRAME_TYPE_INDEX] != type)
    return false;
  if (type != static_cast<uint8_t>(FrameType::FRAME_TYPE_CONTROL) &&
      type != static_cast<uint8_t>(FrameType::FRAME_TYPE_QUERY))
    return true;
  // Commands and queries: the body starts at byte 10 and ends before the checksum
  static constexpr size_t BODY = mideai_protocol::FRAME_HEADER_LENGTH;
  if (length < BODY + 5 || this->current_.frame.size < BODY + 5)
    return false;
  const uint8_t asked = request[BODY];
  const uint8_t reply = frame[BODY];
  if (asked == 0x41 && request[BODY + 1] == 0x21 && request[BODY + 2] == 0x01) {
    // The group is 0x40 | its number; group 3 is also answered with a plain 3 (response.cpp)
    const uint8_t group = request[BODY + 3];
    const uint8_t answered = frame[BODY + 3];
    return reply == 0xC1 && frame[BODY + 1] == 0x21 && frame[BODY + 2] == 0x01 &&
           (answered == group || answered == (group & 0x0F));
  }
  if (asked == 0x40 || asked == 0x41)
    return reply == 0xC0;
  return reply == asked;
}

void Link::give_up_partial_frame_(uint32_t now) {
  this->reader_.flush([this, now](const uint8_t *frame, size_t len) { return this->handle_frame_(frame, len, now); });
  this->reader_.reset();
}

NetworkStatusCommand Link::network_status_(bool answer) const {
  NetworkStatusCommand status = this->network_status_command_;
  status.answer = answer;
  return status;
}

bool Link::request(const Frame &frame, bool expects_answer) {
  return this->enqueue_(frame, expects_answer, Tracked::TRACKED_NONE);
}

bool Link::enqueue_(const Frame &frame, bool expects_answer, Tracked tracked) {
  if (this->queue_count_ == REQUEST_QUEUE_SIZE)
    return false;
  Request &request = this->queue_[(this->queue_head_ + this->queue_count_) % REQUEST_QUEUE_SIZE];
  request.frame = frame;
  request.expects_answer = expects_answer;
  request.purpose = Purpose::PURPOSE_USER;
  request.group = 0;
  request.properties = false;
  request.tracked = tracked;
  this->queue_count_++;
  return true;
}

// Whether the unit's capabilities offer a property: for those a capability speaks for. The others are always asked for.
static bool property_offered(const Capabilities &capabilities, mideai_protocol::PropertyId id) {
  switch (id) {
    case mideai_protocol::PropertyId::PROPERTY_ID_WIND_ON_ME:
      return capabilities.wind_on_me;
    case mideai_protocol::PropertyId::PROPERTY_ID_WIND_OFF_ME:
      return capabilities.wind_off_me;
    // The louver positions (0x0009, 0x000A), as midea-lan asks for them: only on a unit that lists them
    case mideai_protocol::PropertyId::PROPERTY_ID_SWING_UD_ANGLE:
      return capabilities.swing_vertical_angle;
    case mideai_protocol::PropertyId::PROPERTY_ID_SWING_LR_ANGLE:
      return capabilities.swing_horizontal_angle;
    default:
      return true;
  }
}

mideai_protocol::GetPropertiesCommand Link::properties_to_poll_() const {
  mideai_protocol::GetPropertiesCommand properties;
  const mideai_protocol::GetPropertiesCommand &wanted = this->config_.poll_properties;
  for (uint8_t i = 0; i < wanted.count; i++) {
    if (property_offered(this->capabilities_, wanted.properties[i]))
      properties.add(wanted.properties[i]);
  }
  return properties;
}

uint8_t Link::next_message_id() { return ++this->message_id_; }

void Link::set_network_status(const NetworkStatusCommand &status) { this->network_status_command_ = status; }

bool Link::started() const { return this->step_ == Step::STEP_DONE; }

bool Link::busy() const { return this->waiting_; }

}  // namespace esphome::mideai_link

namespace esphome::mideai_link {

// Infinity is no temperature either: a broken sensor ends follow me rather than sending a clamped value
bool Link::follow_me_wanted() const { return this->follow_me_enabled_ && std::isfinite(this->follow_me_temperature_); }

bool Link::request_set_state(const SetStateCommand &command) {
  SetStateCommand sent = command;
  const bool follow_me = this->follow_me_wanted();
  if (follow_me)
    sent.follow_me = true;
  if (!this->enqueue_(sent.to_frame(this->next_message_id()), true, Tracked::TRACKED_SET_STATE))
    return false;
  this->pending_set_state_ = sent;
  this->set_states_pending_++;
  if (follow_me) {
    this->follow_me_flag_sent_ = true;
    this->follow_me_due_ = true;
  }
  return true;
}

SetStateCommand Link::set_state_base() const {
  if (this->set_states_pending_ == 0)
    return SetStateCommand::from_state(this->state_);
  SetStateCommand base = this->pending_set_state_;
  base.beep_on = false;
  base.filter_reset = false;
  return base;
}

bool Link::request_display(bool on) {
  if (!this->state_known_)
    return false;
  if (this->display_on_expected() == on)
    return true;
  if (!this->enqueue_(mideai_protocol::ToggleDisplayCommand{}.to_frame(this->next_message_id()), true,
                      Tracked::TRACKED_DISPLAY_TOGGLE))
    return false;
  this->display_toggles_pending_++;
  return true;
}

bool Link::display_on_expected() const { return this->state_.display_on != (this->display_toggles_pending_ % 2 == 1); }

void Link::set_follow_me(bool enabled) {
  const bool was_wanted = this->follow_me_wanted();
  this->follow_me_enabled_ = enabled;
  this->follow_me_changed_(was_wanted);
}

void Link::set_follow_me_temperature(float temperature) {
  const bool was_wanted = this->follow_me_wanted();
  this->follow_me_temperature_ = temperature;
  this->follow_me_changed_(was_wanted);
}

void Link::follow_me_changed_(bool was_wanted) {
  const bool wanted = this->follow_me_wanted();
  if (was_wanted && !wanted) {
    this->follow_me_end_pending_ = true;
  } else if (!was_wanted && wanted) {
    this->follow_me_end_pending_ = false;
    this->follow_me_flag_sent_ = false;
    this->follow_me_confirmed_ = false;
    this->follow_me_sent_value_ = SetFollowMeTemperatureCommand::NO_TEMPERATURE;
    this->follow_me_due_ = false;
  }
}

bool Link::next_follow_me_request_(uint32_t now, Request &request) {
  // Set state is built from the unit's state: never from one it has not reported
  if (!this->state_known_)
    return false;
  if (!this->follow_me_wanted()) {
    if (!this->follow_me_end_pending_)
      return false;
    this->follow_me_end_pending_ = false;
    if (!this->state_.follow_me)
      return false;
    // Set state without the flag ends it within about a second (C-22)
    SetStateCommand command = SetStateCommand::from_state(this->state_);
    command.follow_me = false;
    request.frame = command.to_frame(this->next_message_id());
    return true;
  }
  // The flag: at first, at once when the unit dropped follow me after taking it, else every interval, so a
  // unit without follow me is not sent set state over and over
  if (!this->state_.follow_me && (!this->follow_me_flag_sent_ || this->follow_me_confirmed_ ||
                                  passed(now, this->follow_me_flag_at_, this->config_.follow_me_interval_ms))) {
    SetStateCommand command = SetStateCommand::from_state(this->state_);
    command.follow_me = true;
    request.frame = command.to_frame(this->next_message_id());
    this->follow_me_flag_sent_ = true;
    this->follow_me_flag_at_ = now;
    this->follow_me_confirmed_ = false;
    // The temperature goes out right after: it is what turns follow me on
    this->follow_me_due_ = true;
    return true;
  }
  // The temperature, as the state poll: right after the flag, on a change once min_gap has passed, and every
  // interval. Also when the unit already had follow me on before we started. (Without the flag sent and follow
  // me off, the flag went out above.)
  const uint8_t value = SetFollowMeTemperatureCommand::encode_temperature(this->follow_me_temperature_);
  const bool first = this->follow_me_sent_value_ == SetFollowMeTemperatureCommand::NO_TEMPERATURE;
  const bool changed =
      value != this->follow_me_sent_value_ && passed(now, this->follow_me_sent_at_, this->config_.follow_me_min_gap_ms);
  if (!this->follow_me_due_ && !first && !changed &&
      !passed(now, this->follow_me_sent_at_, this->config_.follow_me_interval_ms))
    return false;
  this->follow_me_due_ = false;
  SetFollowMeTemperatureCommand command;
  command.temperature = this->follow_me_temperature_;
  request.frame = command.to_frame(this->next_message_id());
  this->follow_me_sent_value_ = value;
  this->follow_me_sent_at_ = now;
  this->state_polled_ = true;
  this->last_state_poll_at_ = now;
  return true;
}

}  // namespace esphome::mideai_link
