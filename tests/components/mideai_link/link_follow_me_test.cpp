// Follow me (C-22): set state with the flag once the state is known, then the temperature as the state poll;
// the temperature again on a change and every follow_me_interval; the flag again when the unit drops follow me;
// set state without the flag to end it. The fake unit behaves as fabcoded describes Midea's units
// (blaueis-hvacshark, analysis_follow_me_serial.md): set state with the flag arms follow me and is answered
// with it still off, the temperature turns it on, set state without the flag ends it.

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

class LinkFollowMeTest : public LinkTest {
 protected:
  void SetUp() override {
    LinkTest::SetUp();
    this->unit_answers_([this](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
      const std::string what = describe(frame);
      if (what == "set state") {
        this->set_states_.push_back(frame);
        const bool flag = (frame[10 + 8] & 0x80) != 0;
        this->armed_ = flag;
        if (!flag)
          this->on_ = false;
        return with_follow_me(authors_first_dimstal_unit::set_state_answer(), this->on_);
      }
      if (what == "follow me") {
        this->temperatures_.push_back(frame[10 + 5]);
        if (this->armed_ && this->takes_follow_me_)
          this->on_ = true;
        return with_follow_me(authors_first_dimstal_unit::state(), this->on_);
      }
      if (what == "state")
        return with_follow_me(authors_first_dimstal_unit::state(), this->on_);
      if (what == "capabilities")
        return authors_first_dimstal_unit::capabilities();
      if (what == "capabilities 2")
        return authors_first_dimstal_unit::capabilities_2();
      if (what == "appliance info")
        return authors_first_dimstal_unit::appliance_info();
      if (what == "rac serial")
        return rac_serial_answer();
      return std::nullopt;
    });
  }
  // The follow me requests the link sent, in order, with what else went out left out.
  std::vector<std::string> follow_me_written_() const {
    std::vector<std::string> out;
    for (const auto &w : this->listener_.written) {
      const std::string what = describe(w.bytes);
      if (what == "set state") {
        out.emplace_back((w.bytes[10 + 8] & 0x80) ? "flag" : "no flag");
      } else if (what == "follow me") {
        out.emplace_back("temperature");
      }
    }
    return out;
  }
  bool on_{false};
  bool armed_{false};
  bool takes_follow_me_{true};
  std::vector<std::vector<uint8_t>> set_states_;
  std::vector<uint8_t> temperatures_;
};
MIDEAI_LINK_TEST_SUITE(LinkFollowMeTest);

// Enabled before start: once the first state is in, the flag, then the temperature, and the unit has it on.
TEST_P(LinkFollowMeTest, FlagThenTemperature) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  EXPECT_THAT(this->follow_me_written_(), ::testing::ElementsAre("flag", "temperature"));
  ASSERT_EQ(this->temperatures_.size(), 1u);
  EXPECT_EQ(this->temperatures_[0], 20.5 * 2 + 50);
  EXPECT_TRUE(this->get_link_().state().follow_me);
  // The flag goes out only once the state is known
  const auto times = this->times_of_("state");
  ASSERT_FALSE(times.empty());
  EXPECT_LT(times[0], this->times_of_("set state")[0]);
}

// Set state for follow me is the unit's state with the flag: the mode, target and fan stay, and it does not beep.
TEST_P(LinkFollowMeTest, FlagKeepsTheState) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  ASSERT_EQ(this->set_states_.size(), 1u);
  State state;
  Capabilities capabilities;
  parse_frame(authors_first_dimstal_unit::state().data(), authors_first_dimstal_unit::state().size(), state,
              capabilities);
  SetStateCommand expected = SetStateCommand::from_state(state);
  expected.follow_me = true;
  const uint8_t id = this->set_states_[0][this->set_states_[0].size() - 3];
  EXPECT_EQ(this->set_states_[0], bytes_of(expected.to_frame(id)));
}

// Without a temperature nothing is sent for follow me; it starts once one comes.
TEST_P(LinkFollowMeTest, WaitsForATemperature) {
  this->get_link_().set_follow_me(true);
  this->start_();
  this->run_until_(10000);
  EXPECT_TRUE(this->follow_me_written_().empty());
  this->get_link_().set_follow_me_temperature(21.0f);
  this->run_until_(12000);
  EXPECT_THAT(this->follow_me_written_(), ::testing::ElementsAre("flag", "temperature"));
}

// Not enabled: a temperature alone sends nothing.
TEST_P(LinkFollowMeTest, NothingUnlessEnabled) {
  this->get_link_().set_follow_me_temperature(21.0f);
  this->start_();
  this->run_until_(10000);
  EXPECT_TRUE(this->follow_me_written_().empty());
  EXPECT_FALSE(this->get_link_().follow_me_wanted());
}

// The temperature takes the place of the state poll: the next state poll comes update_interval after it.
TEST_P(LinkFollowMeTest, TemperatureIsTheStatePoll) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  const auto temperature_at = this->times_of_("follow me")[0];
  for (uint32_t t : this->times_of_("state")) {
    if (t > temperature_at) {
      EXPECT_EQ(t - temperature_at, 1000u);
      break;
    }
  }
}

