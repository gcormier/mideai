// Traces from WookyDO in maiksprenger/mideai#11, see community_traces.md.
//
// Bosch Climate 7000i CL7000iU W 35 E (Midea display board EU-KFR35G/BP3N8Y-OPBU(R)), one of three indoor
// units on one outdoor unit, talking to its stock Bosch Wi-Fi module, the IP-Gateway G10-3, on its UART.
// Recorded with a logic analyzer on 2026-12-11 while every function was used in the Bosch app, one file per
// app action (captures/NN_name.txt in the zip). Frames are as recorded, header to checksum. The unit puts
// protocol version 8 in every reply.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::community_traces {

// The capabilities in two pages, after mains on (00_kaltstart), asked for with `b5 01 00` and `b5 01 01`.
// Both end with message id 00 and CRC-8 00, as about one in twenty of this unit's replies does (C-32).
static constexpr const char *CAPABILITIES_PAGE_1 =
    "aa45ac00000000000803b50c12020100a7000101420001011402010115020101160201001a020101100201011f020103250207203c203c"
    "203c0513020101220201000100001c";
static constexpr const char *CAPABILITIES_PAGE_2 =
    "aa43ac00000000000803b50d1e02010139000101090001010a000101480001013000010124020101670001009c0001029d000100a5000101"
    "a6000101980001010000009e";

// C-32: accepted. The frame checksum is right, and the G10-3 took these pages and asked for nothing again.
TEST(CommunityTracesBoschG103Test, Capabilities) {
  State state;
  Capabilities c;
  ParseResult result = parse_hex(CAPABILITIES_PAGE_1, state, c);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_CAPABILITIES);
  EXPECT_TRUE(c.additional_capabilities);
  result = parse_hex(CAPABILITIES_PAGE_2, state, c);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_CAPABILITIES);
  EXPECT_FALSE(c.additional_capabilities);
  EXPECT_EQ(c.reported_count, 25);

  // Page 1
  EXPECT_FALSE(c.eco);  // 0x0212 = 0
  EXPECT_TRUE(c.cool_mode);
  EXPECT_TRUE(c.heat_mode);
  EXPECT_TRUE(c.dry_mode);
  EXPECT_TRUE(c.auto_mode);
  EXPECT_TRUE(c.swing_vertical);
  EXPECT_TRUE(c.swing_horizontal);
  EXPECT_TRUE(c.fan_custom);  // 0x0210 = 1: fan speed in percent, as the app sends it
  EXPECT_TRUE(c.freeze_protection);
  EXPECT_TRUE(c.turbo_cool);
  EXPECT_TRUE(c.turbo_heat);
  EXPECT_FLOAT_EQ(c.cool_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.heat_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.heat_max_temperature, 30.0f);
  // 0x0216 = 0: no energy monitoring, as Midea's app reads it (C-04). The unit answers group 4 with an energy
  // counter all the same (GroupFourEnergy), and lists 0x009C and 0x009D, its energy per mode (TODO.md).
  EXPECT_TRUE(c.reported(0x0216));
  EXPECT_FALSE(c.energy_stats);
  EXPECT_TRUE(c.reported(0x009C));
  EXPECT_TRUE(c.reported(0x009D));

  // Page 2. The ioniser (0x021E = 1) is listed here, on the second page: mideai shows its switch (D-023).
  EXPECT_TRUE(c.reported(0x021E));
  EXPECT_TRUE(c.anion);
  EXPECT_TRUE(c.self_clean);  // 0x0039
  EXPECT_TRUE(c.swing_vertical_angle);
  EXPECT_TRUE(c.swing_horizontal_angle);
  EXPECT_TRUE(c.smart_eye);
  EXPECT_TRUE(c.display_control);
  EXPECT_FALSE(c.flash);
}

