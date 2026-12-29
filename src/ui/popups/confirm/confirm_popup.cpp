#include "src/ui/popups/confirm/confirm_popup.h"

#include "src/core/config/config_manager.h"
#include "src/core/i18n/i18n.h"
#include "src/tiles/icons/mdi_icons.h"
#include "src/ui/popups/calendar/calendar_popup.h"
#include "src/ui/popups/graph/graph_popup.h"
#include "src/ui/popups/camera/camera_popup.h"
#include "src/ui/popups/climate/climate_popup.h"
#include "src/ui/popups/cover/cover_popup.h"
#include "src/ui/popups/device/device_popup.h"
#include "src/ui/popups/energy/energy_popup.h"
#include "src/ui/popups/light/light_popup.h"
#include "src/ui/popups/media/media_popup.h"
#include "src/ui/popups/pin/pin_popup.h"
#include "src/ui/popups/popup_layout.h"
#include "src/ui/popups/popup_nav_style.h"
#include "src/ui/popups/popup_open.h"
#include "src/ui/popups/popup_shell.h"
#include "src/ui/popups/popup_surface.h"
#include "src/ui/popups/sensor/sensor_popup.h"
#include "src/ui/popups/vacuum/vacuum_popup.h"
#include "src/ui/popups/weather/weather_popup.h"
#include "src/ui/shared/ui_surface_style.h"
#include "src/ui/shared/ui_theme.h"

#include <lvgl.h>

