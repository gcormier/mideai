#pragma once

// The device layer's core (D-020): everything about talking to the unit that is not ESPHome. It is given the
// bytes that came in and the time, and hands the frames to write to its listener. It never reads a clock or a
// UART itself, so the tests drive it with any time they like. How it talks to the unit is D-018.

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "esphome/components/mideai_protocol/capabilities.h"
#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/frame.h"
#include "esphome/components/mideai_protocol/response.h"
#include "esphome/components/mideai_protocol/state.h"
#include "esphome/core/frame_reader.h"

namespace esphome::mideai_link {

using mideai_protocol::ApplianceInfo;
using mideai_protocol::Capabilities;
using mideai_protocol::Frame;
using mideai_protocol::FrameError;
using mideai_protocol::NetworkStatusCommand;
using mideai_protocol::ParseOptions;
using mideai_protocol::ResponseType;
using mideai_protocol::SetFollowMeTemperatureCommand;
using mideai_protocol::SetStateCommand;
using mideai_protocol::State;

// The UART runs at 9600 baud, 8N1: ten bits a byte.
static constexpr uint32_t BAUD_RATE = 9600;

// How long `length` bytes take on the wire, in whole milliseconds, rounded up.
constexpr uint32_t wire_time_ms(size_t length) { return (length * 10 * 1000 + BAUD_RATE - 1) / BAUD_RATE; }

// How many requests of the user (commands, raw frames) can wait at once.
static constexpr size_t REQUEST_QUEUE_SIZE = 4;

// The length rule for the frame reader (D-014): the length byte counts every byte after the start byte, so a
// frame is the length byte plus one.
struct MideaFrameLength {
  static constexpr size_t KNOWN_AT = 2;
  static constexpr size_t get(const uint8_t *buf) { return static_cast<size_t>(buf[1]) + 1; }
};
// Byte 2 is the device type in every frame: an air conditioner (0xAC), a commercial one (0xCC) or any
// appliance (0xFF). Anything else is not the start of a frame, so noise ending in 0xAA does not hold back the
// frame after it until the line goes quiet.
inline bool plausible_frame_start(const uint8_t *buf) { return buf[2] == 0xAC || buf[2] == 0xCC || buf[2] == 0xFF; }
using MideaFrameReader = LengthFrameReader<
    mideai_protocol::MAX_FRAME_LENGTH,
    FrameFormat<FrameHeader<mideai_protocol::FRAME_START>, MideaFrameLength,
                FrameMinLength<mideai_protocol::FRAME_HEADER_LENGTH + 1>, CheckFirstBytes<3, plausible_frame_start>>>;

struct LinkConfig {
  // How long to wait for an answer, from the end of the sent frame (D-018).
  uint32_t timeout_ms{300};
  // The least time between the end of a frame we sent and the start of the next one.
  uint32_t frame_gap_ms{300};
  // How often a request is sent before it is given up.
  uint8_t num_attempts{3};
  // How often the state is asked for.
  uint32_t update_interval_ms{1000};
  // How often the network status is sent (0x0D).
  uint32_t network_status_interval_ms{120000};
  // How often group 4 (power and energy) is asked for, when poll_power is set.
  uint32_t power_interval_ms{30000};
  bool poll_power{false};
  // The other groups to ask for, bit n for group n (1, 2, 3, 5, 7, 11; group 4 is poll_power), each every
  // group_interval, one at a time beside the state poll. For the sensors.
  uint16_t poll_groups{0};
  uint32_t group_interval_ms{30000};
  // The properties to ask for with one properties query (0xB1), every group_interval beside the state poll. For the
  // binary sensors (self clean, wind on me and off me). A property a capability speaks for (wind on me and off me) is
  // asked for only on a unit that lists it, as midea-lan does: some units answer a query that holds a property they
  // lack with no properties at all. None left: no query.
  mideai_protocol::GetPropertiesCommand poll_properties{};
  // A group the unit has not answered this many polls in a row (each with every attempt) is dead: it is not
  // asked for again until the next start. Units answer only some groups. The properties query is dropped the same
  // way.
  uint8_t dead_group_polls{3};
  // How often the follow me temperature is resent unchanged, and a follow me the unit did not take is tried
  // again (C-22). Midea's wall controller resends about every 3 minutes; units drop follow me after about 7
  // without one.
  uint32_t follow_me_interval_ms{180000};
  // The least time between two follow me temperatures: a change sooner waits, then goes out as the latest value.
  uint32_t follow_me_min_gap_ms{15000};
  // A partial frame with no new byte for this long is given up: the line has gone quiet.
  uint32_t line_quiet_ms{50};
  ParseOptions parse_options{};
};

enum class Direction : uint8_t {
  DIRECTION_SENT,
  DIRECTION_RECEIVED,
};

enum class RequestResult : uint8_t {
  // The unit answered.
  REQUEST_RESULT_ANSWERED,
  // No answer after every attempt.
  REQUEST_RESULT_GIVEN_UP,
  // Sent; no answer is waited for.
  REQUEST_RESULT_SENT,
};

// What the link tells the device around it. write() is the only one that must do something.
class LinkListener {
 public:
  virtual ~LinkListener() = default;
  // Put these bytes on the UART now.
  virtual void write(const uint8_t *data, size_t length) = 0;
  // Every whole frame sent or received, valid or not (`error`), for log_frames.
  virtual void on_frame(Direction direction, const uint8_t *data, size_t length, FrameError error) {}
  // A frame from the unit changed the state, the capabilities or the appliance info.
  virtual void on_response(ResponseType type) {}
  // A request is done. `reply_ms` is from the end of the last attempt sent to the end of the answer.
  virtual void on_request_done(const Frame &request, RequestResult result, uint32_t reply_ms) {}
};

class Link {
 public:
  explicit Link(LinkListener *listener, const LinkConfig &config = {});

