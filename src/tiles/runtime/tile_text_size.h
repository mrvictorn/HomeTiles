#pragma once

#include <lvgl.h>

#include "src/core/config/config_manager.h"
#include "src/tiles/config/tile_config.h"
#include "src/tiles/config/tile_options.h"
#include "src/tiles/runtime/tile_renderer_fonts.h"
#include "src/fonts/ui_fonts.h"

// Per-tile and global tile text size. 0 Default, 1 Large, 2 Extra large.
// A tile value of 0 inherits the global default. Half-height tiles step down
// so the title and value stay inside the header row. Bundled fonts only.
namespace tile_text_size {

inline uint8_t global_level() {
  return tile_options::normalizeTextSize(configManager.getConfig().tile_text_size);
}

inline uint8_t effective(const Tile& tile) {
  const uint8_t chosen = tile_options::normalizeTextSize(tile.text_size);
  return chosen ? chosen : global_level();
}

inline uint8_t clamp_for_tile(const Tile& tile, uint8_t level) {
  if (tile.span_h > 0.0f && tile.span_h < 1.0f && level > tile_options::kTextSizeLarge) {
    return tile_options::kTextSizeLarge;
  }
  return level;
}

inline const lv_font_t* title_font_for_level(uint8_t level) {
  switch (level) {
    case tile_options::kTextSizeLarge:
#if defined(DEVICE_LAYOUT_1024X600)
      return &ui_font_20;
#elif defined(DEVICE_LAYOUT_480X480)
      return &ui_font_16;
#else
      return &ui_font_24;
#endif
    case tile_options::kTextSizeExtra:
#if defined(DEVICE_LAYOUT_1024X600)
      return &ui_font_24;
#elif defined(DEVICE_LAYOUT_480X480)
      return &ui_font_20;
#else
      return &ui_font_28;
#endif
    default:
      return tile_layout::header_title_font();
  }
}

inline const lv_font_t* value_font_for_level(uint8_t level, const lv_font_t* fallback) {
  switch (level) {
    case tile_options::kTextSizeLarge:
      return tile_layout::content_font_32();
    case tile_options::kTextSizeExtra:
      return tile_layout::content_font_40();
    default:
      return fallback;
  }
}

inline const lv_font_t* title_font(const Tile& tile) {
  return title_font_for_level(clamp_for_tile(tile, effective(tile)));
}

inline const lv_font_t* value_font(const Tile& tile, const lv_font_t* fallback) {
  return value_font_for_level(clamp_for_tile(tile, effective(tile)), fallback);
}

}  // namespace tile_text_size
