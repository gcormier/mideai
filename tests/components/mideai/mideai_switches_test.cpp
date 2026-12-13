// The switches: they show what the unit reports, ask the hub for a change, and are shown by the unit's capabilities
// or the YAML (supported_switches), hiding the binary sensor of the same flag. Ported from
// maiksprenger/mideai#2 by Greg Cormier.

#include "common.h"

#include <string>

#include "esphome/components/mideai_binary_sensors/mideai_binary_sensors.h"
#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/frame.h"
#include "esphome/components/mideai_switches/mideai_switch.h"

namespace esphome::mideai::testing {

using ::testing::NiceMock;
using mideai_binary_sensors::BinarySensorType;
using mideai_binary_sensors::MideaiBinarySensors;
using mideai_protocol::Capabilities;
using mideai_protocol::SetStateCommand;
using mideai_protocol::State;
using mideai_switches::MideaiSwitch;
using mideai_switches::SwitchType;

// STATE_HEAT_22 with the display off (byte 14 bits 4 to 6 set) and the purifier on (byte 9, 0x20), CRC-8 and
// checksum recomputed (synthetic).
static std::vector<uint8_t> display_off_purifier_on() {
  std::vector<uint8_t> frame = from_hex(STATE_HEAT_22);
  std::vector<uint8_t> payload(frame.begin() + 10, frame.end() - 2);
  payload[14] |= 0x70;
  payload[9] |= 0x20;
  payload.push_back(mideai_protocol::crc8(payload.data(), payload.size()));
  return bytes_of(mideai_protocol::build_frame(mideai_protocol::DeviceType::DEVICE_TYPE_AIR_CONDITIONER,
                                               mideai_protocol::FrameType::FRAME_TYPE_QUERY, payload.data(),
                                               payload.size()));
}

// The display toggle, a query with body 41 61 (C-26)
static bool is_toggle(const std::vector<uint8_t> &frame) {
  return frame.size() > 12 && frame[9] == 0x03 && frame[10] == 0x41 && frame[11] == 0x61;
}
static bool is_set_state(const std::vector<uint8_t> &frame) {
  return frame.size() > 11 && frame[9] == 0x02 && frame[10] == 0x40;
}

class MideaiSwitchesTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->display_.set_parent(&this->hub_);
    this->display_.set_type(SwitchType::SWITCH_TYPE_DISPLAY);
    this->purifier_.set_parent(&this->hub_);
    this->purifier_.set_type(SwitchType::SWITCH_TYPE_PURIFIER);
  }

  // The switches as the generated code attaches them, the binary sensors they replace with them
  void attach_(bool display_always = false, bool purifier_always = false) {
    this->binary_sensors_.set_parent(&this->hub_);
    this->binary_sensors_.set_binary_sensor(BinarySensorType::BINARY_SENSOR_TYPE_DISPLAY, &this->display_sensor_);
    this->binary_sensors_.set_binary_sensor(BinarySensorType::BINARY_SENSOR_TYPE_PURIFIER, &this->purifier_sensor_);
    this->display_.attach(display_always, &this->display_sensor_);
    this->purifier_.attach(purifier_always, &this->purifier_sensor_);
  }
  void setup_() {
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.setup();
  }
  bool can_proceed_() {
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    return this->hub_.can_proceed();
  }
  void boot_() {
    const uint32_t start = this->now_;
    while (!this->can_proceed_() && this->now_ - start < 60000)
      this->run_for_(10);
  }
  // Runs the loop for `ms`, with `bytes` arriving first
  void run_for_(uint32_t ms, const std::vector<uint8_t> &bytes = {}) {
    this->uart_.rx.insert(this->uart_.rx.end(), bytes.begin(), bytes.end());
    for (uint32_t end = this->now_ + ms; this->now_ < end;) {
      this->now_ += 10;
      LoopBlockingGuard clock{nullptr, nullptr, this->now_};
      this->hub_.loop();
    }
  }
  // Without start_on_boot, the unit's state heard, then the link started: requests go out from here
  void listening_(const std::vector<uint8_t> &state = from_hex(STATE_HEAT_22)) {
    this->hub_.set_start_on_boot(false);
    this->attach_();
    this->setup_();
    this->run_for_(10, state);
  }
  void start_() {
    this->now_ += 10;
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.start();
  }
  // Every whole frame written
  std::vector<std::vector<uint8_t>> written_() const {
    std::vector<std::vector<uint8_t>> frames;
    const std::vector<uint8_t> &w = this->uart_.written;
    for (size_t i = 0; i + 1 < w.size() && i + w[i + 1] + 1 <= w.size(); i += w[i + 1] + 1)
      frames.emplace_back(w.begin() + i, w.begin() + i + w[i + 1] + 1);
    return frames;
  }
  size_t count_(bool (*is)(const std::vector<uint8_t> &)) const {
    size_t n = 0;
    for (const std::vector<uint8_t> &frame : this->written_())
      n += is(frame);
    return n;
  }

  uint32_t now_{5000};
  NiceMock<MockUARTComponent> uart_;
  Mideai hub_;
  MideaiSwitch display_;
  MideaiSwitch purifier_;
  MideaiBinarySensors binary_sensors_;
  binary_sensor::BinarySensor display_sensor_;
  binary_sensor::BinarySensor purifier_sensor_;
};

