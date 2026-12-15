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
    // Only listen: the tests start the link when they want frames out. The capabilities are not known at boot,
    // so the entity offers everything.
    this->hub_.set_start_on_boot(false);
    this->climate_.set_parent(&this->hub_);
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->hub_.setup();
    // As ESPHome's boot: the climate entity is set up once the hub lets the boot go on
    EXPECT_TRUE(this->hub_.can_proceed());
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

// Without start_on_boot (a developer's setting) the capabilities are not known at boot: the entity offers every
// mode, preset and swing mode the protocol can send, freeze protection, silent and turbo, and the full temperature
// range.
TEST_F(MideaiClimateTest, WithoutStartOnBootEverythingIsOffered) {
  ClimateTraits traits = this->climate_.get_traits();
  for (ClimateMode mode : {CLIMATE_MODE_OFF, CLIMATE_MODE_HEAT_COOL, CLIMATE_MODE_COOL, CLIMATE_MODE_HEAT,
                           CLIMATE_MODE_DRY, CLIMATE_MODE_FAN_ONLY})
    EXPECT_TRUE(traits.supports_mode(mode)) << mode;
  for (ClimatePreset preset : {CLIMATE_PRESET_NONE, CLIMATE_PRESET_ECO, CLIMATE_PRESET_BOOST, CLIMATE_PRESET_SLEEP})
    EXPECT_TRUE(traits.supports_preset(preset)) << preset;
  for (ClimateSwingMode swing :
       {CLIMATE_SWING_OFF, CLIMATE_SWING_VERTICAL, CLIMATE_SWING_HORIZONTAL, CLIMATE_SWING_BOTH})
    EXPECT_TRUE(traits.supports_swing_mode(swing)) << swing;
  EXPECT_TRUE(traits.supports_fan_mode(CLIMATE_FAN_MEDIUM));
  EXPECT_TRUE(traits.supports_custom_preset(PRESET_FREEZE_PROTECTION));
  EXPECT_TRUE(traits.supports_custom_fan_mode(FAN_MODE_SILENT));
  EXPECT_TRUE(traits.supports_custom_fan_mode(FAN_MODE_TURBO));
  EXPECT_TRUE(traits.has_feature_flags(CLIMATE_SUPPORTS_CURRENT_TEMPERATURE));
  EXPECT_FLOAT_EQ(traits.get_visual_min_temperature(), 16.0f);
  EXPECT_FLOAT_EQ(traits.get_visual_max_temperature(), 30.0f);
}

// Decided at boot: capabilities that come later change nothing until the next boot (D-023).
TEST_F(MideaiClimateTest, CapabilitiesAfterTheBootChangeNothing) {
  this->capabilities_();
  EXPECT_TRUE(this->climate_.get_traits().supports_mode(CLIMATE_MODE_FAN_ONLY));
  EXPECT_FALSE(this->hub_.capabilities_used());
}

// Without autoconf the entity offers what the YAML lists, and fan auto, low, medium, high.
TEST_F(MideaiClimateTest, WithoutAutoconfOnlyTheYaml) {
  this->climate_.set_autoconf(false);
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  this->capabilities_();
  ClimateTraits traits = this->climate_.get_traits();
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_HEAT));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_OFF));
  EXPECT_FALSE(traits.supports_mode(CLIMATE_MODE_COOL));
  EXPECT_TRUE(traits.get_supported_presets().empty());
  EXPECT_TRUE(traits.supports_fan_mode(CLIMATE_FAN_MEDIUM));
}

