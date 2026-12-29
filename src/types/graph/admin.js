  // Graph tile (types/graph, type 31): up to three sensor series, each with
  // an optional label and a line colour. The stored record is Tile::flow_entities
  // (graph_entities), one line per series: entity, label, RRGGBB.
  const GRAPH_TILE_TYPE = 31;
  const GRAPH_SERIES_COUNT = 3;
  const GRAPH_DEFAULT_COLORS = ['#F5A524', '#3DDC97', '#4C8DFF'];

  function graphFieldIds(index) {
    const n = index + 1;
    return {
      entity: '_graph_entity_' + n,
      label: '_graph_label_' + n,
      color: '_graph_color_' + n
    };
  }

  function graphDefaultColor(index) {
    return GRAPH_DEFAULT_COLORS[index] || GRAPH_DEFAULT_COLORS[0];
  }

  function graphNormalizeColor(value, index) {
    const text = String(value || '').trim().replace(/^#/, '');
    return /^[0-9a-fA-F]{6}$/.test(text) ? ('#' + text.toUpperCase()) : graphDefaultColor(index);
  }

  function graphParseRecord(record) {
    const lines = String(record || '').split('\n');
    const series = [];
    for (let i = 0; i < GRAPH_SERIES_COUNT; ++i) {
      const parts = String(lines[i] || '').split('\t');
      series.push({
        entity: String(parts[0] || '').trim(),
        label: String(parts[1] || '').trim(),
        color: graphNormalizeColor(parts[2], i)
      });
    }
    return series;
  }

  function graphRecordFromInputs(tab) {
    const series = [];
    for (let i = 0; i < GRAPH_SERIES_COUNT; ++i) {
      const ids = graphFieldIds(i);
      series.push({
        entity: String(document.getElementById(tab + ids.entity)?.value || '').trim(),
        label: String(document.getElementById(tab + ids.label)?.value || '').trim(),
        color: graphNormalizeColor(document.getElementById(tab + ids.color)?.value, i)
      });
    }
    let last = -1;
    series.forEach((item, i) => { if (item.entity) last = i; });
    if (last < 0) return '';
    return series.slice(0, last + 1).map(item => item.entity + '\t' + item.label + '\t' + item.color.replace('#', '')).join('\n');
  }

  function graphSeriesFromData(data) {
    if (data && data.graph_entities) return graphParseRecord(data.graph_entities);
    if (data && data.flow_entities) return graphParseRecord(data.flow_entities);
    const series = [];
    for (let i = 0; i < GRAPH_SERIES_COUNT; ++i) {
      series.push({
        entity: String(data?.['graph_entity_' + (i + 1)] || '').trim(),
        label: String(data?.['graph_label_' + (i + 1)] || '').trim(),
        color: graphNormalizeColor(data?.['graph_color_' + (i + 1)], i)
      });
    }
    return series;
  }

  function loadGraphFields(tab, data) {
    const series = graphSeriesFromData(data);
    for (let i = 0; i < GRAPH_SERIES_COUNT; ++i) {
      const ids = graphFieldIds(i);
      const entity = document.getElementById(tab + ids.entity);
      const label = document.getElementById(tab + ids.label);
      const color = document.getElementById(tab + ids.color);
      if (entity) entity.value = series[i].entity;
      if (label) label.value = series[i].label;
      if (color) color.value = series[i].color;
    }
  }

  function saveGraphFields(tab, formData) {
    formData.append('graph_entities', graphRecordFromInputs(tab));
    for (let i = 0; i < GRAPH_SERIES_COUNT; ++i) {
      const ids = graphFieldIds(i);
      formData.append('graph_entity_' + (i + 1), document.getElementById(tab + ids.entity)?.value || '');
      formData.append('graph_label_' + (i + 1), document.getElementById(tab + ids.label)?.value || '');
      formData.append('graph_color_' + (i + 1), graphNormalizeColor(document.getElementById(tab + ids.color)?.value, i));
    }
  }

  function resetGraphFields(tab) {
    for (let i = 0; i < GRAPH_SERIES_COUNT; ++i) {
      const ids = graphFieldIds(i);
      const entity = document.getElementById(tab + ids.entity);
      const label = document.getElementById(tab + ids.label);
      const color = document.getElementById(tab + ids.color);
      if (entity) entity.value = '';
      if (label) label.value = '';
      if (color) color.value = graphDefaultColor(i);
    }
  }

  function graphPreviewLabel(item) {
    if (item.label) return item.label;
    const entity = String(item.entity || '');
    const dot = entity.indexOf('.');
    return dot >= 0 && entity.slice(dot + 1) ? entity.slice(dot + 1) : entity;
  }

  function graphPreviewValue(entity, sensorMeta) {
    if (!entity) return '--';
    const raw = sensorMeta?.values?.[entity];
    if (raw === undefined || raw === null || raw === '') return '--';
    const text = String(raw).trim();
    const lower = text.toLowerCase();
    if (lower === 'unknown' || lower === 'unavailable' || lower === 'none' || lower === 'null') return '--';
    const unit = String(sensorMeta?.units?.[entity] || '').trim();
    return unit ? (text + ' ' + unit) : text;
  }

  function graphPreviewHtml(tile, sensorMeta) {
    const series = graphSeriesFromData(tile);
    let html = '<div class="graph-tile-legend">';
    series.forEach((item) => {
      if (!item.entity && !item.label) return;
      html += '<div class="graph-tile-series" style="color:' + escapeHtml(item.color) + '">' +
        escapeHtml(graphPreviewLabel(item) + '  ' + graphPreviewValue(item.entity, sensorMeta)) +
        '</div>';
    });
    html += '</div><svg class="graph-tile-chart" viewBox="0 0 100 36" preserveAspectRatio="none" aria-hidden="true">';
    series.forEach((item, index) => {
      if (!item.entity) return;
      const y = 10 + index * 8;
      html += '<polyline fill="none" stroke="' + escapeHtml(item.color) +
        '" stroke-width="2" points="0,' + (28 - index * 4) + ' 25,' + y + ' 50,' + (18 + index * 3) +
        ' 75,' + (12 + index * 5) + ' 100,' + (20 - index * 2) + '"/>';
    });
    html += '</svg>';
    return html;
  }

  function applyGraphPreview(tileElem, tile, sensorMeta) {
    if (!tileElem) return;
    tileElem.classList.add('graph-tile');
    const title = tileElem.querySelector('.tile-title');
    const existing = tileElem.querySelector('.graph-tile-legend');
    if (existing) existing.remove();
    const chart = tileElem.querySelector('.graph-tile-chart');
    if (chart) chart.remove();
    tileElem.insertAdjacentHTML('beforeend', graphPreviewHtml(tile || {}, sensorMeta || sensorMetaCache));
    if (title) title.style.display = '';
  }
