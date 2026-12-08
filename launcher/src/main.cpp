// P2Launcher: no argument = window; --prepare / --play=is|ep / --check / --version = no window.
#include <SDL3/SDL.h>
#include <windows.h>
#include <shellapi.h>

#include "bootstrap.h"
#include "cli.h"
#include "i18n.h"
#include "paths.h"
#include "recomp.h"
#include "settings.h"
#include "ui/app.h"

using namespace p2;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  Args a = parse_args(argc, argv);
  if (a.has("version")) {
    cli_out("P2Launcher " P2L_VERSION);
    return 0;
  }
  set_paths(resolve_paths(a.get("data")));
  store().load();
  i18n_init(store().launcher.lang.empty() ? system_lang() : store().launcher.lang);
  settle_recomp_version();
  recomp() = locate_recomp(store().launcher.recomp_dir);
  adopt_existing_variants(GameId::IS);
  adopt_existing_variants(GameId::EP);
  if (a.has("check")) return cli_check(a);
  if (a.has("prepare")) return cli_prepare(a);
  if (a.has("play")) return cli_play(a);
  if (a.has("verify")) return cli_verify(a);

  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");
  if (a.has("shots")) {  // dev: screenshots of the UI for the README
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    SDL_Window* w = SDL_CreateWindow("P2 shots", 1280, 720, SDL_WINDOW_HIDDEN);
    SDL_Renderer* rr = w ? SDL_CreateRenderer(w, nullptr) : nullptr;
    if (!rr) return 2;
    int rc = ui::app().shots(w, rr, a.get("shots"));
    SDL_Quit();
    return rc;
  }
  // A windowed app has no console: say why it cannot start instead of closing without a word.
  auto fatal = [](const char* what) {
    std::string msg = std::string(what) + "\n\n" + SDL_GetError();
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Persona 2 Launcher", msg.c_str(), nullptr);
  };
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
    // no sound card / audio service must not prevent the launcher from opening
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
      fatal("SDL could not start.");
      return 1;
    }
  }
  SDL_Window* win = SDL_CreateWindow("Persona 2 Launcher", 1280, 720,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  SDL_Renderer* r = win ? SDL_CreateRenderer(win, nullptr) : nullptr;
  if (!r) {
    fatal(win ? "The graphics renderer could not start (update your graphics driver)." : "The window could not be created.");
    return 2;
  }
  int rc = ui::app().run(win, r);
  SDL_DestroyRenderer(r);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return rc;
}
