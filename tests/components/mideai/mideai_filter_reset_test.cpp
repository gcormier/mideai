// Filter reset and entities shown only when the unit offers them: the hub holds the boot until the unit's
// capabilities are known, hides the buttons it does not offer, and resets the filter with set state.

#include "common.h"

#include <string>

#include "esphome/components/mideai_buttons/mideai_button.h"
#include "esphome/components/mideai_protocol/command.h"

namespace esphome::mideai::testing {

using ::testing::NiceMock;
using mideai_buttons::ButtonType;
using mideai_buttons::MideaiButton;

// A capabilities answer with a filter reminder: b5, one entry, id 0x0217, length 1, value 1. No unit of ours
// lists one (docs/devices.md); built as their pages are, with two zero bytes before the CRC-8.
static std::vector<uint8_t> filter_reminder_capabilities() {
  std::vector<uint8_t> payload = {0xB5, 0x01, 0x17, 0x02, 0x01, 0x01, 0x00, 0x00};
  payload.push_back(mideai_protocol::crc8(payload.data(), payload.size()));
  return bytes_of(mideai_protocol::build_frame(mideai_protocol::DeviceType::DEVICE_TYPE_AIR_CONDITIONER,
                                               mideai_protocol::FrameType::FRAME_TYPE_QUERY, payload.data(),
                                               payload.size()));
}

class MideaiFilterResetTest : public ::testing::Test {
 protected:
  void SetUp() override { this->hub_.set_uart_parent(&this->uart_); }

