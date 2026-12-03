#include "i18n.h"

#include <SDL3/SDL.h>

#include <map>
#include <nlohmann/json.hpp>

#include "paths.h"
#include "util.h"

namespace p2 {

const std::vector<std::string> kLangs = {"fr", "en", "it", "es", "de", "pt-BR"};
const std::vector<std::string> kLangNames = {"Français", "English", "Italiano", "Español", "Deutsch",
                                             "Português (Brasil)"};

static std::map<std::string, std::string> g_cur, g_en;
static std::string g_lang = "en";

static std::map<std::string, std::string> load(const std::string& lang) {
  std::map<std::string, std::string> m;
  std::string sym = lang == "pt-BR" ? "i18n_ptbr" : "i18n_" + lang;
  std::string text(asset(sym));
  // A file next to the exe (i18n/<lang>.json) overrides the embedded one: community translations.
  std::string ext;
  if (read_file(paths().exe_dir / "i18n" / (lang + ".json"), ext)) text = ext;
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_object())
    for (auto& [k, v] : j.items())
      if (v.is_string()) m[k] = v.get<std::string>();
  return m;
}

void i18n_init(const std::string& lang) {
  g_en = load("en");
  i18n_set(lang);
}

void i18n_set(const std::string& lang) {
  g_lang = "en";
  for (auto& l : kLangs)
    if (l == lang) g_lang = lang;
  g_cur = load(g_lang);
}

const std::string& i18n_lang() { return g_lang; }
int i18n_index() {
  for (size_t i = 0; i < kLangs.size(); ++i)
    if (kLangs[i] == g_lang) return (int)i;
  return 1;
}
bool decimal_comma() { return g_lang != "en"; }

std::string expand(const std::string& text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '{') {
      size_t j = text.find('}', i);
      if (j != std::string::npos) {
        std::string k = text.substr(i + 1, j - i - 1);
        const std::string* v = nullptr;
        if (auto it = g_cur.find(k); it != g_cur.end()) v = &it->second;
        else if (auto it2 = g_en.find(k); it2 != g_en.end()) v = &it2->second;
        if (v) {
          out += *v;
          i = j;
          continue;
        }
      }
    }
    out += text[i];
  }
  return out;
}

std::string tr(const std::string& key) {
  auto it = g_cur.find(key);
  if (it != g_cur.end()) return expand(it->second);
  it = g_en.find(key);
  if (it != g_en.end()) return expand(it->second);
  return key;
}

std::string trf(const std::string& key, std::initializer_list<std::pair<const char*, std::string>> vars) {
  std::string s = tr(key);
  for (auto& [k, v] : vars) s = replace_all(s, std::string("{") + k + "}", v);
  return s;
}

std::string fmt_int(long long v) {
  std::string digits = std::to_string(v < 0 ? -v : v), out;
  const char* sep = g_lang == "en" ? "," : (g_lang == "fr" ? "\xE2\x80\xAF" : ".");
  int c = 0;
  for (int i = (int)digits.size() - 1; i >= 0; --i) {
    out.insert(0, 1, digits[i]);
    if (++c % 3 == 0 && i > 0) out.insert(0, sep);
  }
  return (v < 0 ? "-" : "") + out;
}

std::string system_lang() {
  int n = 0;
  SDL_Locale** locs = SDL_GetPreferredLocales(&n);
  std::string res = "en";
  if (locs) {
    for (int i = 0; i < n && locs[i]; ++i) {
      std::string l = locs[i]->language ? locs[i]->language : "";
      if (l == "pt") { res = "pt-BR"; break; }
      bool found = false;
      for (auto& k : kLangs)
        if (k == l) { res = l; found = true; }
      if (found) break;
    }
    SDL_free(locs);
  }
  return res;
}

}  // namespace p2
