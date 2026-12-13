// Derived from midea-lan tests/devices/ac/message_ac_test.py (MIT), see midea_lan.md.
//
// Group data responses (0xC1). Bodies are synthetic unless stated; they end in a byte midea-lan strips as
// the frame checksum, see visible() in midea_lan_helpers.h.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <ostream>
#include <string_view>
#include <utility>
#include <vector>

#include "esphome/components/mideai_protocol/response.h"
#include "midea_lan_helpers.h"

namespace esphome::mideai_protocol::testing::midea_lan {

static constexpr FrameType QUERY = FrameType::FRAME_TYPE_QUERY;
static constexpr FrameType REPORT = FrameType::FRAME_TYPE_REPORT;

static ParseOptions format(PowerFormat power_format) {
  ParseOptions options;
  options.power_format = power_format;
  return options;
}

// Energy counters are large; compare to a millionth of the value, as a float holds about 7 digits.
static void expect_close(float actual, double expected) {
  EXPECT_NEAR(actual, expected, std::fabs(expected) * 1e-6 + 1e-6);
}

static std::vector<uint8_t> group_four(std::initializer_list<std::pair<size_t, uint8_t>> set) {
  std::vector<uint8_t> body = body_of(20, set);
  body[0] = 0xC1;
  body[3] = 0x44;
  return body;
}

// test_message_query_c1_unknown_method: midea-lan's analysis method 5 does not exist, every value is 0
TEST(MideaLanGroupDataTest, UnknownPowerFormat) {
  State state = marked_state();
  parse_body(QUERY, group_four({{4, 0x12}, {16, 0x11}}), state, format(static_cast<PowerFormat>(5)));
  EXPECT_FLOAT_EQ(state.total_energy, 0.0f);
  EXPECT_FLOAT_EQ(state.current_energy, 0.0f);
  EXPECT_FLOAT_EQ(state.real_time_power, 0.0f);
}

// test_message_query_c1_method1: BCD
TEST(MideaLanGroupDataTest, Bcd) {
  State state;
  parse_body(QUERY,
             group_four({{4, 0x12},
                         {5, 0x34},
                         {6, 0x56},
                         {7, 0x78},
                         {12, 0x87},
                         {13, 0x65},
                         {14, 0x43},
                         {15, 0x21},
                         {16, 0x11},
                         {17, 0x22},
                         {18, 0x33}}),
             state, format(PowerFormat::POWER_FORMAT_BCD));
  expect_close(state.total_energy, 12345678 / 100.0);
  expect_close(state.current_energy, 87654321 / 100.0);
  expect_close(state.real_time_power, 112233 / 10.0);
}

// test_message_query_c1_method2, test_message_query_c1_method12: binary, energy in 0.1 or 0.01 kWh
class MideaLanBinaryPowerTest : public ::testing::TestWithParam<PowerFormat> {};

TEST_P(MideaLanBinaryPowerTest, Decodes) {
  const double divisor = GetParam() == PowerFormat::POWER_FORMAT_BINARY ? 10.0 : 100.0;
  State state;
  parse_body(QUERY,
             group_four({{4, 0x01},
                         {5, 0x23},
                         {6, 0x45},
                         {7, 0x67},
                         {12, 0x89},
                         {13, 0xAB},
                         {14, 0xCD},
                         {15, 0xEF},
                         {16, 0x12},
                         {17, 0x34},
                         {18, 0x56}}),
             state, format(GetParam()));
  expect_close(state.total_energy, 0x01234567 / divisor);
  expect_close(state.current_energy, 0x89ABCDEF / divisor);
  expect_close(state.real_time_power, 0x123456 / 10.0);
}

INSTANTIATE_TEST_SUITE_P(Formats, MideaLanBinaryPowerTest,
                         ::testing::Values(PowerFormat::POWER_FORMAT_BINARY, PowerFormat::POWER_FORMAT_BINARY_CENTI));

// test_message_query_c1_bcd_energy_binary_power: frames captured with BCD energy and binary watts
struct PowerSample {
  std::string_view hex;
  double total;
  double current;
  double power;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const PowerSample &c, std::ostream *os) { *os << c.hex; }

class MideaLanBcdEnergyBinaryPowerTest : public ::testing::TestWithParam<PowerSample> {};

TEST_P(MideaLanBcdEnergyBinaryPowerTest, Decodes) {
  const PowerSample &c = GetParam();
  State state;
  parse_body(QUERY, from_hex(c.hex), state, format(PowerFormat::POWER_FORMAT_BCD_ENERGY_BINARY_POWER));
  expect_close(state.total_energy, c.total);
  expect_close(state.current_energy, c.current);
  expect_close(state.real_time_power, c.power);
}

INSTANTIATE_TEST_SUITE_P(
    Samples, MideaLanBcdEnergyBinaryPowerTest,
    ::testing::Values(PowerSample{"c12101440000005800000000000000160016b700000001a9", 0.58, 0.16, 581.5},
                      PowerSample{"c12101440000005900000000000000170016a30000000105", 0.59, 0.17, 579.5},
                      PowerSample{"c12101440000005a000000000000001800162b0000000187", 0.60, 0.18, 567.5}));

// test_message_query_c1_method3: midea-lan's default when no format is configured. Each byte is a
// binary number from 0 to 99 (here above 99, as in midea-lan's test), weighted by powers of 100.
TEST(MideaLanGroupDataTest, Mixed) {
  State state;
  parse_body(QUERY,
             group_four({{4, 0x12},
                         {5, 0x34},
                         {6, 0x56},
                         {7, 0x78},
                         {12, 0x87},
                         {13, 0x65},
                         {14, 0x43},
                         {15, 0x21},
                         {16, 0x11},
                         {17, 0x22},
                         {18, 0x33}}),
             state, format(PowerFormat::POWER_FORMAT_MIXED));
  expect_close(state.total_energy, (0x12 * 1000000.0 + 0x34 * 10000 + 0x56 * 100 + 0x78) / 100);
  expect_close(state.current_energy, (0x87 * 1000000.0 + 0x65 * 10000 + 0x43 * 100 + 0x21) / 100);
  expect_close(state.real_time_power, (0x11 * 10000.0 + 0x22 * 100 + 0x33) / 10);
}

// test_message_query_c1_0x40: group 0 carries no energy
TEST(MideaLanGroupDataTest, GroupZeroHasNoEnergy) {
  State state = marked_state();
  parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, 0x40}}), state);
  EXPECT_EQ(state.total_energy, MARK_FLOAT);
  EXPECT_EQ(state.current_energy, MARK_FLOAT);
  EXPECT_EQ(state.real_time_power, MARK_FLOAT);
}

