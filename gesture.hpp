#pragma once
#include "model.hpp"
#include <cmath>

enum Motion { Natural, Strong, Smooth, Reduced, Instant, ModeCount };
constexpr const char *modeNames[] = {"Natural", "Strong", "Smooth", "Reduced",
                                     "Instant"};
inline float strength(Motion mode) {
  return mode == Natural ? 1.f : mode == Strong ? 1.65f : 0.f;
}

// A quick pull, a check of the wrist, then a shorter push into place.
// All coordinates are evaluated from elapsed seconds, independent of refresh.
struct Gesture {
  Pose from, to;
  float flickX = 0, flickY = 0;
  float elapsed = 0, duration = 0, bend = 0, pause = 0;
  bool valid = false;
  Pose sample(Pose p, Pose target, float dt, Motion mode, int id) {
    if (mode >= Smooth) {
      valid = false;
      flickX = flickY = 0;
      if (mode == Instant)
        return target;
      float k = 1 - expf(-dt * (mode == Reduced ? 42 : 19));
      return {lerp(p.x, target.x, k), lerp(p.y, target.y, k),
              lerp(p.a, target.a, k)};
    }
    if (!valid || to.x != target.x || to.y != target.y || to.a != target.a) {
      if (valid)
        flickX = flickY = 0;
      from = p;
      to = target;
      valid = true;
      elapsed = 0;
      float variation = ((id * 17) % 41 - 20) / 20.f;
      float distance = hypotf(to.x - p.x, to.y - p.y);
      duration = (.106f + min(.155f, distance * .00028f) +
                  min(.065f, abs(to.a - p.a) * .0008f)) *
                 (1 + .11f * variation);
      bend = min(distance * .055f, 24.f) * variation;
      pause = .39f + .05f * variation;
    }
    elapsed += dt;
    if (elapsed >= duration)
      return to;
    float t = elapsed / duration;
    auto ease = [](float v) {
      v = clamp(v, 0.f, 1.f);
      return v * v * (3 - 2 * v);
    };
    float a = strength(mode);
    float strokes = .68f * ease(t / pause) +
                    .32f * ease((t - pause + .04f) / (.83f - pause));
    float u = lerp(1 - powf(1 - t, 3), strokes, .56f * a);
    float arc = a * 4 * u * (1 - u) * bend;
    float settle = a * (ease((t - .60f) / .19f) - ease((t - .79f) / .21f));
    float dx = to.x - from.x, dy = to.y - from.y,
          len = max(1.f, hypotf(dx, dy));
    float extra = settle * min(.045f, 5.f / len);
    float friction = 6.75f * t * (1 - t) * (1 - t);
    return {friction * flickX + from.x + dx * (u + extra) - dy / len * arc,
            friction * flickY + from.y + dy * (u + extra) + dx / len * arc,
            lerp(from.a, to.a, u) + arc * .32f +
                settle * clamp((to.a - from.a) * .09f, -2.f, 2.f)};
  }
};
