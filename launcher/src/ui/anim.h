// Interpolations (UI-SPEC §6): cubic Bézier curves eo / io / bk, tweens driven by a shared clock.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace p2::ui {

struct Clock {
  double now = 0;           // ms
  bool busy = false;        // set when something animates this frame: keep rendering
  bool reduced = false;     // reduced motion
};
Clock& clock();

inline double bezier(double x1, double y1, double x2, double y2, double t) {
  if (t <= 0) return 0;
  if (t >= 1) return 1;
  // solve x(u) = t by Newton, then y(u)
  double u = t;
  for (int i = 0; i < 8; ++i) {
    double ix = 1 - u;
    double x = 3 * ix * ix * u * x1 + 3 * ix * u * u * x2 + u * u * u - t;
    double dx = 3 * ix * ix * x1 + 6 * ix * u * (x2 - x1) + 3 * u * u * (1 - x2);
    if (std::fabs(dx) < 1e-6) break;
    u = std::clamp(u - x / dx, 0.0, 1.0);
  }
  double iu = 1 - u;
  return 3 * iu * iu * u * y1 + 3 * iu * u * u * y2 + u * u * u;
}
inline double eo(double t) { return bezier(.16, 1, .3, 1, t); }
inline double io(double t) { return bezier(.7, 0, .2, 1, t); }
inline double bk(double t) { return bezier(.34, 1.56, .64, 1, t); }
inline double lin(double t) { return std::clamp(t, 0.0, 1.0); }

// Progress 0..1 of an animation started at t0 lasting dur ms (after delay); marks the clock busy.
inline double prog(double t0, double dur, double delay = 0) {
  Clock& c = clock();
  if (c.reduced && dur > 200) dur = std::min(dur, 160.0), delay = 0;
  double t = (c.now - t0 - delay) / std::max(1.0, dur);
  if (t < 1) c.busy = true;
  return std::clamp(t, 0.0, 1.0);
}

// A value that eases towards its target when set.
struct Tween {
  float from = 0, to = 0;
  double t0 = -1e9, dur = 200;
  double (*curve)(double) = eo;
  void set(float target, double d = 200, double (*c)(double) = eo) {
    if (target == to) return;
    from = value();
    to = target;
    t0 = clock().now;
    dur = d;
    curve = c;
  }
  void snap(float v) {
    from = to = v;
    t0 = -1e9;
  }
  float value() const {
    double p = prog(t0, dur);
    return float(from + (to - from) * curve(p));
  }
};

}  // namespace p2::ui
