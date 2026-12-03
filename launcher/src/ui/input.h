// Abstract actions from keyboard, gamepad (SDL3 + embedded SDL_GameControllerDB) and mouse.
#pragma once
#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace p2::ui {

enum class Act { None, Up, Down, Left, Right, A, B, X, Y, LB, RB, Start, Select };

enum class Device { Keyboard, Xbox, PlayStation, Nintendo };

struct Input {
  Device last = Device::Keyboard;
  std::string pad_name;
  std::vector<SDL_Gamepad*> pads;
  // direction repeat (380 ms, then every 85 ms)
  Act held = Act::None;
  double held_since = 0, last_fire = 0;
  int held_src = 0;  // 1 keyboard, 2 pad button, 3 pad axis
  float axis_x = 0, axis_y = 0;
  // remap listening: the next raw gamepad button goes here
  bool listening = false;
  int captured = -1;
  // tester: live button states
  bool btn[32] = {};
  // Presses are ignored while the window is unfocused and just after it gains focus, so a button
  // pressed in a game running beside the launcher never reaches it (it would start a second game).
  bool focused = false;
  double guard_until = 0;
  float axes[6] = {};

  void init();
  // Translates an event; appends actions. Returns true if the event changed something visible.
  bool handle(const SDL_Event& e, std::vector<Act>& out, double now, std::string* toast);
  // Called each frame: emits repeated directions.
  void tick(std::vector<Act>& out, double now);
  bool repeating() const { return held != Act::None; }
};

Device pad_device(SDL_Gamepad* p);
const char* act_name(Act a);

}  // namespace p2::ui
