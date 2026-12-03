// Interface sounds, synthesised at start-up (UI-SPEC §8, "secours" set): no sample file in the repo.
#pragma once
#include <string>

namespace p2::ui::audio {

void init();
void shutdown();
void set_volume(float v);  // 0..1 (interface volume)
void set_enabled(bool on);
// keys: move tick tog ok back err tab go sw done launch
void play(const std::string& key);

}  // namespace p2::ui::audio
