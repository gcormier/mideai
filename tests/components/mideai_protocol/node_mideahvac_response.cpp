// Derived from node-mideahvac test/03_parser.spec.js and test/04_integration_serialbridge.spec.js (MIT),
// see node_mideahvac.md.
//
// node-mideahvac's parser fixtures have their header zeroed and no valid CRC-8, so they are tested as
// payloads: the bytes after the header, as node-mideahvac's parser reads them. Its serial bridge
// fixtures are whole frames.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/frame.h"
#include "esphome/components/mideai_protocol/response.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::node_mideahvac {

static constexpr FrameType QUERY = FrameType::FRAME_TYPE_QUERY;
// The fixture without its zeroed 10-byte header.
static std::vector<uint8_t> after_header(const char *hex) {
  std::vector<uint8_t> fixture = from_hex(hex);
  return {fixture.begin() + 10, fixture.end()};
}

static ResponseType parse(const std::vector<uint8_t> &payload, State &state, Capabilities &capabilities,
                          const ParseOptions &options = {}) {
  return parse_payload(QUERY, payload.data(), payload.size(), state, capabilities, options);
}

// Parsing unknown response: response id 0xFF is not decoded
TEST(NodeMideahvacResponseTest, UnknownResponse) {
  std::vector<uint8_t> payload = after_header("00000000000000000000ff0044667f7f00300000005f5900000000000000000000");
  State state;
  state.operational_mode = MARK_U8;
  state.fan_speed = MARK_U8;
  state.indoor_temperature = MARK_FLOAT;
  Capabilities capabilities;
  EXPECT_EQ(parse(payload, state, capabilities), ResponseType::RESPONSE_TYPE_OTHER);
  EXPECT_EQ(state.operational_mode, MARK_U8);
  EXPECT_EQ(state.fan_speed, MARK_U8);
  EXPECT_EQ(state.indoor_temperature, MARK_FLOAT);
}

// C0 response parser. node-mideahvac checks many fields; those with a counterpart in State are checked
// here.
TEST(NodeMideahvacResponseTest, State) {
  std::vector<uint8_t> payload = after_header("00000000000000000000c00047667f7f0030000000614a00000000000000000000009c");
  State state;
  state.power_on = true;
  Capabilities capabilities;
  EXPECT_EQ(parse(payload, state, capabilities), ResponseType::RESPONSE_TYPE_STATE);

  EXPECT_FALSE(state.power_on);
  EXPECT_EQ(state.operational_mode, 2);
  EXPECT_FLOAT_EQ(state.target_temperature, 23.0f);
  EXPECT_EQ(state.fan_speed, 102);
  EXPECT_FLOAT_EQ(state.indoor_temperature, 23.5f);
  EXPECT_FLOAT_EQ(state.outdoor_temperature, 12.0f);
  EXPECT_EQ(state.swing_mode, 0);
  EXPECT_FALSE(state.eco);
  EXPECT_FALSE(state.turbo);
  EXPECT_FALSE(state.sleep);
  EXPECT_FALSE(state.fahrenheit);
  EXPECT_FALSE(state.freeze_protection);
  EXPECT_FALSE(state.filter_alert);
  EXPECT_FALSE(state.ioniser);
  EXPECT_FALSE(state.aux_heat);
  EXPECT_FALSE(state.smart_eye);
  EXPECT_FALSE(state.natural_wind);
  EXPECT_FALSE(state.follow_me);
  EXPECT_EQ(state.target_humidity, 0);
  EXPECT_EQ(state.error_code, 0);
  EXPECT_EQ(state.power_on_timer, 0);
  EXPECT_EQ(state.power_off_timer, 0);
  // node-mideahvac reports pmv as the raw nibble, 0; on midea-lan's scale that is -3.5
  EXPECT_FLOAT_EQ(state.pmv, -3.5f);
}

