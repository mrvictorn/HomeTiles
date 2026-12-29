#include "src/types/graph/renderer.h"

#include <Arduino.h>
#include <cmath>
#include <cstring>
#include <strings.h>
#include <vector>

#include "src/core/config/config_manager.h"
#include "src/core/i18n/i18n.h"
#include "src/network/bridge/ha_bridge_config.h"
#include "src/tiles/icons/mdi_icons.h"
#include "src/tiles/config/tile_geometry.h"
#include "src/tiles/runtime/tile_graph_days.h"
#include "src/tiles/runtime/tile_icon_disc.h"
#include "src/tiles/runtime/tile_icon_source.h"
#include "src/tiles/runtime/tile_header.h"
#include "src/tiles/runtime/tile_renderer.h"
#include "src/tiles/runtime/tile_renderer_fonts.h"
#include "src/tiles/runtime/tile_renderer_shared.h"
#include "src/tiles/runtime/tile_text_size.h"
#include "src/types/graph/graph_history.h"
#include "src/types/graph/graph_series.h"
#include "src/ui/popups/graph/graph_popup.h"
#include "src/ui/shared/title_label.h"
#include "src/ui/shared/tone_color.h"
#include "src/ui/shared/ui_surface_style.h"
#include "src/ui/shared/ui_theme.h"
#include "src/ui/shared/value_unit.h"

