#pragma once

// Drives a Link with a clock of its own and a fake unit (D-020). Every test runs twice: once from t = 1000 and
// once from shortly before the 32-bit millisecond clock wraps, so no wait may break at the wrap.

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "esphome/components/mideai_link/link.h"
#include "esphome/components/mideai_protocol/command.h"

namespace esphome::mideai_link::testing {

using namespace mideai_protocol;

inline std::vector<uint8_t> from_hex(std::string_view hex) {
  std::vector<uint8_t> bytes;
  auto nibble = [](char c) -> uint8_t {
    if (c >= '0' && c <= '9')
      return c - '0';
    if (c >= 'a' && c <= 'f')
      return c - 'a' + 10;
    return c - 'A' + 10;
  };
  for (size_t i = 0; i + 1 < hex.size();) {
    if (hex[i] == ' ') {
      i++;
      continue;
    }
    bytes.push_back((nibble(hex[i]) << 4) | nibble(hex[i + 1]));
    i += 2;
  }
  return bytes;
}

inline std::vector<uint8_t> bytes_of(const Frame &frame) {
  return std::vector<uint8_t>(frame.data.begin(), frame.data.begin() + frame.size);
}

// A frame of the unit with any frame type and payload, checksum and all.
inline std::vector<uint8_t> unit_frame(FrameType type, const std::vector<uint8_t> &payload) {
  return bytes_of(build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, type, payload.data(), payload.size()));
}

// What a sent frame is, in a word or two, so a test can list what went out.
inline std::string describe(const std::vector<uint8_t> &frame) {
  if (frame.size() < 12)
    return "short";
  const uint8_t *p = frame.data() + 10;
  switch (frame[9]) {
    case 0x07:
      return "electronic id";
    case 0x65:
      return "rac serial";
    case 0xA0:
      return "appliance info";
    case 0x0D:
      return "network status";
    case 0x63:
      return "network status answer";
    case 0x05:
      return "notification";
    case 0x02:
    case 0x03:
      if (p[0] == 0x40)
        return "set state";
      if (p[0] == 0x41 && p[1] == 0x81)
        return p[4] == 0x01 ? "follow me" : "state";
      if (p[0] == 0x41 && p[1] == 0x21 && p[2] == 0x01)
        return "group " + std::to_string(p[3] - 0x40);
      if (p[0] == 0xB5)
        return p[2] == 0x00 ? "capabilities" : "capabilities 2";
      break;
    default:
      break;
  }
  char buf[16];
  snprintf(buf, sizeof(buf), "type %02x %02x", frame[9], p[0]);
  return buf;
}

// Frames from authors_first_dimstal_unit (tests/components/mideai_protocol/own_captures.md).
namespace authors_first_dimstal_unit {
// The state in heat at 22 C, 2026-12-11.
inline std::vector<uint8_t> state() {
  return from_hex(
      "AA 23 AC 00 00 00 00 00 02 03 C0 01 86 66 7F 7F 00 00 80 00 00 5E 34 0A 00 10 00 00 00 00 00 00 00 49 4F BD");
}
// The appliance info, to the long form of the query.
inline std::vector<uint8_t> appliance_info() {
  return from_hex("aa27ac000000000002a000ac08001600000000000000000000000000000000000000000000fde3e1");
}
// The first capabilities page, which says there is a second.
inline std::vector<uint8_t> capabilities() {
  return from_hex(
      "aa3dac00000000000203b50a12020101180001001402010115020101160201001a020101100201011f020100250207203c203c203c00"
      "400001000100c83a");
}
// The second capabilities page, the last.
inline std::vector<uint8_t> capabilities_2() {
  return from_hex("aa2fac00000000000203b5081e0201011302010122020100190201003900010142000101090001010a00010100008bc8");
}
// The answer to set state (frame type 0x02), switching to heat at 22 C, 2026-12-11 at 15:42:45.
inline std::vector<uint8_t> set_state_answer() {
  return from_hex(
      "AA 23 AC 00 00 00 00 00 02 02 C0 01 86 66 7F 7F 00 00 00 00 00 60 FF 0A 00 04 00 00 00 00 00 00 00 00 B0 65");
}
// The answer to the group 4 query (power and energy), heating, 2026-12-11.
inline std::vector<uint8_t> group_4() {
  return from_hex("AA 20 AC 00 00 00 00 00 02 03 C1 21 01 44 00 4E 19 30 64 00 00 00 00 00 60 00 00 00 00 00 3E B5 BA");
}
}  // namespace authors_first_dimstal_unit