// Nothing listed and nothing added: no mode at all, not even off, and no preset or swing mode.
TEST_F(MideaiClimateTest, WithoutAutoconfAndModesNothingIsOffered) {
  this->climate_.set_autoconf(false);
  ClimateTraits traits = this->climate_.get_traits();
  EXPECT_TRUE(traits.get_supported_modes().empty());
  EXPECT_TRUE(traits.get_supported_swing_modes().empty());
  EXPECT_TRUE(traits.get_supported_presets().empty());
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

// The boot as ESPHome runs it, with start_on_boot (the default): the hub holds it until the start-up is done, the
// unit's capabilities arrive meanwhile, and only then is the climate entity set up. Its traits come from them.
class MideaiClimateBootTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->climate_.set_parent(&this->hub_);
  }

  // Boots with `frames` from the unit, which answers nothing else; how long the hub held the boot
  uint32_t boot_(std::initializer_list<const char *> frames) {
    for (const char *hex : frames) {
      std::vector<uint8_t> bytes = from_hex(hex);
      this->uart_.rx.insert(this->uart_.rx.end(), bytes.begin(), bytes.end());
    }
    const uint32_t start = this->now_;
    {
      LoopBlockingGuard clock{nullptr, nullptr, this->now_};
      this->hub_.setup();
    }
    for (;;) {
      LoopBlockingGuard clock{nullptr, nullptr, this->now_};
      if (this->hub_.can_proceed() || this->now_ - start > 60000)
        break;
      this->hub_.loop();
      this->now_ += 10;
    }
    LoopBlockingGuard clock{nullptr, nullptr, this->now_};
    this->climate_.setup();
    return this->now_ - start;
  }

  static size_t count_of(const ClimateCustomModes &modes, const char *name) {
    return std::count_if(modes.begin(), modes.end(), [name](const char *m) { return std::strcmp(m, name) == 0; });
  }
  size_t freeze_protections_() {
    return count_of(this->climate_.get_traits().get_supported_custom_presets(), PRESET_FREEZE_PROTECTION);
  }
  size_t fan_modes_(const char *name) {
    return count_of(this->climate_.get_traits().get_supported_custom_fan_modes(), name);
  }

  // Boots with a unit whose capabilities are one page with the one entry `id`, `value`; built as the units'
  // pages are
  void boot_with_capability_(uint16_t id, uint8_t value) {
    std::vector<uint8_t> payload = {
        0xB5, 0x01, static_cast<uint8_t>(id & 0xFF), static_cast<uint8_t>(id >> 8), 0x01, value, 0x00, 0x00};
    payload.push_back(crc8(payload.data(), payload.size()));
    const Frame frame = build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, FrameType::FRAME_TYPE_QUERY,
                                    payload.data(), payload.size());
    this->boot_({hex_of(bytes_of(frame)).c_str()});
  }

  uint32_t now_{5000};
  NiceMock<MockUARTComponent> uart_;
  Mideai hub_;
  MideaiClimate climate_;
};

// With no modes in the YAML, authors_first_dimstal_unit's capabilities give the modes, presets and swing modes it
// reports, fan only and sleep, which every unit has, freeze protection, and silent and turbo (custom fan
// speeds, 0x0210 is 1). A climate entity that heard of the
// capabilities only through the responses after its setup missed them all and offered no mode at all.
TEST_F(MideaiClimateBootTest, CapabilitiesAtBootGiveTheTraits) {
  this->boot_({CAPABILITIES, CAPABILITIES_2});
  ASSERT_TRUE(this->hub_.capabilities_used());
  const Capabilities &capabilities = this->hub_.link().capabilities();
  ClimateTraits expected;
  add_traits(expected, capabilities);
  ClimateTraits traits = this->climate_.get_traits();
  EXPECT_FALSE(expected.get_supported_modes().empty());
  for (ClimateMode mode : expected.get_supported_modes())
    EXPECT_TRUE(traits.supports_mode(mode)) << mode;
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_OFF));
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_FAN_ONLY));
  EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_SLEEP));
  EXPECT_EQ(traits.get_supported_swing_modes().empty(), expected.get_supported_swing_modes().empty());
  EXPECT_EQ(traits.get_supported_presets().empty(), expected.get_supported_presets().empty());
  EXPECT_FLOAT_EQ(traits.get_visual_min_temperature(), min_temperature(capabilities));
  EXPECT_FLOAT_EQ(traits.get_visual_max_temperature(), max_temperature(capabilities));
  ASSERT_TRUE(capabilities.freeze_protection);
  EXPECT_EQ(this->freeze_protections_(), 1u);
  ASSERT_TRUE(capabilities.fan_custom);
  EXPECT_EQ(this->fan_modes_(FAN_MODE_SILENT), 1u);
  EXPECT_EQ(this->fan_modes_(FAN_MODE_TURBO), 1u);
}

