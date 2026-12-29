#include "src/types/graph/web_handler.h"

#include <cstdio>

#include "src/types/graph/graph_series.h"

namespace {

void append_field_series(WebServer& server, graph_series::Series* series) {
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    char entity_key[24];
    char label_key[24];
    char color_key[24];
    std::snprintf(entity_key, sizeof(entity_key), "graph_entity_%u", static_cast<unsigned>(i + 1));
    std::snprintf(label_key, sizeof(label_key), "graph_label_%u", static_cast<unsigned>(i + 1));
    std::snprintf(color_key, sizeof(color_key), "graph_color_%u", static_cast<unsigned>(i + 1));
    if (server.hasArg(entity_key)) {
      String entity = server.arg(entity_key);
      entity.trim();
      std::snprintf(series[i].entity, sizeof(series[i].entity), "%s", entity.c_str());
    }
    if (server.hasArg(label_key)) {
      String label = server.arg(label_key);
      label.trim();
      std::snprintf(series[i].label, sizeof(series[i].label), "%s", label.c_str());
    }
    if (server.hasArg(color_key)) {
      series[i].color = graph_series::parse_color(server.arg(color_key).c_str(),
                                                 graph_series::kDefaultColor[i]);
    }
  }
}

String record_from_series(const graph_series::Series* series) {
  char record[graph_series::kMaxRecord + 8];
  record[0] = 0;
  size_t last = 0;
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    if (series[i].entity[0]) last = i + 1;
  }
  for (size_t i = 0; i < last; ++i) graph_series::append_series(record, sizeof(record), series[i], i == 0);
  char normalized[graph_series::kMaxRecord + 8];
  graph_series::normalize_record(record, normalized, sizeof(normalized));
  return String(normalized);
}

}  // namespace

void apply_graph_fields_from_request(WebServer& server, Tile& tile) {
  tile.sensor_unit = "";
  tile.sensor_display_mode = 0;
  tile.scene_alias = "";
  tile.key_code = 0;
  tile.key_modifier = 0;

  graph_series::Series series[graph_series::kMaxSeries];
  graph_series::parse(tile.flow_entities.c_str(), series, graph_series::kMaxSeries);

  if (server.hasArg("graph_entities") || server.hasArg("flow_entities")) {
    const String record = server.hasArg("graph_entities") ? server.arg("graph_entities")
                                                         : server.arg("flow_entities");
    graph_series::parse(record.c_str(), series, graph_series::kMaxSeries);
  }
  append_field_series(server, series);
  tile.flow_entities = record_from_series(series);
  tile.sensor_entity = "";
  graph_series::Series stored[graph_series::kMaxSeries];
  graph_series::parse(tile.flow_entities.c_str(), stored, graph_series::kMaxSeries);
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    if (stored[i].entity[0]) {
      tile.sensor_entity = stored[i].entity;
      break;
    }
  }
  if (!server.hasArg("popup_open_mode") && tile.popup_open_mode == TILE_POPUP_OPEN_LONG_PRESS) {
    tile.popup_open_mode = TILE_POPUP_OPEN_SHORT_PRESS;
  }
}
