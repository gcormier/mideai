// Polling once the start-up is done: the state every update_interval, group 4 every 30 s when asked for, and the
// network status every 2 minutes (D-018).

#include <algorithm>
#include <cstdint>

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

class LinkPollingTest : public LinkTest {
 protected:
  static std::vector<uint32_t> gaps_between(const std::vector<uint32_t> &times) {
    std::vector<uint32_t> out;
    for (size_t i = 1; i < times.size(); i++)
      out.push_back(times[i] - times[i - 1]);
    return out;
  }
};
MIDEAI_LINK_TEST_SUITE(LinkPollingTest);

TEST_P(LinkPollingTest, StateEveryUpdateInterval) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(15000);
  auto gaps = gaps_between(this->times_of_("state"));
  ASSERT_GE(gaps.size(), 8u);
  for (uint32_t gap : gaps)
    EXPECT_EQ(gap, 1000u);
}

TEST_P(LinkPollingTest, StateAtAnotherInterval) {
  this->config_.update_interval_ms = 2500;
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(20000);
  auto gaps = gaps_between(this->times_of_("state"));
  ASSERT_GE(gaps.size(), 4u);
  for (uint32_t gap : gaps)
    EXPECT_EQ(gap, 2500u);
}

TEST_P(LinkPollingTest, NoPowerPollUnlessAskedFor) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(70000);
  EXPECT_GE(this->times_of_("state").size(), 60u);
  EXPECT_TRUE(this->times_of_("group 4").empty());
}

TEST_P(LinkPollingTest, PowerEvery30Seconds) {
  this->config_.poll_power = true;
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(100000);
  auto times = this->times_of_("group 4");
  ASSERT_GE(times.size(), 3u);
  for (uint32_t gap : gaps_between(times)) {
    EXPECT_GE(gap, 30000u);
    EXPECT_LT(gap, 31000u);
  }
}

TEST_P(LinkPollingTest, StatePollsGoOnBesideThePowerPoll) {
  this->config_.poll_power = true;
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(40000);
  // A power poll pushes the state poll back by at most the gap and one exchange
  auto gaps = gaps_between(this->times_of_("state"));
  ASSERT_GE(gaps.size(), 30u);
  for (uint32_t gap : gaps)
    EXPECT_LE(gap, 1400u);
}

TEST_P(LinkPollingTest, NetworkStatusEveryTwoMinutes) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(250000);
  auto times = this->times_of_("network status");
  ASSERT_EQ(times.size(), 3u);
  for (uint32_t gap : gaps_between(times)) {
    EXPECT_GE(gap, 120000u);
    EXPECT_LT(gap, 121000u);
  }
}

// A state poll the unit does not answer is retried and given up like any request; polls that fell due
// meanwhile are not sent in a burst.
TEST_P(LinkPollingTest, MissedPollsAreNotCaughtUp) {
  bool answer_state = true;
  this->unit_answers_([&answer_state](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
    const std::string what = describe(frame);
    if (what == "capabilities")
      return authors_first_dimstal_unit::capabilities_2();
    if (what == "state" && answer_state)
      return authors_first_dimstal_unit::state();
    return std::nullopt;
  });
  this->start_();
  this->run_until_(8000);
  answer_state = false;
  this->run_until_(20000);
  size_t given_up = 0;
  for (const auto &d : this->listener_.done)
    given_up += d.what == "state" && d.result == RequestResult::REQUEST_RESULT_GIVEN_UP;
  EXPECT_GE(given_up, 3u);
  // Unanswered polls go out as attempts of one request at a time: never more than three in a row with the
  // same message id, and each new one is due
  const auto &w = this->listener_.written;
  for (size_t i = 1; i < w.size(); i++)
    EXPECT_GE(w[i].at - this->end_of_(i - 1), 300u);
}

TEST_P(LinkPollingTest, StateFromPollsReachesTheListener) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(6000);
  size_t states = 0;
  for (ResponseType type : this->listener_.responses)
    states += type == ResponseType::RESPONSE_TYPE_STATE;
  EXPECT_GE(states, 2u);
  EXPECT_FLOAT_EQ(this->get_link_().state().target_temperature, 22.0f);
}

// The other groups (for the sensors) are asked for only when listed in poll_groups.
TEST_P(LinkPollingTest, NoGroupPollsUnlessAskedFor) {
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(70000);
  for (const char *group : {"group 1", "group 2", "group 3", "group 5", "group 7", "group 11"})
    EXPECT_TRUE(this->times_of_(group).empty()) << group;
}

// Each group in poll_groups is asked for once the state is in, then every group_interval.
TEST_P(LinkPollingTest, GroupsEveryGroupInterval) {
  this->config_.poll_groups = (1u << 1) | (1u << 3) | (1u << 11);
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(100000);
  for (const char *group : {"group 1", "group 3", "group 11"}) {
    auto times = this->times_of_(group);
    ASSERT_GE(times.size(), 3u) << group;
    EXPECT_LT(times[0], 10000u) << group;
    for (uint32_t gap : gaps_between(times)) {
      EXPECT_GE(gap, 30000u) << group;
      EXPECT_LT(gap, 32000u) << group;
    }
  }
  EXPECT_TRUE(this->times_of_("group 5").empty());
  EXPECT_TRUE(this->times_of_("group 4").empty());
}