  // Replaces the settings. Takes effect from the next start().
  void configure(const LinkConfig &config);
  const LinkConfig &config() const { return this->config_; }

  // Begins the start-up: the electronic id query, the RAC serial query, the appliance info, the network status,
  // the capabilities, then polling (D-018).
  void start(uint32_t now);
  // Bytes from the UART, in whatever pieces they came. Answers the unit's network status query and echoes its
  // notifications at once.
  void receive(const uint8_t *data, size_t length, uint32_t now);
  // Sends what is due and gives up on what took too long. Call it often: the link is only as punctual as this.
  void loop(uint32_t now);

  // A request of the user, sent ahead of start-up and polling, in the order they came. Without
  // `expects_answer` it counts as done once written. False when the queue is full.
  bool request(const Frame &frame, bool expects_answer = true);
  // The message id for the next frame that carries one. Each call gives a new one.
  uint8_t next_message_id();

  // Follow me (C-22): while enabled and given a temperature, the unit uses it as the room temperature. The link
  // switches it on with set state once the unit's state is known, sends the temperature with the state poll
  // right after, when it changes (at most every follow_me_min_gap) and every follow_me_interval, and switches it on
  // again when the unit drops it (a mode change does). Disabling it, or a temperature of NAN or infinity (none
  // available), ends it.
  void set_follow_me(bool enabled);
  void set_follow_me_temperature(float temperature);
  // Enabled, with a temperature: every set state should carry the follow me flag.
  bool follow_me_wanted() const;
  // Queues set state. While follow me is wanted it carries the flag, and the temperature goes out right after,
  // as after the link's own flag: the unit takes follow me from set state with the flag only once a
  // temperature follows (C-22). Switching the unit on from off is such a set state.
  bool request_set_state(const SetStateCommand &command);
  // What the next set state is built on: the last one queued while it waits for its answer, else the state as the unit
  // last reported it (SetStateCommand::from_state). So a change that comes before the unit answered the one before
  // keeps it: a mode change and then a target, sent at once, would otherwise switch the unit back off (midea-lan, from
  // midea-local#495). Never with a beep or a filter reset, which are for one set state only.
  SetStateCommand set_state_base() const;
  // Switches the display on or off with the display toggle (C-26), which only flips it: sent only when the display
  // will not be so once the toggles on their way are answered (display_on_expected), so a toggle never goes the wrong
  // way. False when the unit's state is not known yet, as the toggle needs it, or the queue is full; true when the
  // toggle was queued or none is needed.
  bool request_display(bool on);
  // Whether the display is on once the toggles queued or waiting for their answer are done: the unit's state, flipped
  // once for each. The unit answers a toggle with its state, which has it.
  bool display_on_expected() const;

  // What the network status says, from the next one sent on.
  void set_network_status(const NetworkStatusCommand &status);

  const State &state() const { return this->state_; }
  const Capabilities &capabilities() const { return this->capabilities_; }
  const ApplianceInfo &appliance_info() const { return this->appliance_info_; }
  // True once the unit has answered with its whole state (C0), so set state can be built from it. Its unrequested
  // state report (A0) lacks too much of it.
  bool state_known() const { return this->state_known_; }
  // True once the start-up is done and polling has begun.
  bool started() const;
  // The groups the unit did not answer dead_group_polls times in a row, bit n for group n; cleared by start()
  uint16_t dead_groups() const { return this->dead_groups_; }
  // The properties query went unanswered dead_group_polls times in a row; cleared by start()
  bool properties_dead() const { return this->properties_dead_; }
  // True while a request waits for its answer.
  bool busy() const;

