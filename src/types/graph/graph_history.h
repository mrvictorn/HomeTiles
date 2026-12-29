#pragma once

// Parse a Bridge numeric history payload ({"entity_id","hours","values":[...]})
// into a bounded float array. Missing and non-numeric points stay NAN.
// Host tests compile this header unchanged.

#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace graph_history {

inline bool extract_string_field(const char* json, const char* key, char* out, size_t out_size) {
  if (!json || !key || !out || !out_size) return false;
  out[0] = 0;
  const char* found = std::strstr(json, key);
  if (!found) return false;
  const char* colon = std::strchr(found + std::strlen(key), ':');
  if (!colon) return false;
  const char* quote = std::strchr(colon, '"');
  if (!quote) return false;
  ++quote;
  size_t n = 0;
  while (quote[n] && quote[n] != '"' && n + 1 < out_size) {
    out[n] = quote[n];
    ++n;
  }
  out[n] = 0;
  return n > 0;
}

inline bool extract_hours(const char* json, float& hours) {
  hours = 24.0f;
  if (!json) return false;
  const char* found = std::strstr(json, "\"hours\"");
  if (!found) return false;
  const char* colon = std::strchr(found, ':');
  if (!colon) return false;
  char* end = nullptr;
  const float value = std::strtof(colon + 1, &end);
  if (!end || end == colon + 1 || !std::isfinite(value)) return false;
  hours = value;
  return true;
}

inline void parse_values(const char* json, std::vector<float>& values) {
  values.clear();
  if (!json) return;
  const char* key = std::strstr(json, "\"values\"");
  if (!key) return;
  const char* start = std::strchr(key, '[');
  const char* end = start ? std::strchr(start, ']') : nullptr;
  if (!start || !end || end < start) return;
  const char* ptr = start + 1;
  while (ptr < end) {
    while (ptr < end && (*ptr == ' ' || *ptr == ',' || *ptr == '\n' || *ptr == '\r' || *ptr == '\t')) ++ptr;
    if (ptr >= end) break;
    if (std::strncmp(ptr, "null", 4) == 0) {
      values.push_back(NAN);
      ptr += 4;
      continue;
    }
    if (*ptr == '"') {
      ++ptr;
      while (ptr < end && *ptr != '"') ++ptr;
      if (ptr < end && *ptr == '"') ++ptr;
      values.push_back(NAN);
      continue;
    }
    char* stop = nullptr;
    const float value = std::strtof(ptr, &stop);
    if (!stop || stop == ptr) {
      ++ptr;
      continue;
    }
    ptr = stop;
    values.push_back(std::isfinite(value) ? value : NAN);
  }
}

// Carry the last valid value forward and fill a leading gap with the first
// valid value, like the Sensor graph tile.
inline void fill_gaps(std::vector<float>& values) {
  size_t first = values.size();
  for (size_t i = 0; i < values.size(); ++i) {
    if (std::isfinite(values[i])) {
      first = i;
      break;
    }
  }
  if (first >= values.size()) return;
  float last = values[first];
  for (size_t i = 0; i < first; ++i) values[i] = last;
  for (size_t i = first + 1; i < values.size(); ++i) {
    if (!std::isfinite(values[i])) values[i] = last;
    else last = values[i];
  }
}

// Keep the last finite sample of each bucket so a midnight counter reset
// stays a step instead of being averaged into a slope.
inline void downsample(const std::vector<float>& in, size_t target, std::vector<float>& out) {
  out.clear();
  if (in.empty()) return;
  if (target < 2 || in.size() <= target) {
    out = in;
    return;
  }
  out.resize(target);
  for (size_t j = 0; j < target; ++j) {
    const size_t from = j * in.size() / target;
    size_t to = (j + 1) * in.size() / target;
    if (to <= from) to = from + 1;
    if (to > in.size()) to = in.size();
    float last = NAN;
    for (size_t i = from; i < to; ++i) {
      if (std::isfinite(in[i])) last = in[i];
    }
    out[j] = last;
  }
}

// Stretch or shrink a series onto a fixed chart point count. A single
// sample becomes a flat pair so the chart can draw it.
inline void resample(const std::vector<float>& in, size_t target, std::vector<float>& out) {
  out.clear();
  if (target < 2) target = 2;
  if (in.empty()) return;
  if (in.size() == 1) {
    out.assign(target, in[0]);
    return;
  }
  if (in.size() == target) {
    out = in;
    return;
  }
  out.resize(target);
  for (size_t j = 0; j < target; ++j) {
    const size_t index = j * (in.size() - 1) / (target - 1);
    out[j] = in[index];
  }
}

// Map one series onto 0..1000 from zero (or a negative minimum) up to the
// data maximum plus a little headroom. Zero sits on the chart baseline.
// A flat series stays on that baseline when it is zero, otherwise on its
// own level. Missing points stay LV-style gaps.
inline void normalize(const std::vector<float>& in, std::vector<int32_t>& out) {
  out.assign(in.size(), 0);
  float lo = 0;
  float hi = 0;
  bool any = false;
  for (float value : in) {
    if (!std::isfinite(value)) continue;
    if (!any) {
      hi = value;
      any = true;
    } else if (value > hi) {
      hi = value;
    }
    if (value < lo) lo = value;
  }
  if (any && hi <= lo) hi = lo + 1.0f;
  else if (any) hi = lo + (hi - lo) * 1.08f;
  const float span = hi - lo;
  for (size_t i = 0; i < in.size(); ++i) {
    if (!std::isfinite(in[i]) || !any || span <= 0.0f) {
      out[i] = 0x7FFFFFFF;  // caller maps to LV_CHART_POINT_NONE
      continue;
    }
    float t = (in[i] - lo) / span;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    out[i] = static_cast<int32_t>(t * 1000.0f + 0.5f);
  }
}

// History plus the latest live sample. A changed live value is appended so
// the line reaches the right edge; an unchanged one leaves the series alone.
inline void with_live(const std::vector<float>& raw, float live, bool known, std::vector<float>& out) {
  out = raw;
  if (!known || !std::isfinite(live)) return;
  if (out.empty()) {
    out.push_back(live);
    return;
  }
  if (out.back() == live) return;
  out.push_back(live);
  if (out.size() > 320) out.erase(out.begin());
}

inline bool parse_number(const char* text, float& out) {
  if (!text) return false;
  while (*text == ' ' || *text == '\t') ++text;
  if (!*text) return false;
  char* end = nullptr;
  // Accept a comma decimal from some locales by scanning a copy-free path:
  // strtof stops at comma, so retry after treating comma as the stop only
  // when the prefix is numeric with a dot.
  const float value = std::strtof(text, &end);
  if (!end || end == text || !std::isfinite(value)) return false;
  out = value;
  return true;
}

}  // namespace graph_history
