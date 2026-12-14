// What comes from the unit: finding frames in the byte stream (D-014), and the frames the unit sends unasked
// (D-018).

#include "link_test_helpers.h"

namespace esphome::mideai_link::testing {

using ::testing::ElementsAre;

class LinkReceiveTest : public LinkTest {
 protected:
  size_t received_frames_() const {
    size_t n = 0;
    for (const auto &f : this->listener_.frames)
      n += f.direction == Direction::DIRECTION_RECEIVED;
    return n;
  }
};
MIDEAI_LINK_TEST_SUITE(LinkReceiveTest);

// Finding frames

TEST_P(LinkReceiveTest, FrameInPieces) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  std::vector<uint8_t> answer = rac_serial_answer();
  this->unit_sends_(end + 50, std::vector<uint8_t>(answer.begin(), answer.begin() + 1));
  this->unit_sends_(end + 52, std::vector<uint8_t>(answer.begin() + 1, answer.begin() + 2));
  this->unit_sends_(end + 60, std::vector<uint8_t>(answer.begin() + 2, answer.end()));
  EXPECT_EQ(this->received_frames_(), 1u);
  EXPECT_FALSE(this->get_link_().busy());
}

TEST_P(LinkReceiveTest, TwoFramesAtOnce) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  std::vector<uint8_t> bytes = authors_first_dimstal_unit::state();
  std::vector<uint8_t> report = sensor_report();
  bytes.insert(bytes.end(), report.begin(), report.end());
  size_t frames = this->received_frames_();
  size_t responses = this->listener_.responses.size();
  this->unit_sends_(this->now_ - this->t0_ + 1, bytes);
  EXPECT_EQ(this->received_frames_(), frames + 2);
  EXPECT_THAT(std::vector<ResponseType>(this->listener_.responses.begin() + responses, this->listener_.responses.end()),
              ElementsAre(ResponseType::RESPONSE_TYPE_STATE, ResponseType::RESPONSE_TYPE_SENSOR_REPORT));
}

TEST_P(LinkReceiveTest, NoiseBeforeAFrameIsSkipped) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  std::vector<uint8_t> bytes = {0x00, 0xFF, 0x12, 0xAA};
  std::vector<uint8_t> state = authors_first_dimstal_unit::state();
  bytes.insert(bytes.end(), state.begin(), state.end());
  size_t responses = this->listener_.responses.size();
  this->unit_sends_(this->now_ - this->t0_ + 1, bytes);
  ASSERT_GT(this->listener_.responses.size(), responses);
  EXPECT_EQ(this->listener_.responses.back(), ResponseType::RESPONSE_TYPE_STATE);
}

TEST_P(LinkReceiveTest, FrameWithABadChecksumIsLoggedAndDropped) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  std::vector<uint8_t> answer = rac_serial_answer();
  answer.back() ^= 0xFF;
  this->unit_sends_(end + 60, answer);
  ASSERT_EQ(this->received_frames_(), 1u);
  EXPECT_EQ(this->listener_.frames.back().error, FrameError::FRAME_ERROR_CHECKSUM);
  EXPECT_TRUE(this->get_link_().busy());  // not an answer: the wait goes on
  this->run_until_(end + 300);
  EXPECT_EQ(this->times_of_("rac serial").size(), 2u);
}

// A frame for another kind of appliance is not ours.
TEST_P(LinkReceiveTest, FrameOfAnotherDeviceTypeIsDropped) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  std::vector<uint8_t> state = authors_first_dimstal_unit::state();
  state[2] = 0xCC;
  state.back() = frame_checksum(state.data() + 1, state.size() - 2);
  size_t responses = this->listener_.responses.size();
  this->unit_sends_(this->now_ - this->t0_ + 1, state);
  EXPECT_EQ(this->listener_.responses.size(), responses);
  EXPECT_EQ(this->listener_.frames.back().error, FrameError::FRAME_ERROR_DEVICE_TYPE);
}

// A frame addressed to any appliance (device type 0xFF) is read as a frame, not skipped as noise.
TEST_P(LinkReceiveTest, FrameForAnyApplianceIsAFrame) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  std::vector<uint8_t> state = authors_first_dimstal_unit::state();
  state[2] = 0xFF;
  state.back() = frame_checksum(state.data() + 1, state.size() - 2);
  const size_t frames = this->received_frames_();
  this->unit_sends_(this->now_ - this->t0_ + 1, state);
  EXPECT_EQ(this->received_frames_(), frames + 1);
  EXPECT_EQ(this->listener_.frames.back().bytes, state);
}

// The frames after a corrupt length byte are not lost: a length that runs past them is given up when the line
// goes quiet, and the bytes after its start are searched again.
TEST_P(LinkReceiveTest, FrameBehindACorruptLengthIsFound) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  std::vector<uint8_t> bytes = {0xAA, 0xF0};
  std::vector<uint8_t> state = authors_first_dimstal_unit::state();
  bytes.insert(bytes.end(), state.begin(), state.end());
  size_t responses = this->listener_.responses.size();
  uint32_t at = this->now_ - this->t0_ + 1;
  this->unit_sends_(at, bytes);
  this->run_until_(at + 100);
  ASSERT_GT(this->listener_.responses.size(), responses);
  EXPECT_EQ(this->listener_.responses[responses], ResponseType::RESPONSE_TYPE_STATE);
}

TEST_P(LinkReceiveTest, EveryFrameIsLoggedBothWays) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t sent = 0;
  for (const auto &f : this->listener_.frames)
    sent += f.direction == Direction::DIRECTION_SENT;
  EXPECT_EQ(sent, this->listener_.written.size());
  EXPECT_GE(this->received_frames_(), 5u);
  ASSERT_FALSE(this->listener_.frames.empty());
  EXPECT_EQ(this->listener_.frames.front().bytes, this->listener_.written.front().bytes);
}

