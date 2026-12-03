// Game artwork taken from the user's own disc image (PSP_GAME/PIC1.PNG and ICON0.PNG).
// Nothing from Atlus ships with the launcher: the files are read from the ISO/CSO the user
// provided, or from the disc.iso of an already prepared game folder, and cached in {data}/cache/art.
#pragma once
#include <string>

#include "settings.h"

namespace p2 {

struct GameArt {
  std::string pic1;   // PNG bytes, 480x272 background illustration (empty if unavailable)
  std::string icon0;  // PNG bytes, 144x80 game icon (empty if unavailable)
  bool ok() const { return !pic1.empty() || !icon0.empty(); }
};

// Cached copy if present, otherwise extracted from the game's image. Never throws.
GameArt load_game_art(GameId g);

}  // namespace p2
