#pragma once

// The device layer's ESPHome shell (D-020): moves bytes between the UART and mideai_link, gives it the loop
// clock, logs frames, and offers the raw actions. Everything else is in mideai_link.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "esphome/components/mideai_link/link.h"
#include "esphome/components/uart/uart.h"
#include "esphome/core/component.h"
#include "esphome/core/entity_base.h"
#include "esphome/core/helpers.h"

namespace esphome::mideai {

class Mideai : public Component, public uart::UARTDevice, public mideai_link::LinkListener {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override;
  // Holds the boot until the start-up is done, so the entities the unit does not offer are hidden, and the climate
  // entity knows its modes, before the API and MQTT list them (EntityBase::set_internal). At most
  // CAPABILITIES_WAIT_MS; not at all without start_on_boot.
  bool can_proceed() override;

  // The longest the boot waits for the unit's capabilities. A silent unit ends the start-up sooner: every
  // request is given up after its attempts.
  static constexpr uint32_t CAPABILITIES_WAIT_MS = 10000;

  void set_timeout(uint32_t timeout_ms);
  void set_frame_gap(uint32_t frame_gap_ms);
  void set_num_attempts(uint8_t num_attempts);
  void set_update_interval(uint32_t update_interval_ms);
  void set_poll_power(bool poll_power);
  // Asks for this group of data every 30 s (group 4 is the power poll), for the sensors that need it
  void add_poll_group(uint8_t group);
  // Asks for this property every 30 s, in one properties query with the others, for the binary sensors
  void add_poll_property(mideai_protocol::PropertyId id);
  // How the unit encodes energy and power in group 4; unknown reads both (response.h)
  void set_power_format(mideai_protocol::PowerFormat format) { this->config_.parse_options.power_format = format; }
  void set_log_frames(bool log_frames);
  // false: the link only listens after boot, until start() (D-018)
  void set_start_on_boot(bool start_on_boot);
  // Starts the communication with the unit, or runs the start-up again
  void start();

  // raw_frame: sends the bytes as they are, ahead of polling. False when the queue is full.
  bool send_raw_frame(const uint8_t *data, size_t length);
  // raw_query: a query (frame type 0x03) with this body, the next message id and the CRC-8. Waits for the
  // answer like any request. False when the queue is full or the body is too long.
  bool send_raw_query(const uint8_t *body, size_t length);

  // Follow me (C-22): the unit uses this temperature as the room temperature. See Link::set_follow_me.
  void set_follow_me(bool enabled) { this->link_.set_follow_me(enabled); }
  // NAN: none available, which ends follow me until a temperature comes again
  void set_follow_me_temperature(float temperature) { this->link_.set_follow_me_temperature(temperature); }

  // Set state, with the next message id, as a request: it waits for its answer and goes ahead of polling. While
  // follow me is wanted it carries the flag, so a change of mode does not end it. False when the queue is full.
  bool set_state(const mideai_protocol::SetStateCommand &command);
  // Starts the unit's self clean (property 0x0039 set to 1). Only on a unit whose capabilities list it, so not
  // before they are known. False, with a warning, when it is not sent.
  bool start_self_clean();
  // Clears the unit's filter reminder: set state as the unit last reported it, with byte 10 bit 7 (C-28). Only on
  // a unit whose capabilities list a filter reminder, once its state is known. False, with a warning, when it is
  // not sent.
  bool reset_filter();
  // Switches the display on or off with the display toggle (C-26), once the unit's state is known and while the unit
  // is on, as it ignores the toggle while off; nothing is sent when it will be so already (Link::request_display). Not
  // gated on the capabilities: the display switch is shown by them, or by the YAML (supported_switches). False, with a
  // warning, when it is not sent.
  bool set_display(bool on);
  // Switches the ioniser (set state byte 9, 0x20, msmart-ng's purifier) on or off with set state, built on the one
  // still on its way (Link::set_state_base), once the unit's state is known; nothing is sent when it will be so
  // already. False, with a warning, when it is not sent.
  bool set_ioniser(bool on);
  // Moves a louver to a position: set properties (0xB0) with the prompt tone off, then the swing angle property `id`
  // (0x0009 or 0x000A) as `angle`, which stops its swing. Not gated on the capabilities: the louver selects are shown
  // by them, or by the YAML (supported_selects). False, with a warning, when it is not sent.
  bool set_louver(mideai_protocol::PropertyId id, uint8_t angle);
  // An entity shown only on units whose capabilities offer it: `supported` decides once, at boot, when
  // can_proceed lets the boot go on. Capabilities not known by then (no start_on_boot, the start-up not done in
  // time, or no capabilities answer) show every entity: better too many than too few. Before setup.
  void add_entity_condition(EntityBase *entity, std::function<bool(const mideai_protocol::Capabilities &)> supported);
  // Decided once, at boot, when can_proceed lets the boot go on: true when the unit's capabilities were known
  // then, and the entities follow them. False before, and when they were not known (start_on_boot: false, the
  // start-up not done in time, no capabilities answer): every entity is shown, offering everything it can.
  bool capabilities_used() const { return this->capabilities_used_; }
  // The entities hear here what a frame from the unit changed; the shell does not know them (D-020).
  void add_on_response_callback(std::function<void(mideai_protocol::ResponseType)> &&callback) {
    this->response_callbacks_.add(std::move(callback));
  }

  mideai_link::Link &link() { return this->link_; }

  // mideai_link::LinkListener
  void write(const uint8_t *data, size_t length) override;
  void on_frame(mideai_link::Direction direction, const uint8_t *data, size_t length,
                mideai_protocol::FrameError error) override;
  void on_response(mideai_protocol::ResponseType type) override;
  void on_request_done(const mideai_protocol::Frame &request, mideai_link::RequestResult result,
                       uint32_t reply_ms) override;

 protected:
  mideai_link::LinkConfig config_{};
  mideai_link::Link link_{this};
  bool log_frames_{false};
  bool start_on_boot_{true};
  // The dead groups already logged
  uint16_t dead_groups_logged_{0};
  bool properties_dead_logged_{false};
  // When setup ran, for CAPABILITIES_WAIT_MS
  uint32_t setup_at_{0};
  std::vector<std::pair<EntityBase *, std::function<bool(const mideai_protocol::Capabilities &)>>> entity_conditions_;
  bool entities_decided_{false};
  bool capabilities_used_{false};
  uint8_t entities_hidden_{0};
  CallbackManager<void(mideai_protocol::ResponseType)> response_callbacks_;
};

}  // namespace esphome::mideai
