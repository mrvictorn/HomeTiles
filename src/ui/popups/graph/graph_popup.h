#pragma once

#include <Arduino.h>
#include <lvgl.h>

#include "src/types/graph/graph_series.h"

struct GraphPopupInit {
  String title;
  String icon_name;
  String record;
  uint32_t bg_color = 0;
  String icon_colors;
};

void show_graph_popup(const GraphPopupInit& init);
void preload_graph_popup();
void hide_graph_popup();
void queue_graph_popup_history(const char* entity_id, const char* payload, size_t len);
void process_graph_popup_queue();
void graph_popup_follow_value(const char* entity_id);