// `frame`, a state answer (C0), with the follow me flag (byte 8 bit 7) set or cleared, CRC-8 and checksum
// recomputed.
inline std::vector<uint8_t> with_follow_me(const std::vector<uint8_t> &frame, bool on) {
  std::vector<uint8_t> payload(frame.begin() + 10, frame.end() - 2);
  payload[8] = on ? (payload[8] | 0x80) : (payload[8] & 0x7F);
  payload.push_back(crc8(payload.data(), payload.size()));
  return bytes_of(build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, static_cast<FrameType>(frame[9]), payload.data(),
                              payload.size()));
}

// A C1 group answer for `selector` (0x40 | group, or a plain 3), all values zero, with a valid CRC-8 (synthetic).
inline std::vector<uint8_t> group_answer(uint8_t selector) {
  std::vector<uint8_t> payload = {0xC1, 0x21, 0x01, selector};
  payload.resize(20, 0);
  payload.push_back(0);  // message id
  payload.push_back(crc8(payload.data(), payload.size()));
  return unit_frame(FrameType::FRAME_TYPE_QUERY, payload);
}

// The answer to the RAC serial query (tests/components/mideai_protocol/frame_test.cpp).
inline std::vector<uint8_t> rac_serial_answer() {
  return from_hex(std::string("aa20ac0000000000026500ac") + std::string(40, '0') + "21");
}

// The unit's network status query (0x63). No captured one is known; its payload is not read (synthetic).
inline std::vector<uint8_t> network_status_query() {
  return unit_frame(FrameType::FRAME_TYPE_NETWORK_STATUS_QUERY, std::vector<uint8_t>(20, 0));
}

// A notification (0x05): an unrequested capabilities frame, from
// https://github.com/mill1000/midea-msmart/issues/122 (msmart-ng's test_properties_notify).
inline std::vector<uint8_t> notification() {
  return from_hex("aa1aac00000000000205b50310060101090001010a000101dcbcb4");
}

// A sensor report (0x04, A1) with every value zero (synthetic), ending in its CRC-8.
inline std::vector<uint8_t> sensor_report() {
  std::vector<uint8_t> payload(20, 0);
  payload[0] = 0xA1;
  payload.push_back(crc8(payload.data(), payload.size()));
  return unit_frame(FrameType::FRAME_TYPE_REPORT, payload);
}

struct Written {
  uint32_t at;  // relative to the test's start time
  std::vector<uint8_t> bytes;
};

class RecordingListener : public LinkListener {
 public:
  void write(const uint8_t *data, size_t length) override {
    this->written.push_back({*this->clock - this->t0, std::vector<uint8_t>(data, data + length)});
    if (this->on_write)
      this->on_write(this->written.back());
  }
  void on_frame(Direction direction, const uint8_t *data, size_t length, FrameError error) override {
    this->frames.push_back({direction, std::vector<uint8_t>(data, data + length), error});
  }
  void on_response(ResponseType type) override { this->responses.push_back(type); }
  void on_request_done(const Frame &request, RequestResult result, uint32_t reply_ms) override {
    this->done.push_back({describe(bytes_of(request)), result, reply_ms});
  }

  struct LoggedFrame {
    Direction direction;
    std::vector<uint8_t> bytes;
    FrameError error;
  };
  struct Done {
    std::string what;
    RequestResult result;
    uint32_t reply_ms;
  };

  const uint32_t *clock{nullptr};
  uint32_t t0{0};
  std::function<void(const Written &)> on_write;
  std::vector<Written> written;
  std::vector<LoggedFrame> frames;
  std::vector<ResponseType> responses;
  std::vector<Done> done;
};

class LinkTest : public ::testing::TestWithParam<uint32_t> {
 protected:
  void SetUp() override {
    this->t0_ = GetParam();
    this->now_ = this->t0_;
    this->listener_.clock = &this->now_;
    this->listener_.t0 = this->t0_;
    this->listener_.on_write = [this](const Written &w) { this->unit_hears_(w); };
  }

  // Builds the link; call it after changing config_.
  Link &get_link_() {
    if (!this->link_.has_value())
      this->link_.emplace(&this->listener_, this->config_);
    return *this->link_;
  }

  // Starts the link at `at`.
  void start_(uint32_t at = 0) {
    this->run_until_(at);
    this->get_link_().start(this->now_);
  }

  // Runs the loop every millisecond up to `at` (relative to the start time), delivering what the unit says on
  // the way.
  void run_until_(uint32_t at) {
    Link &link = this->get_link_();
    while (this->now_ - this->t0_ < at) {
      this->now_++;
      this->deliver_due_();
      link.loop(this->now_);
    }
  }

  // The unit sends `bytes` at `at`, all at once, then the loop runs.
  void unit_sends_(uint32_t at, const std::vector<uint8_t> &bytes) {
    this->run_until_(at);
    this->get_link_().receive(bytes.data(), bytes.size(), this->now_);
    this->get_link_().loop(this->now_);
  }

