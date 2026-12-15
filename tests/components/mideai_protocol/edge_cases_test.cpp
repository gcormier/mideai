// Tests of our own for what no ported or captured frame reaches: short and malformed input, commands that do
// not fit, and values the sources decode but none of their test frames carries. They keep the protocol layer
// at 100% line and branch coverage (docs/DECISIONS.md, D-019). Where a value is decoded, the comment names
// the source of its meaning.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include "esphome/components/mideai_protocol/capabilities.h"
#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/frame.h"
#include "esphome/components/mideai_protocol/response.h"
#include "esphome/components/mideai_protocol/state.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing {

static constexpr DeviceType AC = DeviceType::DEVICE_TYPE_AIR_CONDITIONER;

// --- Frames

TEST(EdgeCasesFrameTest, LongerThanHeaderButShorterThanLengthByte) {
  const uint8_t payload[] = {0x41, 0x81};
  Frame frame = build_frame(AC, FrameType::FRAME_TYPE_QUERY, payload, sizeof(payload));
  EXPECT_EQ(validate_frame(frame.data.data(), frame.size - 1, AC), FrameError::FRAME_ERROR_TOO_SHORT);
}

TEST(EdgeCasesFrameTest, EmptyPayloadIsValidAndNotDecoded) {
  const std::vector<uint8_t> frame = from_hex("aa0aac0000000000000347");
  State state;
  Capabilities capabilities;
  ParseResult result = parse_frame(frame.data(), frame.size(), state, capabilities);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_OTHER);
}

// --- Capabilities

// msmart-ng: an iECO end value of 1 to 3 is sent as 3
TEST(EdgeCasesCapabilitiesTest, IecoNumberForEndValuesOneToThree) {
  Capabilities capabilities;
  capabilities.ieco_end = 2;
  EXPECT_EQ(capabilities.ieco_number(), 3);
}

// An end value msmart-ng does not know is sent as 1
TEST(EdgeCasesCapabilitiesTest, IecoNumberForAnUnknownEndValue) {
  Capabilities capabilities;
  capabilities.ieco_end = 5;
  EXPECT_EQ(capabilities.ieco_number(), 1);
}

TEST(EdgeCasesCapabilitiesTest, HumidityFromAutoSetAlone) {
  Capabilities capabilities;
  capabilities.humidity_auto_set = true;
  EXPECT_TRUE(capabilities.humidity());
  EXPECT_FALSE(capabilities.target_humidity());
}

TEST(EdgeCasesCapabilitiesTest, HumidityFromManualSetAlone) {
  Capabilities capabilities;
  capabilities.humidity_manual_set = true;
  EXPECT_TRUE(capabilities.humidity());
  EXPECT_TRUE(capabilities.target_humidity());
}

TEST(EdgeCasesCapabilitiesTest, RateSelectLevels) {
  Capabilities five;
  five.rate_select_5_level = true;
  EXPECT_EQ(five.rate_select_levels(), 5);
  Capabilities two;
  two.rate_select_2_level = true;
  EXPECT_EQ(two.rate_select_levels(), 2);
}

// msmart-ng reads wind on me (0x0032) and wind off me (0x0033) as on when the value is 1
TEST(EdgeCasesCapabilitiesTest, WindOnAndOffMe) {
  const std::vector<uint8_t> payload = from_hex("b502320001013300010100");
  Capabilities capabilities;
  parse_capabilities(payload.data(), payload.size(), capabilities);
  EXPECT_TRUE(capabilities.wind_on_me);
  EXPECT_TRUE(capabilities.wind_off_me);
}

TEST(EdgeCasesCapabilitiesTest, TooShortForACount) {
  const std::vector<uint8_t> payload = from_hex("b5");
  Capabilities capabilities;
  capabilities.additional_capabilities = true;
  parse_capabilities(payload.data(), payload.size(), capabilities);
  EXPECT_FALSE(capabilities.additional_capabilities);
}

// The count promises two entries; the second has no room for its header
TEST(EdgeCasesCapabilitiesTest, EntryHeaderCutOff) {
  const std::vector<uint8_t> payload = from_hex("b50232000101"
                                                "33");
  Capabilities capabilities;
  parse_capabilities(payload.data(), payload.size(), capabilities);
  EXPECT_TRUE(capabilities.wind_on_me);
  EXPECT_FALSE(capabilities.wind_off_me);
}

