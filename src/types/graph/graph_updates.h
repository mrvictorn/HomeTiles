#pragma once

// Loop service of the Graph tiles (renderer.cpp), without LVGL for callers
// that only route states.
namespace graph_tile {
void process_updates();
}
