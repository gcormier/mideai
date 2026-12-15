// Derived from msmart-ng msmart/device/AC/test_command.py (MIT), see msmart_ng.md.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <ostream>
#include <string_view>
#include <vector>

#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::msmart_ng {

// Temperatures are reported in steps of 0.1 or 0.5 degrees.
static constexpr float TEMPERATURE_TOLERANCE = 0.001f;

struct StateCase {
  std::string_view source;
  std::string_view hex;
  float target;
  float indoor;
  float outdoor;  // NAN when the unit does not report it
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const StateCase &c, std::ostream *os) { *os << c.source << ": " << c.hex; }

static void expect_temperatures(const State &state, const StateCase &c) {
  EXPECT_NEAR(state.target_temperature, c.target, TEMPERATURE_TOLERANCE) << c.source;
  EXPECT_NEAR(state.indoor_temperature, c.indoor, TEMPERATURE_TOLERANCE) << c.source;
  if (std::isnan(c.outdoor)) {
    EXPECT_TRUE(std::isnan(state.outdoor_temperature)) << c.source;
  } else {
    EXPECT_NEAR(state.outdoor_temperature, c.outdoor, TEMPERATURE_TOLERANCE) << c.source;
  }
}

// Whole frames: test_message_checksum, test_message_v2, test_message_v3 and the frames of
// test_message_additional_precision
class MsmartNgStateFrameTest : public ::testing::TestWithParam<StateCase> {};

TEST_P(MsmartNgStateFrameTest, Decodes) {
  const StateCase &c = GetParam();
  std::vector<uint8_t> frame = from_hex(c.hex);
  State state;
  Capabilities capabilities;

  ParseResult result = parse_frame(frame.data(), frame.size(), state, capabilities);

  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE) << c.source;
  ASSERT_EQ(result.type, ResponseType::RESPONSE_TYPE_STATE) << c.source;
  expect_temperatures(state, c);
}

INSTANTIATE_TEST_SUITE_P(
    Frames, MsmartNgStateFrameTest,
    ::testing::Values(
        // V3 state response with the checksum in place of the CRC, and shorter than expected
        StateCase{"https://github.com/mill1000/midea-ac-py/issues/11#issuecomment-1650647625",
                  "aa1eac00000000000003c0004b1e7f7f000000000069630000000000000d33", 27.0f, 27.5f, 24.5f},
        StateCase{"V2 state response", "aa22ac00000000000303c0014566000000300010045eff00000000000000000069fdb9", 21.0f,
                  22.0f, NAN},
        StateCase{"V3 state response", "aa23ac00000000000303c00145660000003c0010045c6b20000000000000000000020d79",
                  21.0f, 21.0f, 28.5f},
        // Additional temperature precision bits
        StateCase{"https://github.com/mill1000/midea-msmart/issues/89#issuecomment-1783316836",
                  "aa23ac00000000000203c00188647f7f000000000063450c0056190000000000000497c3", 24.0f, 24.6f, 9.5f},
        StateCase{"https://github.com/mill1000/midea-msmart/issues/89#issuecomment-1782352164",
                  "aa23ac00000000000203c00188647f7f000000000067450c00750000000000000001a3b0", 24.0f, 26.5f, 9.7f},
        StateCase{"midea-msmart issue 89, no comment given",
                  "aa23ac00000000000203c00188647f7f000080000064450c00501d00000000000001508e", 24.0f, 25.0f, 9.5f}));

// Payloads only: test_message_additional_precision. Target values corrected from what the user reported.
// https://github.com/mill1000/midea-ac-py/issues/39#issuecomment-1729884851
class MsmartNgStatePayloadTest : public ::testing::TestWithParam<StateCase> {};

TEST_P(MsmartNgStatePayloadTest, Decodes) {
  const StateCase &c = GetParam();
  std::vector<uint8_t> payload = from_hex(c.hex);
  State state;

  parse_state(payload.data(), payload.size(), state);

  expect_temperatures(state, c);
}

static constexpr std::string_view ISSUE_39 =
    "https://github.com/mill1000/midea-ac-py/issues/39#issuecomment-1729884851";

INSTANTIATE_TEST_SUITE_P(
    Payloads, MsmartNgStatePayloadTest,
    ::testing::Values(StateCase{ISSUE_39, "c00181667f7f003c00000060560400420000000000000048", 16.0f, 23.2f, 18.4f},
                      StateCase{ISSUE_39, "c00191667f7f003c00000060560400440000000000000049", 16.5f, 23.4f, 18.4f},
                      StateCase{ISSUE_39, "c00181667f7f003c0000006156050036000000000000004a", 17.0f, 23.6f, 18.3f},
                      StateCase{ISSUE_39, "c00191667f7f003c0000006156050028000000000000004b", 17.5f, 23.8f, 18.2f},
                      StateCase{ISSUE_39, "c00182667f7f003c0000006156060028000000000000004c", 18.0f, 23.8f, 18.2f},
                      StateCase{ISSUE_39, "c00192667f7f003c0000006156060028000000000000004d", 18.5f, 23.8f, 18.2f},
                      StateCase{ISSUE_39, "c00183667f7f003c0000006156070028000000000000004e", 19.0f, 23.8f, 18.2f},
                      StateCase{ISSUE_39, "c00193667f7f003c00000061570700550000000000000050", 19.5f, 23.5f, 18.5f}));

// test_target_temperature. msmart-ng keys this table by target, so its two Midea U-shaped entries
// replace the first two; here every payload is checked.
struct TargetCase {
  std::string_view source;
  std::string_view hex;
  float target;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const TargetCase &c, std::ostream *os) { *os << c.source << ": " << c.hex; }

class MsmartNgTargetTemperatureTest : public ::testing::TestWithParam<TargetCase> {};

TEST_P(MsmartNgTargetTemperatureTest, Decodes) {
  const TargetCase &c = GetParam();
  std::vector<uint8_t> payload = from_hex(c.hex);
  State state;

  parse_state(payload.data(), payload.size(), state);

  EXPECT_NEAR(state.target_temperature, c.target, TEMPERATURE_TOLERANCE) << c.source;
}

INSTANTIATE_TEST_SUITE_P(
    Payloads, MsmartNgTargetTemperatureTest,
    ::testing::Values(TargetCase{ISSUE_39, "c00181667f7f003c00000060560400420000000000000048", 16.0f},
                      TargetCase{ISSUE_39, "c00191667f7f003c00000060560400440000000000000049", 16.5f},
                      TargetCase{ISSUE_39, "c00181667f7f003c0000006156050036000000000000004a", 17.0f},
                      TargetCase{ISSUE_39, "c00191667f7f003c0000006156050028000000000000004b", 17.5f},
                      TargetCase{ISSUE_39, "c00182667f7f003c0000006156060028000000000000004c", 18.0f},
                      TargetCase{ISSUE_39, "c00192667f7f003c0000006156060028000000000000004d", 18.5f},
                      TargetCase{ISSUE_39, "c00183667f7f003c0000006156070028000000000000004e", 19.0f},
                      TargetCase{ISSUE_39, "c00193667f7f003c00000061570700550000000000000050", 19.5f},
                      TargetCase{"Midea U-shaped", "c00040660000003c00000062680400000000000000000004", 16.0f},
                      TargetCase{"Midea U-shaped", "c00050660000003c00000062670400000000000000000004", 16.5f}));

}  // namespace esphome::mideai_protocol::testing::msmart_ng