// A change goes out with the next request, a value that encodes the same does not.
TEST_P(LinkFollowMeTest, TemperatureOnChange) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  this->get_link_().set_follow_me_temperature(20.6f);  // still 20.5
  this->run_until_(20000);
  EXPECT_EQ(this->temperatures_.size(), 1u);
  this->get_link_().set_follow_me_temperature(21.0f);
  this->run_until_(21000);
  ASSERT_EQ(this->temperatures_.size(), 2u);
  EXPECT_EQ(this->temperatures_[1], 21 * 2 + 50);
}

// Unchanged, the temperature is resent every follow_me_interval, 3 minutes by default.
// Changes sooner than follow_me_min_gap (15 s) after the last temperature wait for it, and the latest value goes
// out, once.
TEST_P(LinkFollowMeTest, ChangesAtMostEveryMinGap) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(5000);
  const uint32_t first = this->times_of_("follow me")[0];
  this->get_link_().set_follow_me_temperature(21.0f);
  this->run_until_(6000);
  this->get_link_().set_follow_me_temperature(21.5f);
  this->run_until_(first + 20000);
  const auto times = this->times_of_("follow me");
  ASSERT_EQ(times.size(), 2u);
  EXPECT_GE(times[1] - first, 15000u);
  EXPECT_LT(times[1] - first, 16000u);
  EXPECT_EQ(this->temperatures_[1], 21.5 * 2 + 50);
}

TEST_P(LinkFollowMeTest, MinGapIsASetting) {
  this->config_.follow_me_min_gap_ms = 2000;
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(5000);
  const uint32_t first = this->times_of_("follow me")[0];
  this->get_link_().set_follow_me_temperature(21.0f);
  this->run_until_(first + 4000);
  const auto times = this->times_of_("follow me");
  ASSERT_EQ(times.size(), 2u);
  EXPECT_LT(times[1] - first, 3000u);
}

// After the unit drops follow me, the flag and the temperature go out at once, whatever the gap.
TEST_P(LinkFollowMeTest, TemperatureAfterTheFlagIgnoresMinGap) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(5000);
  const uint32_t first = this->times_of_("follow me")[0];
  this->on_ = false;
  this->armed_ = false;
  this->run_until_(first + 4000);
  EXPECT_EQ(this->times_of_("follow me").size(), 2u);
}

TEST_P(LinkFollowMeTest, TemperatureEveryInterval) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(600000);
  const auto times = this->times_of_("follow me");
  ASSERT_EQ(times.size(), 4u);
  for (size_t i = 1; i < times.size(); i++)
    EXPECT_EQ(times[i] - times[i - 1], 180000u);
  EXPECT_THAT(this->follow_me_written_(),
              ::testing::ElementsAre("flag", "temperature", "temperature", "temperature", "temperature"));
}

TEST_P(LinkFollowMeTest, IntervalIsASetting) {
  this->config_.follow_me_interval_ms = 60000;
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(200000);
  EXPECT_EQ(this->times_of_("follow me").size(), 4u);
}

// The unit drops follow me (a mode change does): the flag and the temperature go out again at once.
TEST_P(LinkFollowMeTest, DroppedIsSwitchedOnAgain) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  this->on_ = false;
  this->armed_ = false;
  this->run_until_(13000);
  EXPECT_THAT(this->follow_me_written_(), ::testing::ElementsAre("flag", "temperature", "flag", "temperature"));
  EXPECT_TRUE(this->get_link_().state().follow_me);
}

// Switched off, the unit drops follow me and ignores the flag and temperature the link sends again. Switched on
// again with set state, which carries the flag, the temperature follows at once, not at the next retry
// (authors_first_dimstal_unit, 2026-12-12).
TEST_P(LinkFollowMeTest, SetStateIsFollowedByTheTemperature) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  this->on_ = false;
  this->armed_ = false;
  this->takes_follow_me_ = false;
  this->run_until_(20000);
  EXPECT_FALSE(this->get_link_().state().follow_me);
  this->takes_follow_me_ = true;
  SetStateCommand command = SetStateCommand::from_state(this->get_link_().state());
  ASSERT_TRUE(this->get_link_().request_set_state(command));
  this->run_until_(22000);
  EXPECT_THAT(this->follow_me_written_(),
              ::testing::ElementsAre("flag", "temperature", "flag", "temperature", "flag", "temperature"));
  EXPECT_TRUE(this->get_link_().state().follow_me);
}

// Without follow me wanted, set state goes out as given, and nothing follows it.
TEST_P(LinkFollowMeTest, SetStateWithoutFollowMe) {
  this->start_();
  this->run_until_(10000);
  SetStateCommand command = SetStateCommand::from_state(this->get_link_().state());
  ASSERT_TRUE(this->get_link_().request_set_state(command));
  this->run_until_(12000);
  EXPECT_THAT(this->follow_me_written_(), ::testing::ElementsAre("no flag"));
}

