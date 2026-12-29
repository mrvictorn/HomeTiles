#include "src/ui/popups/graph/graph_popup.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <vector>

#include "src/core/config/config_manager.h"
#include "src/core/i18n/i18n.h"
#include "src/fonts/ui_fonts.h"
#include "src/network/bridge/ha_bridge_config.h"
#include "src/network/mqtt/mqtt_handlers.h"
#include "src/tiles/icons/mdi_icons.h"
#include "src/tiles/runtime/tile_graph_days.h"
#include "src/tiles/runtime/tile_icon_source.h"
#include "src/tiles/runtime/tile_renderer.h"
#include "src/tiles/runtime/tile_renderer_shared.h"
#include "src/types/graph/graph_history.h"
#include "src/types/graph/graph_series.h"
#include "src/ui/popups/calendar/calendar_popup.h"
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
#include "src/ui/popups/popup_shell.h"
#include "src/ui/popups/popup_surface.h"
#include "src/ui/popups/sensor/sensor_popup.h"
#include "src/ui/popups/vacuum/vacuum_popup.h"
#include "src/ui/popups/weather/weather_popup.h"
#include "src/ui/shared/title_label.h"
#include "src/ui/shared/ui_theme.h"

namespace {

constexpr int32_t kChartNone = 0x7FFFFFFF;
constexpr uint32_t kChartPoints = 120;

struct SeriesState {
  graph_series::Series spec;
  lv_obj_t* swatch = nullptr;
  lv_obj_t* legend = nullptr;
  lv_chart_series_t* line = nullptr;
  std::vector<float> raw;
};

struct Context {
  lv_obj_t* overlay = nullptr;
  lv_obj_t* card = nullptr;
  lv_obj_t* title = nullptr;
  lv_obj_t* icon = nullptr;
  lv_obj_t* close = nullptr;
  lv_obj_t* chart = nullptr;
  lv_obj_t* baseline = nullptr;
  lv_obj_t* range_row = nullptr;
  lv_obj_t* btn_24h = nullptr;
  lv_obj_t* btn_7d = nullptr;
  lv_obj_t* label_24h = nullptr;
  lv_obj_t* label_7d = nullptr;
  SeriesState series[graph_series::kMaxSeries];
  size_t count = 0;
  uint16_t hours = 24;
  uint32_t bg_color = 0;
  String record;
};

Context* g_ctx = nullptr;

struct PendingHistory {
  String entity_id;
  String payload;
};
constexpr size_t kHistoryQueue = 4;
PendingHistory g_history_queue[kHistoryQueue];
size_t g_history_count = 0;

const i18n::Strings& tr() { return i18n::strings(configManager.getConfig().language); }

void hide_peers() {
  hide_pin_popup();
  hide_camera_popup();
  hide_light_popup();
  hide_climate_popup();
  hide_cover_popup();
  hide_sensor_popup();
  hide_weather_popup();
  hide_energy_popup();
  hide_media_popup();
  hide_device_popup();
  hide_vacuum_popup();
  hide_calendar_popup();
}

void request_range(Context* ctx) {
  if (!ctx) return;
  const uint16_t hours = ctx->hours;
  const uint16_t period = hours == 168 ? 60 : 5;
  const uint16_t points = hours == 168 ? 168 : 288;
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    if (!ctx->series[i].spec.entity[0]) continue;
    mqttPublishHistoryRequest(ctx->series[i].spec.entity, hours, period, points);
  }
}

bool series_live(const char* entity, float& live) {
  String payload;
  if (tile_icon_source::cached_payload(String(entity), payload) ||
      (payload = haBridgeConfig.findSensorInitialValue(entity)).length()) {
    payload.trim();
    payload.replace(",", ".");
    return graph_history::parse_number(payload.c_str(), live);
  }
  return false;
}

