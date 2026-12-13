#include "passkey.h"

#include "display/display.h"

#include <inttypes.h>
#include <stdio.h>

#define COLOR_BACKGROUND 0x000000
#define COLOR_TEXT 0xF4F4F5

void display_passkey_create(display_passkey_t *view) {
  view->overlay = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(view->overlay);
  lv_obj_set_size(view->overlay, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(view->overlay, lv_color_hex(COLOR_BACKGROUND),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(view->overlay, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_remove_flag(view->overlay, LV_OBJ_FLAG_SCROLLABLE);

  view->passkey = lv_label_create(view->overlay);
  lv_obj_set_style_text_font(view->passkey, &lv_font_montserrat_48,
                             LV_PART_MAIN);
  lv_obj_set_style_text_color(view->passkey, lv_color_hex(COLOR_TEXT),
                              LV_PART_MAIN);
  lv_obj_center(view->passkey);

  lv_obj_add_flag(view->overlay, LV_OBJ_FLAG_HIDDEN);
}

void display_passkey_set(display_passkey_t *view, uint32_t passkey) {
  if (passkey == DISPLAY_PASSKEY_NONE || passkey > 999999U) {
    lv_obj_add_flag(view->overlay, LV_OBJ_FLAG_HIDDEN);
    return;
  }

  char text[8];
  snprintf(text, sizeof(text), "%06" PRIu32, passkey);
  lv_label_set_text(view->passkey, text);
  lv_obj_remove_flag(view->overlay, LV_OBJ_FLAG_HIDDEN);
}