// A unit that never takes follow me gets the flag again only every follow_me_interval, not with every poll.
TEST_P(LinkFollowMeTest, RefusedIsTriedEveryInterval) {
  this->takes_follow_me_ = false;
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(400000);
  const auto times = this->times_of_("set state");
  ASSERT_EQ(times.size(), 3u);
  EXPECT_EQ(times[1] - times[0], 180000u);
  EXPECT_EQ(times[2] - times[1], 180000u);
}

// The unit already has follow me on when we start (the stock module or a previous firmware switched it on):
// no flag is needed, the temperature keeps it.
TEST_P(LinkFollowMeTest, AlreadyOn) {
  this->on_ = true;
  this->armed_ = true;
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  EXPECT_THAT(this->follow_me_written_(), ::testing::ElementsAre("temperature"));
}

// Disabled: set state without the flag, once, and no more temperatures.
TEST_P(LinkFollowMeTest, DisableEndsIt) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  this->get_link_().set_follow_me(false);
  this->run_until_(400000);
  EXPECT_THAT(this->follow_me_written_(), ::testing::ElementsAre("flag", "temperature", "no flag"));
  EXPECT_FALSE(this->get_link_().state().follow_me);
}

// The temperature goes away (the sensor is unavailable): follow me ends, so the unit does not run on a stale
// value, and starts again when a temperature comes back.
TEST_P(LinkFollowMeTest, NoTemperatureEndsItUntilOneComes) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  this->get_link_().set_follow_me_temperature(NAN);
  this->run_until_(20000);
  EXPECT_FALSE(this->get_link_().follow_me_wanted());
  EXPECT_FALSE(this->get_link_().state().follow_me);
  this->get_link_().set_follow_me_temperature(22.0f);
  this->run_until_(30000);
  EXPECT_THAT(this->follow_me_written_(),
              ::testing::ElementsAre("flag", "temperature", "no flag", "flag", "temperature"));
  EXPECT_TRUE(this->get_link_().state().follow_me);
}

// Infinity is no temperature either (a broken sensor): follow me ends, as with NAN, and nothing is sent for it.
TEST_P(LinkFollowMeTest, InfinityEndsIt) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  this->get_link_().set_follow_me_temperature(INFINITY);
  EXPECT_FALSE(this->get_link_().follow_me_wanted());
  this->get_link_().set_follow_me_temperature(-INFINITY);
  EXPECT_FALSE(this->get_link_().follow_me_wanted());
  this->run_until_(400000);
  EXPECT_THAT(this->follow_me_written_(), ::testing::ElementsAre("flag", "temperature", "no flag"));
  EXPECT_THAT(this->temperatures_, ::testing::ElementsAre(91));
  EXPECT_FALSE(this->get_link_().state().follow_me);
}

// Temperatures beyond the clamp send the clamped value, once: a colder one is no change. -25 C, which used
// to encode as the "nothing sent yet" mark, is clamped like any other.
TEST_P(LinkFollowMeTest, ClampedTemperaturesAreNoChange) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(-25.0f);
  this->start_();
  this->run_until_(10000);
  this->get_link_().set_follow_me_temperature(-40.0f);
  this->run_until_(60000);
  this->get_link_().set_follow_me_temperature(150.0f);
  this->run_until_(120000);
  EXPECT_THAT(this->temperatures_, ::testing::ElementsAre(10, 248));
}

// Follow me switched on by someone else (the remote) is left alone while ours is not enabled.
TEST_P(LinkFollowMeTest, OthersFollowMeIsLeftAlone) {
  this->on_ = true;
  this->start_();
  this->run_until_(10000);
  EXPECT_TRUE(this->follow_me_written_().empty());
  EXPECT_TRUE(this->get_link_().state().follow_me);
}

// With the request queue full, set state is refused, and the temperature is not sent for a flag that did not
// go out.
TEST_P(LinkFollowMeTest, FullQueueRefusesSetState) {
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->run_until_(10000);
  const size_t temperatures = this->temperatures_.size();
  const SetStateCommand command = SetStateCommand::from_state(this->get_link_().state());
  size_t accepted = 0;
  while (this->get_link_().request_set_state(command))
    accepted++;
  EXPECT_EQ(accepted, REQUEST_QUEUE_SIZE);
  // The queued ones go out, each followed by the temperature as before; the refused one adds nothing
  this->run_until_(20000);
  EXPECT_EQ(this->set_states_.size(), 1u + accepted);
  EXPECT_LE(this->temperatures_.size(), temperatures + accepted);
}

// Follow me that ends before the unit ever had it on needs no set state to end it.
TEST_P(LinkFollowMeTest, EndBeforeTheUnitHadItIsNothingToEnd) {
  this->start_();
  this->run_until_(5000);
  ASSERT_TRUE(this->get_link_().state_known());
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->get_link_().set_follow_me_temperature(NAN);
  this->run_until_(10000);
  EXPECT_TRUE(this->follow_me_written_().empty());
}

}  // namespace esphome::mideai_link::testing
