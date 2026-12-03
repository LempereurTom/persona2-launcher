#include "art.h"

#include "iso.h"
#include "paths.h"
#include "util.h"

namespace p2 {

static const char* kPic1 = "PIC1.PNG";
static const char* kIcon0 = "ICON0.PNG";

static bool is_png(const std::string& s) { return s.size() > 8 && s.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0; }

GameArt load_game_art(GameId g) {
  GameArt a;
  const GameState& st = store().st(g);
  std::string key = st.disc_id.empty() ? std::string(gid_str(g)) : st.disc_id;
  fs::path dir = paths().cache() / "art" / key;
  std::error_code ec;
  if (fs::exists(dir / kPic1, ec) || fs::exists(dir / kIcon0, ec)) {
    read_file(dir / kPic1, a.pic1);
    read_file(dir / kIcon0, a.icon0);
    if (!is_png(a.pic1)) a.pic1.clear();
    if (!is_png(a.icon0)) a.icon0.clear();
    return a;
  }
  // Source: the image the user picked, then the disc.iso of every prepared folder.
  std::vector<fs::path> sources;
  if (!st.iso.empty()) sources.push_back(u8path(st.iso));
  if (const Variant* v = st.cur()) sources.push_back(u8path(v->dir) / "disc.iso");
  for (auto& v : st.variants) sources.push_back(u8path(v.dir) / "disc.iso");
  for (auto& src : sources) {
    if (!fs::is_regular_file(src, ec)) continue;
    auto disc = open_disc(src, nullptr);
    if (!disc) continue;
    std::string sfo;
    if (!disc->read_file("/PSP_GAME/PARAM.SFO", sfo)) continue;
    auto kv = parse_sfo(sfo);
    if (!st.disc_id.empty() && kv["DISC_ID"] != st.disc_id) continue;  // another edition: skip
    disc->read_file("/PSP_GAME/PIC1.PNG", a.pic1);
    disc->read_file("/PSP_GAME/ICON0.PNG", a.icon0);
    if (!is_png(a.pic1)) a.pic1.clear();
    if (!is_png(a.icon0)) a.icon0.clear();
    if (!a.ok()) continue;
    fs::create_directories(dir, ec);
    if (!a.pic1.empty()) write_file_atomic(dir / kPic1, a.pic1);
    if (!a.icon0.empty()) write_file_atomic(dir / kIcon0, a.icon0);
    break;
  }
  return a;
}

}  // namespace p2
