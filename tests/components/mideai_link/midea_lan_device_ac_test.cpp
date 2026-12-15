// Derived from midea-lan tests/devices/ac/device_ac_test.py and person_capabilities_test.py (MIT), see
// tests/components/mideai_protocol/midea_lan.md.
//
// The parts of midea-lan's device tests that are the link's: the capabilities pages at start-up, which properties
// are asked for, what the next set state is built on, and which power wins.

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

using mideai_protocol::PropertyId;

// The two capabilities pages of a unit, frames as midea-lan's test_capability_query_lifecycle_stops_after_both
// _frames has them: the first says there is a second, which lists rate select, self clean and iECO.
static const std::vector<uint8_t> BASIC_CAPABILITIES = from_hex(
    "aa3dac00000000000803b50a1202010114020101150201001e020101170201021a02010110020101250207203c203c203c002402010148"
    "00010101199831");
static const std::vector<uint8_t> ADDITIONAL_CAPABILITIES =
    from_hex("aa2fac00000000000803b5081f0201002c020101160201043900010151000101e300010113020101cd000103001a6910");

// A capabilities page listing wind on me (0x0032) and wind off me (0x0033), the last page (synthetic, built as the
// units' pages are)
static std::vector<uint8_t> person_capabilities() {
  std::vector<uint8_t> payload = {0xB5, 0x02, 0x32, 0x00, 0x01, 0x01, 0x33, 0x00, 0x01, 0x01, 0x00, 0x00};
  payload.push_back(crc8(payload.data(), payload.size()));
  return unit_frame(FrameType::FRAME_TYPE_QUERY, payload);
}

// A frame of the unit for a midea-lan payload that ends in its CRC-8: the CRC is made again, so a changed byte
// keeps the frame valid.
static std::vector<uint8_t> frame_of(FrameType type, std::vector<uint8_t> payload) {
  payload.pop_back();
  payload.push_back(crc8(payload.data(), payload.size()));
  return unit_frame(type, payload);
}

// The ids asked for by each properties query written, in order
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

class MideaLanDeviceAcLinkTest : public LinkTest {
 protected:
  // authors_first_dimstal_unit, but with `first` and `second` as its capabilities pages (none: not answered)
  void unit_with_pages_(const std::vector<uint8_t> &first, const std::vector<uint8_t> &second = {}) {
    this->unit_answers_([first, second](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
      const std::string what = describe(frame);
      if (what == "capabilities")
        return first;
      if (what == "capabilities 2")
        return second.empty() ? std::nullopt : std::optional<std::vector<uint8_t>>(second);
      if (what == "rac serial")
        return rac_serial_answer();
      if (what == "appliance info")
        return authors_first_dimstal_unit::appliance_info();
      if (what == "state")
        return authors_first_dimstal_unit::state();
      return std::nullopt;
    });
  }

  size_t count_of_(const std::string &what) const { return this->times_of_(what).size(); }
};
MIDEAI_LINK_TEST_SUITE(MideaLanDeviceAcLinkTest);

// test_capability_query_lifecycle_stops_after_both_frames: the first page says there is more, so the second is
// asked for; once it is in, neither is asked for again, and both are merged.
TEST_P(MideaLanDeviceAcLinkTest, CapabilitiesPagesOnceEach) {
  this->unit_with_pages_(BASIC_CAPABILITIES, ADDITIONAL_CAPABILITIES);
  this->start_();
  this->run_until_(20000);
  ASSERT_TRUE(this->get_link_().started());
  EXPECT_EQ(this->count_of_("capabilities"), 1u);
  EXPECT_EQ(this->count_of_("capabilities 2"), 1u);
  const Capabilities &capabilities = this->get_link_().capabilities();
  // From the first page
  EXPECT_TRUE(capabilities.cool_mode);
  EXPECT_TRUE(capabilities.eco);
  // From the second
  EXPECT_TRUE(capabilities.self_clean);
  // CHANGED: midea-lan checks rate_select == 4, its raw count read from 0x0216, which mideai reads as energy
  // monitoring (C-04).
  EXPECT_FALSE(capabilities.additional_capabilities);
}

