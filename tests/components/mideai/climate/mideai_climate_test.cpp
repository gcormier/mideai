// The climate entity: it shows what the unit reports and turns climate calls into set state requests, through
// the hub (D-006, D-020). The mapping itself is tested in climate_mapping_test.cpp.

#include "../common.h"

#include <algorithm>
#include <cstring>
#include <string>

#include "esphome/components/mideai/climate/climate_mapping.h"
#include "esphome/components/mideai/climate/mideai_climate.h"

namespace esphome::mideai::testing {

using namespace climate;
using ::testing::NiceMock;
using namespace mideai_protocol;

class MideaiClimateTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    // Only listen: the tests start the link when they want frames out
    this->hub_.set_start_on_boot(false);
    this->climate_.set_parent(&this->hub_);
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.setup();
    this->climate_.setup();
  }

  // The unit sends `hex`; the hub reads it on its next loop.
  void unit_sends_(const char *hex) {
    std::vector<uint8_t> bytes = from_hex(hex);
    this->uart_.rx.insert(this->uart_.rx.end(), bytes.begin(), bytes.end());
    this->now_ += 10;
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.loop();
  }

  void capabilities_() {
    this->unit_sends_(CAPABILITIES);
    this->unit_sends_(CAPABILITIES_2);
  }

  // Starts the link; the first frame out is the first request made.
  std::vector<uint8_t> first_frame_out_() {
    this->now_ += 10;
    {
      LoopBlockingGuard clock{nullptr, nullptr, this->now_};
      this->hub_.start();
    }
    std::vector<uint8_t> &w = this->uart_.written;
    if (w.size() < 2 || w.size() < size_t(w[1]) + 1) {
      ADD_FAILURE() << "no frame sent";
      return {};
    }
    return std::vector<uint8_t>(w.begin(), w.begin() + w[1] + 1);
  }

  // The set state frame for `change` from the unit's last state, with the message id of `sent`.
  std::vector<uint8_t> expected_(const Change &change, const std::vector<uint8_t> &sent) {
    if (sent.size() < 3)
      return {};
    return bytes_of(to_command(this->hub_.link().state(), change).to_frame(sent[sent.size() - 3]));
  }

  uint32_t now_{5000};
  NiceMock<MockUARTComponent> uart_;
  Mideai hub_;
  MideaiClimate climate_;
};

// What the unit reports

TEST_F(MideaiClimateTest, StateIsShown) {
  this->unit_sends_(STATE_HEAT_22);
  EXPECT_EQ(this->climate_.mode, CLIMATE_MODE_HEAT);
  EXPECT_FLOAT_EQ(this->climate_.target_temperature, 22.0f);
  EXPECT_FLOAT_EQ(this->climate_.current_temperature, 22.0f);
  ASSERT_TRUE(this->climate_.fan_mode.has_value());
  EXPECT_EQ(*this->climate_.fan_mode, CLIMATE_FAN_AUTO);
  EXPECT_EQ(this->climate_.swing_mode, CLIMATE_SWING_OFF);
  ASSERT_TRUE(this->climate_.preset.has_value());
  EXPECT_EQ(*this->climate_.preset, CLIMATE_PRESET_NONE);
}

TEST_F(MideaiClimateTest, PowerOffIsShownAsOff) {
  this->unit_sends_(STATE_HEAT_22);
  this->unit_sends_(STATE_OFF);
  EXPECT_EQ(this->climate_.mode, CLIMATE_MODE_OFF);
}

// Traits

// Before the capabilities arrive the entity offers what the YAML lists, and fan auto, low, medium, high.
TEST_F(MideaiClimateTest, TraitsBeforeTheCapabilities) {
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  ClimateTraits traits = this->climate_.get_traits();
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_HEAT));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_OFF));
  EXPECT_FALSE(traits.supports_mode(CLIMATE_MODE_COOL));
  EXPECT_TRUE(traits.supports_fan_mode(CLIMATE_FAN_MEDIUM));
  EXPECT_TRUE(traits.has_feature_flags(CLIMATE_SUPPORTS_CURRENT_TEMPERATURE));
}

TEST_F(MideaiClimateTest, AutoconfAddsTheCapabilities) {
  this->capabilities_();
  ClimateTraits traits = this->climate_.get_traits();
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_COOL));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_HEAT));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_OFF));
}