// The module's set state frames, one for each app action. Each sends what the unit last reported with one
// change, as mideai does (D-018): power on, heat at 18 C, fan auto (102), no swing, no beep.
static SetStateCommand bosch_base() {
  SetStateCommand command;
  command.power_on = true;
  command.operational_mode = 4;
  command.target_temperature = 18.0f;
  command.fan_speed = 102;
  command.swing_mode = 0;
  command.beep_on = false;
  command.eco = false;
  command.fahrenheit = false;
  return command;
}

struct BoschSetStateCase {
  const char *name;
  SetStateCommand command;
  const char *body;  // the module's frame bytes 10 to 33: the body, without message id, CRC-8 and checksum
};

class CommunityTracesBoschG103SetStateTest : public ::testing::TestWithParam<BoschSetStateCase> {};

// Byte for byte the module's body, also in bytes 19 to 22, which are 0 in every frame (C-19, C-24).
TEST_P(CommunityTracesBoschG103SetStateTest, AsTheModule) {
  const BoschSetStateCase &c = GetParam();
  EXPECT_EQ(to_hex(slice(c.command.to_frame(1), 10, 34)), c.body) << c.name;
}

template<typename F> static SetStateCommand with(F change) {
  SetStateCommand command = bosch_base();
  change(command);
  return command;
}

// clang-format off
INSTANTIATE_TEST_SUITE_P(
    Cases, CommunityTracesBoschG103SetStateTest,
    ::testing::Values(
        BoschSetStateCase{"01_ein", bosch_base(), "400382667f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"01_aus", with([](auto &c) { c.power_on = false; }),
                          "400282667f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"03_auto", with([](auto &c) { c.operational_mode = 1; }),
                          "400322667f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"03_kuehlen", with([](auto &c) { c.operational_mode = 2; }),
                          "400342667f7f003000000000000000000000000000000000"},
        // In dry mode mideai sends its default target humidity, 40, when the unit reports none (C-24)
        BoschSetStateCase{"03_entfeuchten", with([](auto &c) { c.operational_mode = 3; c.target_humidity = 0; }),
                          "400362667f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"03_luefter", with([](auto &c) { c.operational_mode = 5; }),
                          "4003a2667f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"04_soll_19", with([](auto &c) { c.target_temperature = 19.0f; }),
                          "400383667f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"04_soll_30", with([](auto &c) { c.target_temperature = 30.0f; }),
                          "40038e667f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"05_luefter_1", with([](auto &c) { c.target_temperature = 20.0f; c.fan_speed = 20; }),
                          "400384147f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"05_luefter_3", with([](auto &c) { c.target_temperature = 20.0f; c.fan_speed = 60; }),
                          "4003843c7f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"05_luefter_5", with([](auto &c) { c.target_temperature = 20.0f; c.fan_speed = 100; }),
                          "400384647f7f003000000000000000000000000000000000"},
        BoschSetStateCase{"06_horizontal_an", with([](auto &c) { c.target_temperature = 20.0f; c.swing_mode = 0x03; }),
                          "400384667f7f003300000000000000000000000000000000"},
        BoschSetStateCase{"07_vertikal_an", with([](auto &c) { c.target_temperature = 20.0f; c.swing_mode = 0x0C; }),
                          "400384667f7f003c00000000000000000000000000000000"},
        BoschSetStateCase{"07_beide_an", with([](auto &c) { c.target_temperature = 20.0f; c.swing_mode = 0x0F; }),
                          "400384667f7f003f00000000000000000000000000000000"},
        BoschSetStateCase{"08_frostschutz_an",
                          with([](auto &c) { c.target_temperature = 20.0f; c.freeze_protection = true; }),
                          "400384667f7f003000000000000000000000000000800000"},
        BoschSetStateCase{"09_turbo_an", with([](auto &c) { c.target_temperature = 20.0f; c.turbo = true; }),
                          "400384667f7f003020000200000000000000000000000000"},
        BoschSetStateCase{"10_nacht_an", with([](auto &c) { c.target_temperature = 20.0f; c.sleep = true; }),
                          "400384667f7f003000000100000000000000000000000000"},
        BoschSetStateCase{"11_ionisator_an", with([](auto &c) { c.target_temperature = 20.0f; c.ioniser = true; }),
                          "400384667f7f003000200000000000000000000000000000"}));
