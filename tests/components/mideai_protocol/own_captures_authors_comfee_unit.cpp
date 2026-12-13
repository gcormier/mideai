// Captures from our own `authors_comfee_unit` unit, see own_captures.md and docs/UART-TESTS.md.
//
// Asked for with the raw_query test action, replies logged by ESPHome's uart debug, 2026-12-10. The unit
// was in heat at 17 C with the room at 16.5 C; group 4 reported 0 W, so the compressor was most likely idle.
// Frames are as received, header to checksum. This unit sends protocol version 3 in its headers.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::own_captures {

static ParseResult parse_into(const char *hex, State &state, Capabilities &capabilities) {
  std::vector<uint8_t> frame = from_hex(hex);
  return parse_frame(frame.data(), frame.size(), state, capabilities);
}

// One page of 7 entries, with no byte after them: no more to come. The unit sent the same page for
// b5 01 11, b5 01 00 and b5 01 01 00, so it has no second page (C-18).
// Which ids the unit reported (D-023): it says it has no filter reminder, and does not mention target humidity.
TEST(OwnCapturesAuthorsComfeeUnitTest, ReportedCapabilities) {
  State state;
  Capabilities c;
  parse_into("aa29ac00000000000303b5071202010113020101140201011502010116020101170201001a020101dedb", state, c);
  EXPECT_EQ(c.reported_count, 7);
  for (uint16_t id : {0x0212, 0x0213, 0x0214, 0x0215, 0x0216, 0x0217, 0x021A})
    EXPECT_TRUE(c.reported(id)) << id;
  EXPECT_FALSE(c.reported(0x021F));
  EXPECT_FALSE(c.reported(0x0039));
}

TEST(OwnCapturesAuthorsComfeeUnitTest, Capabilities) {
  State state;
  Capabilities c;
  ParseResult result =
      parse_into("aa29ac00000000000303b5071202010113020101140201011502010116020101170201001a020101dedb", state, c);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_CAPABILITIES);
  EXPECT_FALSE(c.additional_capabilities);

  // 0x0214 = 1, 0x0215 = 1, 0x0212, 0x0213, 0x021A
  EXPECT_TRUE(c.cool_mode);
  EXPECT_TRUE(c.heat_mode);
  EXPECT_TRUE(c.dry_mode);
  EXPECT_TRUE(c.auto_mode);
  EXPECT_TRUE(c.swing_vertical);
  EXPECT_TRUE(c.swing_horizontal);
  EXPECT_TRUE(c.eco);
  EXPECT_TRUE(c.freeze_protection);
  EXPECT_TRUE(c.turbo_cool);
  EXPECT_TRUE(c.turbo_heat);
  EXPECT_FALSE(c.filter_notice);  // 0x0217 = 0
  // 0x0216 = 1: no energy monitoring, as Midea's app reads it (C-04). The unit does answer group 4 with an
  // energy counter.
  EXPECT_FALSE(c.energy_stats);
  // No iECO (no 0x00E3), no fan speed entry (0x0210), no temperature ranges (0x0225): the defaults stay
  EXPECT_FALSE(c.ieco_cool());
  EXPECT_FALSE(c.ieco_heat());
  EXPECT_FALSE(c.fan_custom);
  EXPECT_FLOAT_EQ(c.heat_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.heat_max_temperature, 30.0f);
}

// Group 5 answered with 20 bytes, all 0: byte for byte the frame msmart-ng has from a unit without a
// humidity sensor (MsmartNgGroupDataTest.Humidity). Not the 21-byte layout, so the outdoor fan target
// and the compressor fields are not written (C-09).
TEST(OwnCapturesAuthorsComfeeUnitTest, GroupFiveShortLayout) {
  State state = marked_state();
  Capabilities c;
  ParseResult result = parse_into("aa1fac00000000000303c1210145000000000000000000000000000000001aed", state, c);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.indoor_humidity, 0);
  EXPECT_FALSE(state.defrost);
  EXPECT_EQ(state.outdoor_fan_target_speed, MARK_U16);
  EXPECT_EQ(state.compressor_current_runtime, MARK_U16);
  EXPECT_EQ(state.compressor_cumulative_hours, MARK_U16);
}

// Group 3 answered with 43 as its group byte (the authors_first_dimstal_unit unit answers with a plain 03), all 0.
TEST(OwnCapturesAuthorsComfeeUnitTest, GroupThree) {
  State state = marked_state();
  Capabilities c;
  ParseResult result = parse_into("aa1fac00000000000303c121014300000000000000000000000000000000f811", state, c);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_3);
  EXPECT_EQ(state.outdoor_fan_actual_speed, 0);
}

// Group 4, energy. Total 00 25 87 14 reads as 2587.14 kWh in BCD and 245941.2 kWh in binary. The Shelly
// metering this unit's supply read 2686.5 kWh at the time (since October 2024, standby included), so BCD is
// the right reading here. Real-time power 0 W: the Shelly showed a flat 20 W, the indoor unit idling with the
// compressor off. This unit reports 0x0216 = 1 in its capabilities, which Midea's app and msmart-ng read as no
// energy monitoring (C-04).
TEST(OwnCapturesAuthorsComfeeUnitTest, GroupFourEnergy) {
  State state;
  Capabilities c;
  ParseResult result = parse_into("aa1fac00000000000303c1210144002587140000000000000000000000003117", state, c);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_4);
  EXPECT_NEAR(state.total_energy, 2587.14f, 0.01f);
  EXPECT_NEAR(state.total_energy_binary, 245941.2f, 0.1f);
  EXPECT_FLOAT_EQ(state.real_time_power, 0.0f);
}

// C-10: the state query in the original Wi-Fi module's form, 41 81 00 ff and 16 zeros, sent by the
// dongle with message id 9a (2026-12-11). The unit answered with its full state, as it does for msmart-ng's
// form: heat at 17 C, the room at 17.5 C.
TEST(OwnCapturesAuthorsComfeeUnitTest, GetStateModuleForm) {
  EXPECT_EQ(slice(GetStateCommand{}.to_frame(0x9A), 10, -1), from_hex("418100ff000000000000000000000000000000009a9a"));
  State state;
  Capabilities capabilities;
  ParseResult result =
      parse_into("aa22ac00000000000303c00181667f7f00308000005542000000000000000000ad573b", state, capabilities);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(state.power_on);
  EXPECT_EQ(state.operational_mode, 4);
  EXPECT_FLOAT_EQ(state.target_temperature, 17.0f);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 17.5f);
}

}  // namespace esphome::mideai_protocol::testing::own_captures
