#pragma once

// A Graph tile's series (types/graph): up to three Home Assistant sensors,
// each with an optional label and a line colour. The record lives in
// Tile::flow_entities (/_tile_flow_entities), one line per series, tab
// separated:
//
//   <entity>\t<label>\t<RRGGBB>
//
// An empty label takes the entity's friendly name, then a short id. An empty
// or invalid colour takes the series default. Trailing empty series are
// dropped, so "" means none at all. PackedTileV7 is unchanged.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace graph_series {

constexpr size_t kMaxSeries = 3;
constexpr size_t kMaxEntity = 96;
constexpr size_t kMaxLabel = 24;
constexpr size_t kMaxRecord = kMaxSeries * (kMaxEntity + 1 + kMaxLabel + 1 + 6 + 1);

// Distinct defaults: amber, green, blue.
constexpr uint32_t kDefaultColor[kMaxSeries] = {0xF5A524, 0x3DDC97, 0x4C8DFF};

struct Series {
  char entity[kMaxEntity] = {};
  char label[kMaxLabel] = {};
  uint32_t color = 0;
};

inline bool is_hex(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

inline uint32_t parse_color(const char* text, uint32_t fallback) {
  if (!text) return fallback;
  if (text[0] == '#') ++text;
  uint32_t value = 0;
  for (int i = 0; i < 6; ++i) {
    const char c = text[i];
    if (!is_hex(c)) return fallback;
    value <<= 4;
    if (c >= '0' && c <= '9') value |= static_cast<uint32_t>(c - '0');
    else if (c >= 'a' && c <= 'f') value |= static_cast<uint32_t>(c - 'a' + 10);
    else value |= static_cast<uint32_t>(c - 'A' + 10);
  }
  return text[6] ? fallback : value;
}

inline void format_color(uint32_t color, char* out, size_t out_size) {
  if (!out || out_size < 7) return;
  std::snprintf(out, out_size, "%06X", static_cast<unsigned>(color & 0xFFFFFFu));
}

inline void copy_trim(char* out, size_t out_size, const char* begin, const char* end) {
  if (!out || !out_size) return;
  while (begin < end && (*begin == ' ' || *begin == '\t')) ++begin;
  while (end > begin && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) --end;
  size_t n = static_cast<size_t>(end - begin);
  if (n >= out_size) n = out_size - 1;
  if (n) std::memcpy(out, begin, n);
  out[n] = 0;
}

inline void parse_line(const char* line, size_t index, Series& out) {
  out = Series{};
  out.color = kDefaultColor[index < kMaxSeries ? index : 0];
  if (!line) return;
  const char* tab1 = std::strchr(line, '\t');
  const char* entity_end = tab1 ? tab1 : line + std::strlen(line);
  copy_trim(out.entity, sizeof(out.entity), line, entity_end);
  if (!tab1) return;
  const char* tab2 = std::strchr(tab1 + 1, '\t');
  const char* label_end = tab2 ? tab2 : tab1 + 1 + std::strlen(tab1 + 1);
  copy_trim(out.label, sizeof(out.label), tab1 + 1, label_end);
  if (!tab2) return;
  char color[8] = {};
  copy_trim(color, sizeof(color), tab2 + 1, tab2 + 1 + std::strlen(tab2 + 1));
  out.color = parse_color(color, out.color);
}

// Parse up to kMaxSeries lines. Returns the count of series that have an entity.
inline size_t parse(const char* record, Series* out, size_t capacity) {
  if (!out || !capacity) return 0;
  size_t filled = 0;
  size_t index = 0;
  const char* cursor = record ? record : "";
  while (index < capacity && index < kMaxSeries) {
    const char* end = std::strchr(cursor, '\n');
    char line[kMaxEntity + kMaxLabel + 16];
    const char* stop = end ? end : cursor + std::strlen(cursor);
    copy_trim(line, sizeof(line), cursor, stop);
    parse_line(line, index, out[index]);
    if (out[index].entity[0]) filled = index + 1;
    ++index;
    if (!end) break;
    cursor = end + 1;
  }
  for (; index < capacity && index < kMaxSeries; ++index) {
    out[index] = Series{};
    out[index].color = kDefaultColor[index];
  }
  return filled;
}

inline void append_series(char* record, size_t record_size, const Series& series, bool first) {
  if (!record || !record_size) return;
  const size_t used = std::strlen(record);
  if (used + 1 >= record_size) return;
  char color[8];
  format_color(series.color, color, sizeof(color));
  std::snprintf(record + used, record_size - used, "%s%s\t%s\t%s", first ? "" : "\n",
                series.entity, series.label, color);
}

// Rewrite a record with trimmed fields, default colours and no trailing empty
// series. Invalid entity ids become empty.
inline void normalize_record(const char* in, char* out, size_t out_size) {
  if (!out || !out_size) return;
  out[0] = 0;
  Series series[kMaxSeries];
  parse(in, series, kMaxSeries);
  size_t last = 0;
  for (size_t i = 0; i < kMaxSeries; ++i) {
    if (series[i].entity[0]) last = i + 1;
  }
  for (size_t i = 0; i < last; ++i) append_series(out, out_size, series[i], i == 0);
}

// Entity ids only, one per line, for MQTT subscriptions and the Bridge
// declaration. Labels and colours stay in the stored record.
inline void entity_lines(const char* record, char* out, size_t out_size) {
  if (!out || !out_size) return;
  out[0] = 0;
  Series series[kMaxSeries];
  parse(record, series, kMaxSeries);
  bool first = true;
  for (size_t i = 0; i < kMaxSeries; ++i) {
    if (!series[i].entity[0]) continue;
    const size_t used = std::strlen(out);
    std::snprintf(out + used, out_size - used, "%s%s", first ? "" : "\n", series[i].entity);
    first = false;
  }
}

inline const char* display_label(const Series& series) {
  if (series.label[0]) return series.label;
  if (!series.entity[0]) return "";
  const char* dot = std::strchr(series.entity, '.');
  return dot && dot[1] ? dot + 1 : series.entity;
}

}  // namespace graph_series