TEST(EdgeCasesCapabilitiesTest, EntryLongerThanThePayload) {
  const std::vector<uint8_t> payload = from_hex("b50132000501");
  Capabilities capabilities;
  parse_capabilities(payload.data(), payload.size(), capabilities);
  EXPECT_FALSE(capabilities.wind_on_me);
}

TEST(EdgeCasesCapabilitiesTest, EmptyEntryIsSkipped) {
  const std::vector<uint8_t> payload = from_hex("b502320000"
                                                "330001010000");
  Capabilities capabilities;
  parse_capabilities(payload.data(), payload.size(), capabilities);
  EXPECT_FALSE(capabilities.wind_on_me);
  EXPECT_TRUE(capabilities.wind_off_me);
  EXPECT_FALSE(capabilities.additional_capabilities);
}

// --- Properties

TEST(EdgeCasesPropertiesTest, EncodeWithoutRoom) {
  std::array<uint8_t, 4> out{};
  EXPECT_EQ(encode_property(PropertySetting{PropertyId::PROPERTY_ID_IECO, 1}, out.data(), out.size()), 0u);
}

TEST(EdgeCasesPropertiesTest, DecodeTooShort) {
  const uint8_t data[] = {0x01};
  EXPECT_FALSE(decode_property(PropertyId::PROPERTY_ID_IECO, data, sizeof(data)).has_value());
}

TEST(EdgeCasesPropertiesTest, EntryValueTooLong) {
  std::array<uint8_t, 256> value{};
  std::array<uint8_t, 300> out{};
  EXPECT_EQ(write_property_entry(0x0018, value.data(), value.size(), false, out.data(), out.size()), 0u);
}

TEST(EdgeCasesPropertiesTest, EntryWithoutRoom) {
  const uint8_t value[] = {0x01, 0x02};
  std::array<uint8_t, 5> out{};
  EXPECT_EQ(write_property_entry(0x0018, value, sizeof(value), true, out.data(), out.size()), 0u);
}

// No payload at all: no entry, and nothing read from it
TEST(EdgeCasesPropertiesTest, ReaderOfAnEmptyPayload) {
  PropertyEntry entry;
  PropertyReader reader(nullptr, 0);
  EXPECT_FALSE(reader.next(entry));
}

// A payload of one byte has no count: no entry
TEST(EdgeCasesPropertiesTest, ReaderOfOneByte) {
  const uint8_t payload[] = {0xB1};
  PropertyEntry entry;
  PropertyReader reader(payload, sizeof(payload));
  EXPECT_FALSE(reader.next(entry));
}

// msmart-ng: breeze away direction (0x0058) is a byte, cascade (0x0059) is on and a direction, flash (0x0067)
// is a flag
TEST(EdgeCasesPropertiesTest, BreezeAwayDirectionCascadeAndFlash) {
  const std::vector<uint8_t> payload = from_hex("b103"
                                                "580000"
                                                "0102"
                                                "590000"
                                                "020105"
                                                "670000"
                                                "0101");
  State state;
  parse_properties(payload.data(), payload.size(), state);
  EXPECT_EQ(state.breeze_away_direction, 2);
  EXPECT_EQ(state.cascade, 5);
  EXPECT_TRUE(state.flash);
}

// msmart-ng: cascade off reports no direction
TEST(EdgeCasesPropertiesTest, CascadeOff) {
  const std::vector<uint8_t> payload = from_hex("b101"
                                                "590000"
                                                "020005");
  State state;
  state.cascade = 7;
  parse_properties(payload.data(), payload.size(), state);
  EXPECT_EQ(state.cascade, 0);
}

// Values one byte short of what they need are left alone
TEST(EdgeCasesPropertiesTest, ShortValuesAreIgnored) {
  for (const char *hex : {"b101"
                          "590000"
                          "0101",
                          "b101"
                          "4b0000"
                          "0101",
                          "b101"
                          "e30000"
                          "0101"}) {
    const std::vector<uint8_t> payload = from_hex(hex);
    State state;
    state.cascade = 7;
    state.fresh_air = 9;
    state.ieco_number = 5;
    parse_properties(payload.data(), payload.size(), state);
    EXPECT_EQ(state.cascade, 7) << hex;
    EXPECT_EQ(state.fresh_air, 9) << hex;
    EXPECT_FALSE(state.fresh_air_power) << hex;
    EXPECT_EQ(state.ieco_number, 5) << hex;
  }
}

