// The launcher window: screens, focus engine, transitions, overlays.
#pragma once
#include <SDL3/SDL.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../updates.h"
#include "../verify.h"
#include "iso.h"
#include "prepare.h"
#include "settings.h"
#include "ui/anim.h"
#include "ui/gfx.h"
#include "ui/input.h"
#include "ui/theme.h"

namespace p2::ui {

enum class Screen { Home, Hub, Wizard, Settings };
enum class Zone { Home, Top, Cats, Pan, Set, Wiz, Mdl };

struct Widget {
  std::string id;
  Rect r;
  Zone zone = Zone::Home;
  bool prio = false;        // preferred for vertical moves (wizard Continue / Start)
  bool adjustable = false;  // left/right change the value
  std::function<void()> act;
  std::function<void(int)> adj;
  std::function<void()> reset;
  std::function<void(float)> click_x;  // optional: click position (0..1) inside the widget
};

struct Row {
  enum Kind { Choice, Toggle, Slider, Action, Info, Section, Bind } kind = Action;
  std::string id, label, value, desc;
  int cur = 0, n = 0;  // slider: 0..n
  bool danger = false, on = false;
  std::function<void(int)> adjust;
  std::function<void()> act, reset;
};

struct ModalButton {
  std::string label;
  std::function<void()> fn;
};
struct Modal {
  enum Kind { Confirm, Tester, Credits } kind = Confirm;
  std::string title, text;
  std::vector<ModalButton> buttons;
  std::function<void()> on_back;
  double t0 = 0;
};

struct Toast {
  std::string text;
  double t0 = 0;
};

struct HelpItem {
  Act a;
  std::string label;
  Act a2 = Act::None;  // second glyph (LB/RB, left/right)
};

struct Wizard {
  int step = 0;  // 0 image, 1 detection, 2 patch, 3 preparation, 4 done
  bool rebuild = false;
  std::string image;
  DiscInfo info;
  std::shared_ptr<struct DetectJob> detect;
  std::string patch_id;
  std::shared_ptr<PrepareJob> job;
  double t0 = 0;
};

struct Launching {
  bool active = false;
  GameId game = GameId::IS;
  Spawned proc;
  double t0 = 0;
  int64_t started = 0;
  std::string log;
};

class App {
 public:
  int run(SDL_Window* win, SDL_Renderer* r);
  // Dev: renders a fixed tour of the screens into DIR/<name>.bmp (hidden window, simulated clock).
  int shots(SDL_Window* win, SDL_Renderer* r, const std::string& dir);
  std::string shot_path;  // set: the next frame is saved there before it is presented

  // --- shared state used by screens ---
  SDL_Window* win = nullptr;
  Gfx g;
  Input in;
  Theme th[2];
  GameId game = GameId::IS;
  Screen screen = Screen::Home;
  Screen settings_from = Screen::Home;
  std::string foc;  // focused widget id
  Zone foc_zone = Zone::Home;
  std::map<std::string, std::string> saved_focus;
  std::vector<Widget> widgets;   // registered while drawing the current frame
  std::vector<Widget> live;      // previous frame: navigation + mouse
  std::map<std::string, Tween> fx;  // focus animations
  std::map<std::string, double> pressed, nudged;
  std::vector<Toast> toasts;
  std::vector<Modal> modals;
  std::vector<HelpItem> help;
  Wizard wiz;
  Launching launching;
  std::shared_ptr<VerifyJob> verify;
  std::shared_ptr<UpdateJob> update_job;  // start-up check
  std::vector<UpdateInfo> updates;        // newer releases found (settings list them)  // "verify files" running in the background
  bool quit = false;
  bool dirty = true;
  bool mouse_used = false;
  float mx = -1, my = -1;

  // home
  Tween seam;  // 0 IS active, 1 EP active
  double switch_t0 = -1e9, enter_t0 = 0;
  // hub
  int cat = 0;
  double cat_t0 = 0;
  std::map<std::string, float> scroll;      // per list
  std::map<std::string, Tween> scroll_tw;
  // transitions
  double sweep_t0 = -1e9;
  bool sweep_fwd = true;
  // remap listening
  int listen_bind = -1;
  double listen_t0 = 0;

  Theme& T() { return th[(int)game]; }
  double now() const { return clock().now; }
  bool reduced() const { return clock().reduced; }
  Device glyph_device() const;

  // navigation
  void reg(Widget w);
  void reg(const std::string& id, Rect r, Zone z, std::function<void()> act, std::function<void(int)> adj = {},
           std::function<void()> reset = {});
  bool focused(const std::string& id) const { return foc == id; }
  float focus_t(const std::string& id, double dur = 200);  // animated 0..1
  float press_k(const std::string& id);                     // press scale
  float nudge_x(const std::string& id);
  void set_focus(const std::string& id, Zone z, bool sound = true);
  void focus_first(Zone z);
  void nudge(const std::string& id);
  void go(Screen s, bool forward = true);
  void toast(const std::string& text);
  void confirm(const std::string& title, const std::string& text, std::vector<ModalButton> buttons,
               std::function<void()> on_back = {});
  void switch_game(GameId g);
  void open_hub(int category, const std::string& focus_id = {});
  void refresh_art(GameId g);  // (re)bakes the panel background with the disc's artwork
  void open_settings();
  void start_wizard(bool rebuild, const std::string& patch = {});
  void launch_game(GameId g);
  void request_patch(GameId g, const std::string& patch_id);
  void apply_motion_setting();
  void persist();

  // drawing helpers (app.cpp)
  float button(const std::string& id, const std::string& label, const std::string& sub, float x, float y, int style,
               Zone z, std::function<void()> act, float min_w = 0, float alpha = 1);
  void top_bar(bool show_tabs);
  void help_bar();
  void glyph(Act a, float x, float cy, float* w_out);
  void paper_tag(float x, float y, bool ready, float rot, float scale = 1);
  void draw_rows(const std::string& list, std::vector<Row>& rows, Rect area, Zone z, Col ink, bool dark_panel);
  void stars_decor(float seed, Rect area, Col c);
  void logo(float x, float y, float width, GameId gid, double t0, bool shadow_big, int align = 0);

  // screens
  void draw_home();
  void draw_hub();
  void draw_wizard();
  void draw_settings();
  void draw_modal(Modal& m, bool top);
  void draw_launching();
  void draw_toasts();
  void draw_sweep();
  std::vector<Row> hub_rows(int category);
  std::vector<Row> settings_rows();

 private:
  void frame();
  void on_action(Act a);
  void close_tester();
  void navigate(Act a);
  void handle_mouse(const SDL_Event& e);
  void poll_launch();
  void poll_verify();
  void poll_updates();
  void fit_window();
};

App& app();
std::string patch_label(const std::string& patch_id, bool with_name = true);
std::string region_name(const std::string& disc_id);

}  // namespace p2::ui
