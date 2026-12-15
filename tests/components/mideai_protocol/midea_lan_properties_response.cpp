// Derived from midea-lan tests/devices/ac/message_ac_test.py (MIT), see midea_lan.md.
//
// Properties responses (0xB0, 0xB1), and the status payload (property 0x7E) in properties responses and
// capabilities notifications. Properties entries are id (little endian), result, length, value.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ostream>
#include <string_view>
#include <vector>

#include "esphome/components/mideai_protocol/response.h"
#include "midea_lan_helpers.h"

namespace esphome::mideai_protocol::testing::midea_lan {

static constexpr FrameType QUERY = FrameType::FRAME_TYPE_QUERY;
static constexpr FrameType NOTIFY = FrameType::FRAME_TYPE_NOTIFY;
static constexpr float TOLERANCE = 0.001f;

// One entry with a one-byte value, as a properties response with a trailing checksum byte.
static std::vector<uint8_t> one_property(uint8_t response_id, uint16_t id, std::vector<uint8_t> value) {
  std::vector<uint8_t> body{response_id,
                            0x01,
                            static_cast<uint8_t>(id & 0xFF),
                            static_cast<uint8_t>(id >> 8),
                            0x00,
                            static_cast<uint8_t>(value.size())};
  body.insert(body.end(), value.begin(), value.end());
  body.push_back(0x00);
  return body;
}

// test_message_notify2_b0: a notification (frame type 0x05) with five properties.
// CONFLICT (C-07, decided for midea-lan): msmart-ng does not decode indoor humidity from properties
// (msmart_ng_properties_response.cpp).
TEST(MideaLanPropertiesTest, Notification) {
  std::vector<uint8_t> body = body_of(29, {{0, 0xB0},
                                           {1, 0x05},
                                           {2, 0x42},
                                           {5, 0x01},
                                           {6, 0x02},  // breeze away (indirect wind) on
                                           {7, 0x15},
                                           {10, 0x01},
                                           {11, 30},  // indoor humidity
                                           {12, 0x18},
                                           {15, 0x01},
                                           {16, 0x01},  // breezeless on
                                           {17, 0x17},
                                           {20, 0x01},
                                           {21, 0x01},  // screen display on
                                           // midea-lan fresh_air_1: power, speed 10. Id 0x0233 is the
                                           // guide strip type (C-08).
                                           {22, 0x33},
                                           {23, 0x02},
                                           {25, 0x02},
                                           {26, 0x02},
                                           {27, 10}});
  State state;
  parse_body(NOTIFY, body, state);
  EXPECT_TRUE(state.breeze_away);
  EXPECT_EQ(state.indoor_humidity, 30);
  EXPECT_TRUE(state.breezeless);
  // midea-lan sets screen_display_alternate and screen_display_new; here that is display_on
  EXPECT_TRUE(state.display_on);
  // CONFLICT (C-08, decided for Midea's Lua and app): midea-lan reads id 0x0233 as fresh air on at speed 10.
  // Here it only says the unit has guide strips.
  EXPECT_FALSE(state.fresh_air_power);
  EXPECT_EQ(state.fresh_air, 0);
  EXPECT_TRUE(state.guide_strips);

  // The same with fresh air on id 0x004B (midea-lan fresh_air_2): power, speed 20
  body[22] = 0x4B;
  body[23] = 0x00;
  body[26] = 0x01;
  body[27] = 20;
  state = State{};
  parse_body(NOTIFY, body, state);
  EXPECT_TRUE(state.fresh_air_power);
  EXPECT_EQ(state.fresh_air, 20);
}

// test_message_notify2_b0_rate_select
TEST(MideaLanPropertiesTest, RateSelect) {
  State state;
  parse_body(NOTIFY, one_property(0xB0, 0x0048, {40}), state);
  EXPECT_EQ(state.rate_select, 40);
}

// test_message_notify2_b0_out_silent: any value but 0 is on.
// CONFLICT (C-06, decided for Midea's app and midea-lan): msmart-ng takes only 0x03 as on.
struct OutSilentCase {
  uint8_t raw;
  bool expected;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const OutSilentCase &c, std::ostream *os) { *os << "raw " << int(c.raw); }

class MideaLanOutSilentTest : public ::testing::TestWithParam<OutSilentCase> {};

TEST_P(MideaLanOutSilentTest, Decodes) {
  State state;
  state.out_silent = !GetParam().expected;
  parse_body(NOTIFY, one_property(0xB0, 0x00CD, {GetParam().raw}), state);
  EXPECT_EQ(state.out_silent, GetParam().expected);
}

INSTANTIATE_TEST_SUITE_P(Values, MideaLanOutSilentTest,
                         ::testing::Values(OutSilentCase{0x03, true}, OutSilentCase{0x02, true},
                                           OutSilentCase{0x01, true}, OutSilentCase{0x00, false}));

// test_message_query_b1_self_clean_active, test_message_query_b1_tag_only_states, test_message_b1_sound:
// flags from a query response
struct FlagCase {
  const char *name;
  uint16_t id;
  uint8_t raw;
  bool State::*field;
  bool expected;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const FlagCase &c, std::ostream *os) { *os << c.name << " raw " << int(c.raw); }

class MideaLanPropertyFlagTest : public ::testing::TestWithParam<FlagCase> {};

TEST_P(MideaLanPropertyFlagTest, Decodes) {
  const FlagCase &c = GetParam();
  State state;
  state.*c.field = !c.expected;
  parse_body(QUERY, one_property(0xB1, c.id, {c.raw}), state);
  EXPECT_EQ(state.*c.field, c.expected) << c.name;
}

INSTANTIATE_TEST_SUITE_P(Flags, MideaLanPropertyFlagTest,
                         ::testing::Values(FlagCase{"self clean", 0x0039, 0x01, &State::self_clean, true},
                                           FlagCase{"self clean", 0x0039, 0x00, &State::self_clean, false},
                                           FlagCase{"light sensitive", 0x0208, 0x03, &State::light_sensitive, true},
                                           FlagCase{"light sensitive", 0x0208, 0x00, &State::light_sensitive, false},
                                           FlagCase{"degerming", 0x005A, 0x01, &State::degerming, true},
                                           FlagCase{"degerming", 0x005A, 0x00, &State::degerming, false},
                                           FlagCase{"sound", 0x022C, 0x01, &State::sound, true},
                                           FlagCase{"sound", 0x022C, 0x00, &State::sound, false}));

// test_message_query_b1_ieco_state: number, then switch
TEST(MideaLanPropertiesTest, Ieco) {
  State state;
  parse_body(QUERY, one_property(0xB1, 0x00E3, {0x03, 0x01}), state);
  EXPECT_TRUE(state.ieco);
  EXPECT_EQ(state.ieco_number, 3);

  parse_body(QUERY, one_property(0xB1, 0x00E3, {0x02, 0x00}), state);
  EXPECT_FALSE(state.ieco);
  EXPECT_EQ(state.ieco_number, 2);
}

// test_message_b1_error_code
TEST(MideaLanPropertiesTest, ErrorCode) {
  State state;
  parse_body(QUERY, one_property(0xB1, 0x003F, {0x05}), state);
  EXPECT_EQ(state.error_code, 5);
}

// Captured frames. midea-lan reads the live state from the status payload (0x7E) and from the queried
// properties; both are checked through the frame. Frames that do not validate (a length byte or
// checksum that does not match, as captured) are read as payloads.

struct CapturedCase {
  const char *name;
  std::string_view hex;
  bool State::*field;
  bool expected;
  bool valid_frame;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const CapturedCase &c, std::ostream *os) { *os << c.name; }

class MideaLanCapturedFlagTest : public ::testing::TestWithParam<CapturedCase> {};

TEST_P(MideaLanCapturedFlagTest, Decodes) {
  const CapturedCase &c = GetParam();
  State state;
  state.*c.field = !c.expected;
  if (c.valid_frame) {
    EXPECT_EQ(parse_hex(c.hex, state).error, FrameError::FRAME_ERROR_NONE) << c.name;
  } else {
    parse_frame_body(c.hex, state);
  }
  EXPECT_EQ(state.*c.field, c.expected) << c.name;
}

INSTANTIATE_TEST_SUITE_P(
    Frames, MideaLanCapturedFlagTest,
    ::testing::Values(
        // test_b1_degerming_state_on, _off: byte 19 bit 0x02 of the status payload
        CapturedCase{"B1 degerming on",
                     "aa6bac00000000000803"
                     "b10a42000001011800000100150000013f1700000100330211004b000004002815000a"
                     "00000100090000014b39000001007e00002aa01ba5647f7f0033000c00000065005802"
                     "0700f2000000e000000040000000003c0028283f051400720500d839",
                     &State::degerming, true, true},
        CapturedCase{"B1 degerming off",
                     "aa6bac00000000000803"
                     "b10a4200000101180000010015000001431700000100330211004b000004002813000a"
                     "00000164090000010039000001007e00002aa01a41667f7f0000000c00000065005802"
                     "9000f0000000e000000040000000003c00282843011400700000e329",
                     &State::degerming, false, true},
        // test_b5_degerming_state_reported, _on: unlike self clean, a notification's status payload
        // carries the live degerming state. The "on" frame's length byte and checksum do not match.
        CapturedCase{"B5 degerming off",
                     "aa3cac00000000000805"
                     "b5017e002b001a41667f7f0000000c000000650058029000f0000000e0000000400000"
                     "00003c002828490114006c0900014dd5",
                     &State::degerming, false, true},
        CapturedCase{"B5 degerming on",
                     "aa3cac00000000000805b5017e002b001ba5647f7f0000000c000000650058029700f2000000e0"
                     "00000040000000003c00282835051400720500019c",
                     &State::degerming, true, false},
        // test_b5_degerming_state_on_extended_payload, _off_: model 22019061 (COLMO KFR-50GW/CA3), a 56-byte
        // status payload. Length byte and checksum do not match.
        CapturedCase{"B5 degerming on, extended",
                     "aa3cac00000000000805b5017e0038a11fa5647f7f0033000c00070000000f000000f2000000e0"
                     "00000040000000003c00282835850e00720000000000200008000000000005000145",
                     &State::degerming, true, false},
        CapturedCase{"B5 degerming off, extended",
                     "aa3cac00000000000805b5017e0038a51fa5647f7f0000000c00070000000f009000f0000000e0"
                     "00000040000000003c00282836850e00720300000000200008000000000005000198",
                     &State::degerming, false, false},
        // test_b1_degerming_state_on_extended_payload, _off_
        CapturedCase{"B1 degerming on, extended",
                     "aa78ac00000000000803b10a4200000101180000010015000001351700000164330211004b00"
                     "0004002816000a00000100090000010039000001007e000037a01fa5647f7f0033000c000000"
                     "00000f000000f2000000e000000040000000003c00282835850e007200000000002000080000"
                     "00000000007592",
                     &State::degerming, true, true},
        CapturedCase{"B1 degerming off, extended",
                     "aa78ac00000000000803b10a4200000101180000010015000001331700000100330211004b00"
                     "0004002816000a00000164090000010039000001007e000037a01ea1647f7f0000000c000700"
                     "00000f009000f0000000e000000040000000003c00282833810e007009000000002000080000"
                     "0000000000e5c6",
                     &State::degerming, false, true},
        // test_b5_light_sensitive_on, _off: status payload byte 22, bits 7 and 6 (0xE0 on, 0x20 off),
        // model 22019061
        CapturedCase{"B5 light sensitive on",
                     "aa49ac00000000000805b5017e0038241f42667f7f0000000c00000000400f009000f0000000e000000040000000003c"
                     "00282836850e0068060000000020000800000000000500015766",
                     &State::light_sensitive, true, true},
        CapturedCase{"B5 light sensitive off",
                     "aa49ac00000000000805b5017e00381a1f42667f7f0000000c00000000400f009000f00000002000000040000000003c"
                     "00282835850e0068060000000020000800000000000500017117",
                     &State::light_sensitive, false, true},
        // test_b5_self_clean_on, _off: status payload byte 8 bit 2, model 22019053
        CapturedCase{
            "B5 self clean on",
            "aa3cac00000000000805b5017e002b001a41667f7f0000040c000000650058029000f0000000e000000040000000003c0028"
            "28430114006e09000169b9",
            &State::self_clean, true, true},
        CapturedCase{
            "B5 self clean off",
            "aa3cac00000000000805b5017e002b001a41667f7f0000000c000000650058029000f0000000e000000040000000003c0028"
            "283b0114007001000171c3",
            &State::self_clean, false, true},
        // test_b1_self_clean_on, test_b1_baseline_self_clean_off: payload and property agree
        CapturedCase{
            "B1 self clean on",
            "aa6bac00000000000803b10a4200000101180000010015000001431700000100330211004b000004002813000a0000016409"
            "0000010039000001017e00002aa01a41667f7f0000040c000000650058029000f0000000e000000040000000003c00282843"
            "0114006e09006799",
            &State::self_clean, true, true},
        CapturedCase{
            "B1 self clean off",
            "aa6bac00000000000803b10a4200000101180000010015000001431700000100330211004b000004002813000a0000016409"
            "0000010039000001007e00002aa01a41667f7f0000000c000000650058029000f0000000e000000040000000003c00282843"
            "0114006e0900ef16",
            &State::self_clean, false, true},
        // test_b1_degerming_tag_off: the reply to a query with 0x5A; property and payload agree
        CapturedCase{
            "B1 degerming property off",
            "aa6bac00000000000803b10a4200000101180000010015000001311700000100330211004b000004002815000a0000016409"
            "000001005a000001007e00002aa01a41667f7f0000000c000000650058029000f0000000e000000040000000003c00282831"
            "0114007006009473",
            &State::degerming, false, true},
        // test_b1_degerming_tag_on: made from the frame above, property and payload bit set and the
        // checksum recomputed; its CRC-8 is not, which properties responses are allowed
        CapturedCase{
            "B1 degerming property on",
            "aa6bac00000000000803b10a4200000101180000010015000001311700000100330211004b000004002815000a0000016409"
            "000001005a000001017e00002aa01a41667f7f0000000c000000650058029000f2000000e000000040000000003c00282831"
            "0114007006009470",
            &State::degerming, true, true},
        // test_b1_light_sensitive_tag_on: the reply to a query with 0x0208, level 0x03
        CapturedCase{
            "B1 light sensitive property on",
            "aa6bac00000000000803b10a4200000101180000010015000001311700000100330211004b000004002815000a0000016409"
            "0000010008020001037e00002aa01a41667f7f0000000c000000650058029000f0000000e000000040000000003c00282831"
            "011400700600e371",
            &State::light_sensitive, true, true}));

// test_b1_baseline_light_on_timers_idle: before any countdown, both timer slots read 0x7F
TEST(MideaLanPropertiesTest, BaselineLightOnTimersIdle) {
  State state = marked_state();
  ParseResult result =
      parse_hex("aa78ac00000000000803b10a42000001021800000100150000012d1700000164330211004b000004002811000a000001"
                "64090000010039000001007e000037a01f42667f7f0000000c00000000400f009000f0000000e000000040000000003c"
                "0028282d850e006800000000002000080000000000000094f3",
                state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_TRUE(state.light_sensitive);
  EXPECT_EQ(state.power_on_timer, 0);
  EXPECT_EQ(state.power_off_timer, 0);
}

// Countdown timers from captured frames, model 22019053 and others. A frame captured one minute into a
// countdown reads one minute less.
struct TimerCase {
  const char *name;
  std::string_view hex;
  int on;   // -1: not checked
  int off;  // -1: not checked
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const TimerCase &c, std::ostream *os) { *os << c.name; }

class MideaLanCapturedTimerTest : public ::testing::TestWithParam<TimerCase> {};

TEST_P(MideaLanCapturedTimerTest, Decodes) {
  const TimerCase &c = GetParam();
  State state = marked_state();
  EXPECT_EQ(parse_hex(c.hex, state).error, FrameError::FRAME_ERROR_NONE) << c.name;
  if (c.on >= 0)
    EXPECT_EQ(state.power_on_timer, c.on) << c.name;
  if (c.off >= 0)
    EXPECT_EQ(state.power_off_timer, c.off) << c.name;
}

INSTANTIATE_TEST_SUITE_P(
    Frames, MideaLanCapturedTimerTest,
    ::testing::Values(
        // test_b5_power_off_timer_armed: 5 h set in the vendor app
        TimerCase{"B5 power off timer 5 h",
                  "aa49ac00000000000805b5017e0038fc1f42667f930100000c00000000400f009000f0000000e000000040000000003c"
                  "00282832850e006805000000002000080000000000060001b123",
                  0, 299},
        // test_b1_power_off_timer_two_hours: then changed to 2 h
        TimerCase{"B1 power off timer 2 h",
                  "aa78ac00000000000803b10a4200000102180000010015000001321700000164330211004b000004002810000a000001"
                  "64090000010039000001007e000037a01f42667f870100000c00000000400f009000f0000000e000000040000000003c"
                  "00282832850e00680500000000200008000000000000004e22",
                  -1, 119},
        // test_b5_power_off_timer_cancelled
        TimerCase{"B5 power off timer cancelled",
                  "aa49ac00000000000805b5017e0038051f42667f7f0000000c00000000400f009000f0000000e000000040000000003c"
                  "00282832850e0068040000000020000800000000000600010bd6",
                  -1, 0},
        // test_b5_power_on_timer_armed: 5.5 h on an idle unit, 0x95 = 0x7F + 330 / 15
        TimerCase{"B5 power on timer 5.5 h",
                  "aa3cac00000000000805b5017e002b001a4166957f0000000c000000650058029000f0000000e000000040000000003c"
                  "0028284c01140070030001a665",
                  330, 0},
        // test_b1_power_on_timer_armed
        TimerCase{"B1 power on timer 5.5 h",
                  "aa6bac00000000000803b10a42000001011800000100150000014c1700000164330211004b000004002812000a000001"
                  "64090000010039000001007e00002aa01a4166957f0000000c000000650058029000f0000000e000000040000000003c"
                  "0028284c011400700300e19d",
                  330, -1}));

// test_message_new_protocol_0x7e_live_state: live state and temperatures from the status payload of
// captured notifications and a query response
struct LiveStateCase {
  const char *name;
  std::string_view hex;
  bool power;
  float target;
  uint8_t mode;
  uint8_t fan;
  float indoor;
  int breeze_away = -1;       // -1: not checked
  int humidity = -1;          // -1: not checked
  int swing_vertical = -1;    // -1: not checked
  int swing_horizontal = -1;  // -1: not checked
  int lr_angle = -1;          // -1: not checked
  int ud_angle = -1;          // -1: not checked
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const LiveStateCase &c, std::ostream *os) { *os << c.name; }

class MideaLanLiveStateTest : public ::testing::TestWithParam<LiveStateCase> {};

TEST_P(MideaLanLiveStateTest, Decodes) {
  const LiveStateCase &c = GetParam();
  State state;
  EXPECT_EQ(parse_hex(c.hex, state).error, FrameError::FRAME_ERROR_NONE) << c.name;
  EXPECT_EQ(state.power_on, c.power) << c.name;
  EXPECT_FLOAT_EQ(state.target_temperature, c.target) << c.name;
  EXPECT_EQ(state.operational_mode, c.mode) << c.name;
  EXPECT_EQ(state.fan_speed, c.fan) << c.name;
  EXPECT_NEAR(state.indoor_temperature, c.indoor, TOLERANCE) << c.name;
  if (c.breeze_away >= 0)
    EXPECT_EQ(state.breeze_away, c.breeze_away == 1) << c.name;
  if (c.humidity >= 0)
    EXPECT_EQ(state.indoor_humidity, c.humidity) << c.name;
  if (c.swing_vertical >= 0)
    EXPECT_EQ((state.swing_mode & 0x0C) != 0, c.swing_vertical == 1) << c.name;
  if (c.swing_horizontal >= 0)
    EXPECT_EQ((state.swing_mode & 0x03) != 0, c.swing_horizontal == 1) << c.name;
  if (c.lr_angle >= 0)
    EXPECT_EQ(state.swing_horizontal_angle, c.lr_angle) << c.name;
  if (c.ud_angle >= 0)
    EXPECT_EQ(state.swing_vertical_angle, c.ud_angle) << c.name;
}

INSTANTIATE_TEST_SUITE_P(
    Frames, MideaLanLiveStateTest,
    ::testing::Values(LiveStateCase{"B5 first of the day",
                                    "aa49ac00000000000805b5017e0038cd1d42667f7f0000000c00000000400f"
                                    "009000f2000000e000000040000000003c0028282f850e0066000000000020"
                                    "000800000000000000011d0b",
                                    true, 26.0f, 2, 102, 26.0f, 1, 47},
                      LiveStateCase{"B5 power on",
                                    "aa49ac00000000000805b5017e0038641da5647f7f0033000c00000000000f"
                                    "000000f2000000e000000040000000003c00282833850e0070070000000020"
                                    "00080000000000060001f8ba",
                                    true, 26.0f, 5, 100, 31.7f, 0, 51, 0, 1, 0, 0},
                      LiveStateCase{"B5 fan full",
                                    "aa49ac00000000000805b5017e0038651da5647f7f0033000c00070000000f"
                                    "000000f2000000e000000040000000003c00282833850e0070070000000020"
                                    "00080000000000050001b5f6",
                                    true, 26.0f, 5, 100, 31.7f, 0, 51, 0, 1, 0, 0},
                      LiveStateCase{"B5 heat 30 C",
                                    "aa49ac00000000000805b5017e00386a2584667f7f0000000c00000000000f"
                                    "009000f2000000e000000040000000003c00282830860e0070070000000020"
                                    "00080000000000060001bdab",
                                    true, 30.0f, 4, 102, 31.7f, 0, 48, 0, 0, 100, 0},
                      LiveStateCase{"B5 power off",
                                    "aa49ac00000000000805b5017e0038d11c41667f7f0000000c00000000000f"
                                    "009000f0000000e000000040000000003c00282832810e0064090000000020"
                                    "00080000000000050036d553",
                                    false, 26.0f, 2, 102, 25.9f, 0, 50},
                      LiveStateCase{"B1 reply",
                                    "aa73ac00000000000803b10942000001011800000100150000013217000001"
                                    "64330211004b000004002810000a0000016409000001007e000037a01c4166"
                                    "7f7f0000000c00000000000f009000f0000000e000000040000000003c0028"
                                    "2832810e006408000000002000080000000000000036cd",
                                    false, 26.0f, 2, 102, 25.8f}));

static constexpr std::string_view FIRST_OF_DAY = "aa49ac00000000000805b5017e0038cd1d42667f7f0000000c00000000400f"
                                                 "009000f2000000e000000040000000003c0028282f850e0066000000000020"
                                                 "000800000000000000011d0b";

// The status payload starts 15 bytes into these notifications: header, B5, count, id, length, head byte.
static constexpr size_t STATUS_PAYLOAD_START = 15;

// test_message_new_protocol_0x7e_static_guards: a target of 43.5 C and a humidity of 120 are not written,
// the rest of the payload is. The changed frames are read as payloads.
TEST(MideaLanStatusPayloadTest, Guards) {
  std::vector<uint8_t> frame = from_hex(FIRST_OF_DAY);
  frame[16] = 0xFE;                        // target 43.5 C
  frame[STATUS_PAYLOAD_START + 36] = 120;  // humidity
  refresh_checksum(frame);
  State state = marked_state();
  state.power_on = true;
  parse_frame_body(to_hex(frame), state);
  EXPECT_FALSE(state.power_on);  // bit 0 of 0xFE
  EXPECT_EQ(state.operational_mode, 2);
  EXPECT_EQ(state.fan_speed, 102);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 26.0f);
  EXPECT_EQ(state.target_temperature, MARK_FLOAT);
  EXPECT_EQ(state.indoor_humidity, MARK_U8);

  // payload[40] = 0xFF: no indoor temperature, the target is still written
  frame = from_hex(FIRST_OF_DAY);
  frame[STATUS_PAYLOAD_START + 40] = 0xFF;
  refresh_checksum(frame);
  state = marked_state();
  parse_frame_body(to_hex(frame), state);
  EXPECT_FLOAT_EQ(state.target_temperature, 26.0f);
  EXPECT_EQ(state.indoor_temperature, MARK_FLOAT);
}

// test_message_new_protocol_0x7e_angle_grade_guard: louver nibbles midea-lan cannot map to an angle (2,
// Lua grade 13) are not written, per nibble. The louver byte is payload byte 17.
TEST(MideaLanStatusPayloadTest, AngleGuard) {
  std::vector<uint8_t> frame = from_hex("aa49ac00000000000805b5017e0038651da5647f7f0033000c00070000000f"
                                        "000000f2000000e000000040000000003c00282833850e0070070000000020"
                                        "00080000000000050001b5f6");
  size_t louver = (std::find(frame.begin(), frame.end(), 0x7E) - frame.begin()) + 3 + 17;

  frame[louver] = 0x21;  // horizontal 2, vertical 1
  refresh_checksum(frame);
  State state = marked_state();
  parse_frame_body(to_hex(frame), state);
  EXPECT_EQ(state.swing_horizontal_angle, MARK_U8);
  EXPECT_EQ(state.swing_vertical_angle, 1);

  frame[louver] = 0x12;  // horizontal 1, vertical 2
  refresh_checksum(frame);
  state = marked_state();
  parse_frame_body(to_hex(frame), state);
  EXPECT_EQ(state.swing_horizontal_angle, 1);
  EXPECT_EQ(state.swing_vertical_angle, MARK_U8);
}

static void expect_status_untouched(const State &state) {
  EXPECT_EQ(state.swing_mode, MARK_U8);
  EXPECT_EQ(state.swing_horizontal_angle, MARK_U8);
  EXPECT_EQ(state.indoor_humidity, MARK_U8);
  EXPECT_EQ(state.target_temperature, MARK_FLOAT);
  EXPECT_TRUE(state.power_on);
}

// test_message_new_protocol_0x7e_short_payload_skips_sections: 10 bytes are shorter than every field
TEST(MideaLanStatusPayloadTest, ShortPayload) {
  std::vector<uint8_t> payload(20, 0);
  payload[0] = 0xB1;
  payload[1] = 0x01;
  payload[2] = 0x7E;
  payload[5] = 0x0A;
  State state = marked_state();
  state.power_on = true;
  Capabilities capabilities;
  parse_payload(QUERY, payload.data(), payload.size(), state, capabilities);
  expect_status_untouched(state);
}

// test_message_new_protocol_0x7e_humidity_keeps_tag_reading: a status payload without a humidity (0)
// does not overwrite the property's 52 %
TEST(MideaLanStatusPayloadTest, ZeroHumidityKeepsProperty) {
  std::vector<uint8_t> payload{0xB1, 0x02, 0x15, 0x00, 0x00, 0x01, 0x34, 0x7E, 0x00, 0x00, 0x38};
  payload.resize(payload.size() + 56, 0);
  State state;
  Capabilities capabilities;
  parse_payload(QUERY, payload.data(), payload.size(), state, capabilities);
  EXPECT_EQ(state.indoor_humidity, 0x34);
}

// Temperatures in the status payload, in the layout of model 22013279. A notification with one 56-byte
// status payload; midea-lan's body is 62 bytes with the trailing checksum byte.
static std::vector<uint8_t> status_notification(const std::vector<uint8_t> &status) {
  std::vector<uint8_t> body(62, 0);
  body[0] = 0xB5;
  body[1] = 0x01;
  body[2] = 0x7E;
  body[3] = 0x00;
  body[4] = 0x38;
  std::copy(status.begin(), status.end(), body.begin() + 5);
  return body;
}

static ParseOptions new_protocol_temperature() {
  ParseOptions options;
  options.new_protocol_temperature = true;
  return options;
}

// test_message_b5_notify2_0x7e_temperature_parse: target (byte 1 & 0x3F) / 2 + 11.5, indoor from bytes
// 40 and 41
TEST(MideaLanStatusPayloadTest, Temperatures) {
  State state = marked_state();
  parse_body(NOTIFY,
             status_notification(from_hex("a01d41667f7f0000000400000000000000000078004c00c0000000006400640000000000"
                                          "000000006a080000000000000000000000000500")),
             state, new_protocol_temperature());
  EXPECT_TRUE(state.has_new_protocol_temperature);
  EXPECT_FLOAT_EQ(state.target_temperature, 26.0f);
  EXPECT_NEAR(state.indoor_temperature, 28.8f, TOLERANCE);
  EXPECT_TRUE(std::isnan(state.outdoor_temperature));
}

// test_message_b5_notify2_0x7e_temperature_parse_fallback: byte 1 gives more than 40 C, so byte 3 is used,
// (100 - 50) / 2
TEST(MideaLanStatusPayloadTest, TemperatureFallback) {
  State state = marked_state();
  parse_body(NOTIFY,
             status_notification(from_hex("a07f41647f7f0000000400000000000000000078004c00c0000000006400640000000000"
                                          "000000006a080000000000000000000000000500")),
             state, new_protocol_temperature());
  EXPECT_FLOAT_EQ(state.target_temperature, 25.0f);
}

// test_message_b5_notify2_0x7e_temperature_parse_fallback_invalid: byte 3 gives 43 C too, so no target.
// midea-lan's payload here is 55 bytes, one zero short of the others; it is kept as it is.
TEST(MideaLanStatusPayloadTest, TemperatureFallbackInvalid) {
  State state = marked_state();
  parse_body(NOTIFY,
             status_notification(from_hex("a07f41887f7f0000000400000000000000000078004c00c00000000064006400000000000"
                                          "000006a080000000000000000000000000500")),
             state, new_protocol_temperature());
  EXPECT_EQ(state.target_temperature, MARK_FLOAT);
}

static void expect_no_temperatures(const State &state) {
  EXPECT_FALSE(state.has_new_protocol_temperature);
  EXPECT_EQ(state.target_temperature, MARK_FLOAT);
  EXPECT_EQ(state.indoor_temperature, MARK_FLOAT);
  EXPECT_EQ(state.outdoor_temperature, MARK_FLOAT);
}

// test_message_b5_notify2_0x7e_rejects_invalid_indoor_temperature: byte 40 = 0 decodes to -25 C, which
// rejects the whole payload's temperatures
TEST(MideaLanStatusPayloadTest, InvalidIndoorTemperature) {
  std::vector<uint8_t> status(56, 0);
  status[1] = 0x1D;
  State state = marked_state();
  parse_body(NOTIFY, status_notification(status), state, new_protocol_temperature());
  expect_no_temperatures(state);
}

// test_message_b5_notify2_0x7e_temperature_too_short: a 10-byte status payload
TEST(MideaLanStatusPayloadTest, TemperatureTooShort) {
  std::vector<uint8_t> body(16, 0);
  body[0] = 0xB5;
  body[1] = 0x01;
  body[2] = 0x7E;
  body[4] = 0x0A;
  State state = marked_state();
  parse_body(NOTIFY, body, state, new_protocol_temperature());
  expect_no_temperatures(state);
}

// test_message_b5_notify2_0x7e_dual_path_without_temperature_gate: without the model option, the
// temperatures are still written but has_new_protocol_temperature is not set, so the other responses keep
// updating them
TEST(MideaLanStatusPayloadTest, TemperaturesWithoutOption) {
  std::vector<uint8_t> status(56, 0);
  status[1] = 0x1D;
  status[40] = 0x6A;
  status[41] = 0x08;
  State state = marked_state();
  parse_body(NOTIFY, status_notification(status), state);
  EXPECT_FALSE(state.has_new_protocol_temperature);
  EXPECT_FLOAT_EQ(state.target_temperature, 26.0f);
  EXPECT_NEAR(state.indoor_temperature, 28.8f, TOLERANCE);
  EXPECT_EQ(state.outdoor_temperature, MARK_FLOAT);
}

}  // namespace esphome::mideai_protocol::testing::midea_lan