TEST(EdgeCasesPropertiesTest, TooShortForACount) {
  const std::vector<uint8_t> payload = from_hex("b1");
  State state;
  state.flash = true;
  parse_properties(payload.data(), payload.size(), state);
  EXPECT_TRUE(state.flash);
}

// midea-lan maps the louver nibbles 3 and 5 of the status payload (0x7E) to 25 and 50 degrees
TEST(EdgeCasesPropertiesTest, StatusPayloadLouverAngles) {
  std::array<uint8_t, 18> data{};
  data[17] = 0x35;
  State state;
  parse_status_payload(data.data(), data.size(), state);
  EXPECT_EQ(state.swing_horizontal_angle, 25);
  EXPECT_EQ(state.swing_vertical_angle, 50);
}

// --- Commands

TEST(EdgeCasesCommandTest, CommandBodyTooLong) {
  std::array<uint8_t, MAX_FRAME_LENGTH> body{};
  // The payload has room for 245 bytes: the body, the message id and the CRC-8
  EXPECT_EQ(build_command_frame(FrameType::FRAME_TYPE_QUERY, body.data(), 244, 0).size, 0u);
  EXPECT_EQ(build_command_frame(FrameType::FRAME_TYPE_QUERY, body.data(), 243, 0).size, MAX_FRAME_LENGTH);
}

// Outside 17 to 30 C the target goes in byte 18, as the target minus 12 (msmart-ng)
TEST(EdgeCasesCommandTest, SetStateTargetOutsideByteTwo) {
  for (float target : {16.0f, 31.0f}) {
    SetStateCommand command;
    command.target_temperature = target;
    Frame frame = command.to_frame(0);
    EXPECT_EQ(frame.data[FRAME_HEADER_LENGTH + 2] & 0x0F, 0) << target;
    EXPECT_EQ(frame.data[FRAME_HEADER_LENGTH + 18], static_cast<int>(target) - 12) << target;
  }
}

// Byte 18 carries 7 to 37 C (C-02); a target outside is clamped instead of wrapping (5 C went out as 37 C), and
// NAN sends the default.
TEST(EdgeCasesCommandTest, SetStateTargetClamped) {
  const struct {
    float target;
    uint8_t byte2;
    uint8_t byte18;
  } cases[] = {
      {7.0f, 0x00, 0x1A},  {5.0f, 0x00, 0x1A},  {-40.0f, 0x00, 0x1A},
      {37.5f, 0x10, 0x19}, {45.0f, 0x10, 0x19}, {std::numeric_limits<float>::infinity(), 0x10, 0x19},
      {NAN, 0x08, 0x00},
  };
  for (const auto &c : cases) {
    SetStateCommand command;
    command.target_temperature = c.target;
    Frame frame = command.to_frame(0);
    EXPECT_EQ(frame.data[FRAME_HEADER_LENGTH + 2] & 0x1F, c.byte2) << c.target;
    EXPECT_EQ(frame.data[FRAME_HEADER_LENGTH + 18], c.byte18) << c.target;
  }
}

// Midea's 2024 Lua plugin sends 7 to 12 C in byte 18 as the target plus 19 (26 to 31), as byte 13 of the state
// response reads them, not minus 12: 12 C would go out as 0, which means no target there. Every target from 7 to
// 37.5 C reads back as sent when byte 2 and byte 18 come back as byte 2 and byte 13 of a state response.
TEST(EdgeCasesCommandTest, SetStateTargetRoundTrip) {
  for (int half_degrees = 14; half_degrees <= 75; half_degrees++) {
    const float target = half_degrees * 0.5f;
    SetStateCommand command;
    command.target_temperature = target;
    Frame frame = command.to_frame(0);
    std::array<uint8_t, 24> payload{};
    payload[0] = 0xC0;
    payload[2] = frame.data[FRAME_HEADER_LENGTH + 2];
    payload[13] = frame.data[FRAME_HEADER_LENGTH + 18];
    State state;
    parse_state(payload.data(), payload.size(), state);
    EXPECT_FLOAT_EQ(state.target_temperature, target) << target;
  }
}

