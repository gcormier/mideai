// Self clean: the hub starts it with set properties, the button calls the hub, the hub polls the properties the
// binary sensors ask for, and the self clean binary sensor shows the unit's answer.

#include "common.h"

#include <string>

#include "esphome/components/mideai_binary_sensors/mideai_binary_sensors.h"
#include "esphome/components/mideai_buttons/mideai_button.h"
#include "esphome/components/mideai_protocol/command.h"

namespace esphome::mideai::testing {

using ::testing::NiceMock;
using mideai_binary_sensors::BinarySensorType;
using mideai_binary_sensors::MideaiBinarySensors;
using mideai_buttons::ButtonType;
using mideai_buttons::MideaiButton;
using mideai_protocol::PropertyId;

// The set properties body that starts self clean: b0, one entry, id 0x0039, length 1, value 1
static const std::vector<uint8_t> START_SELF_CLEAN = {0xB0, 0x01, 0x39, 0x00, 0x01, 0x01};
// The unit's properties answer: self clean running (b1, one entry, id 0x0039, result 0, length 1, value 1)
static std::vector<uint8_t> self_clean_answer(uint8_t value) {
  std::vector<uint8_t> payload = {0xB1, 0x01, 0x39, 0x00, 0x00, 0x01, value, 0x00};
  payload.push_back(mideai_protocol::crc8(payload.data(), payload.size()));
  return bytes_of(mideai_protocol::build_frame(mideai_protocol::DeviceType::DEVICE_TYPE_AIR_CONDITIONER,
                                               mideai_protocol::FrameType::FRAME_TYPE_QUERY, payload.data(),
                                               payload.size()));
}

class MideaiSelfCleanTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->hub_.set_start_on_boot(false);
  }

  void setup_() {
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.setup();
  }
  void start_() {
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.start();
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
  // Whether a frame with this body (from byte 10) was written
  bool sent_(const std::vector<uint8_t> &body) const {
    const std::vector<uint8_t> &w = this->uart_.written;
    for (size_t i = 0; i + 10 + body.size() <= w.size(); i++) {
      if (w[i] == 0xAA && std::equal(body.begin(), body.end(), w.begin() + i + 10))
        return true;
    }
    return false;
  }

  uint32_t now_{5000};
  NiceMock<MockUARTComponent> uart_;
  Mideai hub_;
};

// Self clean is set properties with 0x0039 = 1, a request that goes ahead of polling, sent once the unit's
// capabilities list it: authors_first_dimstal_unit's second page has 0x0039 = 1.
TEST_F(MideaiSelfCleanTest, StartSendsSetProperties) {
  this->setup_();
  this->run_for_(10, from_hex(CAPABILITIES_2));
  ASSERT_TRUE(this->hub_.link().capabilities().self_clean);
  const std::string log = captured_log([&] { EXPECT_TRUE(this->hub_.start_self_clean()); });
  EXPECT_NE(log.find("Starting self clean"), std::string::npos) << log;
  this->start_();
  this->run_for_(2000);
  EXPECT_TRUE(this->sent_(START_SELF_CLEAN));
}

// Without self clean in the capabilities, or before they are known, nothing is sent.
TEST_F(MideaiSelfCleanTest, WithoutTheCapabilityNothingIsSent) {
  this->setup_();
  std::string log = captured_log([&] { EXPECT_FALSE(this->hub_.start_self_clean()); });
  EXPECT_NE(log.find("Self clean not started: the unit does not list it"), std::string::npos) << log;
  // The first page has no 0x0039
  this->run_for_(10, from_hex(CAPABILITIES));
  log = captured_log([&] { EXPECT_FALSE(this->hub_.start_self_clean()); });
  EXPECT_NE(log.find("does not list it"), std::string::npos) << log;
  this->start_();
  this->run_for_(2000);
  EXPECT_FALSE(this->sent_(START_SELF_CLEAN));
}

// With the queue full, nothing is sent, and the hub says so.
TEST_F(MideaiSelfCleanTest, FullQueue) {
  this->setup_();
  this->run_for_(10, from_hex(CAPABILITIES_2));
  for (size_t i = 0; i < mideai_link::REQUEST_QUEUE_SIZE; i++)
    EXPECT_TRUE(this->hub_.start_self_clean());
  const std::string log = captured_log([&] { EXPECT_FALSE(this->hub_.start_self_clean()); });
  EXPECT_NE(log.find("Self clean not started: the request queue is full"), std::string::npos) << log;
}

