// The binary sensors: each is published when a response that carries its flag comes in, and one that needs a
// group of data makes the hub ask for it. The mapping itself is tested in binary_sensor_mapping_test.cpp.

#include "common.h"

#include <string>

#include "esphome/components/mideai_binary_sensors/mideai_binary_sensors.h"

namespace esphome::mideai_binary_sensors::testing {

using mideai::testing::bytes_of;
using mideai::testing::captured_log;
using mideai::testing::from_hex;
using mideai::testing::MockUARTComponent;
using mideai::testing::STATE_HEAT_22;
using mideai_protocol::DeviceType;
using mideai_protocol::FrameType;
using ::testing::NiceMock;

// msmart-ng's made-up group 1 (compressor at 28 Hz) and group 2 (water pump running) payloads, and a group 5
// payload of a unit defrosting (https://github.com/mill1000/midea-msmart/issues/248#issue-4000765033)
static constexpr const char *GROUP_1_RUNNING = "c10000411c1d0001e800472666582d0000000000";
static constexpr const char *GROUP_1_STOPPED = "c100004100000000000047266658000000000000";
static constexpr const char *GROUP_2_PUMP = "c100004234350000100000000000000000000000";
static constexpr const char *GROUP_5_DEFROSTING = "c12101451e4f2b5e003c01000000692900cf7e0001";

// A frame from the unit for `payload` (without its CRC-8)
static std::vector<uint8_t> frame_for(const char *payload_hex) {
  std::vector<uint8_t> payload = from_hex(payload_hex);
  payload.push_back(mideai_protocol::crc8(payload.data(), payload.size()));
  return bytes_of(mideai_protocol::build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, FrameType::FRAME_TYPE_QUERY,
                                               payload.data(), payload.size()));
}

// STATE_HEAT_22 with byte `index` of its payload set to `value`, CRC-8 and checksum made again
static std::vector<uint8_t> state_with(std::initializer_list<std::pair<size_t, uint8_t>> changes) {
  std::vector<uint8_t> frame = from_hex(STATE_HEAT_22);
  for (const auto &[index, value] : changes)
    frame[10 + index] = value;
  frame[frame.size() - 2] = mideai_protocol::crc8(&frame[10], frame.size() - 12);
  frame[frame.size() - 1] = mideai_protocol::frame_checksum(&frame[1], frame.size() - 2);
  return frame;
}

class MideaiBinarySensorsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->hub_.set_start_on_boot(false);
    this->binary_sensors_.set_parent(&this->hub_);
  }

  // As the generated code: the binary sensors are set before any setup
  void setup_() {
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.setup();
    this->binary_sensors_.setup();
  }

  void unit_sends_(const std::vector<uint8_t> &bytes) {
    this->uart_.rx.insert(this->uart_.rx.end(), bytes.begin(), bytes.end());
    this->now_ += 10;
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.loop();
  }

  // Starts the link and runs the loop for `ms`, with no answers from the unit.
  void run_for_(uint32_t ms) {
    {
      LoopBlockingGuard clock{nullptr, nullptr, this->now_};
      this->hub_.start();
    }
    for (uint32_t end = this->now_ + ms; this->now_ < end;) {
      this->now_ += 10;
      LoopBlockingGuard clock{nullptr, nullptr, this->now_};
      this->hub_.loop();
    }
  }

  // Whether a group query for `group` went out
  bool group_asked_for_(uint8_t group) const {
    const std::vector<uint8_t> &w = this->uart_.written;
    for (size_t i = 0; i + 13 < w.size(); i++) {
      if (w[i] == 0xAA && w[i + 9] == 0x03 && w[i + 10] == 0x41 && w[i + 11] == 0x21 && w[i + 12] == 0x01 &&
          w[i + 13] == (0x40 | group))
        return true;
    }
    return false;
  }

  void set_(BinarySensorType type, binary_sensor::BinarySensor &binary_sensor) {
    this->binary_sensors_.set_binary_sensor(type, &binary_sensor);
  }

  uint32_t now_{5000};
  NiceMock<MockUARTComponent> uart_;
  mideai::Mideai hub_;
  MideaiBinarySensors binary_sensors_;
  binary_sensor::BinarySensor error_;
  binary_sensor::BinarySensor filter_;
  binary_sensor::BinarySensor display_;
  binary_sensor::BinarySensor follow_me_;
  binary_sensor::BinarySensor compressor_;
  binary_sensor::BinarySensor pump_;
  binary_sensor::BinarySensor defrost_;
};

