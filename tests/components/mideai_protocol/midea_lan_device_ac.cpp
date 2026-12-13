// Derived from midea-lan tests/devices/ac/device_ac_test.py (MIT), see midea_lan.md.
//
// The parts of midea-lan's device tests that are protocol: frames decoded into the state, and set state built
// from it. The rest is in the device layer's tests (tests/components/mideai_link/midea_lan_device_ac_test.cpp and
// tests/components/mideai/climate/midea_lan_device_ac_test.cpp).

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/response.h"
#include "midea_lan_helpers.h"

namespace esphome::mideai_protocol::testing::midea_lan {

static constexpr FrameType QUERY = FrameType::FRAME_TYPE_QUERY;
static constexpr float TOLERANCE = 0.001f;

// The state of model 220F4047, subtype 8, ending in its CRC-8, from https://github.com/wuwentao/midea_ac_lan/issues/998
// (midea-lan's MODEL_220F4047_C0_BODY).
static const std::vector<uint8_t> MODEL_220F4047_C0 =
    from_hex("c00150667f7f0000000c002e200b0003000000000000000058020000f0ff533d");

// test_220f4047_c0_temperature_encoding_is_exactly_gated: the standard decoding of this capture, which midea-lan keeps
// for every model but 220F4047 subtype 8. The target is from test_process_message_0x7e_temperatures_are_gated_by_model,
// which reads the same body. Not taken: midea-lan reads this model's indoor temperature as byte 11 / 2 (23.3 here) and
// its outdoor 0x20 as no reading. That needs the model (SN8), which mideai does not know (TODO.md).
// CONFLICT (C-02): byte 2 says 16.5 C, byte 13 says 23.5 C. midea-lan reads byte 2 (16.5); mideai byte 13, as Midea's
// Lua.
TEST(MideaLanDeviceAcTest, Model220F4047StandardDecoding) {
  State state;
  EXPECT_EQ(parse_body(QUERY, MODEL_220F4047_C0, state), ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_NEAR(state.indoor_temperature, -2.3f, TOLERANCE);
  EXPECT_NEAR(state.outdoor_temperature, -9.0f, TOLERANCE);
  // CHANGED: midea-lan expects 16.5
  EXPECT_NEAR(state.target_temperature, 23.5f, TOLERANCE);
}

// test_target_temperature_set_preserves_follow_me: a state with follow me on, set by the remote (byte 8 bit 7). Set
// state built from it keeps the flag (byte 8 bit 7 of its body), so a change of the target does not end follow me.
TEST(MideaLanDeviceAcTest, SetStateKeepsFollowMe) {
  State state;
  parse_body(QUERY, from_hex("c00185507f7f00308000005e3000000000000000000000c3"), state);
  ASSERT_TRUE(state.follow_me);
  SetStateCommand command = SetStateCommand::from_state(state);
  command.target_temperature = 20.0f;
  EXPECT_TRUE(command.follow_me);
  const std::vector<uint8_t> frame = to_vector(command.to_frame(0x01));
  EXPECT_EQ(frame[10], 0x40);
  EXPECT_NE(frame[10 + 8] & 0x80, 0);
}

// test_c0_timers_update_attributes: power off in 120 minutes (0x88 is 0x7F + 9 quarter hours, less 15 in byte 6's
// low nibble), power on not set (0x7F)
TEST(MideaLanDeviceAcTest, StateTimers) {
  State state;
  parse_body(QUERY, body_of(24, {{0, 0xC0}, {1, 0x01}, {4, 0x7F}, {5, 0x88}, {6, 0xFF}}), state);
  EXPECT_EQ(state.power_off_timer, 120);
  EXPECT_EQ(state.power_on_timer, 0);
}

}  // namespace esphome::mideai_protocol::testing::midea_lan
