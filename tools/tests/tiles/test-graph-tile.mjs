// Graph tile (31, types/graph): a multi-series line chart with up to three
// Home Assistant sensors. Stable type ID, sidecar record, Web Admin fields,
// history reuse, independent series scales, popup ranges, and translations.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const read = file => fs.readFileSync(path.join(root, file), 'utf8').replace(/\r\n?/g, '\n');

assert.match(read('src/types/tile_type.h'), /TILE_TIMER = 30,\n(?:\s*\/\/.*\n)*\s*TILE_GRAPH = 31\n\};/,
             'TILE_GRAPH is appended as 31');
const registry = read('src/types/types_registry.cpp');
assert.match(registry, /\{\s*TILE_GRAPH,\s*"Graph",\s*"graph",\s*"graph",\s*"graph",\s*nullptr,\s*"loadGraphFields",\s*"saveGraphFields",\s*"resetGraphFields",\s*0x2A2A2A,\s*false,\s*render_graph_wrapper,\s*apply_graph_wrapper,\s*append_graph_fields_wrapper,\s*append_graph_styles,\s*append_graph_scripts\s*\}/);
assert.match(registry, /case TILE_GRAPH: return tr\.tile_type_graph;/);
assert.match(read('src/types/tile_type_policy.h'), /type == TILE_GRAPH;/);
assert.match(read('src/tiles/config/tile_config.h'), /type == TILE_GRAPH;/);
assert.match(read('src/tiles/config/tile_config.h'), /graph_series::normalize_record/);
assert.match(read('src/web/server/handlers/web_admin_tiles.cpp'), /graph_entities/);
assert.match(read('src/web/server/handlers/web_admin_tiles.cpp'), /graph_entity_/);
assert.ok(JSON.parse(read('src/web/admin/bundle.json')).sources.includes('src/types/graph/admin.js'));

const handler = read('src/types/graph/web_handler.cpp');
assert.match(handler, /graph_entities/);
assert.match(handler, /graph_entity_%u/);
assert.match(handler, /graph_label_%u/);
assert.match(handler, /graph_color_%u/);

const html = read('src/types/graph/web_html.cpp');
assert.match(html, /appendEntityPickerField\(html, tab_id, entity_field, series_labels\[i\], "sensors"\)/);
assert.match(html, /graph_label_%u/);
assert.match(html, /type=\\"color\\"/);

const renderer = read('src/types/graph/renderer.cpp');
assert.match(renderer, /tile_graph_days::want/);
assert.match(renderer, /request_tile_graph_history/);
assert.match(renderer, /graph_history::normalize/);
assert.match(renderer, /const bool mini = span_w < 1\.5f && span_h < 1\.5f;/);
assert.match(renderer, /if \(!mini\)/);
assert.match(renderer, /tile_header::corner_title/);
assert.match(renderer, /LV_LABEL_LONG_CLIP/);
assert.match(renderer, /show_graph_popup/);
assert.doesNotMatch(renderer, /Unknown/);

const popup = read('src/ui/popups/graph/graph_popup.cpp');
assert.match(popup, /kChartPoints = 120/);
assert.match(popup, /kHistoryQueue = 4/);
assert.match(popup, /graph_history::normalize/);
assert.match(popup, /hours == 168 \? 60 : 5/);
assert.match(popup, /binary_sensor_label\(configManager.getConfig\(\)\.language, 6\)/);
assert.match(popup, /binary_sensor_label\(configManager.getConfig\(\)\.language, 7\)/);
assert.doesNotMatch(popup, /binary_activity/);
assert.match(popup, /create_popup_body/);
assert.match(read('src/ui/navigation/view_navigation.cpp'), /hide_graph_popup\(\);/);
assert.match(read('src/ui/ui_manager.cpp'), /preload_graph_popup\(\);/);
assert.match(read('HomeTiles.ino'), /process_graph_popup_queue\(\);/);
assert.match(read('src/tiles/runtime/tile_renderer.cpp'), /graph_tile::history_arrived/);
assert.match(read('src/network/mqtt/mqtt_handlers.cpp'), /queue_graph_popup_history/);

