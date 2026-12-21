// Per-tile confirmation and text size live in the /_tile_options sidecar so
// PackedTileV7 stays unchanged. Absent records mean confirmation off and the
// default text size. The Web Admin posts require_confirm, confirm_text and
// text_size on /api/tiles; the global default is POST /api/display/tile-text-size.
import assert from 'node:assert/strict';
import {readRepoFile} from '../../lib/admin-source.mjs';

const options = readRepoFile('src/tiles/config/tile_options.h');
const config = readRepoFile('src/tiles/config/tile_config.cpp');
const header = readRepoFile('src/tiles/config/tile_config.h');
const tiles = readRepoFile('src/web/server/handlers/web_admin_tiles.cpp');
const html = readRepoFile('src/web/server/render/web_admin_html.cpp');
const admin = readRepoFile('src/web/assets/admin.js');
const confirm = readRepoFile('src/ui/popups/confirm/confirm_popup.cpp');
const action = readRepoFile('src/tiles/runtime/tile_action_confirm.cpp');
const i18n = readRepoFile('src/core/i18n/i18n.cpp');
const scene = readRepoFile('src/types/scene/renderer.cpp');
const sw = readRepoFile('src/types/switch/renderer.cpp');
const device = readRepoFile('src/types/device/device_tile.cpp');
const timer = readRepoFile('src/types/timer/renderer.cpp');
const fonts = readRepoFile('src/tiles/runtime/tile_text_size.h');
const compact = readRepoFile('src/tiles/runtime/compact_sensor_layout.h');

assert.ok(options.includes('kConfirmTextMax = 160'));
assert.ok(options.includes('tileTypeCanRequireConfirm'));
assert.ok(header.includes('bool require_confirm = false'));
assert.ok(header.includes('uint8_t text_size = 0'));
assert.ok(config.includes('kTileOptionPathDir = "/_tile_options"'));
assert.ok(config.includes('writeTileOptionsSd(folder_id, grid_idx, tileOptionsRecord(tile))'));
assert.ok(config.includes('applyTileOptionsFromSd(folder_id, grid)'));
assert.ok(config.includes('writeTileOptionsSd(id, i, "")'));

assert.ok(tiles.includes('server.hasArg("require_confirm")'));
assert.ok(tiles.includes('server.hasArg("confirm_text")'));
assert.ok(tiles.includes('server.hasArg("text_size")'));
assert.ok(tiles.includes('"require_confirm"'));
assert.ok(html.includes('_tile_require_confirm'));
assert.ok(html.includes('_tile_confirm_text'));
assert.ok(html.includes('_tile_text_size'));
assert.ok(html.includes('/api/display/tile-text-size') || admin.includes('/api/display/tile-text-size'));
assert.ok(admin.includes('require_confirm'));
assert.ok(admin.includes('confirm_text'));
assert.ok(admin.includes('text_size'));
assert.ok(admin.includes('saveTileTextSize'));

assert.ok(confirm.includes('kConfirmTimeoutMs = 10000'));
assert.ok(confirm.includes('confirm_cancel'));
assert.ok(confirm.includes('confirm_confirm'));
assert.ok(action.includes('confirm_switch_off_fmt'));
assert.ok(scene.includes('tile_action_confirm'));
assert.ok(sw.includes('tile_action_confirm'));
assert.ok(device.includes('tile_action_confirm'));
assert.ok(timer.includes('tile_action_confirm'));
assert.ok(fonts.includes('ui_font_20'));
assert.ok(fonts.includes('ui_font_24'));
assert.ok(compact.includes('smaller_ui_font'));
assert.ok(compact.includes('font->line_height'));
assert.ok(compact.includes('tile_text_size::title_font(tile)'));

for (const text of [
  'Require confirmation',
  'Bestätigung verlangen',
  'Требовать подтверждение',
  'Richiedi conferma',
  'Switch off %s?',
  '%s ausschalten?',
  'Выключить %s?',
  'Spegnere %s?',
]) {
  assert.ok(i18n.includes(text), text);
}

console.log('Tile confirmation and text size: sidecar, API fields, dialog and translations');
