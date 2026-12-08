#include "settings.h"

#include <nlohmann/json.hpp>

#include "paths.h"

namespace p2 {

Ini ini_parse(const std::string& text) {
  Ini ini;
  std::string section;
  for (auto& raw : split(text, '\n')) {
    std::string line = trim(raw);
    if (line.empty() || line[0] == ';' || line[0] == '#') continue;
    if (line.front() == '[' && line.back() == ']') {
      section = trim(line.substr(1, line.size() - 2));
      continue;
    }
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    ini[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
  }
  return ini;
}

std::string ini_dump(const Ini& ini) {
  std::string out;
  for (auto& [sec, kv] : ini) {
    if (!sec.empty()) out += "[" + sec + "]\n";
    for (auto& [k, v] : kv) out += k + "=" + v + "\n";
    out += "\n";
  }
  return out;
}

const std::vector<std::string> kRecompKeys = {
    "resolution_index", "fullscreen",   "vsync",         "show_fps_hud",  "scaling_mode",       "texture_filter",
    "frame_gen",        "framerate_mode", "sim_speed_mode", "gpu_backend",  "internal_scale",     "hd_textures",
    "xbrz_scale",       "shader_preset", "master_volume", "muted",         "audio_quality",      "prompt_style",
    "show_control_hints", "discord_rpc",
    "bind_pad_0", "bind_pad_1", "bind_pad_2", "bind_pad_3", "bind_pad_4", "bind_pad_5", "bind_pad_6", "bind_pad_7",
    "bind_pad_8", "bind_pad_9", "bind_pad_10", "bind_pad_11", "bind_pad_12", "bind_pad_13", "bind_pad_14",
    "bind_pad_15"};

// SDL_GamepadButton defaults for the 16 PSP actions (0 Cross … 15 analog right).
// Same values as the recomp v1.1 writes on first run (analog: 104 up, 105 down, 102 left, 103 right).
static const int kDefaultPad[16] = {0, 1, 2, 3, 9, 10, 6, 4, 11, 12, 13, 14, 104, 105, 102, 103};

GameSettings default_game_settings(GameId g) {
  GameSettings s;
  auto& v = s.v;
  v["resolution_index"] = 4;  // 1920x1080 window
  v["fullscreen"] = 0;
  v["vsync"] = 1;
  v["show_fps_hud"] = 0;
  v["scaling_mode"] = 0;
  v["texture_filter"] = 4;
  v["frame_gen"] = 0;
  v["framerate_mode"] = g == GameId::IS ? 1 : 0;
  v["sim_speed_mode"] = 0;
  v["gpu_backend"] = 1;
  v["internal_scale"] = g == GameId::IS ? 4 : 2;
  v["hd_textures"] = 1;
  v["xbrz_scale"] = 0;
  v["shader_preset"] = 2;
  v["master_volume"] = 100;
  v["muted"] = 0;
  v["audio_quality"] = 1;
  v["prompt_style"] = 0;
  v["show_control_hints"] = 1;
  v["discord_rpc"] = 1;
  for (int i = 0; i < 16; ++i) v["bind_pad_" + std::to_string(i)] = kDefaultPad[i];
  // launcher-only
  v["l_backup_mode"] = 1;  // 0 each launch, 1 daily, 2 off
  v["l_loglevel"] = 0;
  v["l_optlevel"] = 2;  // recompiled code: 0 -Og, 1 -O1, 2 -O2 (chantier G: -O2 menus +11 % IS, +2-3 % EP)
  return s;
}

int GameSettings::get(const std::string& k) const {
  auto it = v.find(k);
  return it == v.end() ? 0 : it->second;
}

static Store g_store;
Store& store() { return g_store; }

static int to_int(const std::string& s, int def) {
  try {
    return std::stoi(s);
  } catch (...) {
    return def;
  }
}

void Store::load() {
  const Paths& P = paths();
  std::string text;
  if (read_file(P.launcher_ini(), text)) {
    auto ini = ini_parse(text);
    auto& m = ini["launcher"];
    LauncherSettings d;
    launcher.lang = m.count("lang") ? m["lang"] : "";
    launcher.glyphs = to_int(m["glyphs"], d.glyphs);
    launcher.motion = to_int(m["motion"], d.motion);
    launcher.sounds = to_int(m.count("sounds") ? m["sounds"] : "1", 1) != 0;
    launcher.ui_volume = to_int(m.count("ui_volume") ? m["ui_volume"] : "6", 6);
    launcher.check_updates = to_int(m.count("check_updates") ? m["check_updates"] : "1", 1) != 0;
    launcher.win_w = to_int(m["win_w"], 0);
    launcher.win_h = to_int(m["win_h"], 0);
    launcher.fullscreen = to_int(m["fullscreen"], 0) != 0;
    launcher.recomp_dir = m["recomp_dir"];
    launcher.recomp_version = m["recomp_version"];
    launcher.last_game = m["last_game"] == "ep" ? "ep" : "is";
  }
  for (int g = 0; g < 2; ++g) game[g] = default_game_settings((GameId)g);
  if (read_file(P.config_ini(), text)) {
    auto ini = ini_parse(text);
    for (int g = 0; g < 2; ++g)
      for (auto& [k, v] : ini[gid_str((GameId)g)]) game[g].v[k] = to_int(v, game[g].get(k));
  }
  if (read_file(P.games_json(), text)) {
    auto j = nlohmann::json::parse(text, nullptr, false);
    for (int g = 0; g < 2 && j.is_object(); ++g) {
      if (!j.contains(gid_str((GameId)g))) continue;
      const auto& o = j.at(gid_str((GameId)g));
      if (!o.is_object()) continue;
      GameState& s = state[g];
      try {  // a hand-edited or damaged games.json must not stop the launcher from starting
        s.iso = o.value("iso", "");
        s.disc_id = o.value("disc_id", "");
        s.iso_sha1 = o.value("iso_sha1", "");
        s.iso_size = o.value("iso_size", (uint64_t)0);
        s.active = o.value("active", -1);
        s.last_session = o.value("last_session", (int64_t)0);
        s.playtime = o.value("playtime", (int64_t)0);
        if (o.contains("variants") && o["variants"].is_array())
          for (auto& v : o["variants"])
            if (v.is_object()) s.variants.push_back({v.value("dir", ""), v.value("patch", "")});
      } catch (const nlohmann::json::exception&) {
      }
      if (s.active >= (int)s.variants.size()) s.active = s.variants.empty() ? -1 : 0;
    }
  }
}

void Store::save_launcher() const {
  Ini ini;
  auto& m = ini["launcher"];
  m["lang"] = launcher.lang;
  m["glyphs"] = std::to_string(launcher.glyphs);
  m["motion"] = std::to_string(launcher.motion);
  m["sounds"] = launcher.sounds ? "1" : "0";
  m["ui_volume"] = std::to_string(launcher.ui_volume);
  m["check_updates"] = launcher.check_updates ? "1" : "0";
  m["win_w"] = std::to_string(launcher.win_w);
  m["win_h"] = std::to_string(launcher.win_h);
  m["fullscreen"] = launcher.fullscreen ? "1" : "0";
  m["recomp_dir"] = launcher.recomp_dir;
  m["recomp_version"] = launcher.recomp_version;
  m["last_game"] = launcher.last_game;
  write_file_atomic(paths().launcher_ini(), ini_dump(ini));
}

void Store::save_games() const {
  Ini ini;
  for (int g = 0; g < 2; ++g)
    for (auto& [k, v] : game[g].v) ini[gid_str((GameId)g)][k] = std::to_string(v);
  write_file_atomic(paths().config_ini(),
                    "; Persona 2 launcher: settings per game. [is] = Innocent Sin, [ep] = Eternal Punishment.\n"
                    "; Keys match the recomp's p2_config.ini; the launcher copies one section before each launch.\n\n" +
                        ini_dump(ini));
  nlohmann::json j;
  for (int g = 0; g < 2; ++g) {
    const GameState& s = state[g];
    auto& o = j[gid_str((GameId)g)];
    o["iso"] = s.iso;
    o["disc_id"] = s.disc_id;
    o["iso_sha1"] = s.iso_sha1;
    o["iso_size"] = s.iso_size;
    o["active"] = s.active;
    o["last_session"] = s.last_session;
    o["playtime"] = s.playtime;
    o["variants"] = nlohmann::json::array();
    for (auto& v : s.variants) o["variants"].push_back({{"dir", v.dir}, {"patch", v.patch}});
  }
  write_file_atomic(paths().games_json(), j.dump(2));
}

}  // namespace p2
