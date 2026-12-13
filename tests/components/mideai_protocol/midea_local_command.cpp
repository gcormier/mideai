// Derived from midea-local tests/devices/ac/message_ac_test.py (MIT), see midea_local.md.
//
// midea-local compares a command's body without message id and CRC-8 (`body[:-2]`), which is
// slice(frame, 10, -3) here. Only its filter reset is taken: the rest of its set state test is midea-lan's
// (MideaLanSetStateTest).

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/frame.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::midea_local {

static std::vector<uint8_t> body(const SetStateCommand &command) { return slice(command.to_frame(1), 10, -3); }

// TestMessageGeneralSet.test_general_set_body, `reset_filter`: midea-local sets byte 10 bit 7
// (`common_filter_reset`) and byte 22 bit 3 (`fresh_filter_reset`), as Midea's Lua.
// CONFLICT (C-28, decided): byte 22 bit 3 is also independent aux heat (midea-lan, Midea's Lua) and wind
// blowing (node-mideahvac). We send only byte 10 bit 7, which every source agrees on.
TEST(MideaLocalSetStateTest, FilterReset) {
  SetStateCommand command;
  const std::vector<uint8_t> without = body(command);
  command.filter_reset = true;
  const std::vector<uint8_t> with = body(command);
  ASSERT_EQ(with.size(), without.size());
  ASSERT_GT(with.size(), 22u);
  EXPECT_EQ(with[10], without[10] | 0x80);
  EXPECT_EQ(with[22], without[22]);  // midea-local: without[22] | 0x08
  for (size_t i = 0; i < with.size(); i++) {
    if (i != 10)
      EXPECT_EQ(with[i], without[i]) << i;
  }
}

// The reset is never read back: a set state built from what the unit reported does not reset the filter.
TEST(MideaLocalSetStateTest, FilterResetNotFromState) {
  State state;
  state.filter_alert = true;
  EXPECT_FALSE(SetStateCommand::from_state(state).filter_reset);
}

}  // namespace esphome::mideai_protocol::testing::midea_local