// The state's flags are published from the state: authors_first_dimstal_unit heating with follow me on, the
// display lit, no error and a clean filter; then the same state with an error, the filter alert and the display
// off.
TEST_F(MideaiBinarySensorsTest, StateFlags) {
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_ERROR, this->error_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_FILTER_ALERT, this->filter_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_DISPLAY, this->display_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_FOLLOW_ME, this->follow_me_);
  this->setup_();
  this->unit_sends_(from_hex(STATE_HEAT_22));
  ASSERT_TRUE(this->error_.has_state());
  EXPECT_FALSE(this->error_.state);
  ASSERT_TRUE(this->filter_.has_state());
  EXPECT_FALSE(this->filter_.state);
  ASSERT_TRUE(this->display_.has_state());
  EXPECT_TRUE(this->display_.state);
  ASSERT_TRUE(this->follow_me_.has_state());
  EXPECT_TRUE(this->follow_me_.state);

  // Byte 13: filter alert (0x20) with the target of 0x0a kept; byte 14: display off; byte 16: error 5
  this->unit_sends_(state_with({{13, 0x2a}, {14, 0x70}, {16, 0x05}}));
  EXPECT_TRUE(this->error_.state);
  EXPECT_TRUE(this->filter_.state);
  EXPECT_FALSE(this->display_.state);
  EXPECT_TRUE(this->follow_me_.state);
}

// A binary sensor is published again only when its flag changed: the state comes every second.
TEST_F(MideaiBinarySensorsTest, OnlyChangesArePublished) {
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_ERROR, this->error_);
  int published = 0;
  this->error_.add_on_state_callback([&](bool) { published++; });
  this->setup_();
  this->unit_sends_(from_hex(STATE_HEAT_22));
  this->unit_sends_(from_hex(STATE_HEAT_22));
  EXPECT_EQ(published, 1);
  this->unit_sends_(state_with({{16, 0x05}}));
  this->unit_sends_(state_with({{16, 0x05}}));
  EXPECT_EQ(published, 2);
}

// A group flag waits for its group: the state does not publish the default off.
TEST_F(MideaiBinarySensorsTest, GroupFlagsWaitForTheirGroup) {
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING, this->compressor_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_WATER_PUMP, this->pump_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_DEFROST, this->defrost_);
  this->setup_();
  this->unit_sends_(from_hex(STATE_HEAT_22));
  EXPECT_FALSE(this->compressor_.has_state());
  EXPECT_FALSE(this->pump_.has_state());
  EXPECT_FALSE(this->defrost_.has_state());

  this->unit_sends_(frame_for(GROUP_1_RUNNING));
  ASSERT_TRUE(this->compressor_.has_state());
  EXPECT_TRUE(this->compressor_.state);
  EXPECT_FALSE(this->pump_.has_state());
  this->unit_sends_(frame_for(GROUP_1_STOPPED));
  EXPECT_FALSE(this->compressor_.state);

  this->unit_sends_(frame_for(GROUP_2_PUMP));
  ASSERT_TRUE(this->pump_.has_state());
  EXPECT_TRUE(this->pump_.state);
  EXPECT_FALSE(this->defrost_.has_state());

  this->unit_sends_(frame_for(GROUP_5_DEFROSTING));
  ASSERT_TRUE(this->defrost_.has_state());
  EXPECT_TRUE(this->defrost_.state);
}

