// The properties poll (0xB1): the properties asked for, every group_interval beside the state poll, dropped as a
// dead group is when the unit never answers it.

#include <cstdint>
#include <vector>

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

using mideai_protocol::PropertyId;

// A properties answer: self clean, as the unit reports it, with result 0
inline std::vector<uint8_t> self_clean_answer(bool on) {
  std::vector<uint8_t> payload = {0xB1, 0x01, 0x39, 0x00, 0x00, 0x01, static_cast<uint8_t>(on ? 0x01 : 0x00)};
  payload.push_back(0);  // message id
  payload.push_back(crc8(payload.data(), payload.size()));
  return unit_frame(FrameType::FRAME_TYPE_QUERY, payload);
}

class LinkPropertiesTest : public LinkTest {
 protected:
  void SetUp() override {
    LinkTest::SetUp();
    this->config_.poll_properties.add(PropertyId::PROPERTY_ID_SELF_CLEAN);
  }

  // authors_first_dimstal_unit, answering the properties query unless `silent`. `capabilities`, if given, is its
  // only capabilities page instead of its own two.
  void unit_(bool silent, bool self_clean = false, const std::vector<uint8_t> &capabilities = {}) {
    this->unit_answers_(
        [silent, self_clean, capabilities](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
          const std::string what = describe(frame);
          if (what == "type 03 b1")
            return silent ? std::nullopt : std::optional<std::vector<uint8_t>>(self_clean_answer(self_clean));
          if (what == "rac serial")
            return rac_serial_answer();
          if (what == "appliance info")
            return authors_first_dimstal_unit::appliance_info();
          if (what == "capabilities")
            return capabilities.empty() ? authors_first_dimstal_unit::capabilities() : capabilities;
          if (what == "capabilities 2")
            return authors_first_dimstal_unit::capabilities_2();
          if (what == "state")
            return authors_first_dimstal_unit::state();
          return std::nullopt;
        });
  }
};
MIDEAI_LINK_TEST_SUITE(LinkPropertiesTest);

// The properties are asked for once polling begins, then every 30 s, and the answer fills the state.
TEST_P(LinkPropertiesTest, PolledEvery30Seconds) {
  this->unit_(false, true);
  this->start_();
  this->run_until_(100000);
  const std::vector<uint32_t> times = this->times_of_("type 03 b1");
  ASSERT_GE(times.size(), 3u);
  for (size_t i = 1; i < times.size(); i++) {
    EXPECT_GE(times[i] - times[i - 1], 30000u);
    EXPECT_LT(times[i] - times[i - 1], 31000u);
  }
  EXPECT_TRUE(this->get_link_().state().self_clean);
  EXPECT_FALSE(this->get_link_().properties_dead());
}

// The query asks for exactly the properties set: b1, the count, then each id little endian.
TEST_P(LinkPropertiesTest, AsksForWhatIsSet) {
  this->unit_(false);
  this->start_();
  this->run_until_(20000);
  bool found = false;
  for (const Written &w : this->listener_.written) {
    if (describe(w.bytes) != "type 03 b1")
      continue;
    found = true;
    EXPECT_EQ(w.bytes[11], 0x01);
    EXPECT_EQ(w.bytes[12], 0x39);
    EXPECT_EQ(w.bytes[13], 0x00);
  }
  EXPECT_TRUE(found);
}

// Nothing set, no query.
TEST_P(LinkPropertiesTest, NoneSetNoQuery) {
  this->config_.poll_properties = {};
  this->unit_(false);
  this->start_();
  this->run_until_(100000);
  EXPECT_TRUE(this->times_of_("type 03 b1").empty());
}

// A query the unit never answers is given up after three polls, each with every attempt, until the next start.
TEST_P(LinkPropertiesTest, UnansweredIsDropped) {
  this->unit_(true);
  this->start_();
  this->run_until_(300000);
  EXPECT_EQ(this->times_of_("type 03 b1").size(), 9u);
  EXPECT_TRUE(this->get_link_().properties_dead());
  this->get_link_().start(this->now_);
  EXPECT_FALSE(this->get_link_().properties_dead());
}

// The ids of every properties query sent: b1, the count, then each id little endian
static std::vector<std::vector<uint16_t>> properties_asked(const RecordingListener &listener) {
  std::vector<std::vector<uint16_t>> asked;
  for (const Written &w : listener.written) {
    if (describe(w.bytes) != "type 03 b1")
      continue;
    std::vector<uint16_t> ids;
    ids.reserve(w.bytes[11]);
    for (uint8_t i = 0; i < w.bytes[11]; i++)
      ids.push_back(w.bytes[12 + 2 * i] | (w.bytes[13 + 2 * i] << 8));
    asked.push_back(ids);
  }
  return asked;
}

// The louver positions (0x0009, 0x000A) are asked for on a unit that lists them, as authors_first_dimstal_unit
// does, as msmart-ng and midea-lan ask only then.
TEST_P(LinkPropertiesTest, LouverPositionsWhenListed) {
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_SWING_UD_ANGLE);
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_SWING_LR_ANGLE);
  this->unit_(false);
  this->start_();
  this->run_until_(20000);
  const std::vector<std::vector<uint16_t>> asked = properties_asked(this->listener_);
  ASSERT_FALSE(asked.empty());
  for (const std::vector<uint16_t> &ids : asked)
    EXPECT_EQ(ids, (std::vector<uint16_t>{0x0039, 0x0009, 0x000A}));
}

// A unit whose only capability is self clean (synthetic, one page): no louver positions asked for.
TEST_P(LinkPropertiesTest, NoLouverPositionsWhenNotListed) {
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_SWING_UD_ANGLE);
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_SWING_LR_ANGLE);
  std::vector<uint8_t> payload = {0xB5, 0x01, 0x39, 0x00, 0x01, 0x01, 0x00, 0x00};
  payload.push_back(crc8(payload.data(), payload.size()));
  this->unit_(false, false, unit_frame(FrameType::FRAME_TYPE_QUERY, payload));
  this->start_();
  this->run_until_(20000);
  ASSERT_TRUE(this->get_link_().started());
  const std::vector<std::vector<uint16_t>> asked = properties_asked(this->listener_);
  ASSERT_FALSE(asked.empty());
  for (const std::vector<uint16_t> &ids : asked)
    EXPECT_EQ(ids, (std::vector<uint16_t>{0x0039}));
}

}  // namespace esphome::mideai_link::testing