// A frame of the right type that is not the answer: the unit's reports do not end a wait.
TEST_P(LinkReceiveTest, ReportDoesNotEndAWait) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  this->unit_sends_(end + 60, sensor_report());
  EXPECT_TRUE(this->get_link_().busy());
}

// Frames the unit sends unasked

TEST_P(LinkReceiveTest, NetworkStatusQueryIsAnsweredAtOnce) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t before = this->listener_.written.size();
  uint32_t at = this->now_ - this->t0_ + 1;
  this->unit_sends_(at, network_status_query());
  ASSERT_EQ(this->listener_.written.size(), before + 1);
  EXPECT_EQ(describe(this->listener_.written[before].bytes), "network status answer");
  EXPECT_EQ(this->listener_.written[before].at, at);
}

// Even while a request waits, and without the gap.
TEST_P(LinkReceiveTest, NetworkStatusQueryIsAnsweredWhileWaiting) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  this->unit_sends_(end + 20, network_status_query());
  EXPECT_EQ(this->written_().back(), "network status answer");
  EXPECT_EQ(this->listener_.written.back().at, end + 20);
  EXPECT_TRUE(this->get_link_().busy());
}

// The network status sent every 2 minutes and the answer to the query both carry what the device was given.
TEST_P(LinkReceiveTest, NetworkStatusSaysWhatItWasGiven) {
  NetworkStatusCommand status;
  status.ip = {192, 168, 1, 7};
  status.signal_strength = 2;
  this->get_link_().set_network_status(status);
  ASSERT_NO_FATAL_FAILURE(this->started_());
  bool found = false;
  for (const auto &w : this->listener_.written) {
    if (describe(w.bytes) == "network status") {
      EXPECT_EQ(w.bytes, bytes_of(status.to_frame()));
      found = true;
    }
  }
  EXPECT_TRUE(found);
  this->unit_sends_(this->now_ - this->t0_ + 1, network_status_query());
  status.answer = true;
  EXPECT_EQ(this->listener_.written.back().bytes, bytes_of(status.to_frame()));
}

TEST_P(LinkReceiveTest, NotificationIsEchoedAtOnce) {
  uint32_t end = 0;
  ASSERT_NO_FATAL_FAILURE(this->rac_serial_out_(end));
  this->unit_sends_(end + 20, notification());
  EXPECT_EQ(this->listener_.written.back().bytes, notification());
  EXPECT_EQ(this->listener_.written.back().at, end + 20);
  EXPECT_TRUE(this->get_link_().busy());
}

TEST_P(LinkReceiveTest, ReportIsParsedAndNotAnswered) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t before = this->listener_.written.size();
  size_t responses = this->listener_.responses.size();
  uint32_t at = this->now_ - this->t0_ + 1;
  this->unit_sends_(at, sensor_report());
  ASSERT_GT(this->listener_.responses.size(), responses);
  EXPECT_EQ(this->listener_.responses[responses], ResponseType::RESPONSE_TYPE_SENSOR_REPORT);
  // Nothing goes out in answer
  for (size_t i = before; i < this->listener_.written.size(); i++)
    EXPECT_GT(this->listener_.written[i].at, at);
}

// The unrequested state report (A0, in a 0x05 frame), power on and every other value zero (synthetic), ending
// in its CRC-8.
static std::vector<uint8_t> state_report() {
  std::vector<uint8_t> payload(20, 0);
  payload[0] = 0xA0;
  payload[1] = 0x01;
  payload.push_back(crc8(payload.data(), payload.size()));
  return unit_frame(FrameType::FRAME_TYPE_NOTIFY, payload);
}

// The state report lacks much of the state (Fahrenheit, follow me, freeze protection): set state built from it
// would change those. Only a full state response (C0) makes the state known.
TEST_P(LinkReceiveTest, StateReportDoesNotMakeTheStateKnown) {
  this->unit_sends_(10, state_report());
  ASSERT_FALSE(this->listener_.responses.empty());
  EXPECT_EQ(this->listener_.responses.back(), ResponseType::RESPONSE_TYPE_STATE);
  EXPECT_TRUE(this->get_link_().state().power_on);
  EXPECT_FALSE(this->get_link_().state_known());
  this->unit_sends_(20, authors_first_dimstal_unit::state());
  EXPECT_TRUE(this->get_link_().state_known());
}

// Follow me is not switched on from a state report alone: its set state would be built from a state the unit
// has not fully reported.
TEST_P(LinkReceiveTest, NoFollowMeFromAStateReport) {
  this->unit_answers_([](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
    if (describe(frame) == "capabilities")
      return authors_first_dimstal_unit::capabilities_2();
    return std::nullopt;
  });
  this->get_link_().set_follow_me(true);
  this->get_link_().set_follow_me_temperature(20.5f);
  this->start_();
  this->unit_sends_(100, state_report());
  this->run_until_(10000);
  EXPECT_TRUE(this->times_of_("set state").empty());
}

// The next frame after an answer or an echo still keeps the gap: they are frames we sent.
TEST_P(LinkReceiveTest, GapCountsFromAnEchoToo) {
  ASSERT_NO_FATAL_FAILURE(this->started_());
  size_t last = this->listener_.written.size() - 1;
  uint32_t at = this->end_of_(last) + 200;
  this->unit_sends_(at, notification());
  size_t echo = this->listener_.written.size() - 1;
  this->run_until_(at + 2000);
  ASSERT_GT(this->listener_.written.size(), echo + 1);
  EXPECT_GE(this->listener_.written[echo + 1].at, this->end_of_(echo) + 300);
}

}  // namespace esphome::mideai_link::testing