// clang-format on

// 04_soll_16: 16 C in heat. Byte 18 is the target minus 12 (4), as mideai sends it.
// CONFLICT (C-31): the module puts 17 in byte 2 as well (low nibble 1), mideai and msmart-ng 0, which reads as
// 16 on a unit that does not know byte 18. The unit reports 16 C as the module sends it, byte 2 = 17 and byte 13
// = 4 (C-02), and took the module's frame.
TEST(CommunityTracesBoschG103Test, SetStateSixteen) {
  SetStateCommand command = bosch_base();
  command.target_temperature = 16.0f;
  std::vector<uint8_t> module = from_hex("400381667f7f003000000000000000000000040000000000");
  std::vector<uint8_t> ours = slice(command.to_frame(1), 10, 34);
  EXPECT_EQ(ours[18], module[18]);
  EXPECT_EQ(module[2], 0x81);
  EXPECT_EQ(ours[2], 0x80);
  ours[2] = module[2];
  EXPECT_EQ(to_hex(ours), to_hex(module));

  // The unit's answer: 16 C from byte 13, byte 2 = 17
  State state;
  ParseResult result =
      parse_hex("aa28ac00000000000802c00181667f7f0000000000593f047058190000000000000458020000779f8b", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_FLOAT_EQ(state.target_temperature, 16.0f);
  EXPECT_EQ(state.operational_mode, 4);
}

// The unit's answers to the module's set state, each confirming the change. Heat at 20 C, fan auto.
TEST(CommunityTracesBoschG103Test, StateIoniser) {
  State state;
  EXPECT_EQ(parse_hex("aa28ac00000000000802c00184667f7f0000002000603e0870130000000000000004580200009777c4", state).type,
            ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(state.ioniser);
  EXPECT_FLOAT_EQ(state.target_temperature, 20.0f);
  EXPECT_EQ(state.fan_speed, 102);
}

TEST(CommunityTracesBoschG103Test, StateFrostProtection) {
  State state;
  EXPECT_EQ(parse_hex("aa28ac00000000000802c00184667f7f00000000005d3e087017000000000080000458020000f0d9a8", state).type,
            ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(state.freeze_protection);
  // The target bytes stay at 20 C, as on authors_first_dimstal_unit (C-02)
  EXPECT_FLOAT_EQ(state.target_temperature, 20.0f);
}

// Turbo is sent in byte 8 bit 5 and byte 10 bit 1; the unit answers with byte 8 only.
TEST(CommunityTracesBoschG103Test, StateTurbo) {
  State state;
  EXPECT_EQ(parse_hex("aa28ac00000000000802c00184667f7f00002000005e3e08701000000000000000045802000070d98e", state).type,
            ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(state.turbo);
}

// Sleep is sent in byte 10 bit 0 alone. The unit answers with byte 10 bit 0, and also byte 8 = 08 and byte 9
// = 40, which it did not report before.
// Byte 8 bit 3 is midea-lan's power saving, so mideai reads power saving on as well, as dudanov/MideaUART#59
// saw on another unit; the climate entity clears it when sleep ends (#4), as this module does in its frame
// leaving sleep (10_nacht_aus). Byte 9 bit 6 is not decoded (TODO.md).
TEST(CommunityTracesBoschG103Test, StateSleep) {
  State state;
  EXPECT_EQ(parse_hex("aa28ac00000000000802c00184667f7f00000840015f3d08707600000000000000045802000003ec59", state).type,
            ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(state.sleep);
  EXPECT_TRUE(state.power_saving);
  EXPECT_FALSE(state.ioniser);
}

// Frames the unit sends unasked. 0x05 notifications in the capabilities layout: right after mains on, before
// the module had sent anything (0x00A5 = 1, 0x4805 = 1, 0x6400 = 0?); and 0x0610 after setpoint and fan changes,
// as authors_first_dimstal_unit sends it (own_captures.md), with 1 and 2. Meaning unknown: decoded as live
// properties, they change nothing mideai knows, and leave the capabilities alone.
TEST(CommunityTracesBoschG103Test, UnaskedCapabilitiesLayout) {
  for (const char *hex : {"aa16ac00000000000805b502a5000105480001640073af", "aa12ac00000000000805b50110060101ec2d4e",
                          "aa12ac00000000000805b501100601024074b2"}) {
    State state = marked_state();
    Capabilities c;
    ParseResult result = parse_hex(hex, state, c);
    EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE) << hex;
    EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_OTHER) << hex;
    EXPECT_EQ(c.reported_count, 0) << hex;
    EXPECT_EQ(state.target_temperature, MARK_FLOAT) << hex;
    EXPECT_EQ(state.fan_speed, MARK_U8) << hex;
    EXPECT_EQ(state.indoor_humidity, MARK_U8) << hex;
  }
}

// 0x04 A3 after every power on and off, all zero: short after mains on, with message id 00 and CRC-8 00
// (C-32), and long after a power change. Not decoded.
TEST(CommunityTracesBoschG103Test, UnaskedA3) {
  for (const char *hex : {"aa19ac00000000000804a3070000000000000000000000000085",
                          "aa2bac00000000000804a3000000000000000000000000000000000000000000000000000000000000c29424"}) {
    ParseResult result = parse_hex(hex);
    EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE) << hex;
    EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_OTHER) << hex;
  }
}

// 0x04 A1 after power and mode changes: the room at 20.2 C, outside 6.5 C, 50 % humidity.
TEST(CommunityTracesBoschG103Test, UnaskedSensorReport) {
  State state;
  ParseResult result =
      parse_hex("aa2bac00000000000804a10000031b00000000000000005a3f00003252000000000000000000000000c2ed92", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_SENSOR_REPORT);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 20.2f);
  EXPECT_FLOAT_EQ(state.outdoor_temperature, 6.5f);
  EXPECT_EQ(state.indoor_humidity, 50);
}

