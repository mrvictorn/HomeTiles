#pragma once

#include <Arduino.h>
#include <lvgl.h>

using ConfirmPopupAction = void (*)(void* context);

struct ConfirmPopupInit {
  String title;
  String icon_name;
  String message;
  uint32_t bg_color = 0;
  uint32_t icon_color = 0xFFFFFF;
  ConfirmPopupAction confirm = nullptr;
  void* context = nullptr;
};

void show_confirm_popup(const ConfirmPopupInit& init);
void preload_confirm_popup();
void hide_confirm_popup();
bool is_confirm_popup_visible();
lv_obj_t* confirm_popup_body();
