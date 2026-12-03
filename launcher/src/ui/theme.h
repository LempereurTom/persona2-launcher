// IS / EP palettes (launcher/themes/*.json, from UI-SPEC §1). No Atlus asset.
#pragma once
#include <nlohmann/json.hpp>
#include <string>

#include "ui/gfx.h"
#include "util.h"

namespace p2::ui {

struct Theme {
  std::string id, name, kanji, subtitle;
  Col c, c2, cd, fg, fgi, ft, bt, on, ink, f1, f2, gs;
  SDL_Texture* bg = nullptr;
  SDL_Texture* icon = nullptr;  // ICON0 from the user's disc, if any
};

inline Theme load_theme(const std::string& sym) {
  Theme t;
  auto j = nlohmann::json::parse(std::string(p2::asset(sym)), nullptr, false);
  auto s = [&](const char* k) { return j.is_object() ? j.value(k, std::string("#000000")) : std::string("#000000"); };
  t.id = s("id");
  t.name = s("name");
  t.kanji = s("kanji");
  t.subtitle = s("subtitle");
  t.c = hex(s("c"));
  t.c2 = hex(s("c2"));
  t.cd = hex(s("cd"));
  t.fg = hex(s("fg"));
  t.fgi = hex(s("fgi"));
  t.ft = hex(s("ft"));
  t.bt = hex(s("bt"));
  t.on = hex(s("on"));
  t.ink = hex(s("ink"));
  t.f1 = hex(s("f1"));
  t.f2 = hex(s("f2"));
  t.gs = hex(s("gs"));
  return t;
}

}  // namespace p2::ui