// midea-lan: the sub-protocol's mode is its table entry minus one, so heat (4) is sent as 3
TEST(EdgeCasesCommandTest, SubProtocolSetHeat) {
  SubProtocolSetCommand command;
  command.operational_mode = 4;
  Frame frame = command.to_frame();
  EXPECT_EQ(frame.data[FRAME_HEADER_LENGTH + 6 + 5], 3);
}

// midea-lan: a mode it has no number for is sent as auto (2)
TEST(EdgeCasesCommandTest, SubProtocolSetUnknownMode) {
  SubProtocolSetCommand command;
  command.operational_mode = 9;
  Frame frame = command.to_frame();
  // Header, then the sub-protocol's six bytes, then the body, whose byte 5 is the mode
  EXPECT_EQ(frame.data[FRAME_HEADER_LENGTH + 6 + 5], 2);
}

TEST(EdgeCasesCommandTest, GetPropertiesFull) {
  GetPropertiesCommand command;
  for (size_t i = 0; i < MAX_PROPERTIES; i++)
    EXPECT_TRUE(command.add(PropertyId::PROPERTY_ID_BUZZER));
  EXPECT_FALSE(command.add(PropertyId::PROPERTY_ID_BUZZER));
  EXPECT_EQ(command.count, MAX_PROPERTIES);
}

TEST(EdgeCasesCommandTest, SetPropertiesFull) {
  SetPropertiesCommand command;
  for (size_t i = 0; i < MAX_PROPERTIES; i++)
    EXPECT_TRUE(command.add(PropertySetting{PropertyId::PROPERTY_ID_BUZZER, 1}));
  EXPECT_FALSE(command.add(PropertySetting{PropertyId::PROPERTY_ID_BUZZER, 1}));
  EXPECT_EQ(command.count, MAX_PROPERTIES);
}

// A property that cannot be written is left out of the count
TEST(EdgeCasesCommandTest, SetPropertiesSkipsWhatCannotBeEncoded) {
  SetPropertiesCommand command;
  command.add(PropertySetting{PropertyId::PROPERTY_ID_ERROR_CODE, 1});
  Frame frame = command.to_frame(0);
  EXPECT_EQ(frame.data[FRAME_HEADER_LENGTH + 1], 0);
}

// Sixteen iECO values of 13 bytes do not fit in one frame
TEST(EdgeCasesCommandTest, SetPropertiesTooLongForAFrame) {
  SetPropertiesCommand command;
  for (size_t i = 0; i < MAX_PROPERTIES; i++)
    command.add(PropertySetting{PropertyId::PROPERTY_ID_IECO, 1});
  EXPECT_EQ(command.to_frame(0).size, 0u);
}

// --- Responses

TEST(EdgeCasesResponseTest, EmptyPayload) {
  State state;
  Capabilities capabilities;
  EXPECT_EQ(parse_payload(FrameType::FRAME_TYPE_QUERY, nullptr, 0, state, capabilities),
            ResponseType::RESPONSE_TYPE_OTHER);
}

// The state report comes as a notification (0x05), the sensor report as a report (0x04), and both are at
// least 17 bytes (midea-lan)
TEST(EdgeCasesResponseTest, ReportsOfTheWrongTypeOrTooShort) {
  std::array<uint8_t, 17> state_report{0xA0};
  std::array<uint8_t, 17> sensor_report{0xA1};
  State state;
  Capabilities capabilities;
  EXPECT_EQ(parse_payload(FrameType::FRAME_TYPE_QUERY, state_report.data(), 17, state, capabilities),
            ResponseType::RESPONSE_TYPE_OTHER);
  EXPECT_EQ(parse_payload(FrameType::FRAME_TYPE_NOTIFY, state_report.data(), 16, state, capabilities),
            ResponseType::RESPONSE_TYPE_OTHER);
  EXPECT_EQ(parse_payload(FrameType::FRAME_TYPE_QUERY, sensor_report.data(), 17, state, capabilities),
            ResponseType::RESPONSE_TYPE_OTHER);
  EXPECT_EQ(parse_payload(FrameType::FRAME_TYPE_REPORT, sensor_report.data(), 16, state, capabilities),
            ResponseType::RESPONSE_TYPE_OTHER);
}