// What the YAML lists stays beside what is reported: for a unit that does not report all it has.
TEST_F(MideaiClimateBootTest, YamlListsStay) {
  this->climate_.set_supported_swing_modes({CLIMATE_SWING_HORIZONTAL});
  // A unit that reports one capability, a filter reminder (0x0217), and no swing
  this->boot_with_capability_(0x0217, 0x01);
  ASSERT_TRUE(this->hub_.capabilities_used());
  ASSERT_FALSE(this->hub_.link().capabilities().swing_horizontal);
  ClimateTraits traits = this->climate_.get_traits();
  EXPECT_TRUE(traits.supports_swing_mode(CLIMATE_SWING_HORIZONTAL));
  EXPECT_FALSE(traits.supports_swing_mode(CLIMATE_SWING_VERTICAL));
}

// Freeze protection is added once, beside the presets from the YAML, even when the YAML lists it too.
TEST_F(MideaiClimateBootTest, FreezeProtectionIsAddedOnce) {
  this->climate_.set_supported_custom_presets({"OTHER", "Freeze protection"});
  this->boot_({CAPABILITIES, CAPABILITIES_2});
  EXPECT_EQ(this->freeze_protections_(), 1u);
  EXPECT_EQ(this->climate_.get_traits().get_supported_custom_presets().size(), 2u);
}

// A unit whose capabilities do not list freeze protection does not get it.
TEST_F(MideaiClimateBootTest, NoFreezeProtectionUnlessReported) {
  this->climate_.set_supported_custom_presets({"OTHER"});
  this->boot_({CAPABILITIES});
  ASSERT_TRUE(this->hub_.capabilities_used());
  ASSERT_FALSE(this->hub_.link().capabilities().freeze_protection);
  EXPECT_EQ(this->freeze_protections_(), 0u);
}

// Silent and turbo as msmart-ng offers them: silent when the unit reports it (0x0210 is 6 or 9), turbo (its MAX,
// 100) only with custom speeds (0x0210 is 1). A unit that reports no fan speeds has neither.
TEST_F(MideaiClimateBootTest, SilentAndTurboAsReported) {
  this->boot_with_capability_(0x0210, 6);
  ASSERT_TRUE(this->hub_.capabilities_used());
  EXPECT_EQ(this->fan_modes_(FAN_MODE_SILENT), 1u);
  EXPECT_EQ(this->fan_modes_(FAN_MODE_TURBO), 0u);
}

TEST_F(MideaiClimateBootTest, NoSilentOrTurboUnlessReported) {
  this->boot_with_capability_(0x0217, 0x01);
  ASSERT_TRUE(this->hub_.capabilities_used());
  EXPECT_TRUE(this->climate_.get_traits().get_supported_custom_fan_modes().empty());
}

// Silent and turbo are added once, beside the fan modes from the YAML, even when the YAML lists them too.
TEST_F(MideaiClimateBootTest, SilentAndTurboAreAddedOnce) {
  this->climate_.set_supported_custom_fan_modes({"Turbo"});
  this->boot_({CAPABILITIES, CAPABILITIES_2});
  EXPECT_EQ(this->fan_modes_(FAN_MODE_SILENT), 1u);
  EXPECT_EQ(this->fan_modes_(FAN_MODE_TURBO), 1u);
  EXPECT_EQ(this->climate_.get_traits().get_supported_custom_fan_modes().size(), 2u);
}

