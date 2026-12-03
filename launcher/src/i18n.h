// Translations: one JSON catalogue per language (launcher/i18n/<lang>.json), stable keys.
#pragma once
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace p2 {

extern const std::vector<std::string> kLangs;       // fr en it es de pt-BR
extern const std::vector<std::string> kLangNames;   // native names

void i18n_init(const std::string& lang);
void i18n_set(const std::string& lang);
const std::string& i18n_lang();
int i18n_index();
bool decimal_comma();

// Looks up key; "{key}" inside a value (or the argument itself if wrapped in braces) is expanded.
std::string tr(const std::string& key);
std::string trf(const std::string& key, std::initializer_list<std::pair<const char*, std::string>> vars);
std::string expand(const std::string& text);  // expands {key} references in arbitrary text
std::string fmt_int(long long v);              // locale thousand separators

// Picks the system UI language if supported, else en.
std::string system_lang();

}  // namespace p2