// The button starts self clean.
TEST_F(MideaiSelfCleanTest, ButtonStartsSelfClean) {
  this->setup_();
  this->run_for_(10, from_hex(CAPABILITIES_2));
  MideaiButton button;
  button.set_parent(&this->hub_);
  button.set_type(ButtonType::BUTTON_TYPE_SELF_CLEAN);
  button.press();
  this->start_();
  this->run_for_(2000);
  EXPECT_TRUE(this->sent_(START_SELF_CLEAN));
}

// A button of no known type sends nothing and says so.
TEST_F(MideaiSelfCleanTest, UnknownButtonSendsNothing) {
  this->setup_();
  this->run_for_(10, from_hex(CAPABILITIES_2));
  MideaiButton button;
  button.set_parent(&this->hub_);
  const std::string log = captured_log([&] { button.press(); });
  EXPECT_NE(log.find("Button of unknown type"), std::string::npos) << log;
  this->start_();
  this->run_for_(2000);
  EXPECT_FALSE(this->sent_(START_SELF_CLEAN));
}

// A property asked for twice is polled once, and the settings show it.
TEST_F(MideaiSelfCleanTest, PropertiesArePolledOnce) {
  this->hub_.add_poll_property(PropertyId::PROPERTY_ID_SELF_CLEAN);
  this->hub_.add_poll_property(PropertyId::PROPERTY_ID_SELF_CLEAN);
  this->setup_();
  EXPECT_EQ(this->hub_.link().config().poll_properties.count, 1u);
  const std::string log = captured_log([&] { this->hub_.dump_config(); });
  EXPECT_NE(log.find("Properties polled: 1"), std::string::npos) << log;
}

// Different properties go into the one query, in the order asked for.
TEST_F(MideaiSelfCleanTest, DifferentPropertiesAreAllPolled) {
  this->hub_.add_poll_property(PropertyId::PROPERTY_ID_SELF_CLEAN);
  this->hub_.add_poll_property(PropertyId::PROPERTY_ID_BREEZELESS);
  this->hub_.add_poll_property(PropertyId::PROPERTY_ID_BREEZELESS);
  this->setup_();
  const mideai_protocol::GetPropertiesCommand &properties = this->hub_.link().config().poll_properties;
  ASSERT_EQ(properties.count, 2u);
  EXPECT_EQ(properties.properties[0], PropertyId::PROPERTY_ID_SELF_CLEAN);
  EXPECT_EQ(properties.properties[1], PropertyId::PROPERTY_ID_BREEZELESS);
}

// A properties query the unit never answers is logged as a group is: each give-up at debug, the drop once.
TEST_F(MideaiSelfCleanTest, DeadPropertiesAreLoggedOnce) {
  this->hub_.set_num_attempts(1);
  this->hub_.set_update_interval(600000);
  this->hub_.add_poll_property(PropertyId::PROPERTY_ID_SELF_CLEAN);
  this->setup_();
  const std::string log = captured_log([&] {
    this->start_();
    this->run_for_(200000);
  });
  EXPECT_TRUE(this->hub_.link().properties_dead());
  EXPECT_EQ(count_of(log, "Properties: no answer after 1 attempts"), 3u) << log;
  EXPECT_EQ(count_of(log, "Properties: not answered, no longer asked for"), 1u) << log;
}

// The self clean binary sensor makes the hub poll self clean and shows the unit's answer.
TEST_F(MideaiSelfCleanTest, BinarySensorShowsTheAnswer) {
  MideaiBinarySensors binary_sensors;
  binary_sensor::BinarySensor self_clean;
  binary_sensors.set_parent(&this->hub_);
  binary_sensors.set_binary_sensor(BinarySensorType::BINARY_SENSOR_TYPE_SELF_CLEAN, &self_clean);
  this->setup_();
  binary_sensors.setup();
  EXPECT_EQ(this->hub_.link().config().poll_properties.count, 1u);
  this->run_for_(10, from_hex(STATE_HEAT_22));
  EXPECT_FALSE(self_clean.has_state());
  this->run_for_(10, self_clean_answer(1));
  ASSERT_TRUE(self_clean.has_state());
  EXPECT_TRUE(self_clean.state);
  this->run_for_(10, self_clean_answer(0));
  EXPECT_FALSE(self_clean.state);
}

}  // namespace esphome::mideai::testing