const admin = read('src/types/graph/admin.js');
assert.match(admin, /function loadGraphFields/);
assert.match(admin, /function saveGraphFields/);
assert.match(admin, /function resetGraphFields/);
assert.match(admin, /GRAPH_DEFAULT_COLORS = \['#F5A524', '#3DDC97', '#4C8DFF'\]/);
assert.match(read('src/web/admin/tiles/editor.js'), /_graph_entity_/);
assert.match(read('src/web/admin/tiles/import-export.js'), /safeType === 31/);
assert.match(read('src/web/admin/tiles/live-preview.js'), /previewKind === 'graph'/);
assert.match(read('src/web/admin/tiles/grid-preview.js'), /previewKind === 'graph'/);

const i18n = read('src/core/i18n/i18n.h');
for (const key of ['tile_type_graph', 'graph_series_1', 'graph_series_2', 'graph_series_3', 'graph_label', 'graph_color']) {
  assert.match(i18n, new RegExp(`const char\\* ${key};`));
}

const work = fs.mkdtempSync(path.join(os.tmpdir(), 'graph-tile-'));
const src = path.join(work, 'graph_host.cpp');
fs.writeFileSync(src, `
#include "src/types/graph/graph_series.h"
#include "src/types/graph/graph_history.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
int main() {
  const char* record =
      "sensor.deye_sun_6k_pv_power\\tPV\\tF5A524\\n"
      "sensor.deye_sun_6k_today_battery_charge\\tIn\\t3DDC97\\n"
      "sensor.deye_sun_6k_today_battery_discharge\\tOut\\t4C8DFF";
  graph_series::Series series[3];
  assert(graph_series::parse(record, series, 3) == 3);
  assert(std::strcmp(series[0].entity, "sensor.deye_sun_6k_pv_power") == 0);
  assert(std::strcmp(series[1].label, "In") == 0);
  assert(series[2].color == 0x4C8DFF);
  char entities[graph_series::kMaxRecord];
  graph_series::entity_lines(record, entities, sizeof(entities));
  assert(std::strstr(entities, "sensor.deye_sun_6k_pv_power"));
  assert(!std::strchr(entities, '\\t'));
  std::vector<float> values;
  graph_history::parse_values("{\\"entity_id\\":\\"sensor.pv\\",\\"hours\\":24,\\"values\\":[1,null,3]}", values);
  assert(values.size() == 3);
  graph_history::fill_gaps(values);
  assert(values[1] == 1.0f);
  std::vector<int32_t> scaled;
  graph_history::normalize(values, scaled);
  assert(scaled.front() > 0);
  assert(scaled.back() > scaled.front());
  std::vector<float> zeros = {0.0f, 0.0f, 0.0f};
  graph_history::normalize(zeros, scaled);
  assert(scaled.front() == 0 && scaled.back() == 0);
  std::vector<float> ramp = {0.0f, 1.5f, 3.0f};
  graph_history::normalize(ramp, scaled);
  assert(scaled.front() == 0);
  assert(scaled.back() < 1000);
  std::vector<float> live;
  graph_history::with_live(values, 4.0f, true, live);
  assert(live.size() == 4 && live.back() == 4.0f);
  graph_history::with_live(live, 4.0f, true, live);
  assert(live.size() == 4);
  float hours = 0;
  assert(graph_history::extract_hours("{\\"hours\\":168}", hours) && hours == 168.0f);
  return 0;
}
`);
const bin = path.join(work, 'graph_host');
const compiled = spawnSync('g++', ['-std=c++17', '-I', root, src, '-o', bin], {encoding: 'utf8'});
assert.equal(compiled.status, 0, compiled.stderr || compiled.stdout);
const ran = spawnSync(bin, {encoding: 'utf8'});
assert.equal(ran.status, 0, ran.stderr || ran.stdout);
console.log('graph tile: type 31, three series, history parse, normalize, Web Admin fields');