// test_reset_init_query_re_arms_capability_probes: a new start asks for the pages again, from the first.
TEST_P(MideaLanDeviceAcLinkTest, StartAgainAsksForTheCapabilitiesAgain) {
  this->unit_with_pages_(BASIC_CAPABILITIES, ADDITIONAL_CAPABILITIES);
  this->start_();
  this->run_until_(20000);
  this->get_link_().start(this->now_);
  this->run_until_(40000);
  EXPECT_EQ(this->count_of_("capabilities"), 2u);
  EXPECT_EQ(this->count_of_("capabilities 2"), 2u);
}

// test_build_query_omits_optional_tags_until_capability_confirmed, person_capabilities_test's
// test_customization_controls_existing_capability_collector: wind on me and off me are asked for only on a unit
// that lists them. Self clean, which no capability gates here, is asked for on every unit.
// Not taken: midea-lan's customization, which lets a user turn a capability on or off (TODO.md).
TEST_P(MideaLanDeviceAcLinkTest, PersonPropertiesOnlyWhenListed) {
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_SELF_CLEAN);
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_WIND_ON_ME);
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_WIND_OFF_ME);
  this->unit_with_pages_(authors_first_dimstal_unit::capabilities(), authors_first_dimstal_unit::capabilities_2());
  this->start_();
  this->run_until_(20000);
  ASSERT_TRUE(this->get_link_().started());
  const auto asked = properties_asked(this->listener_);
  ASSERT_FALSE(asked.empty());
  for (const auto &ids : asked)
    EXPECT_EQ(ids, (std::vector<uint16_t>{0x0039}));
}

TEST_P(MideaLanDeviceAcLinkTest, PersonPropertiesAskedForWhenListed) {
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_SELF_CLEAN);
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_WIND_ON_ME);
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_WIND_OFF_ME);
  this->unit_with_pages_(person_capabilities());
  this->start_();
  this->run_until_(20000);
  ASSERT_TRUE(this->get_link_().started());
  const auto asked = properties_asked(this->listener_);
  ASSERT_FALSE(asked.empty());
  for (const auto &ids : asked)
    EXPECT_EQ(ids, (std::vector<uint16_t>{0x0039, 0x0032, 0x0033}));
}

// Only properties a unit does not list: no properties query at all.
TEST_P(MideaLanDeviceAcLinkTest, NoQueryWhenNothingIsLeft) {
  this->config_.poll_properties.add(PropertyId::PROPERTY_ID_WIND_ON_ME);
  this->unit_with_pages_(authors_first_dimstal_unit::capabilities(), authors_first_dimstal_unit::capabilities_2());
  this->start_();
  this->run_until_(40000);
  ASSERT_TRUE(this->get_link_().started());
  EXPECT_TRUE(properties_asked(this->listener_).empty());
  EXPECT_FALSE(this->get_link_().properties_dead());
}

// test_set_mode_then_temperature_keeps_unit_on (midea-local#495): a mode change from off, then a target sent before
// the unit answered the first, is built on the first: the unit stays on, in the new mode. Once the unit answered,
// the next one is built on its state again.
TEST_P(MideaLanDeviceAcLinkTest, SetStateBuiltOnTheOneWaiting) {
  this->config_.update_interval_ms = 60000;
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(4000);
  Link &link = this->get_link_();
  ASSERT_TRUE(link.started());
  ASSERT_TRUE(link.state().power_on);

  // The unit is off; what the base says follows its state
  this->unit_sends_(this->now_ - this->t0_ + 1,
                    from_hex("aa23ac00000000000203c00085667f7f000000000062340900200000000000"
                             "000050e193"));
  ASSERT_FALSE(link.state().power_on);
  EXPECT_FALSE(link.set_state_base().power_on);

  SetStateCommand cool = link.set_state_base();
  cool.power_on = true;
  cool.operational_mode = 2;
  cool.beep_on = true;
  cool.filter_reset = true;
  ASSERT_TRUE(link.request_set_state(cool));
  SetStateCommand target = link.set_state_base();
  EXPECT_TRUE(target.power_on);
  EXPECT_EQ(target.operational_mode, 2);
  // A beep and a filter reset are for the one set state only
  EXPECT_FALSE(target.beep_on);
  EXPECT_FALSE(target.filter_reset);
  target.target_temperature = 21.0f;
  ASSERT_TRUE(link.request_set_state(target));
  EXPECT_FLOAT_EQ(link.set_state_base().target_temperature, 21.0f);

  // Both answered (the unit answers with its heat state at 22 C): the base is the state again
  this->run_until_(this->now_ - this->t0_ + 3000);
  EXPECT_EQ(this->count_of_("set state"), 2u);
  EXPECT_FLOAT_EQ(link.set_state_base().target_temperature, link.state().target_temperature);
  EXPECT_EQ(link.set_state_base().operational_mode, link.state().operational_mode);
}