// C1 response parser: group 4 in BCD. node-mideahvac reports 0.391 kW.
TEST(NodeMideahvacResponseTest, PowerUsage) {
  std::vector<uint8_t> payload = after_header("00000000000000000000c12101440000122000000743000000160039100004");
  State state;
  Capabilities capabilities;
  ParseOptions options;
  options.power_format = PowerFormat::POWER_FORMAT_BCD;
  EXPECT_EQ(parse(payload, state, capabilities, options), ResponseType::RESPONSE_TYPE_GROUP_4);
  EXPECT_FLOAT_EQ(state.real_time_power, 391.0f);
}

// B5 response parser: ten entries, the last two bytes after them are not checked
TEST(NodeMideahvacResponseTest, Capabilities) {
  std::vector<uint8_t> payload = after_header(
      "00000000000000000000b50a12020101180001001402010115020101160201031a020101100201011f020100250207203c203c"
      "203c05400001000100");
  State state;
  Capabilities c;
  EXPECT_EQ(parse(payload, state, c), ResponseType::RESPONSE_TYPE_CAPABILITIES);
  EXPECT_TRUE(c.auto_mode);
  EXPECT_TRUE(c.cool_mode);
  EXPECT_TRUE(c.dry_mode);
  EXPECT_TRUE(c.heat_mode);
  EXPECT_TRUE(c.eco);
  EXPECT_TRUE(c.swing_horizontal);
  EXPECT_TRUE(c.swing_vertical);
  EXPECT_TRUE(c.turbo_cool);
  EXPECT_TRUE(c.turbo_heat);
  EXPECT_FLOAT_EQ(c.cool_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.cool_max_temperature, 30.0f);
  EXPECT_FLOAT_EQ(c.auto_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.auto_max_temperature, 30.0f);
  EXPECT_FLOAT_EQ(c.heat_min_temperature, 16.0f);
  EXPECT_FLOAT_EQ(c.heat_max_temperature, 30.0f);
}

// get capabilities when supported: a whole frame from the serial bridge test, protocol version 3
TEST(NodeMideahvacResponseTest, CapabilitiesFrame) {
  std::vector<uint8_t> frame =
      from_hex("aa29ac00000000000303b5071202010013020101140201011502010116020101170201001a0201018c2e");
  State state;
  Capabilities c;
  ParseResult result = parse_frame(frame.data(), frame.size(), state, c);
  EXPECT_EQ(result.error, FrameError::FRAME_ERROR_NONE);
  EXPECT_EQ(result.type, ResponseType::RESPONSE_TYPE_CAPABILITIES);
  EXPECT_TRUE(c.auto_mode);
  EXPECT_TRUE(c.cool_mode);
  EXPECT_TRUE(c.dry_mode);
  EXPECT_TRUE(c.heat_mode);
  EXPECT_TRUE(c.freeze_protection);
  EXPECT_TRUE(c.swing_horizontal);
  EXPECT_TRUE(c.swing_vertical);
  EXPECT_TRUE(c.turbo_cool);
  EXPECT_TRUE(c.turbo_heat);
}

// A network status frame (0x0D) from the serial bridge test's fixtures, not used by its tests: the 20
// bytes of node-mideahvac's network status for 192.168.5.4, followed by a CRC-8.
// C-21, decided: we send it without the CRC-8, as the original Midea module does; the data bytes are the
// same. Units take this form too: see OwnCapturesAuthorsFirstDimstalUnitTest.NetworkStatus.
TEST(NodeMideahvacResponseTest, NetworkStatusFrame) {
  std::vector<uint8_t> frame = from_hex("aa1fac0000000000030d0101040405a8c0ff0001010100000000000000007b31");
  EXPECT_EQ(validate_frame(frame.data(), frame.size(), DeviceType::DEVICE_TYPE_AIR_CONDITIONER),
            FrameError::FRAME_ERROR_NONE);

  NetworkStatusCommand command;
  command.ip = {192, 168, 5, 4};
  Frame sent = command.to_frame();
  EXPECT_EQ(slice(sent, 10, -1), std::vector<uint8_t>(frame.begin() + 10, frame.end() - 2));
}

}  // namespace esphome::mideai_protocol::testing::node_mideahvac