// Without autoconf the capabilities are not used: only the YAML, and no freeze protection, silent or turbo.
TEST_F(MideaiClimateBootTest, WithoutAutoconfTheCapabilitiesAreNotUsed) {
  this->climate_.set_autoconf(false);
  this->climate_.set_supported_modes({CLIMATE_MODE_HEAT});
  this->boot_({CAPABILITIES, CAPABILITIES_2});
  ClimateTraits traits = this->climate_.get_traits();
  EXPECT_FALSE(traits.supports_mode(CLIMATE_MODE_COOL));
  EXPECT_EQ(this->freeze_protections_(), 0u);
  EXPECT_TRUE(traits.get_supported_custom_fan_modes().empty());
}

// A unit that does not send its capabilities in time: the boot goes on after the limit, and the entity offers
// everything, as without start_on_boot.
TEST_F(MideaiClimateBootTest, CapabilitiesNotKnownInTimeOfferEverything) {
  this->hub_.set_num_attempts(10);
  EXPECT_GE(this->boot_({}), Mideai::CAPABILITIES_WAIT_MS);
  EXPECT_FALSE(this->hub_.capabilities_used());
  ClimateTraits traits = this->climate_.get_traits();
  EXPECT_TRUE(traits.supports_mode(CLIMATE_MODE_FAN_ONLY));
  EXPECT_TRUE(traits.supports_preset(CLIMATE_PRESET_SLEEP));
  EXPECT_EQ(this->freeze_protections_(), 1u);
  EXPECT_EQ(this->fan_modes_(FAN_MODE_SILENT), 1u);
  EXPECT_EQ(this->fan_modes_(FAN_MODE_TURBO), 1u);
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
  this->climate_.set_supported_custom_fan_modes({"Silent", "Turbo"});
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_fan_mode("Silent").perform();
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

// A custom fan speed and a custom preset are shown as such.
TEST_F(MideaiClimateTest, CustomFanModeAndPresetAreShown) {
  this->climate_.set_supported_custom_fan_modes({"Silent", "Turbo"});
  this->climate_.set_supported_custom_presets({"Freeze protection"});
  this->unit_sends_(hex_of(state_with(3, FAN_SPEED_TURBO)).c_str());
  EXPECT_STREQ(this->climate_.get_custom_fan_mode().c_str(), FAN_MODE_TURBO);
  this->unit_sends_(hex_of(state_with(21, 0x80)).c_str());
  EXPECT_STREQ(this->climate_.get_custom_preset().c_str(), PRESET_FREEZE_PROTECTION);
}

// A custom fan speed or preset the YAML does not list cannot be shown. The closest standard one is, rather than
// the one shown before: silent as low, turbo as high, freeze protection as none.
TEST_F(MideaiClimateTest, UnlistedCustomFanModeAndPresetShowTheClosestStandardOne) {
  // Setup adds silent and turbo while the capabilities are not known: here the unit does not offer them
  this->climate_.set_supported_custom_fan_modes({});
  this->unit_sends_(hex_of(state_with(3, FAN_SPEED_MEDIUM)).c_str());
  ASSERT_TRUE(this->climate_.fan_mode.has_value());
  EXPECT_EQ(*this->climate_.fan_mode, CLIMATE_FAN_MEDIUM);
  this->unit_sends_(hex_of(state_with(3, FAN_SPEED_TURBO)).c_str());
  EXPECT_FALSE(this->climate_.has_custom_fan_mode());
  EXPECT_EQ(*this->climate_.fan_mode, CLIMATE_FAN_HIGH);
  this->unit_sends_(hex_of(state_with(3, FAN_SPEED_SILENT)).c_str());
  EXPECT_FALSE(this->climate_.has_custom_fan_mode());
  EXPECT_EQ(*this->climate_.fan_mode, CLIMATE_FAN_LOW);

  // Setup adds freeze protection while the capabilities are not known: here the unit does not offer it
  this->climate_.set_supported_custom_presets({});
  this->climate_.preset = CLIMATE_PRESET_ECO;
  this->unit_sends_(hex_of(state_with(21, 0x80)).c_str());
  EXPECT_FALSE(this->climate_.has_custom_preset());
  ASSERT_TRUE(this->climate_.preset.has_value());
  EXPECT_EQ(*this->climate_.preset, CLIMATE_PRESET_NONE);
}

// The state comes every second: the entity is published the first time, then only when something it shows
// changed, as the sensors and switches are.
TEST_F(MideaiClimateTest, PublishedOnlyWhenChanged) {
  int published = 0;
  this->climate_.add_on_state_callback([&](climate::Climate &) { published++; });
  this->unit_sends_(STATE_HEAT_22);
  EXPECT_EQ(published, 1);
  this->unit_sends_(STATE_HEAT_22);
  this->unit_sends_(STATE_HEAT_22);
  EXPECT_EQ(published, 1);
  this->unit_sends_(STATE_OFF);
  EXPECT_EQ(published, 2);
  this->unit_sends_(STATE_OFF);
  EXPECT_EQ(published, 2);
}

// Each value the entity shows, changed on its own: published once for the change, not again for the same state,
// and once more for the change back. A byte of the state the entity does not show changes nothing.
TEST_F(MideaiClimateTest, PublishedWhenAnyShownValueChanged) {
  this->climate_.set_supported_custom_fan_modes({FAN_MODE_SILENT, FAN_MODE_TURBO});
  this->climate_.set_supported_custom_presets({PRESET_FREEZE_PROTECTION});
  struct Row {
    const char *what;
    size_t index;
    uint8_t value;
    bool shown;
  };
  const Row rows[] = {
      {"power off", 1, 0x00, true},
      {"mode cool", 2, 0x46, true},
      {"target 23", 13, 0x0B, true},
      {"room 23", 11, 0x60, true},
      {"room unknown", 11, 0xFF, true},
      {"swing", 7, 0x0C, true},
      {"fan low", 3, FAN_SPEED_LOW, true},
      {"fan turbo, custom", 3, FAN_SPEED_TURBO, true},
      {"eco", 9, 0x10, true},
      {"freeze protection, custom", 21, 0x80, true},
      {"outdoor temperature", 12, 0x40, false},
      {"error code", 16, 0x05, false},
  };
  int published = 0;
  this->climate_.add_on_state_callback([&](climate::Climate &) { published++; });
  const std::string base = hex_of(from_hex(STATE_HEAT_22));
  this->unit_sends_(base.c_str());
  for (const Row &row : rows) {
    SCOPED_TRACE(row.what);
    published = 0;
    const std::string changed = hex_of(state_with(row.index, row.value));
    this->unit_sends_(changed.c_str());
    this->unit_sends_(changed.c_str());
    EXPECT_EQ(published, row.shown ? 1 : 0);
    this->unit_sends_(base.c_str());
    EXPECT_EQ(published, row.shown ? 2 : 0);
  }
}

// One custom fan mode or preset for another is a change too.
TEST_F(MideaiClimateTest, PublishedWhenTheCustomModeChanged) {
  this->climate_.set_supported_custom_fan_modes({FAN_MODE_SILENT, FAN_MODE_TURBO});
  int published = 0;
  this->climate_.add_on_state_callback([&](climate::Climate &) { published++; });
  this->unit_sends_(hex_of(state_with(3, FAN_SPEED_TURBO)).c_str());
  this->unit_sends_(hex_of(state_with(3, FAN_SPEED_SILENT)).c_str());
  EXPECT_EQ(published, 2);
  EXPECT_STREQ(this->climate_.get_custom_fan_mode().c_str(), FAN_MODE_SILENT);
}

// Other responses do not touch the entity.
TEST_F(MideaiClimateTest, OtherResponsesAreIgnored) {
  int published = 0;
  this->climate_.add_on_state_callback([&](climate::Climate &) { published++; });
  this->unit_sends_("aa20ac00000000000203c121014700fd04010600780100000000000000002eb79f");
  EXPECT_EQ(published, 0);
}

TEST_F(MideaiClimateTest, CustomPresetIsSent) {
  this->climate_.set_supported_custom_presets({"Freeze protection"});
  this->unit_sends_(STATE_HEAT_22);
  this->climate_.make_call().set_preset("Freeze protection").perform();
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
