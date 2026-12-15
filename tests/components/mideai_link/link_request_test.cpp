// Requests of the user: set state, raw frames and raw queries. They go ahead of start-up and polling (D-018).

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

using ::testing::ElementsAre;

class LinkRequestTest : public LinkTest {
 protected:
  Frame set_state_() { return SetStateCommand{}.to_frame(this->get_link_().next_message_id()); }
  Frame group_(uint8_t group) { return GetGroupDataCommand{group}.to_frame(this->get_link_().next_message_id()); }
  // What was written after the first `n` frames.
  std::vector<std::string> written_after_(size_t n) {
    auto all = this->written_();
    return std::vector<std::string>(all.begin() + std::min(n, all.size()), all.end());
  }
};
MIDEAI_LINK_TEST_SUITE(LinkRequestTest);

TEST_P(LinkRequestTest, GoesAheadOfTheNextPoll) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t before = this->listener_.written.size();
  ASSERT_TRUE(this->get_link_().request(this->set_state_()));
  this->run_until_(this->now_ - this->t0_ + 1500);
  auto after = this->written_after_(before);
  ASSERT_FALSE(after.empty());
  EXPECT_EQ(after[0], "set state");
}

TEST_P(LinkRequestTest, WaitsForTheGapOnly) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  // Right after a state poll went out and was answered
  size_t last = this->listener_.written.size() - 1;
  this->run_until_(this->end_of_(last) + 150);
  ASSERT_EQ(this->listener_.written.size(), last + 1);
  ASSERT_TRUE(this->get_link_().request(this->set_state_()));
  this->run_until_(this->end_of_(last) + 400);
  ASSERT_EQ(this->listener_.written.size(), last + 2);
  EXPECT_EQ(this->listener_.written[last + 1].at, this->end_of_(last) + 300);
}

TEST_P(LinkRequestTest, GoesAheadOfTheStartUp) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(10);
  ASSERT_TRUE(this->get_link_().request(this->set_state_()));
  this->run_until_(2000);
  ASSERT_GE(this->listener_.written.size(), 3u);
  const std::vector<std::string> written = this->written_();
  EXPECT_THAT(std::vector<std::string>(written.begin(), written.begin() + 3),
              ElementsAre("electronic id", "set state", "rac serial"));
}

TEST_P(LinkRequestTest, KeepTheirOrder) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t before = this->listener_.written.size();
  ASSERT_TRUE(this->get_link_().request(this->group_(5)));
  ASSERT_TRUE(this->get_link_().request(this->group_(1)));
  ASSERT_TRUE(this->get_link_().request(this->set_state_()));
  this->run_until_(this->now_ - this->t0_ + 3000);
  auto after = this->written_after_(before);
  ASSERT_GE(after.size(), 3u);
  EXPECT_THAT(std::vector<std::string>(after.begin(), after.begin() + 3),
              ElementsAre("group 5", "group 1", "set state"));
}

TEST_P(LinkRequestTest, QueueHasRoomForFour) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  for (size_t i = 0; i < REQUEST_QUEUE_SIZE; i++)
    EXPECT_TRUE(this->get_link_().request(this->group_(1))) << i;
  EXPECT_FALSE(this->get_link_().request(this->group_(1)));
}

TEST_P(LinkRequestTest, RoomAgainOnceSent) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  for (size_t i = 0; i < REQUEST_QUEUE_SIZE; i++)
    this->get_link_().request(this->group_(1));
  this->run_until_(this->now_ - this->t0_ + 1000);
  EXPECT_TRUE(this->get_link_().request(this->group_(1)));
}

// Not waited for: done once written, and the request behind it follows after the gap.
TEST_P(LinkRequestTest, WithoutAnswerIsDoneOnceWritten) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t done_before = this->listener_.done.size();
  ASSERT_TRUE(this->get_link_().request(this->group_(5), false));
  ASSERT_TRUE(this->get_link_().request(this->group_(1)));
  this->run_until_(this->now_ - this->t0_ + 2000);
  auto group_5 = this->times_of_("group 5");
  auto group_1 = this->times_of_("group 1");
  ASSERT_EQ(group_5.size(), 1u);
  ASSERT_EQ(group_1.size(), 1u);
  const auto &w = this->listener_.written;
  size_t n =
      std::find_if(w.begin(), w.end(), [](const Written &x) { return describe(x.bytes) == "group 5"; }) - w.begin();
  EXPECT_EQ(group_1[0], this->end_of_(n) + 300);
  bool found = false;
  for (size_t i = done_before; i < this->listener_.done.size(); i++) {
    if (this->listener_.done[i].what == "group 5") {
      EXPECT_EQ(this->listener_.done[i].result, RequestResult::REQUEST_RESULT_SENT);
      found = true;
    }
  }
  EXPECT_TRUE(found);
}

TEST_P(LinkRequestTest, IsSentAsGiven) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t before = this->listener_.written.size();
  Frame frame = this->set_state_();
  this->get_link_().request(frame);
  this->run_until_(this->now_ - this->t0_ + 1500);
  ASSERT_GT(this->listener_.written.size(), before);
  EXPECT_EQ(this->listener_.written[before].bytes, bytes_of(frame));
}