TEST(EdgeCasesResponseTest, ApplianceInfoWrongStartOrType) {
  std::vector<uint8_t> frame = from_hex("aa0eac000000000003a000ac0100");
  ApplianceInfo info;
  EXPECT_TRUE(parse_appliance_info(frame.data(), frame.size(), info));
  EXPECT_EQ(info.device_type, 0xAC);
  frame[0] = 0xBB;
  EXPECT_FALSE(parse_appliance_info(frame.data(), frame.size(), info));
  frame[0] = FRAME_START;
  frame[9] = 0x03;
  EXPECT_FALSE(parse_appliance_info(frame.data(), frame.size(), info));
}

// The direct parse functions leave the state alone when the payload is too short
TEST(EdgeCasesResponseTest, TooShortPayloadsLeaveTheState) {
  const std::array<uint8_t, 16> zeros{};
  State state;
  state.power_on = true;
  state.indoor_temperature = 21.0f;
  parse_state(zeros.data(), 5, state);
  parse_state_report(zeros.data(), 16, state);
  parse_sensor_report(zeros.data(), 16, state);
  parse_sub_protocol(zeros.data(), 5, state);
  EXPECT_TRUE(state.power_on);
  EXPECT_EQ(state.indoor_temperature, 21.0f);
}

// A state report (midea-lan): the display is on unless its nibble is 7, and only while the unit is on
TEST(EdgeCasesResponseTest, StateReportDisplay) {
  std::array<uint8_t, 17> payload{0xA0};
  State state;
  payload[1] = 0x01;  // on
  parse_state_report(payload.data(), payload.size(), state);
  EXPECT_TRUE(state.display_on);
  payload[14] = 0x70;
  parse_state_report(payload.data(), payload.size(), state);
  EXPECT_FALSE(state.display_on);
  payload[1] = 0x00;  // off
  payload[14] = 0x00;
  parse_state_report(payload.data(), payload.size(), state);
  EXPECT_FALSE(state.display_on);
}

// A sub-protocol state (data type 0x11) needs more than 7 bytes of data
TEST(EdgeCasesResponseTest, SubProtocolStateTooShort) {
  const std::vector<uint8_t> payload = from_hex("bb0d00ffff11"
                                                "00000000000000");
  State state;
  state.power_on = true;
  parse_sub_protocol(payload.data(), payload.size(), state);
  EXPECT_TRUE(state.power_on);
}

TEST(EdgeCasesResponseTest, GroupSelectorUnknown) {
  std::array<uint8_t, 20> payload{0xC1, 0x21, 0x01, 0x05};
  State state;
  EXPECT_EQ(parse_group_data(payload.data(), payload.size(), state), ResponseType::RESPONSE_TYPE_OTHER);
}

TEST(EdgeCasesResponseTest, GroupElevenTooShort) {
  std::array<uint8_t, 9> payload{0xC1, 0x21, 0x01, 0x4B};
  State state;
  EXPECT_EQ(parse_group_data(payload.data(), payload.size(), state), ResponseType::RESPONSE_TYPE_OTHER);
}

// msmart-ng: with the format not known, energy is valid when any of the three values is not zero
TEST(EdgeCasesResponseTest, GroupFourOnlyCurrentEnergy) {
  const std::vector<uint8_t> payload = from_hex("c1210144"
                                                "00000000"
                                                "00000000"
                                                "00000150"
                                                "000000");
  State state;
  EXPECT_EQ(parse_group_data(payload.data(), payload.size(), state), ResponseType::RESPONSE_TYPE_GROUP_4);
  EXPECT_FLOAT_EQ(state.total_energy, 0.0f);
  EXPECT_FLOAT_EQ(state.current_energy, 1.5f);
  EXPECT_FLOAT_EQ(state.real_time_power, 0.0f);
}

// --- Conditions gcc counts one by one

TEST(EdgeCasesCapabilitiesTest, SwingBothNeedsBoth) {
  Capabilities horizontal;
  horizontal.swing_horizontal = true;
  EXPECT_FALSE(horizontal.swing_both());
  Capabilities vertical;
  vertical.swing_vertical = true;
  EXPECT_FALSE(vertical.swing_both());
}