namespace {

constexpr size_t kMaxViews = 24;
constexpr int32_t kChartNone = 0x7FFFFFFF;

struct SeriesView {
  graph_series::Series spec;
  lv_obj_t* legend = nullptr;
  lv_obj_t* value = nullptr;
  lv_obj_t* unit = nullptr;
  lv_chart_series_t* line = nullptr;
  std::vector<float> raw;
  float live = NAN;
  bool live_known = false;
  char unit_text[12] = {};
};

struct View {
  lv_obj_t* card = nullptr;
  lv_obj_t* chart = nullptr;
  lv_obj_t* title = nullptr;
  Tile tile;
  SeriesView series[graph_series::kMaxSeries];
  size_t count = 0;
  bool dirty = true;
  GridType grid = GridType::TAB0;
};

View* g_views[kMaxViews] = {};
bool g_any_dirty = false;

const i18n::Strings& tr() { return i18n::strings(configManager.getConfig().language); }

View* find_view(lv_obj_t* card) {
  for (View* view : g_views) {
    if (view && view->card == card) return view;
  }
  return nullptr;
}

View* alloc_view() {
  for (View*& slot : g_views) {
    if (!slot) {
      slot = new View();
      return slot;
    }
  }
  return nullptr;
}

void forget_view(lv_event_t* e) {
  if (lv_event_get_code(e) != LV_EVENT_DELETE) return;
  lv_obj_t* card = static_cast<lv_obj_t*>(lv_event_get_target(e));
  for (View*& slot : g_views) {
    if (slot && slot->card == card) {
      delete slot;
      slot = nullptr;
      return;
    }
  }
}

bool cached_number(const char* entity, float& out) {
  if (!entity || !*entity) return false;
  String payload;
  if (!tile_icon_source::cached_payload(String(entity), payload)) {
    payload = haBridgeConfig.findSensorInitialValue(entity);
  }
  payload.trim();
  payload.replace(",", ".");
  return graph_history::parse_number(payload.c_str(), out);
}

void format_value(float value, bool known, char* out, size_t out_size) {
  if (!known || !std::isfinite(value)) {
    std::snprintf(out, out_size, "--");
    return;
  }
  const char* language = configManager.getConfig().language;
  const String text = i18n::format_number(language, value, std::fabs(value) >= 100.0f ? 0 : 1, true);
  std::snprintf(out, out_size, "%s", text.c_str());
}

void refresh_legend(View& view) {
  for (size_t i = 0; i < view.count; ++i) {
    SeriesView& series = view.series[i];
    char value[24];
    format_value(series.live, series.live_known, value, sizeof(value));
    const char* label = graph_series::display_label(series.spec);
    if (series.legend) {
      lv_label_set_text(series.legend, label);
      lv_obj_set_style_text_color(series.legend, lv_color_hex(series.spec.color), 0);
    }
    if (series.value) {
      char line[40];
      if (series.unit_text[0] && series.live_known) {
        std::snprintf(line, sizeof(line), "%s %s", value, series.unit_text);
      } else {
        std::snprintf(line, sizeof(line), "%s", value);
      }
      lv_label_set_text(series.value, line);
      lv_obj_set_style_text_color(series.value, lv_color_hex(series.spec.color), 0);
    }
  }
}

void apply_chart(View& view) {
  if (!view.chart) return;
  constexpr uint32_t kPoints = 64;
  if (lv_chart_get_point_count(view.chart) != kPoints) lv_chart_set_point_count(view.chart, kPoints);
  for (size_t i = 0; i < view.count; ++i) {
    SeriesView& series = view.series[i];
    if (!series.line) continue;
    std::vector<float> plotted;
    graph_history::with_live(series.raw, series.live, series.live_known, plotted);
    std::vector<float> sampled;
    graph_history::resample(plotted, kPoints, sampled);
    std::vector<int32_t> scaled;
    graph_history::normalize(sampled, scaled);
    if (scaled.size() < 2) {
      lv_chart_set_all_value(view.chart, series.line, LV_CHART_POINT_NONE);
      continue;
    }
    for (uint32_t p = 0; p < kPoints; ++p) {
      const int32_t point = p < scaled.size() ? scaled[p] : kChartNone;
      lv_chart_set_value_by_id(view.chart, series.line, p, point == kChartNone ? LV_CHART_POINT_NONE : point);
    }
  }
  lv_chart_refresh(view.chart);
}

void refresh_view(View& view) {
  view.dirty = false;
  for (size_t i = 0; i < view.count; ++i) {
    SeriesView& series = view.series[i];
    series.live_known = cached_number(series.spec.entity, series.live);
    String unit = haBridgeConfig.findSensorUnit(series.spec.entity);
    unit.trim();
    std::snprintf(series.unit_text, sizeof(series.unit_text), "%s", unit.c_str());
    uint32_t age = 0;
    if (const char* kept = tile_graph_days::day(series.spec.entity, millis(), age)) {
      std::vector<float> values;
      graph_history::parse_values(kept, values);
      graph_history::fill_gaps(values);
      if (!values.empty()) series.raw.swap(values);
    }
  }
  if (view.chart) apply_chart(view);
  refresh_legend(view);
}

void on_tap(lv_event_t* e) {
  const lv_event_code_t code = lv_event_get_code(e);
  if (code != LV_EVENT_SHORT_CLICKED && code != LV_EVENT_LONG_PRESSED) return;
  View* view = static_cast<View*>(lv_event_get_user_data(e));
  if (!view) return;
  GraphPopupInit init;
  init.title = view->tile.title.length() ? view->tile.title : String(tr().tile_type_graph);
  init.icon_name = view->tile.icon_name;
  init.record = view->tile.flow_entities;
  init.bg_color = tileBgColorOrDefault(view->tile, tileDefaultBgColor());
  init.icon_colors = view->tile.icon_colors;
  show_graph_popup(init);
}

lv_obj_t* make_card(lv_obj_t* parent, int col, int row, const Tile& tile) {
  lv_obj_t* card = lv_button_create(parent);
  if (!card) return nullptr;
  const uint32_t color = tileBgColorOrDefault(tile, tileDefaultBgColor());
  lv_obj_set_style_bg_color(card, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_bg_grad_color(card, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
  lv_obj_set_style_bg_grad_dir(card, LV_GRAD_DIR_NONE, LV_PART_MAIN | LV_STATE_DEFAULT);
  const uint32_t pressed = tone_color::pressed_card(color);
  lv_obj_set_style_bg_color(card, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
  lv_obj_set_style_bg_grad_color(card, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
  lv_obj_set_style_bg_grad_dir(card, LV_GRAD_DIR_NONE, LV_PART_MAIN | LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  ui_surface_style::apply_radius(card, tile_layout::scale_480(22), 0);
  lv_obj_set_style_border_width(card, 0, 0);
  lv_obj_set_style_shadow_width(card, 0, 0);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  disable_pressed_button_animation(card);
  place_tile_card(card, col, row, tile);
  return card;
}

}  // namespace

lv_obj_t* render_graph_tile(lv_obj_t* parent, int col, int row, const Tile& tile, uint8_t index,
                            GridType grid_type) {
  (void)index;
  if (!parent) return nullptr;
  lv_obj_t* card = make_card(parent, col, row, tile);
  if (!card) return nullptr;

  View* view = alloc_view();
  if (!view) return card;
  view->card = card;
  view->tile = tile;
  view->grid = grid_type;
  view->count = 0;
  graph_series::Series parsed[graph_series::kMaxSeries];
  graph_series::parse(tile.flow_entities.c_str(), parsed, graph_series::kMaxSeries);
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    if (!parsed[i].entity[0]) continue;
    view->series[view->count].spec = parsed[i];
    ++view->count;
  }

  lv_obj_set_style_pad_all(card, 0, 0);

  lv_obj_t* icon = nullptr;
  if (!isMdiIconDisabled(tile.icon_name) && FONT_MDI_ICONS) {
    String glyph = getMdiChar(normalizeMdiIconName(tile.icon_name.length() ? tile.icon_name : String("chart-line")));
    if (!glyph.length()) glyph = getMdiChar("chart-line");
    if (glyph.length()) {
      icon = lv_label_create(card);
      set_label_style(icon, lv_color_hex(ui_theme::icon()), FONT_MDI_ICONS);
      lv_label_set_text(icon, glyph.c_str());
      lv_obj_align(icon, LV_ALIGN_TOP_LEFT, tile_layout::scale_480(-8), tile_layout::scale_480(-8));
    }
  }

  const String title = tile.title.length() ? tile.title : String(tr().tile_type_graph);
  view->title = tile_header::corner_title(card, tile, title.c_str());

  const float span_w = tile.span_w < 1.0f ? 1.0f : tile.span_w;
  const float span_h = tile.span_h < 1.0f ? 1.0f : tile.span_h;
  const int card_w = tile_geometry::extent(tile.col, span_w, GRID_CELL_W, GRID_GAP);
  const int card_h = tile_geometry::extent(tile.row, span_h, GRID_CELL_H, GRID_GAP);
  const bool mini = span_w < 1.5f && span_h < 1.5f;
  const int inset = tile_icon_disc::inset();
  const int icon_width =
      FONT_MDI_ICONS ? lv_font_get_glyph_width(FONT_MDI_ICONS, tile_icon_disc::kMdiReferenceGlyph, 0) : 0;
  const int disc = tile_icon_disc::header_diameter(icon_width);
  const int rows_top = inset + disc + 6;
  const lv_font_t* value_font = mini ? &ui_font_20 : &ui_font_16;
  const int row_h = lv_font_get_line_height(value_font) + 2;
  const int label_w = mini ? 46 : 36;
  for (size_t i = 0; i < view->count; ++i) {
    const int y = rows_top + static_cast<int>(i) * row_h;
    lv_obj_t* legend = lv_label_create(card);
    lv_obj_t* value = lv_label_create(card);
    view->series[i].legend = legend;
    view->series[i].value = value;
    if (legend) {
      set_label_style(legend, lv_color_hex(view->series[i].spec.color), value_font);
      lv_label_set_long_mode(legend, LV_LABEL_LONG_CLIP);
      lv_obj_set_width(legend, label_w);
      lv_obj_set_pos(legend, 8, y);
    }
    if (value) {
      set_label_style(value, lv_color_hex(view->series[i].spec.color), value_font);
      lv_label_set_long_mode(value, LV_LABEL_LONG_CLIP);
      lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
      lv_obj_set_width(value, card_w > label_w + 20 ? card_w - label_w - 16 : 40);
      lv_obj_set_pos(value, 8 + label_w, y);
    }
  }

  // A 1x1 tile shows the three readings only. The chart lives in the popup.
  if (!mini) {
    const int chart_top = rows_top + static_cast<int>(view->count) * row_h + 4;
    const int chart_h = card_h - chart_top - 4;
    view->chart = lv_chart_create(card);
    if (view->chart) {
      lv_obj_remove_flag(view->chart, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_remove_flag(view->chart, LV_OBJ_FLAG_SCROLLABLE);
      lv_chart_set_type(view->chart, LV_CHART_TYPE_LINE);
      lv_chart_set_point_count(view->chart, 64);
      lv_chart_set_div_line_count(view->chart, 0, 0);
      lv_chart_set_range(view->chart, LV_CHART_AXIS_PRIMARY_Y, 0, 1000);
      lv_obj_set_style_bg_opa(view->chart, LV_OPA_TRANSP, LV_PART_MAIN);
      lv_obj_set_style_border_width(view->chart, 0, LV_PART_MAIN);
      lv_obj_set_style_pad_all(view->chart, 2, LV_PART_MAIN);
      lv_obj_set_style_line_width(view->chart, 2, LV_PART_ITEMS);
      lv_obj_set_style_size(view->chart, 0, 0, LV_PART_INDICATOR);
      lv_obj_set_pos(view->chart, 2, chart_top);
      lv_obj_set_size(view->chart, card_w > 8 ? card_w - 4 : 8, chart_h > 16 ? chart_h : 16);
      for (size_t i = 0; i < view->count; ++i) {
        view->series[i].line =
            lv_chart_add_series(view->chart, lv_color_hex(view->series[i].spec.color), LV_CHART_AXIS_PRIMARY_Y);
        if (view->series[i].line) lv_chart_set_all_value(view->chart, view->series[i].line, LV_CHART_POINT_NONE);
      }
    }
  }

  if (icon) tile_icon_disc::add_round(card, icon);

  const uint8_t popup_mode = getTilePopupOpenMode(tile);
  if (popup_mode != TILE_POPUP_OPEN_NEVER) {
    const lv_event_code_t popup_event =
        popup_mode == TILE_POPUP_OPEN_SHORT_PRESS ? LV_EVENT_SHORT_CLICKED : LV_EVENT_LONG_PRESSED;
    lv_obj_add_event_cb(card, on_tap, popup_event, view);
  }
  lv_obj_add_event_cb(card, forget_view, LV_EVENT_DELETE, nullptr);

  graph_tile::want_history(tile);
  refresh_view(*view);
  for (size_t i = 0; i < view->count; ++i) {
    if (view->series[i].raw.empty()) request_tile_graph_history(view->series[i].spec.entity);
  }
  return card;
}

namespace graph_tile {

bool entity_changed(const char* entity_id) {
  if (!entity_id || !*entity_id) return false;
  bool used = false;
  for (View* view : g_views) {
    if (!view) continue;
    for (size_t i = 0; i < view->count; ++i) {
      if (strcasecmp(view->series[i].spec.entity, entity_id) != 0) continue;
      view->dirty = true;
      used = true;
      break;
    }
  }
  if (used) g_any_dirty = true;
  return used;
}

void process_updates() {
  if (!g_any_dirty) return;
  g_any_dirty = false;
  for (View* view : g_views) {
    if (view && view->dirty) refresh_view(*view);
  }
}

void history_arrived(const char* entity_id, const char* payload) {
  (void)payload;
  if (!entity_id || !*entity_id) return;
  entity_changed(entity_id);
}

void want_history(const Tile& tile) {
  graph_series::Series series[graph_series::kMaxSeries];
  graph_series::parse(tile.flow_entities.c_str(), series, graph_series::kMaxSeries);
  const uint32_t now = millis();
  bool any = false;
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    if (!series[i].entity[0]) continue;
    tile_graph_days::want(series[i].entity, now);
    any = true;
  }
  if (any) tile_graph_request_soon();
}

}  // namespace graph_tile