  // The fake unit: answers each frame the link writes, as `answer` says, starting `delay_ms` after the frame
  // has left. No answer for frames `answer` returns nothing for.
  void unit_answers_(std::function<std::optional<std::vector<uint8_t>>(const std::vector<uint8_t> &)> answer,
                     uint32_t delay_ms = 60) {
    this->answer_ = std::move(answer);
    this->answer_delay_ms_ = delay_ms;
  }

  // A unit like authors_first_dimstal_unit: answers the RAC serial query, the appliance info, both capabilities
  // pages, the state, set state and the group queries; not the electronic id or the network status.
  void unit_like_authors_first_dimstal_unit_(uint32_t delay_ms = 60) {
    this->unit_answers_(
        [](const std::vector<uint8_t> &frame) -> std::optional<std::vector<uint8_t>> {
          const std::string what = describe(frame);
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
          if (what == "set state")
            return authors_first_dimstal_unit::set_state_answer();
          if (what == "group 4")
            return authors_first_dimstal_unit::group_4();
          if (what.starts_with("group "))
            return group_answer(0x40 | (frame[13] & 0x0F));
          return std::nullopt;
        },
        delay_ms);
  }

  // What the link wrote, described, in order.
  std::vector<std::string> written_() const {
    std::vector<std::string> out;
    out.reserve(this->listener_.written.size());
    for (const auto &w : this->listener_.written)
      out.push_back(describe(w.bytes));
    return out;
  }
  // The times (relative to the start time) at which frames described as `what` were written.
  std::vector<uint32_t> times_of_(const std::string &what) const {
    std::vector<uint32_t> out;
    for (const auto &w : this->listener_.written) {
      if (describe(w.bytes) == what)
        out.push_back(w.at);
    }
    return out;
  }
  // The end of the n-th written frame on the wire, relative to the start time.
  // The build has no exceptions, so a frame that is not there fails the test instead of aborting the run.
  uint32_t end_of_(size_t n) const {
    if (n >= this->listener_.written.size()) {
      ADD_FAILURE() << "no frame " << n << " was written";
      return 0;
    }
    const Written &w = this->listener_.written[n];
    return w.at + wire_time_ms(w.bytes.size());
  }

  // Starts with no unit answering and runs until the RAC serial query is out; `end` is the end of it.
  void rac_serial_out_(uint32_t &end) {
    this->start_();
    ASSERT_EQ(this->listener_.written.size(), 1u);
    this->run_until_(this->end_of_(0) + this->config_.frame_gap_ms);
    ASSERT_EQ(this->written_(), (std::vector<std::string>{"electronic id", "rac serial"}));
    end = this->end_of_(1);
  }

  // Starts a authors_first_dimstal_unit-like link and runs until the start-up is done.
  void started_() {
    this->unit_like_authors_first_dimstal_unit_();
    this->start_();
    this->run_until_(4000);
    ASSERT_TRUE(this->get_link_().started());
  }

  void unit_hears_(const Written &w) {
    if (!this->answer_)
      return;
    auto reply = this->answer_(w.bytes);
    if (!reply.has_value())
      return;
    this->pending_.push_back({w.at + wire_time_ms(w.bytes.size()) + this->answer_delay_ms_, std::move(*reply)});
  }

  // The unit's answers arrive whole, at the time their last byte is in.
  void deliver_due_() {
    for (size_t i = 0; i < this->pending_.size();) {
      Written &p = this->pending_[i];
      if (this->now_ - this->t0_ >= p.at + wire_time_ms(p.bytes.size())) {
        std::vector<uint8_t> bytes = std::move(p.bytes);
        this->pending_.erase(this->pending_.begin() + i);
        this->get_link_().receive(bytes.data(), bytes.size(), this->now_);
      } else {
        i++;
      }
    }
  }

  uint32_t t0_{0};
  uint32_t now_{0};
  LinkConfig config_{};
  RecordingListener listener_;
  std::optional<Link> link_;
  std::function<std::optional<std::vector<uint8_t>>(const std::vector<uint8_t> &)> answer_;
  uint32_t answer_delay_ms_{60};
  std::vector<Written> pending_;
};

// From t = 1000, and from 10 s before the clock wraps.
#define MIDEAI_LINK_TEST_SUITE(suite) \
  INSTANTIATE_TEST_SUITE_P(Clock, suite, ::testing::Values(1000u, 0xFFFFFFFFu - 10000u), \
                           [](const ::testing::TestParamInfo<uint32_t> &info) { \
                             return info.param == 1000u ? std::string("Early") : std::string("BeforeWrap"); \
                           })

}  // namespace esphome::mideai_link::testing