void apply_chart(Context* ctx) {
  if (!ctx || !ctx->chart) return;
  if (lv_chart_get_point_count(ctx->chart) != kChartPoints) {
    lv_chart_set_point_count(ctx->chart, kChartPoints);
  }
  for (size_t s = 0; s < graph_series::kMaxSeries; ++s) {
    SeriesState& series = ctx->series[s];
    if (!series.line) continue;
    if (s >= ctx->count) {
      lv_chart_set_all_value(ctx->chart, series.line, LV_CHART_POINT_NONE);
      continue;
    }
    float live = NAN;
    const bool known = series_live(series.spec.entity, live);
    std::vector<float> plotted;
    graph_history::with_live(series.raw, live, known, plotted);
    std::vector<float> sampled;
    graph_history::resample(plotted, kChartPoints, sampled);
    std::vector<int32_t> scaled;
    graph_history::normalize(sampled, scaled);
    if (scaled.size() < 2) {
      lv_chart_set_all_value(ctx->chart, series.line, LV_CHART_POINT_NONE);
      continue;
    }
    for (uint32_t i = 0; i < kChartPoints; ++i) {
      const int32_t point = i < scaled.size() ? scaled[i] : kChartNone;
      lv_chart_set_value_by_id(ctx->chart, series.line, i, point == kChartNone ? LV_CHART_POINT_NONE : point);
    }
  }
  lv_chart_refresh(ctx->chart);
}

void refresh_legend(Context* ctx) {
  if (!ctx) return;
  const char* language = configManager.getConfig().language;
  for (size_t i = 0; i < ctx->count; ++i) {
    SeriesState& series = ctx->series[i];
    if (!series.legend) continue;
    float live = NAN;
    const bool known = series_live(series.spec.entity, live);
    String unit = haBridgeConfig.findSensorUnit(series.spec.entity);
    unit.trim();
    char line[80];
    const char* label = graph_series::display_label(series.spec);
    if (known) {
      const String value = i18n::format_number(language, live, std::fabs(live) >= 100.0f ? 0 : 1, true);
      if (unit.length()) std::snprintf(line, sizeof(line), "%s  %s %s", label, value.c_str(), unit.c_str());
      else std::snprintf(line, sizeof(line), "%s  %s", label, value.c_str());
    } else {
      std::snprintf(line, sizeof(line), "%s  --", label);
    }
    lv_label_set_text(series.legend, line);
    lv_obj_set_style_text_color(series.legend, lv_color_hex(ui_theme::text()), 0);
    if (series.swatch) lv_obj_set_style_bg_color(series.swatch, lv_color_hex(series.spec.color), 0);
  }
}

void style_range(Context* ctx) {
  if (!ctx) return;
  const lv_color_t popup = lv_obj_get_style_bg_color(ctx->card, LV_PART_MAIN);
  const lv_color_t icon = lv_color_hex(ui_theme::icon());
  popup_nav_style::style_toggle(ctx->btn_24h, ctx->label_24h, popup, icon, ctx->hours == 24);
  popup_nav_style::style_toggle(ctx->btn_7d, ctx->label_7d, popup, icon, ctx->hours == 168);
}

void apply_history(Context* ctx, const char* entity_id, const char* payload) {
  if (!ctx || !payload) return;
  char found[graph_series::kMaxEntity] = {};
  graph_history::extract_string_field(payload, "\"entity_id\"", found, sizeof(found));
  const char* match = found[0] ? found : entity_id;
  if (!match || !*match) return;
  float hours = 24.0f;
  graph_history::extract_hours(payload, hours);
  if (static_cast<uint16_t>(std::lround(hours)) != ctx->hours) return;
  for (size_t i = 0; i < ctx->count; ++i) {
    if (strcasecmp(ctx->series[i].spec.entity, match) != 0) continue;
    std::vector<float> values;
    graph_history::parse_values(payload, values);
    graph_history::fill_gaps(values);
    ctx->series[i].raw.swap(values);
    return;
  }
}

void on_close(lv_event_t* e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) hide_graph_popup();
}

void on_range(lv_event_t* e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED || !g_ctx) return;
  lv_obj_t* btn = static_cast<lv_obj_t*>(lv_event_get_target(e));
  g_ctx->hours = btn == g_ctx->btn_7d ? 168 : 24;
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) g_ctx->series[i].raw.clear();
  g_history_count = 0;
  style_range(g_ctx);
  apply_chart(g_ctx);
  request_range(g_ctx);
}

