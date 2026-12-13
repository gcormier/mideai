// Derived from midea-lan tests/devices/ac/person_capabilities_test.py (MIT), see midea_lan.md.
//
// Wind on me (0x0032, midea-lan's wind straight) and wind off me (0x0033, wind avoid): the airflow follows or
// avoids the person the unit sees. midea-lan's device tests check them through its device; the protocol part is
// here, which properties the link asks for is in tests/components/mideai_link/midea_lan_device_ac_test.cpp.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/response.h"
#include "midea_lan_helpers.h"

namespace esphome::mideai_protocol::testing::midea_lan {

// A B0 or B1 payload (no CRC-8) with 0x0032 and 0x0033, both `raw`, as midea-lan packs them: id, result, length,
// value.
static std::vector<uint8_t> both_flags(uint8_t response_id, uint8_t raw) {
  return {response_id, 0x02, 0x32, 0x00, 0x00, 0x01, raw, 0x33, 0x00, 0x00, 0x01, raw};
}

// test_live_flags_are_not_capability_advertisements: "straight 02 is not straight-on; avoid follows its ordinary
// nonzero flag", for B0 and B1, raw 0, 1 and 2.
TEST(MideaLanPersonCapabilitiesTest, LiveFlags) {
  for (uint8_t response_id : {0xB0, 0xB1}) {
    for (uint8_t raw : {0, 1, 2}) {
      const std::vector<uint8_t> payload = both_flags(response_id, raw);
      State state;
      parse_properties(payload.data(), payload.size(), state);
      EXPECT_EQ(state.wind_on_me, raw == 1) << int(response_id) << " " << int(raw);
      EXPECT_EQ(state.wind_off_me, raw > 0) << int(response_id) << " " << int(raw);
    }
  }
}

// Not in midea-lan, which leaves a 2 in 0x0032 undecoded: Midea's Lua reads it as wind off me, on units that
// have no 0x0033 (C-29). A 0x0033 after it has the last word.
// CONFLICT (C-29): midea-lan does not read wind off me from 0x0032.
TEST(MideaLanPersonCapabilitiesTest, WindOffMeInWindOnMe) {
  const std::vector<uint8_t> only_straight = {0xB1, 0x01, 0x32, 0x00, 0x00, 0x01, 0x02};
  State state;
  parse_properties(only_straight.data(), only_straight.size(), state);
  EXPECT_FALSE(state.wind_on_me);
  EXPECT_TRUE(state.wind_off_me);

  // 0 in 0x0032 is both off
  const std::vector<uint8_t> off = {0xB1, 0x01, 0x32, 0x00, 0x00, 0x01, 0x00};
  parse_properties(off.data(), off.size(), state);
  EXPECT_FALSE(state.wind_on_me);
  EXPECT_FALSE(state.wind_off_me);

  // 0x0033 after 0x0032 decides wind off me
  const std::vector<uint8_t> then_avoid = {0xB1, 0x02, 0x32, 0x00, 0x00, 0x01, 0x02, 0x33, 0x00, 0x00, 0x01, 0x00};
  parse_properties(then_avoid.data(), then_avoid.size(), state);
  EXPECT_FALSE(state.wind_on_me);
  EXPECT_FALSE(state.wind_off_me);
}

// test_missing_flags_stay_unknown_and_b5_does_not_create_live_state: no entry leaves the flags as they were (here,
// marked), and a capabilities notification (B5, no result byte) with both ids says what the unit supports, not what
// it is doing.
// CHANGED: midea-lan checks the attribute is absent; here the field keeps its value.
TEST(MideaLanPersonCapabilitiesTest, MissingAndCapabilitiesLeaveStateAlone) {
  const std::vector<uint8_t> empty = {0xB1, 0x00};
  State state;
  state.wind_on_me = true;
  state.wind_off_me = true;
  parse_properties(empty.data(), empty.size(), state);
  EXPECT_TRUE(state.wind_on_me);
  EXPECT_TRUE(state.wind_off_me);

  const std::vector<uint8_t> advertised = {0xB5, 0x02, 0x32, 0x00, 0x01, 0x01, 0x33, 0x00, 0x01, 0x01};
  State fresh;
  parse_properties(advertised.data(), advertised.size(), fresh);
  EXPECT_FALSE(fresh.wind_on_me);
  EXPECT_FALSE(fresh.wind_off_me);

  // The same payload as capabilities: both are listed
  Capabilities capabilities;
  parse_capabilities(advertised.data(), advertised.size(), capabilities);
  EXPECT_TRUE(capabilities.wind_on_me);
  EXPECT_TRUE(capabilities.wind_off_me);
}

// test_property_setter_uses_existing_packet: only the flag asked for is written, as `id 00 01 value`.
// CHANGED: midea-lan always adds the prompt tone (count 2); mideai sends the one property (count 1).
TEST(MideaLanPersonCapabilitiesTest, SetOneFlag) {
  for (PropertyId id : {PropertyId::PROPERTY_ID_WIND_ON_ME, PropertyId::PROPERTY_ID_WIND_OFF_ME}) {
    for (uint8_t on : {0, 1}) {
      SetPropertiesCommand command;
      command.add({id, on});
      const std::vector<uint8_t> frame = to_vector(command.to_frame(0x01));
      // Header, B0, the count, then the entry
      ASSERT_GE(frame.size(), 16u);
      EXPECT_EQ(frame[10], 0xB0);
      EXPECT_EQ(frame[11], 0x01);
      const auto tag = static_cast<uint8_t>(static_cast<uint16_t>(id) & 0xFF);
      EXPECT_EQ(std::vector<uint8_t>(frame.begin() + 12, frame.begin() + 16),
                (std::vector<uint8_t>{tag, 0x00, 0x01, on}))
          << int(tag) << " " << int(on);
    }
  }
}

// decode_property, for the link and the entities: wind on me only on 1, wind off me on anything but 0.
TEST(MideaLanPersonCapabilitiesTest, DecodeProperty) {
  for (uint8_t raw : {0, 1, 2}) {
    EXPECT_EQ(decode_property(PropertyId::PROPERTY_ID_WIND_ON_ME, &raw, 1), raw == 1 ? 1 : 0) << int(raw);
    EXPECT_EQ(decode_property(PropertyId::PROPERTY_ID_WIND_OFF_ME, &raw, 1), raw > 0 ? 1 : 0) << int(raw);
  }
  EXPECT_FALSE(decode_property(PropertyId::PROPERTY_ID_WIND_ON_ME, nullptr, 0).has_value());
}

}  // namespace esphome::mideai_protocol::testing::midea_lan