TEST_F(MideaiClimateTest, WithoutAutoconfTheCapabilitiesAreNotUsed) {
  this->climate_.set_autoconf(false);
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  this->capabilities_();
  EXPECT_FALSE(this->climate_.get_traits().supports_mode(CLIMATE_MODE_COOL));
}

// Climate calls

TEST_F(MideaiClimateTest, TargetTemperatureIsSent) {
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_target_temperature(23.5f).perform();
  std::vector<uint8_t> sent = this->first_frame_out_();
  Change change;
  change.target_temperature = 23.5f;
  EXPECT_EQ(sent, this->expected_(change, sent));
}

TEST_F(MideaiClimateTest, ModeOffIsSent) {
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_mode(CLIMATE_MODE_OFF).perform();
  std::vector<uint8_t> sent = this->first_frame_out_();
  Change change;
  change.mode = CLIMATE_MODE_OFF;
  EXPECT_EQ(sent, this->expected_(change, sent));
}

TEST_F(MideaiClimateTest, CustomFanModeIsSent) {
  this->climate_.set_supported_custom_fan_modes({"SILENT", "TURBO"});
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_fan_mode("SILENT").perform();
  std::vector<uint8_t> sent = this->first_frame_out_();
  Change change;
  change.custom_fan_mode = FAN_MODE_SILENT;
  EXPECT_EQ(sent, this->expected_(change, sent));
}

TEST_F(MideaiClimateTest, BeeperIsSent) {
  this->climate_.set_beeper(true);
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_target_temperature(21.0f).perform();
  std::vector<uint8_t> sent = this->first_frame_out_();
  Change change;
  change.target_temperature = 21.0f;
  change.beeper = true;
  EXPECT_EQ(sent, this->expected_(change, sent));
}

// The unit's answer to set state is a state frame: the entity shows it as any other.
TEST_F(MideaiClimateTest, AnswerToSetStateIsShown) {
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_mode(CLIMATE_MODE_OFF).perform();
  this->first_frame_out_();
  this->unit_sends_(STATE_OFF);
  EXPECT_EQ(this->climate_.mode, CLIMATE_MODE_OFF);
}

// Before the unit has reported its state there is nothing to build set state from: nothing is sent, so the
// unit is not switched off.
TEST_F(MideaiClimateTest, NothingIsSentBeforeTheState) {
  this->climate_.make_call().set_target_temperature(23.5f).perform();
  const std::vector<uint8_t> sent = this->first_frame_out_();
  ASSERT_GE(sent.size(), 11u);
  EXPECT_NE(sent[10], 0x40);  // the start-up, not set state
}

// STATE_HEAT_22 with payload byte `index` set to `value`, CRC-8 and checksum recomputed.
static std::vector<uint8_t> state_with(size_t index, uint8_t value) {
  std::vector<uint8_t> frame = from_hex(STATE_HEAT_22);
  frame[10 + index] = value;
  frame[frame.size() - 2] = crc8(frame.data() + 10, frame.size() - 12);
  frame[frame.size() - 1] = frame_checksum(frame.data() + 1, frame.size() - 2);
  return frame;
}

static std::string hex_of(const std::vector<uint8_t> &bytes) {
  static const char *const DIGITS = "0123456789abcdef";
  std::string hex;
  for (uint8_t b : bytes) {
    hex += DIGITS[b >> 4];
    hex += DIGITS[b & 0x0F];
  }
  return hex;
}

// A custom fan speed and a custom preset are shown as such.
TEST_F(MideaiClimateTest, CustomFanModeAndPresetAreShown) {
  this->climate_.set_supported_custom_fan_modes({"SILENT", "TURBO"});
  this->climate_.set_supported_custom_presets({"FREEZE_PROTECTION"});
  this->unit_sends_(hex_of(state_with(3, FAN_SPEED_TURBO)).c_str());
  EXPECT_STREQ(this->climate_.get_custom_fan_mode().c_str(), FAN_MODE_TURBO);
  this->unit_sends_(hex_of(state_with(21, 0x80)).c_str());
  EXPECT_STREQ(this->climate_.get_custom_preset().c_str(), PRESET_FREEZE_PROTECTION);
}