namespace {

constexpr uint32_t kConfirmTimeoutMs = 10000;

struct ConfirmPopupContext {
  lv_obj_t* overlay = nullptr;
  lv_obj_t* card = nullptr;
  lv_obj_t* close_button = nullptr;
  lv_obj_t* title_label = nullptr;
  lv_obj_t* icon_label = nullptr;
  lv_obj_t* message_label = nullptr;
  lv_obj_t* cancel_button = nullptr;
  lv_obj_t* confirm_button = nullptr;
  lv_timer_t* timeout_timer = nullptr;
  ConfirmPopupAction confirm = nullptr;
  void* context = nullptr;
};

ConfirmPopupContext* g_ctx = nullptr;

void pause_timeout(ConfirmPopupContext* ctx) {
  if (ctx && ctx->timeout_timer) lv_timer_pause(ctx->timeout_timer);
}

void timeout_cb(lv_timer_t* timer) {
  ConfirmPopupContext* ctx = static_cast<ConfirmPopupContext*>(lv_timer_get_user_data(timer));
  if (!ctx || ctx != g_ctx) {
    lv_timer_pause(timer);
    return;
  }
  hide_confirm_popup();
}

void arm_timeout(ConfirmPopupContext* ctx) {
  if (!ctx) return;
  if (!ctx->timeout_timer) {
    ctx->timeout_timer = lv_timer_create(timeout_cb, kConfirmTimeoutMs, ctx);
    return;
  }
  lv_timer_set_period(ctx->timeout_timer, kConfirmTimeoutMs);
  lv_timer_reset(ctx->timeout_timer);
  lv_timer_resume(ctx->timeout_timer);
}

void style_action_button(lv_obj_t* button, bool confirm) {
  lv_color_t fill;
  lv_opa_t opa = LV_OPA_COVER;
  popup_nav_style::fill(lv_color_hex(ui_theme::popup_card()), lv_color_hex(ui_theme::icon()), fill, opa);
  popup_nav_style::set_bg(button, fill, confirm ? LV_OPA_COVER : static_cast<lv_opa_t>(opa / 2),
                          LV_PART_MAIN);
  popup_nav_style::set_bg(button, fill, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
  popup_nav_style::no_press_filter(button, LV_PART_MAIN | LV_STATE_PRESSED);
  lv_obj_set_style_text_color(button, lv_color_hex(ui_theme::text()), 0);
  lv_obj_set_style_text_font(button, popup_layout::font28(), 0);
}

lv_obj_t* make_action_button(lv_obj_t* parent, const char* text, lv_event_cb_t handler, void* user) {
  lv_obj_t* button = lv_button_create(parent);
  lv_obj_set_style_border_width(button, 0, 0);
  lv_obj_set_style_outline_width(button, 0, 0);
  lv_obj_set_style_shadow_width(button, 0, 0);
  lv_obj_set_style_anim_time(button, 0, 0);
  lv_obj_set_style_pad_all(button, 0, 0);
  ui_surface_style::apply_radius(button, popup_layout::scale(16), 0);
  lv_obj_t* label = lv_label_create(button);
  lv_label_set_text(label, text);
  lv_obj_center(label);
  lv_obj_add_event_cb(button, handler, LV_EVENT_CLICKED, user);
  return button;
}

void layout_body(ConfirmPopupContext* ctx) {
  if (!ctx || !ctx->card) return;
  const int pad = popup_layout::kCardPad;
  const int width = popup_layout::kContentWidth;
  const int button_h = popup_layout::scale(72);
  const int gap = popup_layout::scale(16);
  const int button_w = (width - gap) / 2;
  const int button_y = popup_layout::kCardHeight - pad - button_h - popup_layout::scale(8);
  if (ctx->message_label) {
    lv_obj_set_width(ctx->message_label, width);
    lv_label_set_long_mode(ctx->message_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(ctx->message_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(ctx->message_label, popup_layout::font28(), 0);
    lv_obj_set_style_text_color(ctx->message_label, lv_color_hex(ui_theme::text()), 0);
    lv_obj_align(ctx->message_label, LV_ALIGN_TOP_MID, 0, popup_layout::kBodyY);
  }
  if (ctx->cancel_button) {
    lv_obj_set_size(ctx->cancel_button, button_w, button_h);
    lv_obj_set_pos(ctx->cancel_button, 0, button_y - pad);
  }
  if (ctx->confirm_button) {
    lv_obj_set_size(ctx->confirm_button, button_w, button_h);
    lv_obj_set_pos(ctx->confirm_button, button_w + gap, button_y - pad);
  }
}

void apply_init(ConfirmPopupContext* ctx, const ConfirmPopupInit& init) {
  const auto& tr = i18n::strings(configManager.getConfig().language);
  lv_label_set_text(ctx->title_label, init.title.length() ? init.title.c_str() : tr.confirm_dialog_title);
  lv_label_set_text(ctx->icon_label, getMdiChar(init.icon_name.length() ? init.icon_name.c_str() : "alert-circle-outline").c_str());
  lv_obj_set_style_text_color(ctx->icon_label, lv_color_hex(init.icon_color), 0);
  lv_label_set_text(ctx->message_label, init.message.c_str());
  if (lv_obj_t* cancel = lv_obj_get_child(ctx->cancel_button, 0)) lv_label_set_text(cancel, tr.confirm_cancel);
  if (lv_obj_t* ok = lv_obj_get_child(ctx->confirm_button, 0)) lv_label_set_text(ok, tr.confirm_confirm);
  style_action_button(ctx->cancel_button, false);
  style_action_button(ctx->confirm_button, true);
  ctx->confirm = init.confirm;
  ctx->context = init.context;
  popup_layout::alignHeader(ctx->card, ctx->title_label, ctx->icon_label);
  layout_body(ctx);
}

void on_close(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
  hide_confirm_popup();
}

void on_confirm(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
  ConfirmPopupContext* ctx = static_cast<ConfirmPopupContext*>(lv_event_get_user_data(event));
  if (!ctx || ctx != g_ctx) return;
  ConfirmPopupAction action = ctx->confirm;
  void* context = ctx->context;
  hide_confirm_popup();
  if (action) action(context);
}

void on_delete(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
  ConfirmPopupContext* ctx = static_cast<ConfirmPopupContext*>(lv_event_get_user_data(event));
  if (g_ctx == ctx) g_ctx = nullptr;
  if (ctx && ctx->timeout_timer) {
    lv_timer_delete(ctx->timeout_timer);
    ctx->timeout_timer = nullptr;
  }
  delete ctx;
}

void hide_peer_popups() {
  hide_pin_popup();
  hide_camera_popup();
  hide_light_popup();
  hide_cover_popup();
  hide_climate_popup();
  hide_sensor_popup();
  hide_weather_popup();
  hide_energy_popup();
  hide_media_popup();
  hide_device_popup();
  hide_vacuum_popup();
  hide_calendar_popup();
  hide_graph_popup();
}

}  // namespace

void show_confirm_popup(const ConfirmPopupInit& init) {
  const ui_theme::SurfaceScope popup_scope = popup_surface::scope();
  hide_peer_popups();

  if (g_ctx && g_ctx->overlay && g_ctx->card) {
    apply_init(g_ctx, init);
    lv_obj_clear_flag(g_ctx->card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g_ctx->overlay, LV_OBJ_FLAG_CLICKABLE);
    arm_timeout(g_ctx);
    show_popup_shell(g_ctx->overlay, g_ctx->card, g_ctx->title_label, g_ctx->icon_label,
                     g_ctx->close_button);
    return;
  }

  ConfirmPopupContext* ctx = new ConfirmPopupContext();
  if (!ctx) return;
  g_ctx = ctx;
  const auto parts = create_popup_body(on_close, ctx, init.bg_color ? init.bg_color : ui_theme::popup_card());
  ctx->overlay = parts.overlay;
  ctx->card = parts.card;
  ctx->title_label = parts.title;
  ctx->icon_label = parts.icon;
  ctx->close_button = parts.close;
  ctx->message_label = lv_label_create(ctx->card);
  ctx->cancel_button = make_action_button(ctx->card, "", on_close, ctx);
  ctx->confirm_button = make_action_button(ctx->card, "", on_confirm, ctx);
  lv_obj_add_event_cb(ctx->overlay, on_delete, LV_EVENT_DELETE, ctx);
  apply_init(ctx, init);
  lv_obj_move_foreground(ctx->icon_label);
  lv_obj_move_foreground(ctx->title_label);
  lv_obj_move_foreground(ctx->close_button);
  arm_timeout(ctx);
  show_popup_shell(ctx->overlay, ctx->card, ctx->title_label, ctx->icon_label, ctx->close_button);
}

void preload_confirm_popup() {
  const ui_theme::SurfaceScope popup_scope = popup_surface::theme_scope();
  if (g_ctx && g_ctx->overlay && g_ctx->card) return;
  ConfirmPopupInit init;
  init.title = " ";
  init.message = " ";
  show_confirm_popup(init);
  hide_confirm_popup();
}

void hide_confirm_popup() {
  if (!g_ctx || !g_ctx->card || !g_ctx->overlay) return;
  pause_timeout(g_ctx);
  g_ctx->confirm = nullptr;
  g_ctx->context = nullptr;
  hide_popup_shell(g_ctx->card);
  cancel_popup_open(g_ctx->card);
  lv_obj_add_flag(g_ctx->card, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(g_ctx->overlay, LV_OBJ_FLAG_CLICKABLE);
}

bool is_confirm_popup_visible() {
  return g_ctx && g_ctx->card && !lv_obj_has_flag(g_ctx->card, LV_OBJ_FLAG_HIDDEN) &&
         popup_shell_active();
}

lv_obj_t* confirm_popup_body() {
  return g_ctx ? g_ctx->card : nullptr;
}
