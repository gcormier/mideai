// Waiting for answers, retries and the gap between frames (D-018). The RAC serial query is the second frame
// of the start-up and the first that waits for an answer, so most tests use it.

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

using ::testing::ElementsAre;

class LinkTimingTest : public LinkTest {};
MIDEAI_LINK_TEST_SUITE(LinkTimingTest);

TEST_P(LinkTimingTest, WireTime) {
  EXPECT_EQ(wire_time_ms(0), 0u);
  EXPECT_EQ(wire_time_ms(1), 2u);    // 1.04 ms
  EXPECT_EQ(wire_time_ms(33), 35u);  // 34.4 ms
  EXPECT_EQ(wire_time_ms(36), 38u);  // 37.5 ms
  EXPECT_EQ(wire_time_ms(256), 267u);
}

TEST_P(LinkTimingTest, AnswerEndsTheWait) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(1000);
  ASSERT_GE(this->listener_.done.size(), 2u);
  EXPECT_EQ(this->listener_.done[1].what, "rac serial");
  EXPECT_EQ(this->listener_.done[1].result, RequestResult::REQUEST_RESULT_ANSWERED);
  EXPECT_EQ(this->listener_.done[1].reply_ms, 60 + wire_time_ms(rac_serial_answer().size()));
  EXPECT_EQ(this->times_of_("rac serial").size(), 1u);
}

// The timeout counts from the end of the sent frame: an answer that is whole exactly timeout_ms after it counts.
TEST_P(LinkTimingTest, AnswerWhoseLastByteComesAtTheTimeoutCounts) {
  this->unit_like_authors_first_dimstal_unit_(300 - wire_time_ms(rac_serial_answer().size()));
  this->start_();
  this->run_until_(2000);
  EXPECT_EQ(this->times_of_("rac serial").size(), 1u);
  ASSERT_GE(this->listener_.done.size(), 2u);
  EXPECT_EQ(this->listener_.done[1].result, RequestResult::REQUEST_RESULT_ANSWERED);
}

TEST_P(LinkTimingTest, NoAnswerIsSentAgainAfterTheTimeout) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  this->run_until_(end + 299);
  EXPECT_EQ(this->times_of_("rac serial").size(), 1u);
  this->run_until_(end + 300);
  EXPECT_THAT(this->times_of_("rac serial"), ElementsAre(this->listener_.written[1].at, end + 300));
}

TEST_P(LinkTimingTest, AttemptsAreTheSameBytes) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  this->run_until_(3000);
  ASSERT_GE(this->listener_.written.size(), 4u);
  EXPECT_EQ(this->listener_.written[2].bytes, this->listener_.written[1].bytes);
  EXPECT_EQ(this->listener_.written[3].bytes, this->listener_.written[1].bytes);
}

TEST_P(LinkTimingTest, GivenUpAfterNumAttempts) {
  this->config_.num_attempts = 2;
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  this->run_until_(3000);
  EXPECT_EQ(this->times_of_("rac serial").size(), 2u);
  ASSERT_GE(this->listener_.done.size(), 2u);
  EXPECT_EQ(this->listener_.done[1].what, "rac serial");
  EXPECT_EQ(this->listener_.done[1].result, RequestResult::REQUEST_RESULT_GIVEN_UP);
  // The next step follows frame_gap after the last attempt
  ASSERT_GE(this->listener_.written.size(), 4u);
  EXPECT_EQ(this->written_()[3], "appliance info");
  EXPECT_EQ(this->listener_.written[3].at, this->end_of_(2) + 300);
}

// While an answer is coming in, the wait goes on until it is whole: a full frame takes 267 ms to arrive.
TEST_P(LinkTimingTest, WaitIsExtendedWhileAnAnswerComesIn) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  std::vector<uint8_t> answer = rac_serial_answer();
  this->unit_sends_(end + 290, std::vector<uint8_t>(answer.begin(), answer.begin() + 10));
  this->unit_sends_(end + 330, std::vector<uint8_t>(answer.begin() + 10, answer.end()));
  this->run_until_(end + 400);
  EXPECT_EQ(this->times_of_("rac serial").size(), 1u);
  ASSERT_GE(this->listener_.done.size(), 2u);
  EXPECT_EQ(this->listener_.done[1].result, RequestResult::REQUEST_RESULT_ANSWERED);
}