lv_obj_t* make_range_button(lv_obj_t* parent, const char* text, lv_obj_t** label_out) {
  lv_obj_t* btn = lv_button_create(parent);
  lv_obj_set_size(btn, popup_layout::scale(88), popup_layout::kNavHeight);
  lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
  disable_pressed_button_animation(btn);
  lv_obj_t* label = lv_label_create(btn);
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, popup_layout::font20(), 0);
  lv_obj_center(label);
  if (label_out) *label_out = label;
  return btn;
}

void build(Context* ctx, const GraphPopupInit& init) {
  const auto parts = create_popup_body(on_close, ctx, init.bg_color ? init.bg_color : ui_theme::popup_card());
  ctx->overlay = parts.overlay;
  ctx->card = parts.card;
  ctx->title = parts.title;
  ctx->icon = parts.icon;
  ctx->close = parts.close;
  disable_pressed_button_animation(ctx->close);

  ctx->chart = lv_chart_create(ctx->card);
  lv_obj_remove_flag(ctx->chart, LV_OBJ_FLAG_CLICKABLE);
  lv_chart_set_type(ctx->chart, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(ctx->chart, kChartPoints);
  lv_chart_set_div_line_count(ctx->chart, 4, 0);
  lv_chart_set_range(ctx->chart, LV_CHART_AXIS_PRIMARY_Y, 0, 1000);
  lv_obj_set_style_bg_opa(ctx->chart, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(ctx->chart, 0, LV_PART_MAIN);
  lv_obj_set_style_line_width(ctx->chart, 3, LV_PART_ITEMS);
  lv_obj_set_style_size(ctx->chart, 0, 0, LV_PART_INDICATOR);
  lv_obj_set_style_line_color(ctx->chart, lv_color_hex(0x3A3A3A), LV_PART_MAIN);

  ctx->baseline = lv_obj_create(ctx->card);
  lv_obj_remove_style_all(ctx->baseline);
  lv_obj_set_style_bg_color(ctx->baseline, lv_color_hex(0x8A8A8A), 0);
  lv_obj_set_style_bg_opa(ctx->baseline, LV_OPA_COVER, 0);
  lv_obj_remove_flag(ctx->baseline, LV_OBJ_FLAG_CLICKABLE);

  ctx->range_row = lv_obj_create(ctx->card);
  lv_obj_remove_style_all(ctx->range_row);
  lv_obj_set_size(ctx->range_row, popup_layout::scale(88) * 2 + popup_layout::scale(12), popup_layout::kNavHeight);
  lv_obj_align(ctx->range_row, LV_ALIGN_BOTTOM_MID, 0, -popup_layout::kNavBottomInset);
  lv_obj_set_style_bg_opa(ctx->range_row, LV_OPA_TRANSP, 0);
  lv_obj_set_layout(ctx->range_row, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(ctx->range_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(ctx->range_row, popup_layout::scale(12), 0);
  ctx->btn_24h = make_range_button(ctx->range_row, i18n::binary_sensor_label(configManager.getConfig().language, 6),
                                   &ctx->label_24h);
  ctx->btn_7d = make_range_button(ctx->range_row, i18n::binary_sensor_label(configManager.getConfig().language, 7),
                                  &ctx->label_7d);
  lv_obj_add_event_cb(ctx->btn_24h, on_range, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(ctx->btn_7d, on_range, LV_EVENT_CLICKED, nullptr);

  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    ctx->series[i].swatch = lv_obj_create(ctx->card);
    lv_obj_remove_style_all(ctx->series[i].swatch);
    lv_obj_set_size(ctx->series[i].swatch, 10, 10);
    lv_obj_set_style_radius(ctx->series[i].swatch, 5, 0);
    lv_obj_set_style_bg_opa(ctx->series[i].swatch, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ctx->series[i].swatch, lv_color_hex(graph_series::kDefaultColor[i]), 0);
    lv_obj_remove_flag(ctx->series[i].swatch, LV_OBJ_FLAG_CLICKABLE);
    ctx->series[i].legend = lv_label_create(ctx->card);
    lv_obj_set_style_text_font(ctx->series[i].legend, popup_layout::font20(), 0);
    lv_label_set_long_mode(ctx->series[i].legend, LV_LABEL_LONG_CLIP);
    ctx->series[i].line =
        lv_chart_add_series(ctx->chart, lv_color_hex(graph_series::kDefaultColor[i]), LV_CHART_AXIS_PRIMARY_Y);
    if (ctx->series[i].line) lv_chart_set_all_value(ctx->chart, ctx->series[i].line, LV_CHART_POINT_NONE);
  }
}

void apply_init(Context* ctx, const GraphPopupInit& init) {
  ctx->record = init.record;
  ctx->bg_color = init.bg_color;
  ctx->hours = 24;
  ctx->count = 0;
  graph_series::Series parsed[graph_series::kMaxSeries];
  graph_series::parse(init.record.c_str(), parsed, graph_series::kMaxSeries);
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    ctx->series[i].raw.clear();
    ctx->series[i].spec = parsed[i];
    const bool used = parsed[i].entity[0] != 0;
    if (used) ctx->count = i + 1;
    if (ctx->chart && ctx->series[i].line) {
      lv_chart_set_series_color(ctx->chart, ctx->series[i].line,
                                lv_color_hex(used ? parsed[i].color : graph_series::kDefaultColor[i]));
      if (!used) lv_chart_set_all_value(ctx->chart, ctx->series[i].line, LV_CHART_POINT_NONE);
    }
    if (ctx->series[i].legend) {
      if (used) lv_obj_clear_flag(ctx->series[i].legend, LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(ctx->series[i].legend, LV_OBJ_FLAG_HIDDEN);
    }
    if (ctx->series[i].swatch) {
      if (used) lv_obj_clear_flag(ctx->series[i].swatch, LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(ctx->series[i].swatch, LV_OBJ_FLAG_HIDDEN);
    }
  }

  if (ctx->card) lv_obj_set_style_bg_color(ctx->card, lv_color_hex(init.bg_color ? init.bg_color : ui_theme::popup_card()), 0);
  if (ctx->title) hometiles_title::set(ctx->title, init.title.c_str());
  if (ctx->icon) {
    String icon_name = init.icon_name;
    icon_name.trim();
    if (!icon_name.length() || isMdiIconDisabled(icon_name)) icon_name = "chart-line";
    String glyph = getMdiChar(normalizeMdiIconName(icon_name));
    lv_label_set_text(ctx->icon, glyph.c_str());
  }

  const int32_t card_w = lv_obj_get_content_width(ctx->card);
  const int32_t card_h = lv_obj_get_content_height(ctx->card);
  const int legend_top = popup_layout::kHeaderCenterY + popup_layout::scale(28);
  const int legend_h = lv_font_get_line_height(popup_layout::font20()) + 4;
  const int col_w = card_w > 60 ? card_w / 3 : 80;
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    const int x = 10 + static_cast<int>(i) * col_w;
    if (ctx->series[i].swatch) {
      lv_obj_set_pos(ctx->series[i].swatch, x, legend_top + (legend_h - 10) / 2);
      if (i < ctx->count) lv_obj_clear_flag(ctx->series[i].swatch, LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(ctx->series[i].swatch, LV_OBJ_FLAG_HIDDEN);
    }
    if (!ctx->series[i].legend) continue;
    lv_obj_set_width(ctx->series[i].legend, col_w > 24 ? col_w - 22 : 40);
    lv_obj_set_pos(ctx->series[i].legend, x + 16, legend_top);
    if (i >= ctx->count) lv_obj_add_flag(ctx->series[i].legend, LV_OBJ_FLAG_HIDDEN);
  }
  if (ctx->chart) {
    const int chart_top = legend_top + legend_h + 8;
    const int chart_bottom = popup_layout::kNavHeight + popup_layout::kNavBottomInset + popup_layout::scale(12);
    const int chart_w = card_w > 16 ? card_w - 16 : 100;
    const int chart_h = card_h - chart_top - chart_bottom;
    lv_obj_set_size(ctx->chart, chart_w, chart_h > 40 ? chart_h : 40);
    lv_obj_align(ctx->chart, LV_ALIGN_TOP_MID, 0, chart_top);
    if (ctx->baseline) {
      lv_obj_set_size(ctx->baseline, chart_w, 2);
      lv_obj_align(ctx->baseline, LV_ALIGN_TOP_MID, 0, chart_top + (chart_h > 40 ? chart_h : 40) - 2);
    }
  }

  if (ctx->hours == 24) {
    for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
      if (!ctx->series[i].spec.entity[0]) continue;
      uint32_t age = 0;
      if (const char* kept = tile_graph_days::day(ctx->series[i].spec.entity, millis(), age)) {
        apply_history(ctx, ctx->series[i].spec.entity, kept);
      }
    }
  }
  refresh_legend(ctx);
  style_range(ctx);
  apply_chart(ctx);
}

}  // namespace

void show_graph_popup(const GraphPopupInit& init) {
  const ui_theme::SurfaceScope popup_scope = popup_surface::scope();
  hide_peers();
  if (!g_ctx) {
    g_ctx = new Context();
    build(g_ctx, init);
  }
  apply_init(g_ctx, init);
  lv_obj_clear_flag(g_ctx->card, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(g_ctx->overlay, LV_OBJ_FLAG_CLICKABLE);
  show_popup_shell(g_ctx->overlay, g_ctx->card, g_ctx->title, g_ctx->icon, g_ctx->close);
  request_range(g_ctx);
}

void preload_graph_popup() {
  const ui_theme::SurfaceScope popup_scope = popup_surface::theme_scope();
  if (g_ctx && g_ctx->overlay && g_ctx->card) return;
  GraphPopupInit init;
  init.title = " ";
  show_graph_popup(init);
  hide_graph_popup();
}

void hide_graph_popup() {
  if (!g_ctx || !g_ctx->card || !g_ctx->overlay) return;
  hide_popup_shell(g_ctx->card);
  lv_obj_add_flag(g_ctx->card, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(g_ctx->overlay, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(g_ctx->overlay, LV_OBJ_FLAG_HIDDEN);
}

void queue_graph_popup_history(const char* entity_id, const char* payload, size_t len) {
  if (!payload || !len) return;
  if (g_history_count >= kHistoryQueue) {
    for (size_t i = 1; i < kHistoryQueue; ++i) g_history_queue[i - 1] = g_history_queue[i];
    g_history_count = kHistoryQueue - 1;
  }
  PendingHistory& slot = g_history_queue[g_history_count++];
  slot.entity_id = entity_id ? entity_id : "";
  slot.payload = String(payload).substring(0, len);
}

void process_graph_popup_queue() {
  if (!g_history_count) return;
  const size_t count = g_history_count;
  g_history_count = 0;
  if (!g_ctx || !g_ctx->card || lv_obj_has_flag(g_ctx->card, LV_OBJ_FLAG_HIDDEN)) return;
  for (size_t i = 0; i < count; ++i) {
    apply_history(g_ctx, g_history_queue[i].entity_id.c_str(), g_history_queue[i].payload.c_str());
    g_history_queue[i].payload = "";
  }
  apply_chart(g_ctx);
  refresh_legend(g_ctx);
}

void graph_popup_follow_value(const char* entity_id) {
  if (!g_ctx || !g_ctx->card || lv_obj_has_flag(g_ctx->card, LV_OBJ_FLAG_HIDDEN)) return;
  if (!entity_id) return;
  for (size_t i = 0; i < g_ctx->count; ++i) {
    if (strcasecmp(g_ctx->series[i].spec.entity, entity_id) == 0) {
      refresh_legend(g_ctx);
      apply_chart(g_ctx);
      return;
    }
  }
}
