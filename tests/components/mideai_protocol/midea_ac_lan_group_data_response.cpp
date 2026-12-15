// Derived from midea_ac_lan tests/ac/test_group5_diagnostics.py (MIT), see midea_ac_lan.md.
//
// Real group 5 (0xC1, group 0x45) responses of two units, the diagnostic layout of C-09: eight frames, four
// each, as the unit sent them while its outdoor unit went through a defrost cycle. They are whole frames,
// header to checksum, and go through parse_frame.

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <string_view>
#include <vector>

#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::midea_ac_lan {

// One frame of a defrost cycle and what midea_ac_lan reads from it. The fan is the target (C-09), the
// runtime is in seconds (64 s steps), the hours are the compressor's cumulative hours.
struct CycleFrame {
  std::string_view hex;
  uint8_t phase;
  uint16_t fan_target_speed;
  uint16_t runtime;
  uint16_t hours;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const CycleFrame &c, std::ostream *os) { *os << c.hex; }

class MideaAcLanGroupFiveTest : public ::testing::TestWithParam<CycleFrame> {};

// test_group5_original_frame_updates: the phases inactive, starting, active and ending, in this order.
TEST_P(MideaAcLanGroupFiveTest, Decodes) {
  const CycleFrame &c = GetParam();
  std::vector<uint8_t> frame = from_hex(c.hex);
  State state;
  Capabilities capabilities;
  ParseResult result = parse_frame(frame.data(), frame.size(), state, capabilities);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.defrost_phase, c.phase);
  EXPECT_EQ(state.defrost, c.phase != DEFROST_PHASE_INACTIVE);
  EXPECT_EQ(state.outdoor_fan_target_speed, c.fan_target_speed);
  EXPECT_EQ(state.compressor_current_runtime, c.runtime);
  EXPECT_EQ(state.compressor_cumulative_hours, c.hours);
  EXPECT_EQ(state.indoor_humidity, 0);  // neither unit has a humidity sensor
}

// Subtype 0 (models 00000Q11 and 00000Q13, and an unknown one). The target is 824 RPM while starting.
INSTANTIATE_TEST_SUITE_P(
    SubtypeZero, MideaAcLanGroupFiveTest,
    ::testing::Values(CycleFrame{"aa20ac00000000000203c12101450054b03564000000000d1b1200cc9c00015671",
                                 DEFROST_PHASE_INACTIVE, 800, 832, 4635},
                      CycleFrame{"aa20ac00000000000203c1210145004eb0356700010000001c1200cc9c0001b124",
                                 DEFROST_PHASE_STARTING, 824, 0, 4636},
                      CycleFrame{"aa20ac00000000000203c1210145004eb0350000020000031c1200cc9c00015bdd",
                                 DEFROST_PHASE_ACTIVE, 0, 192, 4636},
                      CycleFrame{"aa20ac00000000000203c1210145004eb0356400030000001c1200cc9c0001f2e4",
                                 DEFROST_PHASE_ENDING, 800, 0, 4636}));

// Subtype 44204: the same layout, the target stays 800 RPM.
INSTANTIATE_TEST_SUITE_P(
    SubtypeFortyFourThousand, MideaAcLanGroupFiveTest,
    ::testing::Values(CycleFrame{"aa20ac00000000000203c12101450048cb32640000000022971200c69600019a9c",
                                 DEFROST_PHASE_INACTIVE, 800, 2176, 4759},
                      CycleFrame{"aa20ac00000000000203c12101450048cb32640001000000981200c69600012333",
                                 DEFROST_PHASE_STARTING, 800, 0, 4760},
                      CycleFrame{"aa20ac00000000000203c12101450048cb32000002000002981200c69600017a3d",
                                 DEFROST_PHASE_ACTIVE, 0, 128, 4760},
                      CycleFrame{"aa20ac00000000000203c12101450048cb32640003000000981200c696000190c4",
                                 DEFROST_PHASE_ENDING, 800, 0, 4760}));

}  // namespace esphome::mideai_protocol::testing::midea_ac_lan
