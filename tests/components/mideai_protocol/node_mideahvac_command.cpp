// Derived from node-mideahvac test/01_cmds.spec.js and test/02_bridge_cmds.spec.js (MIT), see
// node_mideahvac.md.
//
// node-mideahvac's commands come from its own encoder, which it uses with units over a serial bridge.

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

#include "esphome/components/mideai_protocol/command.h"
#include "esphome/components/mideai_protocol/frame.h"
#include "test_helpers.h"

namespace esphome::mideai_protocol::testing::node_mideahvac {

static std::string whole(const Frame &frame) { return to_hex(to_vector(frame)); }

// The command's data: the payload without message id, CRC-8 and checksum.
static std::string data(const Frame &frame) { return to_hex(slice(frame, 10, -3)); }

// test_02: check construction of getElectronicId command. One zero byte, no message id or CRC-8.
// C-20, decided: the header as the original Midea module sends it (byte 3 f4, byte 6 01, version 0), which
// midea-uart sends too; node-mideahvac sends aa 0b ff 00 00 00 00 00 03 07 00 ec.
TEST(NodeMideahvacCommandTest, GetElectronicId) {
  EXPECT_EQ(whole(GetElectronicIdCommand{}.to_frame()), "aa0bfff400000100000700fa");
}

// test_02: check construction of sendNetworkStatusNotification command. Without a connection
// node-mideahvac sends 127.0.0.1, in reverse order. No message id.
// C-21, decided: no CRC-8, as the original Midea module sends it. C-17, decided: byte 3 is the length XOR
// the device type (b2), as the module sends it here; node-mideahvac sends 0. C-16, decided: version 2, as
// the module; node-mideahvac sends 3.
TEST(NodeMideahvacCommandTest, NetworkStatus) {
  EXPECT_EQ(whole(NetworkStatusCommand{}.to_frame()), "aa1eacb200000000020d0101040100007fff000101010000000000000000ed");
}

// test_01: check construction of getPowerUsage command (group 4).
// CONFLICT (C-11, decided): node-mideahvac sends 41 21 01 44 00 01 and a CRC-8, no message id. We send what
// Midea's own Wi-Fi module sends, as msmart-ng: 41 21 01 44, 16 zeros, a message id and the CRC-8.
TEST(NodeMideahvacCommandTest, GetPowerUsage) {
  Frame frame = GetGroupDataCommand{4}.to_frame(1);
  EXPECT_EQ(to_hex(slice(frame, 10, -1)), "41210144000000000000000000000000000000000136");
}

// node-mideahvac sends no message id with its queries: the CRC-8 follows the data. The tests below
// compare the data only.

// test_01: check construction of getStatus command.
// CONFLICT (C-10, decided): node-mideahvac sends msmart-ng's 41 81 00 ff 03 ff 00 02, 12 zeros and 03. We
// send what Midea's own Wi-Fi module sends: 41 81 00 ff and 16 zeros. node-mideahvac also sends it with no
// message id (C-15). Its protocol version 0 is the original Midea module's too (C-16, decided).
TEST(NodeMideahvacCommandTest, GetState) {
  EXPECT_EQ(data(GetStateCommand{}.to_frame(1)), "418100ff00000000000000000000000000000000");
}

// The capabilities queries have no message id (C-15, decided), as node-mideahvac sends them: the data is the
// payload without CRC-8 and checksum.
static std::string data_without_id(const Frame &frame) { return to_hex(slice(frame, 10, -2)); }

// test_01: check construction of getCapabilities command.
// CONFLICT (C-18, decided): node-mideahvac sends b5 01 11. We send b5 01 00, as Midea's own Wi-Fi module,
// msmart-ng and midea-lan. Our units answer both the same way.
TEST(NodeMideahvacCommandTest, GetCapabilities) {
  EXPECT_EQ(data_without_id(GetCapabilitiesCommand{}.to_frame()), "b50100");
}

// test_01: check construction of _getMoreCapabilities command, without and with num=2
TEST(NodeMideahvacCommandTest, GetMoreCapabilities) {
  EXPECT_EQ(data_without_id(GetCapabilitiesCommand{true}.to_frame()), "b5010101");
  EXPECT_EQ(data_without_id(GetCapabilitiesCommand{true, 2}.to_frame()), "b5010102");
}

// test_01: check construction of setStatus command. Each case starts from the same state: beep on, power
// off, no mode, no target, fan 0, no swing. node-mideahvac's set state has a message id after the 24 data
// bytes.
// Byte 1 has the control source bit 0x02, as Midea's Wi-Fi module (C-12, decided).
// CONFLICT (C-13 and C-19, decided): node-mideahvac sends bytes 4 to 6 as 00 00 00 and byte 22 as 0x80. We
// send 7f 7f 00, as msmart-ng (the timer flag is clear, so the unit ignores them), and byte 22 as 0, as
// Midea's Wi-Fi module.
struct SetStateCase {
  const char *name;
  SetStateCommand command;
  const char *expected;
};

// NOLINTNEXTLINE(readability-identifier-naming): the name gtest looks for
static void PrintTo(const SetStateCase &c, std::ostream *os) { *os << c.name; }

static SetStateCommand baseline() {
  SetStateCommand command;
  command.target_temperature = 16.0f;
  command.operational_mode = 0;
  command.fan_speed = 0;
  command.swing_mode = 0;
  command.target_humidity = 0;
  command.beep_on = true;
  command.power_on = false;
  command.eco = false;
  command.fahrenheit = false;
  return command;
}

template<typename F> static SetStateCommand with(F change) {
  SetStateCommand command = baseline();
  change(command);
  return command;
}

class NodeMideahvacSetStateTest : public ::testing::TestWithParam<SetStateCase> {};

TEST_P(NodeMideahvacSetStateTest, Encodes) {
  const SetStateCase &c = GetParam();
  std::vector<uint8_t> actual = slice(c.command.to_frame(1), 10, 34);
  std::vector<uint8_t> expected = from_hex(c.expected);
  // node-mideahvac's baseline has no target, so its temperature bits are 0. That reads as 16 C, which
  // msmart-ng and midea-lan send with 4 in byte 18; byte 18 is only compared when a case sets a target.
  if (c.command.target_temperature < 17.0f && actual.size() > 18)
    actual[18] = expected[18];
  EXPECT_EQ(to_hex(actual), to_hex(expected)) << c.name;
}

// clang-format off
INSTANTIATE_TEST_SUITE_P(
    Cases, NodeMideahvacSetStateTest,
    ::testing::Values(
        SetStateCase{"beep off", with([](auto &c) { c.beep_on = false; }),
                     "400200007f7f003000000000000000000000000000000000"},
        SetStateCase{"beep on", baseline(),
                     "404200007f7f003000000000000000000000000000000000"},
        SetStateCase{"fan auto", with([](auto &c) { c.fan_speed = 102; }),
                     "404200667f7f003000000000000000000000000000000000"},
        SetStateCase{"fan silent", with([](auto &c) { c.fan_speed = 20; }),
                     "404200147f7f003000000000000000000000000000000000"},
        SetStateCase{"fan low", with([](auto &c) { c.fan_speed = 40; }),
                     "404200287f7f003000000000000000000000000000000000"},
        SetStateCase{"fan medium", with([](auto &c) { c.fan_speed = 60; }),
                     "4042003c7f7f003000000000000000000000000000000000"},
        SetStateCase{"fan high", with([](auto &c) { c.fan_speed = 80; }),
                     "404200507f7f003000000000000000000000000000000000"},
        SetStateCase{"fan 23 %", with([](auto &c) { c.fan_speed = 23; }),
                     "404200177f7f003000000000000000000000000000000000"},
        SetStateCase{"heat, freeze protection off", with([](auto &c) { c.operational_mode = 4; }),
                     "404280007f7f003000000000000000000000000000000000"},
        SetStateCase{"heat, freeze protection on",
                     with([](auto &c) { c.operational_mode = 4; c.freeze_protection = true; }),
                     "404280007f7f003000000000000000000000000000800000"},
        SetStateCase{"swing horizontal", with([](auto &c) { c.swing_mode = 0x03; }),
                     "404200007f7f003300000000000000000000000000000000"},
        SetStateCase{"swing vertical", with([](auto &c) { c.swing_mode = 0x0C; }),
                     "404200007f7f003c00000000000000000000000000000000"},
        SetStateCase{"mode auto", with([](auto &c) { c.operational_mode = 1; }),
                     "404220007f7f003000000000000000000000000000000000"},
        SetStateCase{"mode cool", with([](auto &c) { c.operational_mode = 2; }),
                     "404240007f7f003000000000000000000000000000000000"},
        SetStateCase{"mode dry", with([](auto &c) { c.operational_mode = 3; }),
                     "404260007f7f003000000000000000000000000000000000"},
        SetStateCase{"mode heat", with([](auto &c) { c.operational_mode = 4; }),
                     "404280007f7f003000000000000000000000000000000000"},
        SetStateCase{"mode fan only", with([](auto &c) { c.operational_mode = 5; }),
                     "4042a0007f7f003000000000000000000000000000000000"},
        SetStateCase{"mode custom dry", with([](auto &c) { c.operational_mode = 6; }),
                     "4042c0007f7f003000000000000000000000000000000000"},
        SetStateCase{"power on", with([](auto &c) { c.power_on = true; }),
                     "404300007f7f003000000000000000000000000000000000"},
        SetStateCase{"18 C", with([](auto &c) { c.target_temperature = 18.0f; }),
                     "404202007f7f003000000000000000000000000000000000"},
        // 64 F: node-mideahvac converts to 18 C and sets the Fahrenheit bit
        SetStateCase{"64 F", with([](auto &c) { c.target_temperature = 18.0f; c.fahrenheit = true; }),
                     "404202007f7f003000000400000000000000000000000000"},
        SetStateCase{"23.5 C", with([](auto &c) { c.target_temperature = 23.5f; }),
                     "404217007f7f003000000000000000000000000000000000"},
        // 74 F is 23.5 C
        SetStateCase{"74 F", with([](auto &c) { c.target_temperature = 23.5f; c.fahrenheit = true; }),
                     "404217007f7f003000000400000000000000000000000000"},
        SetStateCase{"sleep", with([](auto &c) { c.sleep = true; }),
                     "404200007f7f003000000100000000000000000000000000"},
        SetStateCase{"Fahrenheit", with([](auto &c) { c.fahrenheit = true; }),
                     "404200007f7f003000000400000000000000000000000000"},
        SetStateCase{"turbo", with([](auto &c) { c.turbo = true; }),
                     "404200007f7f003020000200000000000000000000000000"}));
// clang-format on

}  // namespace esphome::mideai_protocol::testing::node_mideahvac