// test_message_query_c1_0x41: compressor and temperatures
TEST(MideaLanGroupDataTest, GroupOne) {
  State state;
  EXPECT_EQ(parse_body(QUERY,
                       body_of(20, {{0, 0xC1},
                                    {3, 0x41},
                                    {4, 28},     // compressor frequency
                                    {5, 25},     // target compressor frequency
                                    {7, 1},      // compressor current
                                    {8, 232},    // compressor voltage
                                    {10, 71},    // T1: (71 - 30) / 2
                                    {11, 38},    // T2: (38 - 30) / 2
                                    {12, 102},   // T3: (102 - 50) / 2
                                    {13, 88},    // T4: (88 - 50) / 2
                                    {14, 36}}),  // TP
                       state),
            ResponseType::RESPONSE_TYPE_GROUP_1);
  EXPECT_EQ(state.compressor_frequency, 28);
  EXPECT_EQ(state.target_compressor_frequency, 25);
  EXPECT_EQ(state.compressor_current, 1);
  EXPECT_EQ(state.compressor_voltage, 232);
  EXPECT_FLOAT_EQ(state.indoor_ambient_temperature, 20.5f);
  EXPECT_FLOAT_EQ(state.indoor_coil_temperature, 4.0f);
  EXPECT_FLOAT_EQ(state.outdoor_coil_temperature, 26.0f);
  EXPECT_FLOAT_EQ(state.outdoor_ambient_temperature, 19.0f);
  EXPECT_EQ(state.discharge_pipe_temperature, 36);
}

// test_message_query_c1_0x41_short_body
TEST(MideaLanGroupDataTest, GroupOneShort) {
  State state = marked_state();
  parse_body(QUERY, body_of(10, {{0, 0xC1}, {3, 0x41}}), state);
  EXPECT_EQ(state.compressor_frequency, MARK_U8);
  EXPECT_EQ(state.discharge_pipe_temperature, MARK_U8);
}