// The display is offered by capability 0x0224, the purifier by the ioniser (0x021E), nothing else.
TEST(SwitchSupportedTest, ByCapability) {
  Capabilities capabilities;
  capabilities.self_clean = true;
  EXPECT_FALSE(mideai_switches::switch_supported(SwitchType::SWITCH_TYPE_DISPLAY, capabilities));
  EXPECT_FALSE(mideai_switches::switch_supported(SwitchType::SWITCH_TYPE_PURIFIER, capabilities));
  capabilities.display_control = true;
  EXPECT_TRUE(mideai_switches::switch_supported(SwitchType::SWITCH_TYPE_DISPLAY, capabilities));
  EXPECT_FALSE(mideai_switches::switch_supported(SwitchType::SWITCH_TYPE_PURIFIER, capabilities));
  capabilities.anion = true;
  EXPECT_TRUE(mideai_switches::switch_supported(SwitchType::SWITCH_TYPE_PURIFIER, capabilities));
  EXPECT_FALSE(mideai_switches::switch_supported(SwitchType::SWITCH_TYPE_COUNT, capabilities));
}

TEST(SwitchValueTest, FromTheState) {
  State state;
  state.display_on = true;
  EXPECT_TRUE(mideai_switches::switch_value(SwitchType::SWITCH_TYPE_DISPLAY, state));
  EXPECT_FALSE(mideai_switches::switch_value(SwitchType::SWITCH_TYPE_PURIFIER, state));
  state.purifier = true;
  EXPECT_TRUE(mideai_switches::switch_value(SwitchType::SWITCH_TYPE_PURIFIER, state));
  EXPECT_FALSE(mideai_switches::switch_value(SwitchType::SWITCH_TYPE_COUNT, state));
}

// authors_first_dimstal_unit lists the ioniser and not display control, though it switches its display (C-26): the
// purifier switch is shown and its binary sensor hidden; the display stays a binary sensor.
TEST_F(MideaiSwitchesTest, ShownByTheCapabilities) {
  this->attach_();
  this->setup_();
  this->run_for_(10, from_hex(CAPABILITIES));
  this->run_for_(10, from_hex(CAPABILITIES_2));
  this->boot_();
  ASSERT_TRUE(this->hub_.capabilities_used());
  EXPECT_TRUE(this->display_.is_internal());
  EXPECT_FALSE(this->display_sensor_.is_internal());
  EXPECT_FALSE(this->purifier_.is_internal());
  EXPECT_TRUE(this->purifier_sensor_.is_internal());
}

// supported_switches: the owner knows the unit switches its display, so the switch is shown, and replaces the binary
// sensor, whatever the capabilities say.
TEST_F(MideaiSwitchesTest, ShownByTheYaml) {
  this->attach_(true, true);
  this->setup_();
  this->run_for_(10, from_hex(CAPABILITIES));
  this->run_for_(10, from_hex(CAPABILITIES_2));
  this->boot_();
  ASSERT_TRUE(this->hub_.capabilities_used());
  EXPECT_FALSE(this->display_.is_internal());
  EXPECT_TRUE(this->display_sensor_.is_internal());
  EXPECT_FALSE(this->purifier_.is_internal());
  EXPECT_TRUE(this->purifier_sensor_.is_internal());
}

