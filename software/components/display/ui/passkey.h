#ifndef PEAK_DISPLAY_PASSKEY_H
#define PEAK_DISPLAY_PASSKEY_H

#include <stdint.h>

#include "lvgl.h"

/*
 * Full-screen BLE pairing passkey on LVGL's top layer. A placeholder for the
 * pairing spike (CycleIQ/peak#19): the real pairing UI belongs to the UI design
 * track. Only the display task calls these functions.
 */
typedef struct {
  lv_obj_t *overlay;
  lv_obj_t *passkey;
} display_passkey_t;

void display_passkey_create(display_passkey_t *view);
/** Shows passkey (0..999999); DISPLAY_PASSKEY_NONE hides the overlay. */
void display_passkey_set(display_passkey_t *view, uint32_t passkey);

#endif