// test_message_query_c1_0x42, _idle: fan speeds in steps of 8 rpm, water pump byte 8 bit 0x10
TEST(MideaLanGroupDataTest, GroupTwo) {
  State state;
  EXPECT_EQ(parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, 0x42}, {4, 52}, {5, 53}, {8, 0x10}}), state),
            ResponseType::RESPONSE_TYPE_GROUP_2);
  EXPECT_EQ(state.indoor_fan_target_speed, 416);
  EXPECT_EQ(state.indoor_fan_actual_speed, 424);
  EXPECT_TRUE(state.water_pump_running);

  parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, 0x42}}), state);
  EXPECT_EQ(state.indoor_fan_actual_speed, 0);
  EXPECT_FALSE(state.water_pump_running);
}

// test_message_query_c1_0x42_short_body: midea-lan needs 9 bytes counting the CRC, a payload of 8
// CHANGED: midea-lan's body is 9 bytes; 8 here.
TEST(MideaLanGroupDataTest, GroupTwoShort) {
  State state = marked_state();
  state.water_pump_running = true;
  parse_body(QUERY, body_of(8, {{0, 0xC1}, {3, 0x42}}), state);
  EXPECT_EQ(state.indoor_fan_actual_speed, MARK_U16);
  EXPECT_TRUE(state.water_pump_running);
}

// test_message_query_c1_group_three: outdoor fan speed in steps of 8 rpm, with group byte 0x03 or 0x43
class MideaLanGroupThreeTest : public ::testing::TestWithParam<uint8_t> {};

TEST_P(MideaLanGroupThreeTest, Decodes) {
  State state;
  EXPECT_EQ(parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, GetParam()}, {10, 99}}), state),
            ResponseType::RESPONSE_TYPE_GROUP_3);
  EXPECT_EQ(state.outdoor_fan_actual_speed, 792);
}

INSTANTIATE_TEST_SUITE_P(GroupBytes, MideaLanGroupThreeTest, ::testing::Values(0x03, 0x43));

// test_message_query_c1_group_three_zero, _short_body
TEST(MideaLanGroupDataTest, GroupThreeZeroAndShort) {
  State state = marked_state();
  parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, 0x43}}), state);
  EXPECT_EQ(state.outdoor_fan_actual_speed, 0);

  state = marked_state();
  parse_body(QUERY, body_of(10, {{0, 0xC1}, {3, 0x43}}), state);
  EXPECT_EQ(state.outdoor_fan_actual_speed, MARK_U16);
}

// test_message_query_c1_0x47, _short_body: midea-lan's compressor_power is msmart-ng's outdoor unit power
TEST(MideaLanGroupDataTest, GroupSeven) {
  State state = marked_state();
  parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, 0x47}, {10, 13}, {11, 1}}), state);
  EXPECT_EQ(state.outdoor_unit_power, 269);

  state = marked_state();
  parse_body(QUERY, body_of(10, {{0, 0xC1}, {3, 0x47}}), state);
  EXPECT_EQ(state.outdoor_unit_power, MARK_U16);
}

// test_captured_c1_0x41_response: model 22390001, sub type 8
TEST(MideaLanGroupDataTest, CapturedGroupOne) {
  State state;
  ParseResult result = parse_hex("aa29ac00000000000803c12101412b2b0403d6005446736c2600000000000000"
                                 "00000000000000019e8b",
                                 state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(state.compressor_frequency, 43);
  EXPECT_EQ(state.target_compressor_frequency, 43);
  EXPECT_EQ(state.compressor_current, 3);
  EXPECT_EQ(state.compressor_voltage, 214);
}

// test_short_c1_response_does_not_raise, test_recognized_short_c1_response_does_not_raise
TEST(MideaLanGroupDataTest, ShortResponses) {
  State state;
  parse_body(QUERY, {0xC1, 0x00, 0x00}, state);
  for (uint8_t group : {0x40, 0x41, 0x42, 0x44, 0x45, 0x47})
    parse_body(QUERY, {0xC1, 0x00, 0x00, group, 0x00}, state);
}

// test_unknown_c1_group_stays_unparsed
TEST(MideaLanGroupDataTest, UnknownGroup) {
  State state = marked_state();
  parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, 0x46}}), state);
  EXPECT_EQ(state.compressor_frequency, MARK_U8);
  EXPECT_EQ(state.total_energy, MARK_FLOAT);
  EXPECT_EQ(state.indoor_humidity, MARK_U8);
}