TEST_P(LinkRequestTest, AnswerUpdatesTheState) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t responses = this->listener_.responses.size();
  this->get_link_().request(this->set_state_());
  this->run_until_(this->now_ - this->t0_ + 1500);
  ASSERT_GT(this->listener_.responses.size(), responses);
  EXPECT_EQ(this->listener_.responses[responses], ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(this->get_link_().state().power_on);
}

TEST_P(LinkRequestTest, MessageIdsCountUp) {
  uint8_t first = this->get_link_().next_message_id();
  uint8_t second = this->get_link_().next_message_id();
  EXPECT_EQ(static_cast<uint8_t>(first + 1), second);
}

// Polls take their message id from the same counter as the user's requests.
TEST_P(LinkRequestTest, PollsUseTheSameCounter) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  uint8_t next = this->get_link_().next_message_id();
  size_t before = this->listener_.written.size();
  this->run_until_(this->now_ - this->t0_ + 1500);
  ASSERT_GT(this->listener_.written.size(), before);
  const auto &poll = this->listener_.written[before].bytes;
  ASSERT_EQ(describe(poll), "state");
  EXPECT_EQ(poll[poll.size() - 3], static_cast<uint8_t>(next + 1));  // then the CRC-8 and the checksum
}

// A restart drops the request that was waiting: set_state_base no longer builds on its set state. The queued
// ones are still on their way and count. Ported from maiksprenger/mideai#1 by Greg Cormier.
TEST_P(LinkRequestTest, RestartKeepsOnlyQueuedSetStates) {
  Link &link = this->get_link_();
  SetStateCommand command;
  command.target_temperature = 18.0f;
  ASSERT_TRUE(link.request_set_state(command));  // queued, not sent yet
  ASSERT_TRUE(link.request(this->group_(1)));
  this->unit_answers_([](const std::vector<uint8_t> &) { return std::nullopt; });
  this->start_();
  // The set state went out first and waits; the group query is still queued
  ASSERT_EQ(this->written_(), (std::vector<std::string>{"set state"}));
  EXPECT_FLOAT_EQ(link.set_state_base().target_temperature, 18.0f);
  link.start(this->now_);
  EXPECT_FLOAT_EQ(link.set_state_base().target_temperature, SetStateCommand::DEFAULT_TARGET_TEMPERATURE);
  // Queued before a restart: kept
  ASSERT_TRUE(link.request_set_state(command));
  link.start(this->now_);
  EXPECT_FLOAT_EQ(link.set_state_base().target_temperature, 18.0f);
}

// The display toggle needs the unit's state, as it only flips the display.
TEST_P(LinkRequestTest, DisplayNeedsTheState) {
  Link &link = this->get_link_();
  EXPECT_FALSE(link.request_display(false));
  EXPECT_FALSE(link.request_display(true));
}

// Toggles on their way count until done; a restart drops the one that was waiting and keeps the queued ones, as
// for set state.
TEST_P(LinkRequestTest, RestartKeepsOnlyQueuedToggles) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  Link &link = this->get_link_();
  const bool on = link.state().display_on;
  this->unit_answers_([](const std::vector<uint8_t> &) { return std::nullopt; });
  // Until the toggle is on the wire, waiting for its answer
  auto until_busy = [&](bool busy) {
    for (int i = 0; i < 300 && link.busy() != busy; i++)
      this->run_until_(this->now_ - this->t0_ + 10);
    ASSERT_EQ(link.busy(), busy);
  };
  ASSERT_NO_FATAL_FAILURE(until_busy(false));
  ASSERT_TRUE(link.request_display(!on));
  ASSERT_TRUE(link.request_display(!on));  // already on its way: nothing more
  ASSERT_NO_FATAL_FAILURE(until_busy(true));
  ASSERT_TRUE(link.request_display(on));
  EXPECT_EQ(link.display_on_expected(), on);
  link.start(this->now_);
  EXPECT_EQ(link.display_on_expected(), !on);  // the queued one is still on its way
  ASSERT_NO_FATAL_FAILURE(until_busy(true));
  link.start(this->now_);
  EXPECT_EQ(link.display_on_expected(), on);  // dropped while it waited
}

// Once the toggle is done, answered or given up, the unit's state is what counts again.
TEST_P(LinkRequestTest, ToggleDoneCountsNoMore) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  Link &link = this->get_link_();
  const bool on = link.state().display_on;
  ASSERT_TRUE(link.request_display(!on));
  EXPECT_EQ(link.display_on_expected(), !on);
  this->run_until_(this->now_ - this->t0_ + 5000);
  EXPECT_EQ(link.display_on_expected(), link.state().display_on);
}

TEST_P(LinkRequestTest, ToggleQueueFull) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  Link &link = this->get_link_();
  const bool on = link.state().display_on;
  while (link.request(this->group_(1))) {
  }
  EXPECT_FALSE(link.request_display(!on));
  EXPECT_EQ(link.display_on_expected(), on);
}

}  // namespace esphome::mideai_link::testing
