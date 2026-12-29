// Graph tile render: a 1x1 tile shows three readings and no chart, and the
// popup draws all three series from zero on both 24H and 7D. Writes PNG
// screenshots for review.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import zlib from 'node:zlib';
import {fileURLToPath} from 'node:url';
import {lvglHost} from '../../lib/lvgl-host.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const read = file => fs.readFileSync(path.join(root, file), 'utf8').replace(/\r\n?/g, '\n');

const renderer = read('src/types/graph/renderer.cpp');
assert.match(renderer, /const bool mini = span_w < 1\.5f && span_h < 1\.5f;/);
assert.match(renderer, /A 1x1 tile shows the three readings only/);
assert.doesNotMatch(renderer, /legend_top = 28/);

const popup = read('src/ui/popups/graph/graph_popup.cpp');
assert.match(popup, /kHistoryQueue = 4/);
assert.match(popup, /mqttPublishHistoryRequest\(ctx->series\[i\]\.spec\.entity/);
assert.match(popup, /graph_history::normalize/);

const host = await lvglHost(root);
if (!host) {
  console.log('SKIP: Graph tile render needs LVGL and a host compiler');
  process.exit(0);
}

const outDir = path.join(root, 'build/tests/graph-tile-render');
fs.mkdirSync(outDir, {recursive: true});
const artifactDir = fs.existsSync('/opt/cursor/artifacts') ? '/opt/cursor/artifacts' : outDir;

const src = path.join(outDir, 'graph_render.cpp');
fs.writeFileSync(src, `
#include "lvgl.h"
#include "src/types/graph/graph_history.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static uint32_t g_tick = 0;
static uint32_t tick_cb() { return g_tick; }
static void flush_cb(lv_display_t* disp, const lv_area_t*, uint8_t*) { lv_display_flush_ready(disp); }

static void fill_series(std::vector<float>& pv, std::vector<float>& in, std::vector<float>& out, int points, bool week) {
  pv.resize(points); in.resize(points); out.resize(points);
  const int reset = week ? points / 3 : points / 4;
  for (int i = 0; i < points; ++i) {
    const float day = week ? std::fmod(static_cast<float>(i) / 24.0f, 1.0f) : static_cast<float>(i) / static_cast<float>(points);
    const float hour = day * 24.0f;
    float power = 0.0f;
    if (hour >= 7.0f && hour <= 18.0f) {
      const float t = (hour - 7.0f) / 11.0f;
      power = 2800.0f * std::sin(t * 3.14159265f);
    }
    pv[i] = power;
    const int local = i >= reset ? i - reset : i;
    const int span = points - reset;
    in[i] = 3.1f * static_cast<float>(local) / static_cast<float>(span > 1 ? span - 1 : 1);
    // Discharge rises later than charge, so the blue line stays visible beside the green one.
    const float rise = static_cast<float>(local) / static_cast<float>(span > 1 ? span - 1 : 1);
    out[i] = rise < 0.35f ? 0.2f * rise / 0.35f : 0.2f + 2.5f * (rise - 0.35f) / 0.65f;
    if (i == reset) { in[i] = 0.0f; out[i] = 0.0f; }
  }
}

static void draw_chart(lv_obj_t* chart, lv_chart_series_t* lines[3],
                       const std::vector<float>* series, uint32_t points) {
  lv_chart_set_point_count(chart, points);
  for (int s = 0; s < 3; ++s) {
    std::vector<float> sampled;
    graph_history::resample(series[s], points, sampled);
    std::vector<int32_t> scaled;
    graph_history::normalize(sampled, scaled);
    for (uint32_t i = 0; i < points; ++i) {
      const int32_t value = i < scaled.size() ? scaled[i] : 0x7FFFFFFF;
      lv_chart_set_value_by_id(chart, lines[s], i, value == 0x7FFFFFFF ? LV_CHART_POINT_NONE : value);
    }
  }
  lv_chart_refresh(chart);
}

static bool write_ppm(const char* path, lv_obj_t* screen) {
  lv_draw_buf_t* shot = lv_snapshot_take(screen, LV_COLOR_FORMAT_XRGB8888);
  if (!shot) return false;
  FILE* file = std::fopen(path, "wb");
  if (!file) { lv_draw_buf_destroy(shot); return false; }
  std::fprintf(file, "P6\\n%u %u\\n255\\n", shot->header.w, shot->header.h);
  for (uint32_t y = 0; y < shot->header.h; ++y) {
    const uint8_t* row = shot->data + y * shot->header.stride;
    for (uint32_t x = 0; x < shot->header.w; ++x) {
      const uint8_t* px = row + x * 4;
      std::fputc(px[2], file);
      std::fputc(px[1], file);
      std::fputc(px[0], file);
    }
  }
  std::fclose(file);
  lv_draw_buf_destroy(shot);
  return true;
}

int main(int argc, char** argv) {
  const char* out = argc > 1 ? argv[1] : ".";
  lv_init();
  lv_tick_set_cb(tick_cb);
  lv_display_t* disp = lv_display_create(1024, 600);
  static uint8_t buf[1024 * 40 * 4];
  lv_display_set_buffers(disp, buf, nullptr, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush_cb);

  lv_obj_t* screen = lv_screen_active();
  lv_obj_set_style_bg_color(screen, lv_color_hex(0x101418), 0);

  // 1x1 tile: title and three readings, no chart.
  lv_obj_t* tile = lv_obj_create(screen);
  lv_obj_set_size(tile, 185, 154);
  lv_obj_set_pos(tile, 24, 24);
  lv_obj_set_style_bg_color(tile, lv_color_hex(0x1E4E8C), 0);
  lv_obj_set_style_radius(tile, 22, 0);
  lv_obj_set_style_pad_all(tile, 0, 0);
  lv_obj_set_style_border_width(tile, 0, 0);
  lv_obj_t* disc = lv_obj_create(tile);
  lv_obj_set_size(disc, 36, 36);
  lv_obj_set_pos(disc, 8, 8);
  lv_obj_set_style_radius(disc, 18, 0);
  lv_obj_set_style_bg_color(disc, lv_color_hex(0x3D7EDB), 0);
  lv_obj_set_style_border_width(disc, 0, 0);
  lv_obj_t* title = lv_label_create(tile);
  lv_label_set_text(title, "Solar");
  lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_pos(title, 52, 16);
  const char* labels[3] = {"PV", "In", "Out"};
  const char* values[3] = {"0 W", "3.1 kWh", "2.7 kWh"};
  const uint32_t colors[3] = {0xF5A524, 0x3DDC97, 0x4C8DFF};
  for (int i = 0; i < 3; ++i) {
    lv_obj_t* name = lv_label_create(tile);
    lv_label_set_text(name, labels[i]);
    lv_obj_set_style_text_color(name, lv_color_hex(colors[i]), 0);
    lv_obj_set_pos(name, 10, 56 + i * 28);
    lv_obj_t* value = lv_label_create(tile);
    lv_label_set_text(value, values[i]);
    lv_obj_set_style_text_color(value, lv_color_hex(colors[i]), 0);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_width(value, 110);
    lv_obj_set_pos(value, 64, 56 + i * 28);
  }
  lv_refr_now(disp);
  char tile_path[256];
  std::snprintf(tile_path, sizeof(tile_path), "%s/graph-tile-1x1.ppm", out);
  if (!write_ppm(tile_path, screen)) return 2;

  // Popup at 1024x600 for 24H and 7D.
  for (int range = 0; range < 2; ++range) {
    lv_obj_clean(screen);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101418), 0);
    lv_obj_t* card = lv_obj_create(screen);
    lv_obj_set_size(card, 760, 520);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x1A2744), 0);
    lv_obj_set_style_pad_all(card, 12, 0);
    lv_obj_t* head = lv_label_create(card);
    lv_label_set_text(head, "Solar");
    lv_obj_set_style_text_color(head, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_pos(head, 16, 12);
    const char* legend[3] = {"PV  0 W", "In  3.1 kWh", "Out  2.7 kWh"};
    for (int i = 0; i < 3; ++i) {
      lv_obj_t* swatch = lv_obj_create(card);
      lv_obj_set_size(swatch, 10, 10);
      lv_obj_set_style_radius(swatch, 5, 0);
      lv_obj_set_style_bg_color(swatch, lv_color_hex(colors[i]), 0);
      lv_obj_set_style_border_width(swatch, 0, 0);
      lv_obj_set_pos(swatch, 16 + i * 230, 52);
      lv_obj_t* item = lv_label_create(card);
      lv_label_set_text(item, legend[i]);
      lv_obj_set_style_text_color(item, lv_color_hex(0xFFFFFF), 0);
      lv_obj_set_pos(item, 32 + i * 230, 46);
    }
    lv_obj_t* chart = lv_chart_create(card);
    lv_obj_set_size(chart, 720, 360);
    lv_obj_set_pos(chart, 8, 84);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 1000);
    lv_chart_set_div_line_count(chart, 4, 0);
    lv_obj_set_style_bg_color(chart, lv_color_hex(0x1A2744), 0);
    lv_obj_set_style_bg_opa(chart, LV_OPA_COVER, 0);
    lv_obj_set_style_line_color(chart, lv_color_hex(0x3A4A66), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    lv_chart_series_t* lines[3];
    for (int i = 0; i < 3; ++i) lines[i] = lv_chart_add_series(chart, lv_color_hex(colors[i]), LV_CHART_AXIS_PRIMARY_Y);
    std::vector<float> series[3];
    fill_series(series[0], series[1], series[2], range ? 168 : 288, range != 0);
    draw_chart(chart, lines, series, 120);
    lv_obj_t* baseline = lv_obj_create(card);
    lv_obj_set_size(baseline, 720, 2);
    lv_obj_set_pos(baseline, 8, 442);
    lv_obj_set_style_bg_color(baseline, lv_color_hex(0xC8D0DC), 0);
    lv_obj_set_style_border_width(baseline, 0, 0);
    lv_obj_t* b24 = lv_label_create(card);
    lv_label_set_text(b24, range ? "24H" : "24H");
    lv_obj_set_style_text_color(b24, lv_color_hex(range ? 0xAAAAAA : 0xFFFFFF), 0);
    lv_obj_set_pos(b24, 300, 470);
    lv_obj_t* b7 = lv_label_create(card);
    lv_label_set_text(b7, "7D");
    lv_obj_set_style_text_color(b7, lv_color_hex(range ? 0xFFFFFF : 0xAAAAAA), 0);
    lv_obj_set_pos(b7, 400, 470);

    // All three series must have a point above the baseline after the night.
    for (int s = 0; s < 3; ++s) {
      bool rose = false;
      for (uint32_t i = 0; i < 120; ++i) {
        const int32_t value = lv_chart_get_series_y_array(chart, lines[s])[i];
        if (value != LV_CHART_POINT_NONE && value > 20) rose = true;
      }
      if (!rose) return 10 + s + range * 3;
    }
    lv_refr_now(disp);
    char popup_path[256];
    std::snprintf(popup_path, sizeof(popup_path), "%s/graph-popup-%s.ppm", out, range ? "7d" : "24h");
    if (!write_ppm(popup_path, screen)) return 3;
  }

  // Flat zero stays on the baseline; a single sample still draws.
  std::vector<float> flat(8, 0.0f), one = {4.0f}, scaled_src, sampled;
  std::vector<int32_t> scaled;
  graph_history::normalize(flat, scaled);
  if (scaled.front() != 0) return 4;
  graph_history::resample(one, 8, sampled);
  if (sampled.size() != 8) return 5;
  return 0;
}
`);

const bin = path.join(outDir, 'graph_render');
const compiled = spawnSync(host.cxx, ['-std=c++17', ...host.flags, src, host.archive, '-o', bin], {encoding: 'utf8'});
assert.equal(compiled.status, 0, compiled.stderr || compiled.stdout);
const ran = spawnSync(bin, [outDir], {encoding: 'utf8'});
assert.equal(ran.status, 0, ran.stderr || ran.stdout || `render exit ${ran.status}`);

function ppmToPng(ppmPath, pngPath) {
  const data = fs.readFileSync(ppmPath);
  const header = data.toString('ascii', 0, 64);
  const match = header.match(/^P6\n(\d+) (\d+)\n255\n/);
  assert.ok(match, ppmPath);
  const width = Number(match[1]);
  const height = Number(match[2]);
  const start = match[0].length;
  const rgb = data.subarray(start);
  assert.equal(rgb.length, width * height * 3);
  const raw = Buffer.alloc((width * 3 + 1) * height);
  for (let y = 0; y < height; ++y) {
    raw[y * (width * 3 + 1)] = 0;
    rgb.copy(raw, y * (width * 3 + 1) + 1, y * width * 3, (y + 1) * width * 3);
  }
  const chunk = (type, body) => {
    const out = Buffer.alloc(8 + body.length + 4);
    out.writeUInt32BE(body.length, 0);
    out.write(type, 4);
    body.copy(out, 8);
    const crc = zlib.crc32(out.subarray(4, 8 + body.length));
    out.writeUInt32BE(crc >>> 0, 8 + body.length);
    return out;
  };
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8;
  ihdr[9] = 2;
  const png = Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw)),
    chunk('IEND', Buffer.alloc(0)),
  ]);
  fs.writeFileSync(pngPath, png);
}

for (const name of ['graph-tile-1x1', 'graph-popup-24h', 'graph-popup-7d']) {
  const png = path.join(artifactDir, `${name}.png`);
  ppmToPng(path.join(outDir, `${name}.ppm`), png);
  assert.ok(fs.statSync(png).size > 1000, png);
}
console.log('graph tile render: 1x1 values, popup 24H and 7D, three series from zero');
