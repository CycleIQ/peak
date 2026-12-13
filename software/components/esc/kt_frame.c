#include "kt_frame.h"

#include <stddef.h>

#define KT_FRAME_CHECKSUM_INDEX 6

bool esc_kt_frame_valid(const uint8_t *frame) {
  if (frame[0] != 0x41 || frame[2] != 0 || frame[10] != 0 || frame[11] != 0) {
    return false;
  }

  uint8_t checksum = 0;
  for (size_t i = 0; i < ESC_KT_FRAME_RX_LEN; ++i) {
    if (i != KT_FRAME_CHECKSUM_INDEX) {
      checksum ^= frame[i];
    }
  }
  return checksum == frame[KT_FRAME_CHECKSUM_INDEX];
}

void esc_kt_frame_parse(const uint8_t *frame, esc_kt_frame_status_t *out) {
  out->battery_percent = frame[1];
  out->wheel_period_ms = ((uint16_t)frame[3] << 8) | frame[4];
  out->power_w = (uint16_t)frame[8] * 13;
  out->motor_temp_c = (int8_t)frame[9] + 15;
  out->throttle_active = (frame[7] & 0x01u) != 0;
  out->cruise_active = (frame[7] & 0x08u) != 0;
  out->assist_active = (frame[7] & 0x10u) != 0;
  out->brake_active = (frame[7] & 0x20u) != 0;
}
