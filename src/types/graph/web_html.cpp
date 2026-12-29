#include "src/types/graph/web_html.h"

#include <cstdio>

#include "src/core/config/config_manager.h"
#include "src/core/i18n/i18n.h"
#include "src/types/graph/graph_series.h"
#include "src/web/server/web_admin_utils.h"

void append_graph_fields_html(String& html, const String& tab_id) {
  const auto& tr = i18n::strings(configManager.getConfig().language);
  html += R"html(
            <!-- Graph Fields -->
            <div id=")html";
  html += tab_id;
  html += R"html(_graph_fields" class="type-fields" data-auto-title=")html";
  appendHtmlEscaped(html, tr.tile_type_graph);
  html += R"html(" data-auto-icon="chart-line">
)html";
  const char* series_labels[graph_series::kMaxSeries] = {tr.graph_series_1, tr.graph_series_2, tr.graph_series_3};
  for (size_t i = 0; i < graph_series::kMaxSeries; ++i) {
    char entity_field[24];
    char label_field[24];
    char color_field[24];
    std::snprintf(entity_field, sizeof(entity_field), "graph_entity_%u", static_cast<unsigned>(i + 1));
    std::snprintf(label_field, sizeof(label_field), "graph_label_%u", static_cast<unsigned>(i + 1));
    std::snprintf(color_field, sizeof(color_field), "graph_color_%u", static_cast<unsigned>(i + 1));
    html += "                ";
    appendEntityPickerField(html, tab_id, entity_field, series_labels[i], "sensors");
    html += "\n                <label for=\"";
    html += tab_id;
    html += "_";
    html += label_field;
    html += "\">";
    appendHtmlEscaped(html, tr.graph_label);
    html += "</label><input type=\"text\" id=\"";
    html += tab_id;
    html += "_";
    html += label_field;
    html += "\" maxlength=\"24\" autocomplete=\"off\">\n                <label for=\"";
    html += tab_id;
    html += "_";
    html += color_field;
    html += "\">";
    appendHtmlEscaped(html, tr.graph_color);
    html += "</label><input type=\"color\" id=\"";
    html += tab_id;
    html += "_";
    html += color_field;
    html += "\" value=\"#";
    char color[8];
    graph_series::format_color(graph_series::kDefaultColor[i], color, sizeof(color));
    html += color;
    html += "\">\n";
  }
  html += R"html(            </div>
)html";
}