// A partial answer with no new byte for line_quiet_ms is given up, and the attempt counts as unanswered.
TEST_P(LinkTimingTest, PartialAnswerIsGivenUpWhenTheLineGoesQuiet) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  std::vector<uint8_t> answer = rac_serial_answer();
  this->unit_sends_(end + 290, std::vector<uint8_t>(answer.begin(), answer.begin() + 10));
  this->run_until_(end + 339);
  EXPECT_EQ(this->times_of_("rac serial").size(), 1u);
  this->run_until_(end + 340);
  EXPECT_EQ(this->times_of_("rac serial").size(), 2u);
}

// A partial frame that lies before a timeout does not stop the timeout from counting once it is given up.
TEST_P(LinkTimingTest, PartialFrameEarlyDoesNotHoldTheWait) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  std::vector<uint8_t> answer = rac_serial_answer();
  this->unit_sends_(end + 10, std::vector<uint8_t>(answer.begin(), answer.begin() + 5));
  this->run_until_(end + 300);
  EXPECT_EQ(this->times_of_("rac serial").size(), 2u);
}

TEST_P(LinkTimingTest, FrameGapIsKept) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(10000);
  const auto &w = this->listener_.written;
  ASSERT_GE(w.size(), 10u);
  for (size_t i = 1; i < w.size(); i++)
    EXPECT_GE(w[i].at - this->end_of_(i - 1), 300u) << "frame " << i << ": " << describe(w[i].bytes);
}

TEST_P(LinkTimingTest, ShorterSettingsAreKept) {
  this->config_.timeout_ms = 100;
  this->config_.frame_gap_ms = 20;
  uint32_t start_end;
  this->start_();
  start_end = this->end_of_(0);
  this->run_until_(start_end + 20);
  ASSERT_EQ(this->listener_.written.size(), 2u);
  EXPECT_EQ(this->listener_.written[1].at, start_end + 20);
  this->run_until_(this->end_of_(1) + 100);
  EXPECT_EQ(this->times_of_("rac serial").size(), 2u);
}

TEST_P(LinkTimingTest, BusyWhileWaiting) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  EXPECT_TRUE(this->get_link_().busy());
  this->unit_sends_(end + 60, rac_serial_answer());
  EXPECT_FALSE(this->get_link_().busy());
}

// configure() replaces the settings the link was built with.
TEST_P(LinkTimingTest, ConfigureReplacesTheSettings) {
  LinkConfig config;
  config.frame_gap_ms = 20;
  this->get_link_().configure(config);
  EXPECT_EQ(this->get_link_().config().frame_gap_ms, 20u);
  this->start_();
  this->run_until_(this->end_of_(0) + 20);
  ASSERT_EQ(this->listener_.written.size(), 2u);
  EXPECT_EQ(this->listener_.written[1].at, this->end_of_(0) + 20);
}

// A retry keeps the gap too, when the timeout is the shorter of the two.
TEST_P(LinkTimingTest, RetryWaitsForTheGap) {
  this->config_.timeout_ms = 100;
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  this->run_until_(end + 299);
  EXPECT_EQ(this->times_of_("rac serial").size(), 1u);
  this->run_until_(end + 300);
  EXPECT_EQ(this->times_of_("rac serial").size(), 2u);
}

// A read with no bytes is not a byte: the line still goes quiet on time.
TEST_P(LinkTimingTest, EmptyReadDoesNotKeepAPartialFrame) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  std::vector<uint8_t> answer = rac_serial_answer();
  this->unit_sends_(end + 290, std::vector<uint8_t>(answer.begin(), answer.begin() + 10));
  this->unit_sends_(end + 320, {});
  this->run_until_(end + 340);
  EXPECT_EQ(this->times_of_("rac serial").size(), 2u);
}

// A listener needs nothing but write(): the rest have defaults that do nothing.
TEST_P(LinkTimingTest, ListenerNeedsOnlyWrite) {
  struct WriteOnly : LinkListener {
    void write(const uint8_t *data, size_t length) override { this->bytes += length; }
    size_t bytes{0};
  } listener;
  Link link(&listener);
  link.start(this->t0_);
  std::vector<uint8_t> state = authors_first_dimstal_unit::state();
  link.receive(state.data(), state.size(), this->t0_ + 10);
  EXPECT_GT(listener.bytes, 0u);
  EXPECT_FLOAT_EQ(link.state().target_temperature, 22.0f);
}

}  // namespace esphome::mideai_link::testing