// A binary sensor that needs a group makes the hub ask for it; the state's add nothing. Nothing answers here, so
// each state poll takes its retries; a long update_interval leaves room for the group polls.
TEST_F(MideaiBinarySensorsTest, BinarySensorsAskForTheirGroups) {
  this->hub_.set_update_interval(60000);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_ERROR, this->error_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_COMPRESSOR_RUNNING, this->compressor_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_DEFROST, this->defrost_);
  this->setup_();
  this->unit_sends_(from_hex(STATE_HEAT_22));
  this->run_for_(20000);
  EXPECT_TRUE(this->group_asked_for_(1));
  EXPECT_TRUE(this->group_asked_for_(5));
  for (uint8_t group : {2, 3, 4, 7, 11})
    EXPECT_FALSE(this->group_asked_for_(group)) << int(group);
}

// A binary sensor set before the hub is known asks for no group, and does not crash.
TEST_F(MideaiBinarySensorsTest, NoParentNoGroup) {
  MideaiBinarySensors binary_sensors;
  binary_sensors.set_binary_sensor(BinarySensorType::BINARY_SENSOR_TYPE_DEFROST, &this->defrost_);
  this->setup_();
  EXPECT_EQ(this->hub_.link().config().poll_groups, 0u);
}

// A binary sensor type out of range is ignored.
TEST_F(MideaiBinarySensorsTest, UnknownTypeIgnored) {
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_COUNT, this->error_);
  this->setup_();
  this->unit_sends_(from_hex(STATE_HEAT_22));
  EXPECT_FALSE(this->error_.has_state());
}

// Wind on me and off me are hidden when the unit says it lacks them (midea-lan's person capabilities, D-023): a unit
// offering wind on me (0x0032 = 1) and reporting wind off me as absent (0x0033 = 0) keeps the first and loses the
// second. The other binary sensors have no capability and stay. The capabilities answer is synthetic, built as the
// units' pages are.
TEST_F(MideaiBinarySensorsTest, WindHiddenWhenLacking) {
  binary_sensor::BinarySensor on_me, off_me;
  this->hub_.set_start_on_boot(true);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_ERROR, this->error_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME, on_me);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME, off_me);
  this->setup_();
  std::vector<uint8_t> payload = {0xB5, 0x02, 0x32, 0x00, 0x01, 0x01, 0x33, 0x00, 0x01, 0x00, 0x00, 0x00};
  payload.push_back(mideai_protocol::crc8(payload.data(), payload.size()));
  this->unit_sends_(bytes_of(mideai_protocol::build_frame(
      DeviceType::DEVICE_TYPE_AIR_CONDITIONER, FrameType::FRAME_TYPE_QUERY, payload.data(), payload.size())));
  for (int i = 0; i < 6000; i++) {
    this->now_ += 10;
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    if (this->hub_.can_proceed())
      break;
    this->hub_.loop();
  }
  ASSERT_TRUE(this->hub_.link().started());
  EXPECT_FALSE(this->error_.is_internal());
  EXPECT_FALSE(on_me.is_internal());
  EXPECT_TRUE(off_me.is_internal());
  // Both properties were set for polling; the link asks only for the one offered (link tests)
  EXPECT_EQ(this->hub_.link().config().poll_properties.count, 2);
}

// Without the capabilities (start_on_boot: false) both are shown, as every entity (D-023).
TEST_F(MideaiBinarySensorsTest, WindShownWithoutCapabilities) {
  binary_sensor::BinarySensor on_me, off_me;
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_ERROR, this->error_);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_WIND_ON_ME, on_me);
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_WIND_OFF_ME, off_me);
  this->setup_();
  LoopBlockingGuard clock{nullptr, nullptr, this->now_};
  EXPECT_TRUE(this->hub_.can_proceed());
  EXPECT_FALSE(this->error_.is_internal());
  EXPECT_FALSE(on_me.is_internal());
  EXPECT_FALSE(off_me.is_internal());
}

TEST_F(MideaiBinarySensorsTest, DumpConfig) {
  this->set_(BinarySensorType::BINARY_SENSOR_TYPE_ERROR, this->error_);
  const std::string log = captured_log([&] { this->binary_sensors_.dump_config(); });
  EXPECT_NE(log.find("Midea binary sensors:"), std::string::npos) << log;
}

}  // namespace esphome::mideai_binary_sensors::testing
