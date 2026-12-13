// Tests of our own for the ids a unit reported in its capabilities (D-023): each kept once, an entry without a
// value not kept, and ids past the room left out.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "esphome/components/mideai_protocol/response.h"

namespace esphome::mideai_protocol::testing {

static void parse(const std::vector<uint8_t> &payload, Capabilities &capabilities) {
  State state;
  parse_payload(FrameType::FRAME_TYPE_QUERY, payload.data(), payload.size(), state, capabilities);
}

// An id reported twice, on one page or two, is kept once; an entry of length 0 is not reported.
TEST(CapabilitiesReportedTest, OnceAndOnlyWithAValue) {
  Capabilities c;
  parse({0xB5, 0x03, 0x39, 0x00, 0x01, 0x01, 0x39, 0x00, 0x01, 0x00, 0x1F, 0x02, 0x00, 0x00, 0x00}, c);
  parse({0xB5, 0x01, 0x39, 0x00, 0x01, 0x01, 0x00, 0x00}, c);
  EXPECT_EQ(c.reported_count, 1);
  EXPECT_TRUE(c.reported(0x0039));
  EXPECT_FALSE(c.reported(0x021F));
}

// Nothing parsed, nothing reported.
TEST(CapabilitiesReportedTest, NoneByDefault) {
  Capabilities c;
  EXPECT_EQ(c.reported_count, 0);
  EXPECT_FALSE(c.reported(0x0039));
}

// Past REPORTED_IDS_SIZE ids, the rest are not kept: reported() is false for them, so an entity that depends on
// one stays shown.
TEST(CapabilitiesReportedTest, Full) {
  Capabilities c;
  for (uint16_t id = 1; id <= Capabilities::REPORTED_IDS_SIZE + 2; id++)
    c.add_reported(id);
  EXPECT_EQ(c.reported_count, Capabilities::REPORTED_IDS_SIZE);
  EXPECT_TRUE(c.reported(Capabilities::REPORTED_IDS_SIZE));
  EXPECT_FALSE(c.reported(Capabilities::REPORTED_IDS_SIZE + 1));
}

}  // namespace esphome::mideai_protocol::testing