// msmart-ng: iECO heat from the raw value (3, 4, 8) or from the end value (2, 3, 8), either alone
TEST(EdgeCasesCapabilitiesTest, IecoHeatFromEitherValue) {
  Capabilities raw;
  raw.ieco = 4;
  EXPECT_TRUE(raw.ieco_heat());
  Capabilities end;
  end.ieco_end = 3;
  EXPECT_TRUE(end.ieco_heat());
}

// msmart-ng and midea-lan read turbo from byte 8 (0x20) or byte 10 (0x02); byte 10 alone is enough
TEST(EdgeCasesResponseTest, TurboFromByteTenAlone) {
  std::array<uint8_t, 17> payload{};
  payload[10] = 0x02;
  State state;
  payload[0] = 0xC0;
  parse_state(payload.data(), payload.size(), state);
  EXPECT_TRUE(state.turbo);
  State report;
  payload[0] = 0xA0;
  parse_state_report(payload.data(), payload.size(), report);
  EXPECT_TRUE(report.turbo);
}

TEST(EdgeCasesResponseTest, GroupFourOnlyPower) {
  const std::vector<uint8_t> payload = from_hex("c1210144"
                                                "00000000"
                                                "00000000"
                                                "00000000"
                                                "000150");
  State state;
  parse_group_data(payload.data(), payload.size(), state);
  EXPECT_FLOAT_EQ(state.total_energy, 0.0f);
  EXPECT_FLOAT_EQ(state.real_time_power, 15.0f);
}

// Each flag of set state on its own sets its bit and no other (msmart-ng: follow me, turbo, eco, purifier,
// aux heat, forced aux heat; midea-lan: power saving, dry, smart eye)
TEST(EdgeCasesCommandTest, SetStateFlagBits) {
  struct Flag {
    bool SetStateCommand::*flag;
    size_t byte;
    uint8_t bit;
  };
  const Flag flags[] = {
      {&SetStateCommand::follow_me, 8, 0x80},    {&SetStateCommand::turbo, 8, 0x20},
      {&SetStateCommand::power_saving, 8, 0x08}, {&SetStateCommand::eco, 9, 0x80},
      {&SetStateCommand::ioniser, 9, 0x20},      {&SetStateCommand::force_aux_heat, 9, 0x10},
      {&SetStateCommand::aux_heat, 9, 0x08},     {&SetStateCommand::dry, 9, 0x04},
      {&SetStateCommand::smart_eye, 9, 0x01},
  };
  for (const Flag &f : flags) {
    SetStateCommand off;
    off.eco = false;
    SetStateCommand on = off;
    on.*f.flag = true;
    const uint8_t before = off.to_frame(0).data[FRAME_HEADER_LENGTH + f.byte];
    const uint8_t after = on.to_frame(0).data[FRAME_HEADER_LENGTH + f.byte];
    EXPECT_EQ(after ^ before, f.bit) << "byte " << f.byte << " bit " << int(f.bit);
  }
}

// midea-lan: dry (0x10 in body byte 0) only while on, and the timer bit (0x04 in byte 25) only with the SN8 flag
TEST(EdgeCasesCommandTest, SubProtocolSetDryAndTimerNeedTheirPartner) {
  auto byte = [](const SubProtocolSetCommand &command, size_t i) {
    return command.to_frame().data[FRAME_HEADER_LENGTH + 6 + i];
  };
  SubProtocolSetCommand command;
  command.power_on = true;
  EXPECT_EQ(byte(command, 0) & 0x10, 0);
  command.dry = true;
  EXPECT_EQ(byte(command, 0) & 0x10, 0x10);
  command.power_on = false;
  EXPECT_EQ(byte(command, 0) & 0x10, 0);
  command.sn8_flag = true;
  EXPECT_EQ(byte(command, 25) & 0x04, 0);
  command.timer = true;
  EXPECT_EQ(byte(command, 25) & 0x04, 0x04);
  command.sn8_flag = false;
  EXPECT_EQ(byte(command, 25) & 0x04, 0);
}