 protected:
  // What a request is for, so its end can move the start-up on.
  enum class Purpose : uint8_t {
    PURPOSE_USER,
    PURPOSE_START_UP,
    PURPOSE_POLL,
  };
  enum class Step : uint8_t {
    STEP_IDLE,  // not started
    STEP_ELECTRONIC_ID,
    STEP_RAC_SERIAL,
    STEP_APPLIANCE_INFO,
    STEP_NETWORK_STATUS,
    STEP_CAPABILITIES,
    STEP_CAPABILITIES_2,
    STEP_DONE,
  };
  // A user request whose effect on the state is counted until it is done
  enum class Tracked : uint8_t {
    TRACKED_NONE,
    TRACKED_SET_STATE,       // request_set_state
    TRACKED_DISPLAY_TOGGLE,  // request_display
  };
  struct Request {
    Frame frame{};
    bool expects_answer{true};
    Purpose purpose{Purpose::PURPOSE_USER};
    // The group a group poll asks for, 0 for any other request
    uint8_t group{0};
    // The properties poll
    bool properties{false};
    // What it counts in until done: set_states_pending_ or display_toggles_pending_
    Tracked tracked{Tracked::TRACKED_NONE};
  };

  // The next request due, if any: the user's first, then the start-up, then polling.
  bool next_request_(uint32_t now, Request &request);
  void send_(const Request &request, uint32_t now);
  void write_(const uint8_t *data, size_t length, uint32_t now);
  void finish_(RequestResult result, uint32_t reply_ms);
  bool handle_frame_(const uint8_t *frame, size_t length, uint32_t now);
  // Whether a valid frame from the unit answers the request waiting: the same frame type and, for commands and
  // queries, the reply that request gets (C0 to set state and the state query, C1 with the same group to a
  // group query, the same id to the rest). A late answer to an earlier request does not end the wait.
  bool answers_current_(const uint8_t *frame, size_t length) const;
  // The partial frame has had no new byte for line_quiet_ms: search it for frames, then drop it.
  void give_up_partial_frame_(uint32_t now);
  // Whether `elapsed` ms have passed since `since`, written to work across the clock's wrap.
  static bool passed(uint32_t now, uint32_t since, uint32_t elapsed) { return now - since >= elapsed; }
  NetworkStatusCommand network_status_(bool answer) const;
  // The follow me request due, if any (C-22).
  bool next_follow_me_request_(uint32_t now, Request &request);
  void follow_me_changed_(bool was_wanted);
  bool enqueue_(const Frame &frame, bool expects_answer, Tracked tracked);
  // The properties to poll: those of the config the unit's capabilities offer
  mideai_protocol::GetPropertiesCommand properties_to_poll_() const;

  LinkListener *listener_;
  LinkConfig config_;
  State state_{};
  Capabilities capabilities_{};
  ApplianceInfo appliance_info_{};
  NetworkStatusCommand network_status_command_{};

  MideaFrameReader reader_{};
  uint32_t last_byte_at_{0};

  Request queue_[REQUEST_QUEUE_SIZE]{};
  size_t queue_head_{0};
  size_t queue_count_{0};

  // The request on the wire or waiting for its answer
  Request current_{};
  bool waiting_{false};
  uint8_t attempts_{0};
  uint32_t current_sent_at_{0};

  // The last frame written, for frame_gap
  bool sent_any_{false};
  uint32_t last_write_at_{0};
  uint32_t last_write_length_{0};

  // Set by start(): until then the link sends nothing, it only listens
  bool running_{false};
  Step step_{Step::STEP_IDLE};
  uint32_t last_state_poll_at_{0};
  // When each group polled was last asked for, by group number, and which were asked since start
  uint32_t last_group_poll_at_[16]{};
  uint16_t groups_polled_{0};
  // Group polls given up in a row, by group number, and the groups found dead since start
  uint8_t group_failures_[16]{};
  uint16_t dead_groups_{0};
  // The same for the properties query
  uint32_t last_properties_poll_at_{0};
  bool properties_polled_{false};
  uint8_t properties_failures_{0};
  bool properties_dead_{false};
  // The last set state queued with request_set_state, and how many of them wait for their answer
  SetStateCommand pending_set_state_{};
  uint8_t set_states_pending_{0};
  // Display toggles queued with request_display or waiting for their answer
  uint8_t display_toggles_pending_{0};
  // The unit sends its outdoor unit report (0xA5): its power wins over group 4's, which some units report as 0
  // (midea-lan, a Q1A in its issue 318). Group 1 with the compressor stopped sets it to 0.
  bool outdoor_unit_power_seen_{false};
  uint32_t last_network_status_at_{0};
  bool state_polled_{false};

  uint8_t message_id_{0};

  bool state_known_{false};
  bool follow_me_enabled_{false};
  float follow_me_temperature_{NAN};
  // Set state with the flag sent, and when
  bool follow_me_flag_sent_{false};
  uint32_t follow_me_flag_at_{0};
  // The unit showed follow me on since the flag was sent: if it drops it now, it is sent again at once
  bool follow_me_confirmed_{false};
  // Follow me was wanted and no longer is: end it, if the unit has it on
  bool follow_me_end_pending_{false};
  // The temperature last sent, encoded (NO_TEMPERATURE for none yet), and when
  uint8_t follow_me_sent_value_{SetFollowMeTemperatureCommand::NO_TEMPERATURE};
  uint32_t follow_me_sent_at_{0};
  // The temperature goes out with the next request, whatever the gap: the flag was just sent
  bool follow_me_due_{false};
};

}  // namespace esphome::mideai_link
