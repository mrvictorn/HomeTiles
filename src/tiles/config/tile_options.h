#pragma once

#include <Arduino.h>

#include "src/types/tile_type.h"
#include "src/types/tile_type_policy.h"

// Per-tile options that do not fit PackedTileV7. Absent sidecar = defaults:
// confirmation off, empty confirmation text, text size inherits the global
// default. Record lines (order free):
//   c1
//   s1 | s2
//   t<custom confirmation text>
namespace tile_options {

static constexpr size_t kConfirmTextMax = 160;
static constexpr size_t kRecordMax = 8 + kConfirmTextMax;
static constexpr uint8_t kTextSizeInherit = 0;
static constexpr uint8_t kTextSizeLarge = 1;
static constexpr uint8_t kTextSizeExtra = 2;
static constexpr uint8_t kTextSizeMax = 2;

inline bool tileTypeCanRequireConfirm(int type) {
  return type == TILE_SCENE || type == TILE_SWITCH || type == TILE_FAN ||
         type == TILE_LOCK || type == TILE_TIMER;
}

inline bool tileTypeHasTextSize(int type) {
  return type != TILE_EMPTY && !isRetiredTileType(static_cast<TileType>(type));
}

inline uint8_t normalizeTextSize(int value) {
  if (value < 0 || value > kTextSizeMax) return kTextSizeInherit;
  return static_cast<uint8_t>(value);
}

inline String normalizeConfirmText(const String& value) {
  const char* text = value.c_str();
  size_t begin = 0;
  size_t end = value.length();
  while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) ++begin;
  while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' ||
                         text[end - 1] == '\r' || text[end - 1] == '\n')) {
    --end;
  }
  if (end <= begin) return String();
  if (end - begin > kConfirmTextMax) end = begin + kConfirmTextMax;
  String out;
  out.reserve(end - begin);
  for (size_t i = begin; i < end; ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 0x20 && c != '\t') continue;
    out += static_cast<char>(c);
  }
  return out;
}

inline String encode(bool require_confirm, uint8_t text_size, const String& confirm_text) {
  String out;
  if (require_confirm) out += "c1\n";
  const uint8_t size = normalizeTextSize(text_size);
  if (size) {
    out += "s";
    out += static_cast<char>('0' + size);
    out += "\n";
  }
  const String text = normalizeConfirmText(confirm_text);
  if (text.length()) {
    out += "t";
    out += text;
  }
  return out;
}

inline void decode(const String& record, bool& require_confirm, uint8_t& text_size,
                   String& confirm_text) {
  require_confirm = false;
  text_size = kTextSizeInherit;
  confirm_text = "";
  const char* text = record.c_str();
  size_t i = 0;
  const size_t n = record.length();
  while (i < n) {
    size_t line_end = i;
    while (line_end < n && text[line_end] != '\n' && text[line_end] != '\r') ++line_end;
    if (line_end > i) {
      const char kind = text[i];
      if (kind == 'c' && line_end == i + 2 && text[i + 1] == '1') {
        require_confirm = true;
      } else if (kind == 's' && line_end == i + 2) {
        text_size = normalizeTextSize(text[i + 1] - '0');
      } else if (kind == 't') {
        String raw;
        raw.reserve(line_end - i - 1);
        for (size_t k = i + 1; k < line_end; ++k) raw += text[k];
        confirm_text = normalizeConfirmText(raw);
      }
    }
    i = line_end;
    while (i < n && (text[i] == '\n' || text[i] == '\r')) ++i;
  }
}

}  // namespace tile_options