// test_message_query_c1_0x45: indoor humidity at byte 4. midea-lan reads 0 as no humidity (None); here
// that is 0.
TEST(MideaLanGroupDataTest, GroupFiveHumidity) {
  State state;
  EXPECT_EQ(parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, 0x45}, {4, 55}}), state),
            ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.indoor_humidity, 55);

  parse_body(QUERY, body_of(20, {{0, 0xC1}, {3, 0x45}}), state);
  EXPECT_EQ(state.indoor_humidity, 0);
}

// test_message_query_c1_0x45_defrost: frames from mill1000/midea-msmart#248, also in msmart-ng's tests
struct DefrostCase {
  std::string_view hex;
  bool defrost;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const DefrostCase &c, std::ostream *os) { *os << c.hex; }

class MideaLanDefrostTest : public ::testing::TestWithParam<DefrostCase> {};

TEST_P(MideaLanDefrostTest, Decodes) {
  State state;
  state.defrost = !GetParam().defrost;
  parse_body(QUERY, from_hex(GetParam().hex), state);
  EXPECT_EQ(state.indoor_humidity, 30);
  EXPECT_EQ(state.defrost, GetParam().defrost);
}

INSTANTIATE_TEST_SUITE_P(Frames, MideaLanDefrostTest,
                         ::testing::Values(DefrostCase{"c12101451e4f2b5e003c01000000692900cf7e0001bb38", true},
                                           DefrostCase{"c12101451e4dcf5e611f00000052ad2900cf7e0002", false}));

// The diagnostic layout of group 5: a 21-byte payload, 22 bytes with the CRC-8 that ends it here, as
// midea-lan counts it. Byte 10 is the defrost phase, bytes 14 and 15 the compressor's cumulative hours
// (little endian). parse_body() strips the CRC.
static constexpr std::string_view DIAGNOSTIC = "c1210145004aae356400000000501a1200cc9c000182";

// test_message_query_c1_0x45_diagnostic_boundaries: phases above 3 and hours 0 or 0xFFFF are unknown
struct DiagnosticCase {
  uint8_t phase;
  uint16_t hours;
  uint8_t expected_phase;
  uint16_t expected_hours;  // 0: unknown
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const DiagnosticCase &c, std::ostream *os) {
  *os << "phase " << int(c.phase) << " hours " << c.hours;
}

// CHANGED: midea-lan passes the CRC-8 to its parser as the body's last byte; here it is stripped, as
// parse_frame does.
class MideaLanDiagnosticTest : public ::testing::TestWithParam<DiagnosticCase> {};

TEST_P(MideaLanDiagnosticTest, Decodes) {
  const DiagnosticCase &c = GetParam();
  std::vector<uint8_t> body = from_hex(DIAGNOSTIC);
  body[10] = c.phase;
  body[14] = c.hours & 0xFF;
  body[15] = c.hours >> 8;
  State state;
  parse_body(QUERY, body, state);
  EXPECT_EQ(state.defrost, c.phase != 0);
  EXPECT_EQ(state.defrost_phase, c.expected_phase);
  EXPECT_EQ(state.compressor_cumulative_hours, c.expected_hours);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, MideaLanDiagnosticTest,
                         ::testing::Values(DiagnosticCase{0, 0x0000, DEFROST_PHASE_INACTIVE, 0},
                                           DiagnosticCase{1, 0x0001, DEFROST_PHASE_STARTING, 1},
                                           DiagnosticCase{2, 0x00FF, DEFROST_PHASE_ACTIVE, 255},
                                           DiagnosticCase{3, 0x0100, DEFROST_PHASE_ENDING, 256},
                                           DiagnosticCase{4, 0xFFFE, DEFROST_PHASE_UNKNOWN, 65534},
                                           DiagnosticCase{0xFF, 0xFFFF, DEFROST_PHASE_UNKNOWN, 0}));

static void expect_no_diagnostics(const State &state) {
  EXPECT_EQ(state.defrost_phase, MARK_U8);
  EXPECT_EQ(state.compressor_cumulative_hours, MARK_U16);
  EXPECT_EQ(state.outdoor_fan_target_speed, MARK_U16);
  EXPECT_EQ(state.compressor_current_runtime, MARK_U16);
}