  void setup_() {
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.setup();
  }
  void start_() {
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.start();
  }
  bool can_proceed_() {
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    return this->hub_.can_proceed();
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
  // Runs the loop as ESPHome's boot does while the hub holds it; how long that took
  uint32_t boot_() {
    const uint32_t start = this->now_;
    while (!this->can_proceed_() && this->now_ - start < 60000)
      this->run_for_(10);
    return this->now_ - start;
  }
  // The set state bodies (from byte 10) written
  std::vector<std::vector<uint8_t>> set_states_() const {
    std::vector<std::vector<uint8_t>> found;
    const std::vector<uint8_t> &w = this->uart_.written;
    for (size_t i = 0; i + 11 < w.size(); i++) {
      if (w[i] == 0xAA && w[i + 2] == 0xAC && w[i + 9] == 0x02 && w[i + 10] == 0x40 && i + w[i + 1] < w.size())
        found.emplace_back(w.begin() + i + 10, w.begin() + i + w[i + 1]);
    }
    return found;
  }
  void add_button_(MideaiButton &button, ButtonType type) {
    button.set_parent(&this->hub_);
    button.set_type(type);
    button.show_only_when_supported();
  }

  uint32_t now_{5000};
  NiceMock<MockUARTComponent> uart_;
  Mideai hub_;
};

// The boot waits for the start-up. A unit that lists self clean and no filter reminder (authors_first_dimstal_unit's
// pages, own_captures.md) keeps the self clean button and loses the filter reset button.
TEST_F(MideaiFilterResetTest, BootWaitsAndHidesWhatIsNotOffered) {
  MideaiButton self_clean, filter_reset;
  this->add_button_(self_clean, ButtonType::BUTTON_TYPE_SELF_CLEAN);
  this->add_button_(filter_reset, ButtonType::BUTTON_TYPE_FILTER_RESET);
  this->setup_();
  EXPECT_FALSE(this->can_proceed_());
  // The unit's pages arrive; it answers nothing else, so each start-up request is given up
  this->run_for_(10, from_hex(CAPABILITIES));
  this->run_for_(10, from_hex(CAPABILITIES_2));
  EXPECT_FALSE(this->can_proceed_());
  std::string log;
  uint32_t waited = 0;
  log = captured_log([&] { waited = this->boot_(); });
  EXPECT_LT(waited, Mideai::CAPABILITIES_WAIT_MS);
  EXPECT_TRUE(this->hub_.link().started());
  EXPECT_FALSE(self_clean.is_internal());
  EXPECT_TRUE(filter_reset.is_internal());
  EXPECT_NE(log.find("1 of 2 entities hidden: the unit does not offer them"), std::string::npos) << log;
  EXPECT_EQ(log.find("capabilities not known"), std::string::npos) << log;
  // Decided once
  EXPECT_TRUE(this->can_proceed_());
  log = captured_log([&] { this->hub_.dump_config(); });
  EXPECT_NE(log.find("Entities hidden (not offered by the unit): 1"), std::string::npos) << log;
}

// A start-up that takes longer than CAPABILITIES_WAIT_MS lets the boot go on then, and hides every button.
TEST_F(MideaiFilterResetTest, BootWaitsAtMostTheLimit) {
  this->hub_.set_num_attempts(10);
  MideaiButton self_clean, filter_reset;
  this->add_button_(self_clean, ButtonType::BUTTON_TYPE_SELF_CLEAN);
  this->add_button_(filter_reset, ButtonType::BUTTON_TYPE_FILTER_RESET);
  this->setup_();
  std::string log;
  uint32_t waited = 0;
  log = captured_log([&] { waited = this->boot_(); });
  EXPECT_GE(waited, Mideai::CAPABILITIES_WAIT_MS);
  EXPECT_LT(waited, Mideai::CAPABILITIES_WAIT_MS + 100);
  EXPECT_FALSE(this->hub_.link().started());
  EXPECT_TRUE(self_clean.is_internal());
  EXPECT_TRUE(filter_reset.is_internal());
  EXPECT_NE(log.find("2 of 2 entities hidden: the unit does not offer them (capabilities not known)"),
            std::string::npos)
      << log;
}

// Without start_on_boot the boot does not wait: the capabilities cannot come, so the buttons are hidden.
TEST_F(MideaiFilterResetTest, NoWaitWithoutStartOnBoot) {
  this->hub_.set_start_on_boot(false);
  MideaiButton self_clean;
  this->add_button_(self_clean, ButtonType::BUTTON_TYPE_SELF_CLEAN);
  this->setup_();
  EXPECT_TRUE(this->can_proceed_());
  EXPECT_TRUE(self_clean.is_internal());
}

// With no entity to decide, the boot does not wait, and nothing is logged or shown in the settings.
TEST_F(MideaiFilterResetTest, NoWaitWithoutConditions) {
  this->setup_();
  const std::string log = captured_log([&] { EXPECT_TRUE(this->can_proceed_()); });
  EXPECT_EQ(log.find("hidden"), std::string::npos) << log;
  EXPECT_EQ(captured_log([&] { this->hub_.dump_config(); }).find("hidden"), std::string::npos);
}

// The filter reset is set state as the unit reported it, with byte 10 bit 7, and goes ahead of polling.
TEST_F(MideaiFilterResetTest, ResetSendsSetState) {
  this->hub_.set_start_on_boot(false);
  this->setup_();
  this->run_for_(10, filter_reminder_capabilities());
  ASSERT_TRUE(this->hub_.link().capabilities().filter_reminder());
  this->run_for_(10, from_hex(STATE_HEAT_22));
  ASSERT_TRUE(this->hub_.link().state_known());
  const std::string log = captured_log([&] { EXPECT_TRUE(this->hub_.reset_filter()); });
  EXPECT_NE(log.find("Resetting the filter reminder"), std::string::npos) << log;
  this->start_();
  this->run_for_(2000);
  // Sent with every attempt: the mock unit does not answer
  const auto sent = this->set_states_();
  ASSERT_EQ(sent.size(), 3u);
  mideai_protocol::SetStateCommand expected = mideai_protocol::SetStateCommand::from_state(this->hub_.link().state());
  expected.filter_reset = true;
  const mideai_protocol::Frame frame = expected.to_frame(0);
  const std::vector<uint8_t> body(frame.data.begin() + 10, frame.data.begin() + frame.size - 2);
  for (const auto &payload : sent) {
    // The same but for the message id
    ASSERT_GE(payload.size(), body.size());
    EXPECT_TRUE(std::equal(body.begin(), body.end() - 1, payload.begin()));
    EXPECT_TRUE(payload[10] & 0x80);
    EXPECT_TRUE(payload[1] & 0x01);  // still on, as reported
  }
}

// The button resets the filter.
TEST_F(MideaiFilterResetTest, ButtonResetsTheFilter) {
  this->hub_.set_start_on_boot(false);
  this->setup_();
  this->run_for_(10, filter_reminder_capabilities());
  this->run_for_(10, from_hex(STATE_HEAT_22));
  MideaiButton button;
  this->add_button_(button, ButtonType::BUTTON_TYPE_FILTER_RESET);
  button.press();
  this->start_();
  this->run_for_(2000);
  const auto sent = this->set_states_();
  ASSERT_FALSE(sent.empty());
  EXPECT_TRUE(sent[0][10] & 0x80);
}

// Without a filter reminder in the capabilities, or before the state is known, nothing is sent.
TEST_F(MideaiFilterResetTest, NotSentWithoutTheCapabilityOrTheState) {
  this->hub_.set_start_on_boot(false);
  this->setup_();
  std::string log = captured_log([&] { EXPECT_FALSE(this->hub_.reset_filter()); });
  EXPECT_NE(log.find("Filter not reset: the unit does not list a filter reminder"), std::string::npos) << log;
  this->run_for_(10, filter_reminder_capabilities());
  log = captured_log([&] { EXPECT_FALSE(this->hub_.reset_filter()); });
  EXPECT_NE(log.find("Filter not reset: the unit's state is not known yet"), std::string::npos) << log;
  this->start_();
  this->run_for_(2000);
  EXPECT_TRUE(this->set_states_().empty());
}

// With the queue full, nothing is sent, and the hub says so.
TEST_F(MideaiFilterResetTest, FullQueue) {
  this->hub_.set_start_on_boot(false);
  this->setup_();
  this->run_for_(10, filter_reminder_capabilities());
  this->run_for_(10, from_hex(STATE_HEAT_22));
  for (size_t i = 0; i < mideai_link::REQUEST_QUEUE_SIZE; i++)
    EXPECT_TRUE(this->hub_.reset_filter());
  const std::string log = captured_log([&] { EXPECT_FALSE(this->hub_.reset_filter()); });
  EXPECT_NE(log.find("Filter not reset: the request queue is full"), std::string::npos) << log;
}

}  // namespace esphome::mideai::testing