// Capabilities not known: every entity is shown, the switches and their binary sensors (D-023).
TEST_F(MideaiSwitchesTest, EverythingShownWithoutCapabilities) {
  this->hub_.set_start_on_boot(false);
  this->attach_();
  this->setup_();
  this->boot_();
  EXPECT_FALSE(this->display_.is_internal());
  EXPECT_FALSE(this->display_sensor_.is_internal());
  EXPECT_FALSE(this->purifier_.is_internal());
  EXPECT_FALSE(this->purifier_sensor_.is_internal());
}

TEST_F(MideaiSwitchesTest, ShowWhatTheUnitReports) {
  this->listening_();
  EXPECT_TRUE(this->display_.state);
  EXPECT_FALSE(this->purifier_.state);
  this->run_for_(10, display_off_purifier_on());
  EXPECT_FALSE(this->display_.state);
  EXPECT_TRUE(this->purifier_.state);
}

// The state comes every second: a switch is published the first time and then only when it changes.
TEST_F(MideaiSwitchesTest, PublishedOnlyWhenChanged) {
  int published = 0;
  this->display_.add_on_state_callback([&published](bool) { published++; });
  this->listening_();
  this->run_for_(10, from_hex(STATE_HEAT_22));
  EXPECT_EQ(published, 1);
  this->run_for_(10, display_off_purifier_on());
  EXPECT_EQ(published, 2);
  // Not a state: nothing
  this->run_for_(10, from_hex(CAPABILITIES));
  EXPECT_EQ(published, 2);
}

TEST_F(MideaiSwitchesTest, DisplayIsToggled) {
  this->listening_();
  this->display_.turn_off();
  this->start_();
  const std::vector<std::vector<uint8_t>> sent = this->written_();
  ASSERT_FALSE(sent.empty());
  const uint8_t id = sent[0][sent[0].size() - 3];
  EXPECT_EQ(sent[0], bytes_of(mideai_protocol::ToggleDisplayCommand{}.to_frame(id)));
  // Not optimistic: the unit's answer moves it
  EXPECT_TRUE(this->display_.state);
}

// Twice off before the unit has answered: one toggle, or the second would switch it on again. Then on again: a
// second toggle, built on the first.
TEST_F(MideaiSwitchesTest, ToggleOnItsWayCounts) {
  this->listening_();
  this->display_.turn_off();
  this->display_.turn_off();
  EXPECT_FALSE(this->hub_.link().display_on_expected());
  EXPECT_TRUE(this->hub_.link().state().display_on);
  this->display_.turn_on();
  EXPECT_TRUE(this->hub_.link().display_on_expected());
  this->start_();
  // The unit answers nothing: both are given up in turn
  this->run_for_(10000);
  EXPECT_EQ(this->count_(is_toggle), 2u * 3u);  // each with every attempt
  EXPECT_TRUE(this->hub_.link().display_on_expected());
}

// The display and the purifier already as asked: nothing sent, which for the display would switch it the wrong way.
TEST_F(MideaiSwitchesTest, NothingSentWhenAlreadySo) {
  this->listening_();
  this->display_.turn_on();
  this->purifier_.turn_off();
  this->start_();
  const std::vector<std::vector<uint8_t>> sent = this->written_();
  ASSERT_FALSE(sent.empty());
  EXPECT_EQ(sent[0][9], 0x07);  // the start-up's electronic id query
}

// The purifier goes out with set state, everything else as the unit reported it.
TEST_F(MideaiSwitchesTest, PurifierIsSentWithSetState) {
  this->listening_();
  this->purifier_.turn_on();
  this->start_();
  const std::vector<std::vector<uint8_t>> sent = this->written_();
  ASSERT_FALSE(sent.empty());
  SetStateCommand command = SetStateCommand::from_state(this->hub_.link().state());
  command.purifier = true;
  EXPECT_EQ(sent[0], bytes_of(command.to_frame(sent[0][sent[0].size() - 3])));
}

