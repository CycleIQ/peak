#ifndef ESC_KT_FRAME_H
#define ESC_KT_FRAME_H

// Pure KT frame codec: no FreeRTOS, no driver calls, no state. Kept apart
// from kt.c so the host tests in software/test/host can compile it.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ESC_KT_FRAME_RX_LEN 12

// One status frame from the KT controller, decoded but not yet combined with
// the display's settings (wheel size) into speed.
typedef struct {
  uint8_t battery_percent;
  uint16_t wheel_period_ms;
  uint16_t power_w;
  int8_t motor_temp_c;
  bool throttle_active;
  bool cruise_active;
  bool assist_active;
  bool brake_active;
} esc_kt_frame_status_t;

// True if `frame` (ESC_KT_FRAME_RX_LEN bytes) has the fixed header and zero
// bytes of a status frame and its XOR checksum (byte 6) matches.
bool esc_kt_frame_valid(const uint8_t *frame);

// Decodes a frame that esc_kt_frame_valid() accepted.
void esc_kt_frame_parse(const uint8_t *frame, esc_kt_frame_status_t *out);

#ifdef __cplusplus
}
#endif

#endif
