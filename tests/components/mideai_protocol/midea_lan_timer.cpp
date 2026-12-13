// Derived from midea-lan tests/devices/ac/message_ac_test.py (MIT), see midea_lan.md. Only the timer
// decoder: we do not write timers (C-13).

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>

#include "esphome/components/mideai_protocol/timer.h"

namespace esphome::mideai_protocol::testing::midea_lan {

// TestMessageACResponse.test_countdown_timer_minute_correction: 0x95 is 0x7F plus 330 / 15
struct ParseCase {
  uint8_t value;
  uint8_t correction;
  uint16_t minutes;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const ParseCase &c, std::ostream *os) {
  *os << "value " << int(c.value) << " correction " << int(c.correction);
}

class MideaLanCountdownParseTest : public ::testing::TestWithParam<ParseCase> {};

TEST_P(MideaLanCountdownParseTest, Parses) {
  const ParseCase &c = GetParam();
  EXPECT_EQ(parse_countdown_timer(c.value, c.correction), c.minutes);
}

INSTANTIATE_TEST_SUITE_P(Values, MideaLanCountdownParseTest,
                         ::testing::Values(ParseCase{0x95, 0, 330}, ParseCase{0x95, 1, 329}, ParseCase{0x7F, 0, 0}));

}  // namespace esphome::mideai_protocol::testing::midea_lan