// 0x05 A0 after a mode change (03_heizen): on, heat at 18 C, fan auto.
TEST(CommunityTracesBoschG103Test, UnaskedStateReport) {
  State state;
  ParseResult result = parse_hex("aa22ac00000000000805a00d80667f7f00000000000700000000000000000000da179c", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(state.power_on);
  EXPECT_EQ(state.operational_mode, 4);
  EXPECT_FLOAT_EQ(state.target_temperature, 18.0f);
  EXPECT_EQ(state.fan_speed, 102);
}

// Group data while heating (14_energie, the compressor running).
TEST(CommunityTracesBoschG103Test, GroupData) {
  State state;
  EXPECT_EQ(parse_hex("aa20ac00000000000803c121014126260503ff035061323e340000000000f0a0ca", state).type,
            ResponseType::RESPONSE_TYPE_GROUP_1);
  EXPECT_EQ(state.compressor_frequency, 38);
  EXPECT_EQ(state.target_compressor_frequency, 38);
  EXPECT_EQ(state.compressor_current, 3);
  EXPECT_EQ(state.compressor_voltage, 0xFF);  // not reported
  EXPECT_FLOAT_EQ(state.indoor_ambient_temperature, 25.0f);
  EXPECT_FLOAT_EQ(state.indoor_coil_temperature, 33.5f);
  EXPECT_FLOAT_EQ(state.outdoor_coil_temperature, 0.0f);
  EXPECT_FLOAT_EQ(state.outdoor_ambient_temperature, 6.0f);
  EXPECT_EQ(state.discharge_pipe_temperature, 52);

  EXPECT_EQ(parse_hex("aa20ac00000000000803c12101425757000000000000400100000000000024846d", state).type,
            ResponseType::RESPONSE_TYPE_GROUP_2);
  EXPECT_EQ(state.indoor_fan_target_speed, 696);
  EXPECT_EQ(state.indoor_fan_actual_speed, 696);

  // Group 5 in the short layout: 39 % humidity, no defrost
  EXPECT_EQ(parse_hex("aa20ac00000000000803c1210145274a3600002000000000000000000000f281c7", state).type,
            ResponseType::RESPONSE_TYPE_GROUP_5);
  EXPECT_EQ(state.indoor_humidity, 39);
  EXPECT_FALSE(state.defrost);
}

// Group 4 in binary, 0.01 kWh and 0.1 W: total 03 1D is no BCD. Through the captures the total went from 7.95
// to 8.00 kWh, in step with the sum of the 0x009D fields (6.15 to 6.20 kWh), and the power from 3.0 W off to
// 468.5 W heating with fan auto (05_luefter_auto). The total is not the app's (6.16 kWh). TODO.md.
TEST(CommunityTracesBoschG103Test, GroupFourEnergy) {
  State state;
  ParseOptions options;
  options.power_format = PowerFormat::POWER_FORMAT_BINARY_CENTI;
  ParseResult result = parse_hex("aa20ac00000000000803c12101440000031d000000000000000100124d0050fd35", state, options);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_GROUP_4);
  EXPECT_NEAR(state.total_energy, 7.97f, 0.001f);
  EXPECT_NEAR(state.current_energy, 0.01f, 0.001f);
  EXPECT_NEAR(state.real_time_power, 468.5f, 0.01f);
}