// The purifier switched while a climate change is on its way: built on it, so it does not undo it.
TEST_F(MideaiSwitchesTest, PurifierKeepsTheChangeOnItsWay) {
  this->listening_();
  SetStateCommand cool = this->hub_.link().set_state_base();
  cool.operational_mode = 2;
  ASSERT_TRUE(this->hub_.set_state(cool));
  this->purifier_.turn_on();
  // And on again before either is answered: nothing more
  this->purifier_.turn_on();
  this->start_();
  this->run_for_(10000);
  std::vector<std::vector<uint8_t>> set_states;
  for (const std::vector<uint8_t> &frame : this->written_()) {
    if (is_set_state(frame))
      set_states.push_back(frame);
  }
  ASSERT_EQ(set_states.size(), 2u * 3u);  // each with every attempt
  const std::vector<uint8_t> &last = set_states.back();
  EXPECT_EQ(last[12] >> 5, 2);       // cool
  EXPECT_EQ(last[19] & 0x20, 0x20);  // the purifier
}

TEST_F(MideaiSwitchesTest, NothingSentBeforeTheState) {
  this->hub_.set_start_on_boot(false);
  this->attach_();
  this->setup_();
  std::string log = captured_log([&] {
    this->purifier_.turn_on();
    this->display_.turn_off();
  });
  EXPECT_NE(log.find("Purifier not switched: the unit's state is not known yet"), std::string::npos) << log;
  EXPECT_NE(log.find("Display not switched: the unit's state is not known yet"), std::string::npos) << log;
  this->start_();
  const std::vector<std::vector<uint8_t>> sent = this->written_();
  ASSERT_FALSE(sent.empty());
  EXPECT_EQ(sent[0][9], 0x07);
}

TEST_F(MideaiSwitchesTest, QueueFull) {
  this->listening_();
  const uint8_t frame[] = {0xAA, 0x0B, 0xAC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00};
  while (this->hub_.send_raw_frame(frame, sizeof(frame))) {
  }
  const std::string log = captured_log([&] {
    this->display_.turn_off();
    this->purifier_.turn_on();
  });
  EXPECT_NE(log.find("Display not switched: the request queue is full"), std::string::npos) << log;
  EXPECT_NE(log.find("Purifier not switched: the request queue is full"), std::string::npos) << log;
  EXPECT_TRUE(this->display_.state);
  EXPECT_FALSE(this->purifier_.state);
  EXPECT_TRUE(this->hub_.link().display_on_expected());
}

// A switch of no type does nothing, and says so.
TEST_F(MideaiSwitchesTest, UnknownType) {
  this->listening_();
  MideaiSwitch unknown;
  unknown.set_parent(&this->hub_);
  const std::string log = captured_log([&] { unknown.turn_on(); });
  EXPECT_NE(log.find("Switch of unknown type"), std::string::npos) << log;
}

// A switch with no binary sensor to replace is decided on its own.
TEST_F(MideaiSwitchesTest, NothingToReplace) {
  this->display_.attach(false, nullptr);
  this->purifier_.attach(false, nullptr);
  this->setup_();
  this->run_for_(10, from_hex(CAPABILITIES));
  this->run_for_(10, from_hex(CAPABILITIES_2));
  this->boot_();
  ASSERT_TRUE(this->hub_.capabilities_used());
  EXPECT_TRUE(this->display_.is_internal());
  EXPECT_FALSE(this->purifier_.is_internal());
}

// The unit is off: it ignores the toggle then (C-26), so none is sent, and the warning says why. Asking for what the
// display is already needs nothing, and says nothing.
TEST_F(MideaiSwitchesTest, DisplayNotToggledWhileOff) {
  this->listening_(from_hex(STATE_OFF));
  ASSERT_FALSE(this->hub_.link().state().power_on);
  const bool on = this->hub_.link().state().display_on;
  std::string log = captured_log([&] { this->display_.control(on); });
  EXPECT_EQ(log.find("Display not switched"), std::string::npos) << log;
  log = captured_log([&] { this->display_.control(!on); });
  EXPECT_NE(log.find("Display not switched: the unit is off"), std::string::npos) << log;
  EXPECT_EQ(this->hub_.link().display_on_expected(), on);
  this->start_();
  EXPECT_EQ(this->count_(is_toggle), 0u);
}

}  // namespace esphome::mideai::testing
