#include "src/tiles/runtime/tile_action_confirm.h"

#include "src/core/config/config_manager.h"
#include "src/core/i18n/i18n.h"
#include "src/tiles/config/tile_options.h"
#include "src/ui/shared/ui_theme.h"

namespace {

const char* action_format(const i18n::Strings& tr, TileConfirmAction action) {
  switch (action) {
    case TileConfirmAction::SwitchOn: return tr.confirm_switch_on_fmt;
    case TileConfirmAction::SwitchOff: return tr.confirm_switch_off_fmt;
    case TileConfirmAction::TurnOn: return tr.confirm_turn_on_fmt;
    case TileConfirmAction::TurnOff: return tr.confirm_turn_off_fmt;
    case TileConfirmAction::Lock: return tr.confirm_lock_fmt;
    case TileConfirmAction::Unlock: return tr.confirm_unlock_fmt;
    case TileConfirmAction::Start: return tr.confirm_start_fmt;
    case TileConfirmAction::Run:
    default: return tr.confirm_run_fmt;
  }
}

}  // namespace

String tile_confirm_message(const Tile& tile, TileConfirmAction action) {
  const String custom = tile_options::normalizeConfirmText(tile.confirm_text);
  if (custom.length()) return custom;
  const auto& tr = i18n::strings(configManager.getConfig().language);
  const char* name = tile.title.length() ? tile.title.c_str() : tr.confirm_unnamed_tile;
  char buf[192];
  snprintf(buf, sizeof(buf), action_format(tr, action), name);
  return String(buf);
}

bool tile_action_confirm(const Tile& tile, TileConfirmAction action,
                         ConfirmPopupAction run, void* context) {
  if (!run) return false;
  if (!tile.require_confirm || !tile_options::tileTypeCanRequireConfirm(tile.type)) {
    run(context);
    return true;
  }
  ConfirmPopupInit init;
  init.title = tile.title.length() ? tile.title : String(i18n::strings(configManager.getConfig().language).confirm_dialog_title);
  init.icon_name = tile.icon_name;
  init.message = tile_confirm_message(tile, action);
  init.bg_color = tile.bg_color ? tile.bg_color : ui_theme::popup_card();
  init.confirm = run;
  init.context = context;
  show_confirm_popup(init);
  return true;
}