// Freeze protection is added once, however often the capabilities come, beside the presets from the YAML.
TEST_F(MideaiClimateTest, FreezeProtectionIsAddedOnce) {
  this->climate_.set_autoconf(true);
  this->climate_.set_supported_custom_presets({"OTHER"});
  this->capabilities_();
  this->capabilities_();
  const auto &presets = this->climate_.get_traits().get_supported_custom_presets();
  EXPECT_EQ(std::count_if(presets.begin(), presets.end(),
                          [](const char *p) { return std::strcmp(p, PRESET_FREEZE_PROTECTION) == 0; }),
            1);
  EXPECT_EQ(presets.size(), 2u);
}

// Other responses do not touch the entity.
TEST_F(MideaiClimateTest, OtherResponsesAreIgnored) {
  int published = 0;
  this->climate_.add_on_state_callback([&](climate::Climate &) { published++; });
  this->unit_sends_("aa20ac00000000000203c121014700fd04010600780100000000000000002eb79f");
  EXPECT_EQ(published, 0);
}

TEST_F(MideaiClimateTest, CustomPresetIsSent) {
  this->climate_.set_supported_custom_presets({"FREEZE_PROTECTION"});
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_preset("FREEZE_PROTECTION").perform();
  std::vector<uint8_t> sent = this->first_frame_out_();
  Change change;
  change.custom_preset = PRESET_FREEZE_PROTECTION;
  EXPECT_EQ(sent, this->expected_(change, sent));
}

// When the request queue is full, the change is dropped with a warning.
TEST_F(MideaiClimateTest, FullQueueDropsTheChange) {
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  this->unit_sends_(STATE_HEAT_22);
  const std::string log = captured_log([&] {
    for (int i = 0; i < 20; i++)
      this->climate_.make_call().set_target_temperature(20.0f + i * 0.5f).perform();
  });
  EXPECT_NE(log.find("Request queue full"), std::string::npos) << log;
}

TEST_F(MideaiClimateTest, DumpConfig) {
  this->climate_.set_beeper(true);
  this->climate_.set_autoconf(false);
  std::string log = captured_log([&] { this->climate_.dump_config(); });
  EXPECT_NE(log.find("Beeper: YES"), std::string::npos) << log;
  EXPECT_NE(log.find("Autoconf: NO"), std::string::npos) << log;
  this->climate_.set_beeper(false);
  this->climate_.set_autoconf(true);
  log = captured_log([&] { this->climate_.dump_config(); });
  EXPECT_NE(log.find("Beeper: NO"), std::string::npos) << log;
  EXPECT_NE(log.find("Autoconf: YES"), std::string::npos) << log;
}

class MideaiClimateExternalSensorTest : public MideaiClimateTest {
 protected:
  void SetUp() override {
    this->climate_.set_external_sensor(&this->sensor_);
    MideaiClimateTest::SetUp();
  }
  sensor::Sensor sensor_;
};

// The external sensor drives follow me: enabled from setup, its values are the temperature.
TEST_F(MideaiClimateExternalSensorTest, SensorDrivesFollowMe) {
  EXPECT_FALSE(this->hub_.link().follow_me_wanted());  // no value yet
  this->sensor_.publish_state(20.5f);
  EXPECT_TRUE(this->hub_.link().follow_me_wanted());
  this->sensor_.publish_state(NAN);
  EXPECT_FALSE(this->hub_.link().follow_me_wanted());
}

// A change of mode carries the follow me flag.
TEST_F(MideaiClimateExternalSensorTest, ChangesCarryFollowMe) {
  this->sensor_.publish_state(20.5f);
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_mode(CLIMATE_MODE_COOL).perform();
  const std::vector<uint8_t> sent = this->first_frame_out_();
  ASSERT_GE(sent.size(), 19u);
  EXPECT_EQ(sent[10], 0x40);
  EXPECT_TRUE(sent[18] & 0x80);
}

class MideaiClimateSensorFirstTest : public MideaiClimateTest {
 protected:
  void SetUp() override {
    this->sensor_.publish_state(19.0f);
    this->climate_.set_external_sensor(&this->sensor_);
    MideaiClimateTest::SetUp();
  }
  sensor::Sensor sensor_;
};

// A sensor that already has a value at setup is used at once.
TEST_F(MideaiClimateSensorFirstTest, ValueAtSetupIsUsed) { EXPECT_TRUE(this->hub_.link().follow_me_wanted()); }

}  // namespace esphome::mideai::testing