TEST_P(LinkPollingTest, GroupIntervalIsASetting) {
  this->config_.poll_groups = 1u << 5;
  this->config_.group_interval_ms = 10000;
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(45000);
  auto times = this->times_of_("group 5");
  ASSERT_GE(times.size(), 4u);
  for (uint32_t gap : gaps_between(times)) {
    EXPECT_GE(gap, 10000u);
    EXPECT_LT(gap, 11000u);
  }
}

// Group polls take turns with the state poll and the power poll: the state keeps coming every second or so.
TEST_P(LinkPollingTest, StatePollsGoOnBesideTheGroupPolls) {
  this->config_.poll_power = true;
  this->config_.poll_groups = (1u << 1) | (1u << 2) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 11);
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(70000);
  auto gaps = gaps_between(this->times_of_("state"));
  ASSERT_GE(gaps.size(), 40u);
  for (uint32_t gap : gaps)
    EXPECT_LE(gap, 1400u);
}

// The answers reach the listener with their group's response type.
TEST_P(LinkPollingTest, GroupAnswersAreReported) {
  this->config_.poll_groups = (1u << 2) | (1u << 7);
  this->unit_like_authors_first_dimstal_unit_();
  this->start_();
  this->run_until_(10000);
  const auto &responses = this->listener_.responses;
  EXPECT_NE(std::find(responses.begin(), responses.end(), ResponseType::RESPONSE_TYPE_GROUP_2), responses.end());
  EXPECT_NE(std::find(responses.begin(), responses.end(), ResponseType::RESPONSE_TYPE_GROUP_7), responses.end());
}

// A unit like authors_first_dimstal_unit that does not answer the groups in `silent`, or answers them only once
// `answer_after` of their frames have gone unanswered.
class LinkDeadGroupTest : public LinkPollingTest {
 protected:
  void unit_without_groups_(uint16_t silent, size_t answer_after = SIZE_MAX) {
    this->unit_answers_(
        [this, silent, answer_after](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
          const std::string what = describe(frame);
          if (what.starts_with("group ")) {
            const uint8_t group = frame[13] & 0x0F;
            if ((silent & (1u << group)) != 0 && this->unanswered_[group]++ < answer_after)
              return std::nullopt;
            return group == 4 ? authors_first_dimstal_unit::group_4() : group_answer(0x40 | group);
          }
          if (what == "rac serial")
            return rac_serial_answer();
          if (what == "appliance info")
            return authors_first_dimstal_unit::appliance_info();
          if (what == "capabilities")
            return authors_first_dimstal_unit::capabilities();
          if (what == "capabilities 2")
            return authors_first_dimstal_unit::capabilities_2();
          if (what == "state")
            return authors_first_dimstal_unit::state();
          return std::nullopt;
        });
  }
  size_t unanswered_[16]{};
};
MIDEAI_LINK_TEST_SUITE(LinkDeadGroupTest);

// A group the unit never answers is given up after three polls, each with every attempt; the others go on.
TEST_P(LinkDeadGroupTest, DeadGroupIsDropped) {
  this->config_.poll_groups = (1u << 1) | (1u << 7);
  this->unit_without_groups_(1u << 7);
  this->start_();
  this->run_until_(300000);
  EXPECT_EQ(this->times_of_("group 7").size(), 9u);
  EXPECT_GE(this->times_of_("group 1").size(), 9u);
  EXPECT_EQ(this->get_link_().dead_groups(), 1u << 7);
}

// Only failures in a row count: a group that answers in between stays.
TEST_P(LinkDeadGroupTest, AnAnswerResetsTheCount) {
  this->config_.poll_groups = 1u << 7;
  // Two whole polls (three attempts each) unanswered, then answered
  this->unit_without_groups_(1u << 7, 6);
  this->start_();
  this->run_until_(300000);
  EXPECT_EQ(this->get_link_().dead_groups(), 0u);
  EXPECT_GE(this->times_of_("group 7").size(), 12u);
}

// The power group can be dead too.
TEST_P(LinkDeadGroupTest, PowerGroupCanBeDead) {
  this->config_.poll_power = true;
  this->unit_without_groups_(1u << 4);
  this->start_();
  this->run_until_(300000);
  EXPECT_EQ(this->times_of_("group 4").size(), 9u);
  EXPECT_EQ(this->get_link_().dead_groups(), 1u << 4);
}

// dead_group_polls is a setting.
TEST_P(LinkDeadGroupTest, DeadGroupPollsIsASetting) {
  this->config_.poll_groups = 1u << 11;
  this->config_.dead_group_polls = 1;
  this->unit_without_groups_(1u << 11);
  this->start_();
  this->run_until_(300000);
  EXPECT_EQ(this->times_of_("group 11").size(), 3u);
  EXPECT_EQ(this->get_link_().dead_groups(), 1u << 11);
}

// Starting again asks for dead groups again.
TEST_P(LinkDeadGroupTest, StartClearsDeadGroups) {
  this->config_.poll_groups = 1u << 2;
  this->unit_without_groups_(1u << 2);
  this->start_();
  this->run_until_(200000);
  ASSERT_EQ(this->get_link_().dead_groups(), 1u << 2);
  this->get_link_().start(this->now_);
  EXPECT_EQ(this->get_link_().dead_groups(), 0u);
  this->run_until_(400000);
  EXPECT_EQ(this->times_of_("group 2").size(), 18u);
}

}  // namespace esphome::mideai_link::testing
