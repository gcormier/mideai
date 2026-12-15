// The louver selects: set properties out, the reported position in, shown by the unit's capabilities or the YAML
// (supported_selects). After maiksprenger/mideai#5 by Greg Cormier.

#include "common.h"

#include <string>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_selects/mideai_select.h"

namespace esphome::mideai::testing {

using ::testing::NiceMock;
using mideai_protocol::Capabilities;
using mideai_protocol::PropertyId;
using mideai_protocol::State;
using mideai_selects::LOUVER_ANGLES;
using mideai_selects::LouverAxis;
using mideai_selects::MideaiLouverSelect;
using mideai_selects::NO_LOUVER_POSITION;

static const char *const VERTICAL_OPTIONS[] = {"Up", "Up middle", "Middle", "Down middle", "Down"};
static const char *const HORIZONTAL_OPTIONS[] = {"Left", "Left middle", "Middle", "Right middle", "Right"};

// msmart-ng's test_properties_ack: the answer to set properties of a unit that took the horizontal angle (50) and
// refused the vertical one (result 0x11, value 0). https://github.com/mill1000/midea-msmart/issues/97
static constexpr const char *ACK_HORIZONTAL_50 = "aa18ac00000000000302b0020a0000013209001101000089a4";

// The body of a set properties frame: from b0 to before the message id, CRC-8 and checksum
static std::vector<uint8_t> body_of(const std::vector<uint8_t> &frame) {
  return std::vector<uint8_t>(frame.begin() + 10, frame.end() - 3);
}
static bool is_set_properties(const std::vector<uint8_t> &frame) {
  return frame.size() > 11 && frame[9] == 0x02 && frame[10] == 0xB0;
}

class MideaiSelectsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->vertical_.traits.set_options_static(VERTICAL_OPTIONS, 5);
    this->vertical_.set_parent(&this->hub_);
    this->vertical_.set_axis(LouverAxis::LOUVER_AXIS_VERTICAL);
    this->horizontal_.traits.set_options_static(HORIZONTAL_OPTIONS, 5);
    this->horizontal_.set_parent(&this->hub_);
    this->horizontal_.set_axis(LouverAxis::LOUVER_AXIS_HORIZONTAL);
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
  // Without start_on_boot: the link only listens
  void listening_() {
    this->hub_.set_start_on_boot(false);
    this->vertical_.attach(false);
    this->horizontal_.attach(false);
    this->setup_();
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

  uint32_t now_{5000};
  NiceMock<MockUARTComponent> uart_;
  Mideai hub_;
  MideaiLouverSelect vertical_;
  MideaiLouverSelect horizontal_;
};

// The nearest position to what the unit reports; 0 is none. Halfway between two goes to the first.
TEST(LouverMappingTest, PositionNearestTheAngle) {
  EXPECT_EQ(mideai_selects::louver_position(0), NO_LOUVER_POSITION);
  EXPECT_EQ(mideai_selects::louver_position(1), 0u);
  EXPECT_EQ(mideai_selects::louver_position(13), 0u);
  EXPECT_EQ(mideai_selects::louver_position(14), 1u);
  EXPECT_EQ(mideai_selects::louver_position(25), 1u);
  EXPECT_EQ(mideai_selects::louver_position(60), 2u);
  EXPECT_EQ(mideai_selects::louver_position(75), 3u);
  EXPECT_EQ(mideai_selects::louver_position(100), 4u);
  EXPECT_EQ(mideai_selects::louver_position(255), 4u);
  for (size_t i = 0; i < LOUVER_ANGLES.size(); i++)
    EXPECT_EQ(mideai_selects::louver_position(LOUVER_ANGLES[i]), i);
}

TEST(LouverMappingTest, ByAxis) {
  EXPECT_EQ(mideai_selects::louver_property(LouverAxis::LOUVER_AXIS_VERTICAL), PropertyId::PROPERTY_ID_SWING_UD_ANGLE);
  EXPECT_EQ(mideai_selects::louver_property(LouverAxis::LOUVER_AXIS_HORIZONTAL),
            PropertyId::PROPERTY_ID_SWING_LR_ANGLE);
  State state;
  state.swing_vertical_angle = 25;
  state.swing_horizontal_angle = 75;
  EXPECT_EQ(mideai_selects::louver_angle(LouverAxis::LOUVER_AXIS_VERTICAL, state), 25);
  EXPECT_EQ(mideai_selects::louver_angle(LouverAxis::LOUVER_AXIS_HORIZONTAL, state), 75);
}

// Shown by capability 0x0009 (vertical) and 0x000A (horizontal)
TEST(LouverMappingTest, SupportedByCapability) {
  Capabilities capabilities;
  EXPECT_FALSE(mideai_selects::louver_supported(LouverAxis::LOUVER_AXIS_VERTICAL, capabilities));
  EXPECT_FALSE(mideai_selects::louver_supported(LouverAxis::LOUVER_AXIS_HORIZONTAL, capabilities));
  capabilities.swing_vertical_angle = true;
  EXPECT_TRUE(mideai_selects::louver_supported(LouverAxis::LOUVER_AXIS_VERTICAL, capabilities));
  EXPECT_FALSE(mideai_selects::louver_supported(LouverAxis::LOUVER_AXIS_HORIZONTAL, capabilities));
  capabilities.swing_horizontal_angle = true;
  EXPECT_TRUE(mideai_selects::louver_supported(LouverAxis::LOUVER_AXIS_HORIZONTAL, capabilities));
}

// authors_first_dimstal_unit lists both louver positions: both selects are shown, and their properties polled.
TEST_F(MideaiSelectsTest, ShownAndPolledByTheCapabilities) {
  this->vertical_.attach(false);
  this->horizontal_.attach(false);
  this->setup_();
  this->run_for_(10, from_hex(CAPABILITIES));
  this->run_for_(10, from_hex(CAPABILITIES_2));
  this->boot_();
  ASSERT_TRUE(this->hub_.capabilities_used());
  EXPECT_FALSE(this->vertical_.is_internal());
  EXPECT_FALSE(this->horizontal_.is_internal());
  // The link asks for them with the other properties (link_properties_test.cpp)
  const mideai_protocol::GetPropertiesCommand &polled = this->hub_.link().config().poll_properties;
  ASSERT_EQ(polled.count, 2u);
  EXPECT_EQ(polled.properties[0], PropertyId::PROPERTY_ID_SWING_UD_ANGLE);
  EXPECT_EQ(polled.properties[1], PropertyId::PROPERTY_ID_SWING_LR_ANGLE);
}

// Capabilities not known: both are shown (D-023). With supported_selects: shown whatever they say.
TEST_F(MideaiSelectsTest, ShownWithoutCapabilitiesAndByTheYaml) {
  this->hub_.set_start_on_boot(false);
  this->vertical_.attach(true);
  this->horizontal_.attach(false);
  this->setup_();
  this->boot_();
  EXPECT_FALSE(this->vertical_.is_internal());
  EXPECT_FALSE(this->horizontal_.is_internal());
}

// The prompt tone off, then the angle, as dudanov/MideaUART#42 sends them; shown at once, as not every unit reports
// the position.
TEST_F(MideaiSelectsTest, PositionIsSentAndShown) {
  this->listening_();
  this->vertical_.make_call().set_option("Up middle").perform();
  this->horizontal_.make_call().set_option("Right").perform();
  EXPECT_EQ(this->vertical_.current_option(), "Up middle");
  EXPECT_EQ(this->horizontal_.current_option(), "Right");
  this->start_();
  this->run_for_(5000);
  std::vector<std::vector<uint8_t>> sent;
  for (const std::vector<uint8_t> &frame : this->written_()) {
    if (is_set_properties(frame))
      sent.push_back(body_of(frame));
  }
  ASSERT_GE(sent.size(), 2u);
  EXPECT_EQ(sent[0], from_hex("b0021a00010009000119"));
  EXPECT_EQ(sent.back(), from_hex("b0021a0001000a000164"));
}

// msmart-ng's answer: the horizontal louver moves to Middle; the vertical one, refused (0), stays as it was. The
// same again publishes nothing.
TEST_F(MideaiSelectsTest, ReportedPositionIsShown) {
  int published = 0;
  this->horizontal_.add_on_state_callback([&published](size_t) { published++; });
  this->listening_();
  this->vertical_.make_call().set_option("Down").perform();
  this->run_for_(10, from_hex(ACK_HORIZONTAL_50));
  EXPECT_EQ(this->horizontal_.current_option(), "Middle");
  EXPECT_EQ(this->vertical_.current_option(), "Down");
  this->run_for_(10, from_hex(ACK_HORIZONTAL_50));
  EXPECT_EQ(published, 1);
  // Not properties: nothing
  this->horizontal_.make_call().set_option("Left").perform();
  this->run_for_(10, from_hex(STATE_HEAT_22));
  EXPECT_EQ(this->horizontal_.current_option(), "Left");
}

TEST_F(MideaiSelectsTest, QueueFull) {
  this->listening_();
  const uint8_t frame[] = {0xAA, 0x0B, 0xAC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00};
  while (this->hub_.send_raw_frame(frame, sizeof(frame))) {
  }
  const std::string log = captured_log([&] { this->vertical_.make_call().set_option("Middle").perform(); });
  EXPECT_NE(log.find("Louver not moved: the request queue is full"), std::string::npos) << log;
  EXPECT_FALSE(this->vertical_.has_state());
}

}  // namespace esphome::mideai::testing
