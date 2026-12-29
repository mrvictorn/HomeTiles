#include "src/types/graph/web_scripts.h"

#include "src/core/config/config_manager.h"
#include "src/core/i18n/i18n.h"

namespace {

void append_js_string(String& html, const char* value) {
  html += "'";
  for (const char* c = value ? value : ""; *c; ++c) {
    switch (*c) {
      case '\\': html += "\\\\"; break;
      case '\'': html += "\\'"; break;
      case '\r': break;
      case '\n': html += "\\n"; break;
      case '<': html += "\\x3c"; break;
      default: html += *c; break;
    }
  }
  html += "'";
}

}  // namespace

void append_graph_scripts(String& html) {
  const auto& tr = i18n::strings(configManager.getConfig().language);
  html += "\n  <script>\n  const GRAPH_I18N = Object.freeze({\n";
  html += "    defaultName: ";
  append_js_string(html, tr.tile_type_graph);
  html += ",\n  });\n  </script>\n";
}