// The follow me temperature is clamped to -20 to 99 C before rounding, so lround never sees a value it cannot
// hold. Infinity is "no temperature", as NAN is.
TEST(EdgeCasesTest, FollowMeTemperatureClamp) {
  auto encode = &SetFollowMeTemperatureCommand::encode_temperature;
  EXPECT_EQ(encode(-20.0f), 10);
  EXPECT_EQ(encode(99.0f), 248);
  EXPECT_EQ(encode(-9.5f), 31);
  EXPECT_EQ(encode(69.5f), 189);
  EXPECT_EQ(encode(-20.5f), 10);
  EXPECT_EQ(encode(-25.0f), 10);
  EXPECT_EQ(encode(99.5f), 248);
  EXPECT_EQ(encode(102.0f), 248);
  EXPECT_EQ(encode(1e30f), 248);
  EXPECT_EQ(encode(-1e30f), 10);
  EXPECT_EQ(encode(std::numeric_limits<float>::max()), 248);
  EXPECT_EQ(encode(std::numeric_limits<float>::lowest()), 10);
  EXPECT_EQ(encode(INFINITY), SetFollowMeTemperatureCommand::NO_TEMPERATURE);
  EXPECT_EQ(encode(-INFINITY), SetFollowMeTemperatureCommand::NO_TEMPERATURE);
  EXPECT_EQ(encode(NAN), SetFollowMeTemperatureCommand::NO_TEMPERATURE);
}

// No temperature in the frame: byte 5 of the payload is 0xFF.
TEST(EdgeCasesTest, FollowMeInfinityFrame) {
  SetFollowMeTemperatureCommand command;
  command.temperature = INFINITY;
  Frame frame = command.to_frame(0);
  EXPECT_EQ(frame.data[10 + 5], 0xFF);
}

}  // namespace esphome::mideai_protocol::testing

namespace esphome::mideai_protocol::testing {

// Set state from the unit's last state (D-018): the device layer and the climate entity change only what they
// mean to, so everything else is sent back as the unit reported it.
TEST(EdgeCasesCommandTest, SetStateFromState) {
  State state;
  state.power_on = true;
  state.operational_mode = 4;
  state.target_temperature = 21.5f;
  state.fan_speed = 60;
  state.swing_mode = 0x0C;
  state.target_humidity = 55;
  state.eco = true;
  state.turbo = true;
  state.sleep = true;
  state.freeze_protection = true;
  state.fahrenheit = true;
  state.follow_me = true;
  state.ioniser = true;
  state.aux_heat = true;
  state.independent_aux_heat = true;
  state.power_saving = true;
  state.smart_eye = true;
  state.dry = true;
  state.natural_wind = true;
  state.comfort_mode = true;
  SetStateCommand command = SetStateCommand::from_state(state);
  EXPECT_TRUE(command.power_on);
  EXPECT_EQ(command.operational_mode, 4);
  EXPECT_FLOAT_EQ(command.target_temperature, 21.5f);
  EXPECT_EQ(command.fan_speed, 60);
  EXPECT_EQ(command.swing_mode, 0x0C);
  EXPECT_EQ(command.target_humidity, 55);
  EXPECT_TRUE(command.eco && command.turbo && command.sleep && command.freeze_protection);
  EXPECT_TRUE(command.fahrenheit && command.follow_me && command.ioniser);
  EXPECT_TRUE(command.aux_heat && command.independent_aux_heat);
  EXPECT_TRUE(command.power_saving && command.smart_eye && command.dry && command.natural_wind && command.comfort_mode);
  // Not part of the state: no beep, and no forced aux heat
  EXPECT_FALSE(command.beep_on);
  EXPECT_FALSE(command.force_aux_heat);
}

// Before the unit has reported, the state is empty: a sane target, the default humidity, off.
TEST(EdgeCasesCommandTest, SetStateFromEmptyState) {
  SetStateCommand command = SetStateCommand::from_state(State{});
  EXPECT_FLOAT_EQ(command.target_temperature, SetStateCommand::DEFAULT_TARGET_TEMPERATURE);
  EXPECT_EQ(command.target_humidity, 40);
  EXPECT_FALSE(command.power_on);
  EXPECT_FALSE(command.eco);
  EXPECT_FALSE(command.fahrenheit);
}

}  // namespace esphome::mideai_protocol::testing
