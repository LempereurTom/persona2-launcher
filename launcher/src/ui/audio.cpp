#include "ui/audio.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <map>
#include <random>
#include <vector>

namespace p2::ui::audio {

constexpr int kRate = 44100;
static SDL_AudioDeviceID g_dev = 0;
static std::vector<SDL_AudioStream*> g_streams;
static size_t g_next = 0;
static std::map<std::string, std::vector<float>> g_snd;
static float g_vol = .6f;
static bool g_on = true;
static std::mt19937 g_rng(1234);

using Buf = std::vector<float>;

static void ensure(Buf& b, size_t n) {
  if (b.size() < n) b.resize(n, 0.f);
}

// Filtered noise burst: simple state-variable band/high/low pass, exponential envelope.
static void noise(Buf& b, double at, double dur, double f0, double f1, int mode, double q, double gain) {
  size_t s0 = size_t(at * kRate), n = size_t(dur * kRate);
  ensure(b, s0 + n);
  std::uniform_real_distribution<float> u(-1, 1);
  double low = 0, band = 0;
  for (size_t i = 0; i < n; ++i) {
    double t = double(i) / n;
    double f = f0 + (f1 - f0) * t;
    double F = 2 * std::sin(3.14159 * std::min(f, kRate / 6.0) / kRate);
    double x = u(g_rng);
    low += F * band;
    double high = x - low - band / q;
    band += F * high;
    double y = mode == 0 ? band : mode == 1 ? high : low;
    double env = std::exp(-5.0 * t) * std::min(1.0, i / (kRate * .002));
    b[s0 + i] += float(y * env * gain);
  }
}

// Body: sine with a fast pitch drop.
static void body(Buf& b, double at, double dur, double f0, double f1, double gain) {
  size_t s0 = size_t(at * kRate), n = size_t(dur * kRate);
  ensure(b, s0 + n);
  double ph = 0;
  for (size_t i = 0; i < n; ++i) {
    double t = double(i) / n;
    double f = f1 + (f0 - f1) * std::exp(-8 * t);
    ph += 2 * 3.14159265 * f / kRate;
    double env = std::exp(-6 * t) * std::min(1.0, i / (kRate * .001));
    b[s0 + i] += float(std::sin(ph) * env * gain);
  }
}

// Wood: fundamental + partial at x3.98.
static void wood(Buf& b, double at, double f, double gain) {
  size_t s0 = size_t(at * kRate), n = size_t(.32 * kRate);
  ensure(b, s0 + n);
  for (size_t i = 0; i < n; ++i) {
    double t = double(i) / kRate;
    double y = std::sin(2 * 3.14159265 * f * t) * std::exp(-t / .32 * 5) +
               .5 * std::sin(2 * 3.14159265 * f * 3.98 * t) * std::exp(-t / .07 * 5);
    b[s0 + i] += float(y * gain);
  }
}

static void normalize(Buf& b, float peak) {
  float m = 1e-6f;
  for (float v : b) m = std::max(m, std::fabs(v));
  for (float& v : b) v = std::tanh(v / m * 1.2f) * peak;
}

static void build() {
  Buf s;
  noise(s, 0, .022, 2300, 2300, 0, 2.2, 1);
  body(s, 0, .025, 460, 380, .5);
  normalize(s, .05f);
  g_snd["move"] = s;
  s.clear();
  noise(s, 0, .012, 3800, 3800, 1, 1, 1);
  body(s, 0, .03, 820, 640, .5);
  normalize(s, .07f);
  g_snd["tick"] = s;
  s.clear();
  noise(s, 0, .02, 1500, 1500, 0, 2, 1);
  noise(s, .045, .02, 3200, 3200, 0, 2, 1);
  normalize(s, .1f);
  g_snd["tog"] = s;
  s.clear();
  body(s, 0, .13, 150, 62, 1);
  noise(s, 0, .06, 900, 900, 0, 1.5, .6);
  noise(s, 0, .03, 4500, 4500, 1, 1, .3);
  normalize(s, .18f);
  g_snd["ok"] = s;
  s.clear();
  noise(s, 0, .15, 1900, 650, 0, 2, 1);
  body(s, .08, .05, 200, 120, .4);
  normalize(s, .16f);
  g_snd["back"] = s;
  s.clear();
  body(s, 0, .08, 110, 90, 1);
  noise(s, 0, .06, 400, 400, 2, 1, .4);
  body(s, .085, .08, 110, 90, .9);
  normalize(s, .2f);
  g_snd["err"] = s;
  s.clear();
  noise(s, 0, .05, 3000, 900, 0, 1.5, 1);
  noise(s, .03, .05, 2600, 700, 0, 1.5, .8);
  body(s, .02, .03, 300, 200, .3);
  normalize(s, .08f);
  g_snd["tab"] = s;
  s.clear();
  noise(s, 0, .42, 500, 3000, 0, 1.2, 1);
  body(s, .42, .1, 120, 60, .9);
  normalize(s, .22f);
  g_snd["go"] = s;
  s.clear();
  noise(s, 0, .66, 350, 2600, 0, 1.2, 1);
  body(s, .66, .1, 140, 60, .9);
  for (int i = 0; i < 8; ++i) noise(s, .58 + i * .055, .02, 1800, 1800, 0, 2, .5);
  body(s, 1.08, .13, 150, 62, 1);
  normalize(s, .22f);
  g_snd["sw"] = s;
  s.clear();
  wood(s, 0, 392, .6);
  wood(s, .075, 494, .6);
  wood(s, .15, 587, .6);
  body(s, .27, .13, 150, 62, .8);
  normalize(s, .24f);
  g_snd["done"] = s;
  s.clear();
  noise(s, 0, .9, 200, 3400, 0, 1.2, 1);
  body(s, .85, .2, 70, 38, 1);
  wood(s, .95, 587, .5);
  wood(s, 1.03, 880, .5);
  normalize(s, .26f);
  g_snd["launch"] = s;
}

void init() {
  SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kRate};
  g_dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
  if (!g_dev) return;
  for (int i = 0; i < 6; ++i) {
    SDL_AudioStream* st = SDL_CreateAudioStream(&spec, &spec);
    if (st && SDL_BindAudioStream(g_dev, st)) g_streams.push_back(st);
  }
  build();
}

void shutdown() {
  for (auto* s : g_streams) SDL_DestroyAudioStream(s);
  g_streams.clear();
  if (g_dev) SDL_CloseAudioDevice(g_dev);
  g_dev = 0;
}

void set_volume(float v) { g_vol = v; }
void set_enabled(bool on) { g_on = on; }

void play(const std::string& key) {
  if (!g_on || g_vol <= 0 || g_streams.empty()) return;
  auto it = g_snd.find(key);
  if (it == g_snd.end()) return;
  SDL_AudioStream* st = g_streams[g_next++ % g_streams.size()];
  SDL_ClearAudioStream(st);
  // ±4 % pitch variation through the stream's frequency ratio
  std::uniform_real_distribution<float> u(.96f, 1.04f);
  SDL_SetAudioStreamFrequencyRatio(st, u(g_rng));
  SDL_SetAudioStreamGain(st, g_vol);
  SDL_PutAudioStreamData(st, it->second.data(), int(it->second.size() * sizeof(float)));
}

}  // namespace p2::ui::audio
