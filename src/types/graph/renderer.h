#pragma once

#include "src/tiles/runtime/tile_renderer.h"

lv_obj_t* render_graph_tile(lv_obj_t* parent, int col, int row, const Tile& tile, uint8_t index,
                            GridType grid_type);

namespace graph_tile {

// A cached entity state changed: mark every Graph tile that shows it.
bool entity_changed(const char* entity_id);
// Loop: redraw marked tiles from the cache and apply kept 24 h days.
void process_updates();
// A 24 h history answer arrived (tile graph queue).
void history_arrived(const char* entity_id, const char* payload);
// Ask for each series' day, like a Sensor graph tile.
void want_history(const Tile& tile);

}  // namespace graph_tile
