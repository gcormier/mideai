// Before start() the link only listens (start_on_boot: false): it finds, reports and parses what the unit sends,
// and sends nothing at all, not even the answers to 0x63 and 0x05. That shows what a unit sends on its own after
// its boot, and lets a test log the whole start-up.

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

class LinkListenTest : public LinkTest {};
MIDEAI_LINK_TEST_SUITE(LinkListenTest);

TEST_P(LinkListenTest, NothingIsSentBeforeStart) {
  this->run_until_(5000);
  EXPECT_TRUE(this->listener_.written.empty());
}

TEST_P(LinkListenTest, FramesAreReportedAndParsedBeforeStart) {
  this->unit_sends_(100, authors_first_dimstal_unit::state());
  ASSERT_EQ(this->listener_.frames.size(), 1u);
  EXPECT_EQ(this->listener_.frames[0].direction, Direction::DIRECTION_RECEIVED);
  EXPECT_EQ(this->listener_.responses.size(), 1u);
  EXPECT_FLOAT_EQ(this->get_link_().state().target_temperature, 22.0f);
}

TEST_P(LinkListenTest, NetworkStatusQueryIsNotAnsweredBeforeStart) {
  this->unit_sends_(100, network_status_query());
  this->run_until_(1000);
  EXPECT_TRUE(this->listener_.written.empty());
}

TEST_P(LinkListenTest, NotificationIsNotEchoedBeforeStart) {
  this->unit_sends_(100, notification());
  this->run_until_(1000);
  EXPECT_TRUE(this->listener_.written.empty());
}

// A request made before start() waits for it, then goes ahead of the start-up.
TEST_P(LinkListenTest, RequestWaitsForStart) {
  GetGroupDataCommand command;
  command.group = 5;
  ASSERT_TRUE(this->get_link_().request(command.to_frame(this->get_link_().next_message_id())));
  this->run_until_(2000);
  EXPECT_TRUE(this->listener_.written.empty());
  this->start_(2000);
  ASSERT_FALSE(this->listener_.written.empty());
  EXPECT_EQ(describe(this->listener_.written[0].bytes), "group 5");
}

// After start() the link answers what the unit sends unasked, as always.
TEST_P(LinkListenTest, NetworkStatusQueryIsAnsweredAfterStart) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  this->run_until_(4500);
  const size_t before = this->listener_.written.size();
  this->unit_sends_(4600, network_status_query());
  ASSERT_GT(this->listener_.written.size(), before);
  EXPECT_EQ(this->listener_.written[before].bytes[9], 0x63);
}

// start() again runs the start-up again, from the electronic id query, once frame_gap allows.
TEST_P(LinkListenTest, StartAgainRunsTheStartUpAgain) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  this->run_until_(5000);
  const size_t before = this->listener_.written.size();
  this->start_(5000);
  this->run_until_(5000 + 400);
  ASSERT_GT(this->listener_.written.size(), before);
  EXPECT_EQ(this->listener_.written[before].bytes, bytes_of(GetElectronicIdCommand{}.to_frame()));
  this->run_until_(9000);
  EXPECT_TRUE(this->get_link_().started());
}

}  // namespace esphome::mideai_link::testing
