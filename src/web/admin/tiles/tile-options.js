  const CONFIRM_TILE_TYPES = ['2', '5', '24', '26', '30'];

  function tileTypeCanRequireConfirm(typeValue) {
    return CONFIRM_TILE_TYPES.includes(String(typeValue || '0'));
  }

  function syncTileOptionFields(tab) {
    const typeValue = document.getElementById(tab + '_tile_type')?.value || '0';
    const confirmRow = document.getElementById(tab + '_tile_require_confirm_row');
    const textRow = document.getElementById(tab + '_tile_confirm_text_row');
    const allowed = tileTypeCanRequireConfirm(typeValue);
    confirmRow?.classList.toggle('hidden', !allowed);
    const checked = !!document.getElementById(tab + '_tile_require_confirm')?.checked;
    textRow?.classList.toggle('hidden', !allowed || !checked);
  }

  function loadTileOptionFields(tab, data) {
    const sizeEl = document.getElementById(tab + '_tile_text_size');
    if (sizeEl) {
      const size = Number(data?.text_size);
      sizeEl.value = size === 1 || size === 2 ? String(size) : '0';
    }
    const confirmEl = document.getElementById(tab + '_tile_require_confirm');
    if (confirmEl) confirmEl.checked = String(data?.require_confirm || '0') === '1' || data?.require_confirm === true;
    const textEl = document.getElementById(tab + '_tile_confirm_text');
    if (textEl) textEl.value = data?.confirm_text || '';
    syncTileOptionFields(tab);
  }

  function collectTileOptionFields(tab) {
    const typeValue = document.getElementById(tab + '_tile_type')?.value || '0';
    const size = document.getElementById(tab + '_tile_text_size')?.value || '0';
    const confirm = tileTypeCanRequireConfirm(typeValue) &&
      !!document.getElementById(tab + '_tile_require_confirm')?.checked;
    return {
      text_size: size === '1' || size === '2' ? size : '0',
      require_confirm: confirm ? '1' : '0',
      confirm_text: confirm ? (document.getElementById(tab + '_tile_confirm_text')?.value || '') : ''
    };
  }

  function effectiveTileTextSize(tile) {
    const chosen = Number(tile?.text_size);
    if (chosen === 1 || chosen === 2) return chosen;
    const globalSize = Number(globalThis.HOMETILES_TILE_TEXT_SIZE || 0);
    return globalSize === 1 || globalSize === 2 ? globalSize : 0;
  }

  function applyTileTextSizePreview(tileElem, tile) {
    if (!tileElem) return;
    const half = Number(tile?.span_h) === 0.5;
    let size = effectiveTileTextSize(tile);
    if (half && size > 1) size = 1;
    tileElem.dataset.textSize = String(size);
  }

  async function saveTileTextSize(size) {
    const wanted = Number(size) === 1 || Number(size) === 2 ? Number(size) : 0;
    const previous = Number(globalThis.HOMETILES_TILE_TEXT_SIZE || 0);
    const show = value => {
      globalThis.HOMETILES_TILE_TEXT_SIZE = value;
      document.querySelectorAll('.global-tile-text-size button').forEach(button => {
        button.classList.toggle('active', Number(button.dataset.tileTextSize) === value);
      });
      document.querySelectorAll('.tile-grid .tile').forEach(tile => {
        applyTileTextSizePreview(tile, { text_size: tile.dataset.tileTextSize || 0, span_h: tile.dataset.spanH });
      });
    };
    show(wanted);
    try {
      const response = await fetch('/api/display/tile-text-size', {
        method: 'POST',
        headers: {'Content-Type': 'application/x-www-form-urlencoded'},
        body: 'size=' + wanted
      });
      if (!response.ok) throw new Error('HTTP ' + response.status);
    } catch (error) {
      show(previous);
      showNotification(t('networkErrorSave'), false);
    }
  }
