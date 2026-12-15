// The start-up, in the order of Midea's own Wi-Fi module (D-018), then polling.

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

using ::testing::ElementsAre;

class LinkStartUpTest : public LinkTest {};
MIDEAI_LINK_TEST_SUITE(LinkStartUpTest);

TEST_P(LinkStartUpTest, NothingIsSentBeforeStart) {
  this->unit_like_authors_first_dimstal_unit_();
  this->run_until_(5000);
  EXPECT_TRUE(this->listener_.written.empty());
  EXPECT_FALSE(this->get_link_().started());
}

TEST_P(LinkStartUpTest, InTheModulesOrder) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(4000);
  ASSERT_GE(this->listener_.written.size(), 7u);
  const std::vector<std::string> written = this->written_();
  EXPECT_THAT(std::vector<std::string>(written.begin(), written.begin() + 7),
              ElementsAre("electronic id", "rac serial", "appliance info", "network status", "capabilities",
                          "capabilities 2", "state"));
}

TEST_P(LinkStartUpTest, FirstFrameGoesOutAtStart) {
  this->start_(100);
  ASSERT_FALSE(this->listener_.written.empty());
  EXPECT_EQ(this->listener_.written[0].at, 100u);
  EXPECT_EQ(this->written_()[0], "electronic id");
}

// The module's unit never answers the electronic id query, so nothing waits for an answer.
TEST_P(LinkStartUpTest, ElectronicIdIsNotWaitedFor) {
  this->start_();
  this->run_until_(1000);
  ASSERT_GE(this->listener_.written.size(), 2u);
  EXPECT_EQ(this->written_()[1], "rac serial");
  EXPECT_EQ(this->listener_.written[1].at, this->end_of_(0) + 300);
  ASSERT_FALSE(this->listener_.done.empty());
  EXPECT_EQ(this->listener_.done[0].what, "electronic id");
  EXPECT_EQ(this->listener_.done[0].result, RequestResult::REQUEST_RESULT_SENT);
}

// authors_first_dimstal_unit never answered the network status in two days of logs (own_captures.md, 2026-12-11).
TEST_P(LinkStartUpTest, NetworkStatusIsNotWaitedFor) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(4000);
  auto written = this->written_();
  auto it = std::find(written.begin(), written.end(), "network status");
  ASSERT_NE(it, written.end());
  size_t n = it - written.begin();
  ASSERT_LT(n + 1, written.size());
  EXPECT_EQ(this->listener_.written[n + 1].at, this->end_of_(n) + 300);
}

// The next frame waits frame_gap from the end of the last one sent, even when the answer came long before.
TEST_P(LinkStartUpTest, NextFrameAfterAnAnswerWaitsForTheGap) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(2000);
  ASSERT_GE(this->listener_.written.size(), 3u);
  EXPECT_EQ(this->written_()[2], "appliance info");
  EXPECT_EQ(this->listener_.written[2].at, this->end_of_(1) + 300);
}

// authors_comfee_unit answers no appliance info query (C-25): it is given up after every attempt, and the start-up
// goes on.
TEST_P(LinkStartUpTest, UnansweredStepIsGivenUpAndStartUpGoesOn) {
  this->unit_answers_([](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
    const std::string what = describe(frame);
    if (what == "capabilities")
      return authors_first_dimstal_unit::capabilities_2();  // a single page
    if (what == "state")
      return authors_first_dimstal_unit::state();
    return std::nullopt;
  });
  this->start_();
  this->run_until_(8000);
  EXPECT_EQ(this->times_of_("rac serial").size(), 3u);
  EXPECT_EQ(this->times_of_("appliance info").size(), 3u);
  EXPECT_EQ(this->times_of_("capabilities").size(), 1u);
  EXPECT_TRUE(this->get_link_().started());
}

TEST_P(LinkStartUpTest, SecondCapabilitiesPageWhenTheFirstSaysSo) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(4000);
  EXPECT_EQ(this->times_of_("capabilities 2").size(), 1u);
  EXPECT_TRUE(this->get_link_().capabilities().heat_mode);
  EXPECT_FALSE(this->get_link_().capabilities().additional_capabilities);
}

TEST_P(LinkStartUpTest, NoSecondCapabilitiesPageWhenTheFirstIsTheLast) {
  this->unit_answers_([](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
    if (describe(frame) == "capabilities")
      return authors_first_dimstal_unit::capabilities_2();
    return std::nullopt;
  });
  this->start_();
  this->run_until_(8000);
  EXPECT_EQ(this->times_of_("capabilities").size(), 1u);
  EXPECT_TRUE(this->times_of_("capabilities 2").empty());
}

TEST_P(LinkStartUpTest, ApplianceInfoIsKept) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(4000);
  EXPECT_EQ(this->get_link_().appliance_info().device_type, 0xAC);
  EXPECT_EQ(this->get_link_().appliance_info().subtype, 0x0008);
}

TEST_P(LinkStartUpTest, StartedOnceTheCapabilitiesAreIn) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(1000);
  EXPECT_FALSE(this->get_link_().started());
  this->run_until_(4000);
  EXPECT_TRUE(this->get_link_().started());
}

TEST_P(LinkStartUpTest, StartAgainStartsOver) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(4000);
  size_t before = this->listener_.written.size();
  this->get_link_().start(this->now_);
  this->run_until_(8000);
  ASSERT_GT(this->listener_.written.size(), before);
  EXPECT_EQ(describe(this->listener_.written[before].bytes), "electronic id");
}

}  // namespace esphome::mideai_link::testing
