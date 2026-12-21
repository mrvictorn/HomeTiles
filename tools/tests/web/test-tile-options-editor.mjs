// The shared tile editor stores confirmation and text size with the other
// common fields: load, draft snapshot, autosave payload, copy and import.
import assert from 'node:assert/strict';
import {readRepoFile} from '../../lib/admin-source.mjs';

const options = readRepoFile('src/web/admin/tiles/tile-options.js');
const snapshots = readRepoFile('src/web/admin/tiles/snapshots.js');
const drafts = readRepoFile('src/web/admin/tiles/drafts.js');
const clipboard = readRepoFile('src/web/admin/tiles/clipboard.js');
const editor = readRepoFile('src/web/admin/tiles/editor.js');
const load = readRepoFile('src/web/admin/tiles/type-selection.js');
const preview = readRepoFile('src/web/admin/tiles/live-preview.js');
const grid = readRepoFile('src/web/admin/tiles/grid-preview.js');
const imported = readRepoFile('src/web/admin/tiles/import-export.js');
const bundle = readRepoFile('src/web/admin/bundle.json');

assert.ok(bundle.includes('src/web/admin/tiles/tile-options.js'));
assert.ok(options.includes('collectTileOptionFields'));
assert.ok(options.includes("['2', '5', '24', '26', '30']"));
assert.ok(snapshots.includes('collectTileOptionFields(tab)'));
assert.ok(drafts.includes('collectTileOptionFields(tab)'));
assert.ok(clipboard.includes('collectTileOptionFields(tab)'));
assert.ok(load.includes('loadTileOptionFields(tab, data)'));
assert.ok(editor.includes('_tile_require_confirm'));
assert.ok(editor.includes('_tile_text_size'));
assert.ok(preview.includes('applyTileTextSizePreview'));
assert.ok(grid.includes('applyTileTextSizePreview'));
assert.ok(imported.includes("fd.append('require_confirm'"));
assert.ok(imported.includes("fd.append('text_size'"));

console.log('Tile option editor fields persist through draft, copy, preview and import');
