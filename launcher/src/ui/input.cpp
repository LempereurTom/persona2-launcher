#include "ui/input.h"

#include <cmath>

#include "i18n.h"
#include "util.h"

namespace p2::ui {

const char* act_name(Act a) {
  switch (a) {
    case Act::Up: return "up";
    case Act::Down: return "down";
    case Act::Left: return "left";
    case Act::Right: return "right";
    case Act::A: return "a";
    case Act::B: return "b";
    case Act::X: return "x";
    case Act::Y: return "y";
    case Act::LB: return "lb";
    case Act::RB: return "rb";
    case Act::Start: return "start";
    case Act::Select: return "select";
    default: return "none";
  }
}

Device pad_device(SDL_Gamepad* p) {
  switch (SDL_GetGamepadType(p)) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return Device::PlayStation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return Device::Nintendo;
    default: return Device::Xbox;
  }
}

static std::string clean_name(const char* n) {
  std::string s = n ? n : "Gamepad";
  if (s.size() > 28) s = s.substr(0, 27) + "…";
  return s;
}

void Input::init() {
  std::string_view db = p2::asset("gamecontrollerdb");
  if (!db.empty()) SDL_AddGamepadMappingsFromIO(SDL_IOFromConstMem(db.data(), db.size()), true);
}

static bool is_dir(Act a) { return a == Act::Up || a == Act::Down || a == Act::Left || a == Act::Right; }

bool Input::handle(const SDL_Event& e, std::vector<Act>& out, double now, std::string* toast) {
  auto press = [&](Act a, int src) {
    out.push_back(a);
    if (is_dir(a)) {
      held = a;
      held_since = last_fire = now;
      held_src = src;
    }
  };
  switch (e.type) {
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
      focused = true;
      guard_until = now + 600;
      held = Act::None;
      return false;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      focused = false;
      held = Act::None;
      return false;
    default:
      break;
  }
  if ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
       e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) && (!focused || now < guard_until))
    return false;
  switch (e.type) {
    case SDL_EVENT_KEY_DOWN: {
      if (last != Device::Keyboard) last = Device::Keyboard;
      SDL_Keycode k = e.key.key;
      bool shift = e.key.mod & SDL_KMOD_SHIFT;
      Act a = Act::None;
      switch (k) {
        case SDLK_UP: case SDLK_W: a = Act::Up; break;
        case SDLK_DOWN: case SDLK_S: a = Act::Down; break;
        case SDLK_LEFT: case SDLK_A: a = Act::Left; break;
        case SDLK_RIGHT: case SDLK_D: a = Act::Right; break;
        case SDLK_TAB: a = shift ? Act::Up : Act::Down; break;
        case SDLK_RETURN: case SDLK_SPACE: case SDLK_KP_ENTER: a = Act::A; break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: a = Act::B; break;
        case SDLK_R: a = Act::X; break;
        case SDLK_Q: a = Act::LB; break;
        case SDLK_E: a = Act::RB; break;
        case SDLK_P: a = Act::Start; break;
        default: break;
      }
      if (a == Act::None) return false;
      if (e.key.repeat) return false;  // auto-repeat ignored: we repeat directions ourselves
      press(a, 1);
      return true;
    }
    case SDL_EVENT_KEY_UP:
      if (held_src == 1) held = Act::None;
      return false;
    case SDL_EVENT_GAMEPAD_ADDED: {
      SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which);
      if (p) {
        pads.push_back(p);
        pad_name = clean_name(SDL_GetGamepadName(p));
        last = pad_device(p);
        if (toast) *toast = p2::trf("t_padon", {{"n", pad_name}});
      }
      return true;
    }
    case SDL_EVENT_GAMEPAD_REMOVED: {
      for (size_t i = 0; i < pads.size(); ++i)
        if (SDL_GetGamepadID(pads[i]) == e.gdevice.which) {
          SDL_CloseGamepad(pads[i]);
          pads.erase(pads.begin() + i);
          break;
        }
      if (toast) *toast = p2::tr("t_padoff");
      if (pads.empty()) {
        last = Device::Keyboard;
        pad_name.clear();
      } else {
        pad_name = clean_name(SDL_GetGamepadName(pads.back()));
      }
      held = Act::None;
      return true;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
      SDL_Gamepad* p = SDL_GetGamepadFromID(e.gbutton.which);
      if (p) {
        last = pad_device(p);
        pad_name = clean_name(SDL_GetGamepadName(p));
      }
      if (e.gbutton.button < 32) btn[e.gbutton.button] = true;
      if (listening) {
        captured = e.gbutton.button;
        return true;
      }
      Act a = Act::None;
      switch (e.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: a = Act::A; break;
        case SDL_GAMEPAD_BUTTON_EAST: a = Act::B; break;
        case SDL_GAMEPAD_BUTTON_WEST: a = Act::X; break;
        case SDL_GAMEPAD_BUTTON_NORTH: a = Act::Y; break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: a = Act::LB; break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: a = Act::RB; break;
        case SDL_GAMEPAD_BUTTON_START: a = Act::Start; break;
        case SDL_GAMEPAD_BUTTON_BACK: a = Act::Select; break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: a = Act::Up; break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: a = Act::Down; break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: a = Act::Left; break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: a = Act::Right; break;
        default: break;
      }
      if (a != Act::None) press(a, 2);
      return true;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      if (e.gbutton.button < 32) btn[e.gbutton.button] = false;
      if (held_src == 2) held = Act::None;
      return true;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
      float v = e.gaxis.value / 32767.f;
      if (e.gaxis.axis < 6) axes[e.gaxis.axis] = v;
      if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
        float& ax = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX ? axis_x : axis_y;
        float prev = ax;
        ax = v;
        bool x = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX;
        if (std::fabs(prev) < .5f && std::fabs(v) >= .5f) {
          if (SDL_Gamepad* p = SDL_GetGamepadFromID(e.gaxis.which)) last = pad_device(p);
          press(x ? (v < 0 ? Act::Left : Act::Right) : (v < 0 ? Act::Up : Act::Down), 3);
        } else if (std::fabs(prev) >= .5f && std::fabs(v) < .5f && held_src == 3) {
          held = Act::None;
        }
      }
      return true;  // tester shows axes live
    }
    default: return false;
  }
}

void Input::tick(std::vector<Act>& out, double now) {
  if (held == Act::None) return;
  if (now - held_since >= 380 && now - last_fire >= 85) {
    out.push_back(held);
    last_fire = now;
  }
}

}  // namespace p2::ui
