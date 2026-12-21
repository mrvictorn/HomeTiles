#pragma once

#include "src/tiles/config/tile_config.h"
#include "src/ui/popups/confirm/confirm_popup.h"

enum class TileConfirmAction : uint8_t {
  Run,
  SwitchOn,
  SwitchOff,
  TurnOn,
  TurnOff,
  Lock,
  Unlock,
  Start
};

// Runs `action` at once when the tile does not require confirmation.
// Otherwise opens the confirmation dialog; the action runs only on Confirm.
bool tile_action_confirm(const Tile& tile, TileConfirmAction action,
                         ConfirmPopupAction run, void* context);
String tile_confirm_message(const Tile& tile, TileConfirmAction action);