// test_message_query_c1_0x45_diagnostics_require_verified_layout: the diagnostic fields only come from a
// group 5 query response with header c1 21 01 45 and a 21-byte payload (22 in midea-lan, counting the CRC).
// The lengths below are payload lengths.
// CONFLICT (C-09, settled for midea-lan by a capture): msmart-ng reads byte 8 of every group 5 response as the
// outdoor fan speed.
// CHANGED: midea-lan's lengths count the CRC-8 (22 for the layout, 23 for the longer one); these are
// payload lengths, one less. The CRC-8 is no longer set, as the frame checks it.
struct LayoutCase {
  std::string_view header;
  size_t length;
  FrameType frame_type;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const LayoutCase &c, std::ostream *os) {
  *os << c.header << " length " << c.length << " frame type " << int(c.frame_type);
}

class MideaLanDiagnosticLayoutTest : public ::testing::TestWithParam<LayoutCase> {};

TEST_P(MideaLanDiagnosticLayoutTest, IgnoresOtherLayouts) {
  const LayoutCase &c = GetParam();
  std::vector<uint8_t> body(std::max<size_t>(23, c.length), 0);
  std::vector<uint8_t> header = from_hex(c.header);
  std::copy(header.begin(), header.end(), body.begin());
  body[4] = 55;
  body[10] = 2;
  body[14] = 0x1A;
  body.resize(c.length);
  body.push_back(0x00);  // stripped by parse_body()

  State state = marked_state();
  state.defrost = false;
  parse_body(c.frame_type, body, state);
  expect_no_diagnostics(state);
  if (c.header == "c1210145" && c.frame_type == QUERY) {
    EXPECT_TRUE(state.defrost);
    EXPECT_EQ(state.indoor_humidity, 55);
  }
}

INSTANTIATE_TEST_SUITE_P(Layouts, MideaLanDiagnosticLayoutTest,
                         ::testing::Values(LayoutCase{"c1210145", 11, QUERY},     // defrost byte, no hours
                                           LayoutCase{"c1210145", 15, QUERY},     // low hours byte only
                                           LayoutCase{"c1210145", 16, QUERY},     // both hours bytes, truncated
                                           LayoutCase{"c1210145", 22, QUERY},     // unverified longer layout
                                           LayoutCase{"c1020145", 21, QUERY},     // C1-02 service protocol
                                           LayoutCase{"c1020145", 80, QUERY},     // long service response
                                           LayoutCase{"c1010145", 21, QUERY},     // other C1 selector
                                           LayoutCase{"c1210245", 21, QUERY},     // other C1 format byte
                                           LayoutCase{"c1210144", 21, QUERY},     // other group
                                           LayoutCase{"c1210145", 21, REPORT}));  // not a query response

// test_message_query_c1_0x45_diagnostics_require_valid_crc: midea-lan checks the CRC that ends its body,
// which is the frame's CRC. Here the frame is checked before its payload is decoded.
// CHANGED: midea-lan breaks the CRC-8 in the body it parses; here the frame carries the broken CRC-8 and
// parse_frame must reject it.
TEST(MideaLanGroupDataTest, DiagnosticsNeedValidCrc) {
  std::vector<uint8_t> frame = from_hex("aa20ac00000000000803");
  std::vector<uint8_t> body = from_hex(DIAGNOSTIC);
  body.back() ^= 0x01;
  frame.insert(frame.end(), body.begin(), body.end());
  frame.push_back(0x00);
  refresh_checksum(frame);
  State state = marked_state();
  Capabilities capabilities;
  EXPECT_EQ(parse_frame(frame.data(), frame.size(), state, capabilities).error, FrameError::FRAME_ERROR_PAYLOAD_CRC);
  expect_no_diagnostics(state);
}

// test_message_query_c1_0x45_short_body_no_defrost: without byte 10, defrost is not written
TEST(MideaLanGroupDataTest, GroupFiveWithoutDefrostByte) {
  State state;
  state.defrost = true;
  parse_body(QUERY, {0xC1, 0x21, 0x01, 0x45, 55, 0, 0, 0, 0, 0, 0}, state);
  EXPECT_EQ(state.indoor_humidity, 55);
  EXPECT_TRUE(state.defrost);
}

}  // namespace esphome::mideai_protocol::testing::midea_lan