// Properties 0x009D and 0x009C, energy per mode, which the module asks for every 30 s. Not decoded yet
// (TODO.md): the answer is accepted and changes nothing.
TEST(CommunityTracesBoschG103Test, EnergyPerModeProperties) {
  for (const char *hex :
       {"aa37ac00000000000803b1019d00002501000000040000025e0000000100000000000000050000000100000003000000000000000000"
        "c46b",
        "aa2eac00000000000803b1019c00001c02000000000000081500000009000000120005fd0000000000000000008ee7"}) {
    State state = marked_state();
    ParseResult result = parse_hex(hex, state);
    EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE) << hex;
    EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_PROPERTIES) << hex;
    EXPECT_EQ(state.total_energy, MARK_FLOAT) << hex;
  }
}

// C-32: a state reply with message id 00 and CRC-8 00 (48.602 in 00_kaltstart) is read.
TEST(CommunityTracesBoschG103Test, ZeroCrcAccepted) {
  State state;
  ParseResult result =
      parse_hex("aa28ac00000000000803c00082667f7f00000000005aff067000000000000000000158020000000051", state);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_FALSE(state.power_on);
  EXPECT_EQ(state.operational_mode, 4);
  EXPECT_FLOAT_EQ(state.target_temperature, 18.0f);
}

// C-32: CRC-8 00 is accepted only after message id 00. The same reply with message id 01, the frame
// checksum fixed, is rejected.
TEST(CommunityTracesBoschG103Test, ZeroCrcNeedsZeroMessageId) {
  std::vector<uint8_t> frame =
      from_hex("aa28ac00000000000803c00082667f7f00000000005aff067000000000000000000158020000000051");
  frame[frame.size() - 3] = 0x01;
  refresh_checksum(frame);
  State state;
  Capabilities c;
  EXPECT_EQ(parse_frame(frame.data(), frame.size(), state, c).error, FrameError::FRAME_ERROR_PAYLOAD_CRC);
}

// A payload of one byte has no message id: its CRC-8 is checked as before.
TEST(CommunityTracesBoschG103Test, ZeroCrcOneBytePayload) {
  std::vector<uint8_t> frame = from_hex("aa0bac00000000000803ff00");
  refresh_checksum(frame);
  State state;
  Capabilities c;
  EXPECT_EQ(parse_frame(frame.data(), frame.size(), state, c).error, FrameError::FRAME_ERROR_PAYLOAD_CRC);
}

}  // namespace esphome::mideai_protocol::testing::community_traces