// A set state the unit never answers is given up: the base is the state again.
TEST_P(MideaLanDeviceAcLinkTest, SetStateGivenUpLeavesTheState) {
  this->config_.update_interval_ms = 60000;
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(4000);
  Link &link = this->get_link_();
  ASSERT_TRUE(link.started());
  this->unit_answers_([](const std::vector<uint8_t> &) { return std::nullopt; });
  SetStateCommand command = link.set_state_base();
  command.target_temperature = 18.0f;
  ASSERT_TRUE(link.request_set_state(command));
  EXPECT_FLOAT_EQ(link.set_state_base().target_temperature, 18.0f);
  this->run_until_(this->now_ - this->t0_ + 3000);
  bool given_up = false;
  for (const auto &done : this->listener_.done)
    given_up = given_up || (done.what == "set state" && done.result == RequestResult::REQUEST_RESULT_GIVEN_UP);
  EXPECT_TRUE(given_up);
  EXPECT_FLOAT_EQ(link.set_state_base().target_temperature, 22.0f);
}

// A full queue takes no set state, and the base stays as it was.
TEST_P(MideaLanDeviceAcLinkTest, SetStateQueueFull) {
  Link &link = this->get_link_();
  for (size_t i = 0; i < REQUEST_QUEUE_SIZE; i++)
    ASSERT_TRUE(link.request(GetStateCommand{}.to_frame(1)));
  SetStateCommand command;
  command.target_temperature = 18.0f;
  EXPECT_FALSE(link.request_set_state(command));
  EXPECT_FLOAT_EQ(link.set_state_base().target_temperature, SetStateCommand::DEFAULT_TARGET_TEMPERATURE);
}

// test_a5_power_survives_c1_group44_and_resets, test_a5_power_is_not_limited_by_model_or_subtype: once the unit
// sent its outdoor unit report (0xA5), group 4's power (0 on the Q1A of midea-lan's issue 318) and the state do not
// change the power; group 1 with the compressor stopped sets it to 0. Before any A5, group 4's power is taken.
TEST_P(MideaLanDeviceAcLinkTest, OutdoorUnitPowerWins) {
  const std::vector<uint8_t> a5 = from_hex("a539003900000000da07000000000000030050004b000075231900000000006692");
  const std::vector<uint8_t> group_44 = from_hex("c1210144005eb8004b6200000000000000000000017a");
  const std::vector<uint8_t> group_41_off = from_hex("c121014100000001da055250424109000000000001a6");
  std::vector<uint8_t> group_41_running = group_41_off;
  group_41_running[4] = 57;
  const std::vector<uint8_t> c0_off = from_hex("c00085147f7f003f00000066410900730000000000000030fa");
  const FrameType query = FrameType::FRAME_TYPE_QUERY;
  const FrameType report = FrameType::FRAME_TYPE_REPORT;
  this->config_.parse_options.power_format = PowerFormat::POWER_FORMAT_BCD;
  Link &link = this->get_link_();

  this->unit_sends_(10, frame_of(query, group_44));
  EXPECT_FLOAT_EQ(link.state().real_time_power, 0.0f);

  this->unit_sends_(20, frame_of(report, a5));
  EXPECT_FLOAT_EQ(link.state().real_time_power, 2010.0f);
  this->unit_sends_(30, frame_of(query, group_44));
  EXPECT_FLOAT_EQ(link.state().real_time_power, 2010.0f);
  this->unit_sends_(40, frame_of(query, group_41_running));
  EXPECT_FLOAT_EQ(link.state().real_time_power, 2010.0f);
  this->unit_sends_(50, frame_of(query, c0_off));
  EXPECT_FLOAT_EQ(link.state().real_time_power, 2010.0f);
  this->unit_sends_(60, frame_of(query, group_44));
  EXPECT_FLOAT_EQ(link.state().real_time_power, 2010.0f);
  this->unit_sends_(70, frame_of(query, group_41_off));
  EXPECT_FLOAT_EQ(link.state().real_time_power, 0.0f);
}

}  // namespace esphome::mideai_link::testing
