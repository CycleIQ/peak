// KT status frame checks and decoding (components/esc/kt_frame.c).

#include <doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "kt_frame.h"

namespace {

using Frame = std::array<uint8_t, ESC_KT_FRAME_RX_LEN>;

constexpr std::size_t kChecksumIndex = 6;

// 80 % battery, 500 ms wheel period, assist on, power byte 10, temp byte 15.
// The checksum byte (0xf1) was worked out by hand, not with the code under
// test.
constexpr Frame kStatusFrame = {0x41, 0x50, 0x00, 0x01, 0xf4, 0x00,
                                0xf1, 0x10, 0x0a, 0x0f, 0x00, 0x00};

// Recomputes the checksum after a test edits the payload.
Frame with_checksum(Frame frame) {
  uint8_t checksum = 0;
  for (std::size_t i = 0; i < frame.size(); ++i) {
    if (i != kChecksumIndex) {
      checksum ^= frame[i];
    }
  }
  frame[kChecksumIndex] = checksum;
  return frame;
}

esc_kt_frame_status_t parse(const Frame &frame) {
  REQUIRE(esc_kt_frame_valid(frame.data()));
  esc_kt_frame_status_t status{};
  esc_kt_frame_parse(frame.data(), &status);
  return status;
}

} // namespace

TEST_CASE("a known status frame is valid and decodes") {
  const esc_kt_frame_status_t status = parse(kStatusFrame);

  CHECK(status.battery_percent == 80);
  CHECK(status.wheel_period_ms == 500);
  CHECK(status.power_w == 130);
  CHECK(status.motor_temp_c == 30);
  CHECK_FALSE(status.throttle_active);
  CHECK_FALSE(status.cruise_active);
  CHECK(status.assist_active);
  CHECK_FALSE(status.brake_active);
}

TEST_CASE("a wrong checksum is rejected") {
  for (std::size_t i = 0; i < kStatusFrame.size(); ++i) {
    CAPTURE(i);
    Frame frame = kStatusFrame;
    // Any single changed byte, the checksum byte included, breaks the XOR.
    frame[i] ^= 0x40;
    CHECK_FALSE(esc_kt_frame_valid(frame.data()));
  }
}

TEST_CASE("the fixed header and zero bytes are checked") {
  // Each edit gets a correct checksum, so only the fixed byte can fail.
  const std::array<std::size_t, 4> fixed = {0, 2, 10, 11};
  for (std::size_t index : fixed) {
    CAPTURE(index);
    Frame frame = kStatusFrame;
    frame[index] ^= 0x01;
    CHECK_FALSE(esc_kt_frame_valid(with_checksum(frame).data()));
  }
}

TEST_CASE("an all-zero frame is rejected") {
  const Frame frame{};
  CHECK_FALSE(esc_kt_frame_valid(frame.data()));
}

TEST_CASE("each status flag maps to its own bit") {
  struct FlagCase {
    uint8_t bits;
    bool throttle;
    bool cruise;
    bool assist;
    bool brake;
  };
  const std::array<FlagCase, 6> cases = {{
      {0x00, false, false, false, false},
      {0x01, true, false, false, false},
      {0x08, false, true, false, false},
      {0x10, false, false, true, false},
      {0x20, false, false, false, true},
      {0xff, true, true, true, true},
  }};

  for (const FlagCase &c : cases) {
    CAPTURE(c.bits);
    Frame frame = kStatusFrame;
    frame[7] = c.bits;
    const esc_kt_frame_status_t status = parse(with_checksum(frame));
    CHECK(status.throttle_active == c.throttle);
    CHECK(status.cruise_active == c.cruise);
    CHECK(status.assist_active == c.assist);
    CHECK(status.brake_active == c.brake);
  }
}

TEST_CASE("wheel period is big-endian") {
  Frame frame = kStatusFrame;
  frame[3] = 0x12;
  frame[4] = 0x34;
  CHECK(parse(with_checksum(frame)).wheel_period_ms == 0x1234);
}

TEST_CASE("power is 13 W per step") {
  Frame frame = kStatusFrame;
  frame[8] = 0xff;
  CHECK(parse(with_checksum(frame)).power_w == 3315);
}

TEST_CASE("motor temperature is a signed byte offset by 15 C") {
  Frame frame = kStatusFrame;
  frame[9] = 0xf6; // -10
  CHECK(parse(with_checksum(frame)).motor_temp_c == 5);
}
