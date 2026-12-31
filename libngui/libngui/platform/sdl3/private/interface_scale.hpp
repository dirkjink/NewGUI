// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The arithmetic between SDL's units and NewGUI's logical pixels (ADR-165):
// pure functions, so that tests can check them without a window system.

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <span>

namespace ngui::platform::details {

// How SDL's desktop coordinates on one screen become logical ones: the
// distance from the screen's origin is divided by its scale, the origin
// stays. Screens so never overlap while no scale is below 1.
struct DesktopScale {
  gfx::Point origin = {0, 0};  // of the screen, in SDL's units
  float scale = 1;             // SDL's units per logical pixel
};

// \a scale if it can be divided by, else 1.
inline float usable_factor(float scale) {
  return std::isfinite(scale) && scale > 0 ? scale : 1.0F;
}

inline gfx::Point to_logical(gfx::Point where, const DesktopScale& screen) {
  return {screen.origin.x + ((where.x - screen.origin.x) / screen.scale),
          screen.origin.y + ((where.y - screen.origin.y) / screen.scale)};
}

inline gfx::Point from_logical(gfx::Point where, const DesktopScale& screen) {
  return {screen.origin.x + ((where.x - screen.origin.x) * screen.scale),
          screen.origin.y + ((where.y - screen.origin.y) * screen.scale)};
}

inline gfx::Rect to_logical(const gfx::Rect& rect, const DesktopScale& screen) {
  const gfx::Point from = to_logical(gfx::Point{rect.x0, rect.y0}, screen);
  const gfx::Point to = to_logical(gfx::Point{rect.x1, rect.y1}, screen);
  return {from.x, from.y, to.x, to.y};
}

// \a rect of a window's logical pixels in SDL's units.
inline gfx::Rect scaled(const gfx::Rect& rect, float scale) {
  return {rect.x0 * scale, rect.y0 * scale, rect.x1 * scale, rect.y1 * scale};
}

// \a logical pixels in SDL's whole units: the nearest, as a backend rounds
// the size of a surface.
inline int units_of(float logical, float scale) {
  return static_cast<int>(std::lround(logical * scale));
}

// The logical length of \a units of SDL: the first of \a known (what the
// window asked for, its limits) that gives these units, else their exact
// share. Without that a window of 641 at 125 %, 801 pixels, would hear 640.8.
inline float logical_of(int units, float scale,
                        std::initializer_list<float> known) {
  for (const float length : known) {
    // lengths beyond int are "no limit"
    if (std::isfinite(length) && std::abs(length * scale) < 1.0e9F &&
        units_of(length, scale) == units) {
      return length;
    }
  }
  return static_cast<float>(units) / scale;
}

// The index of the rectangle in \a screens that contains \a where, or the
// nearest one; 0 without any.
inline std::size_t nearest_screen(std::span<const gfx::Rect> screens,
                                  gfx::Point where) {
  const auto distance = [where](const gfx::Rect& screen) {
    const float dx = std::max({screen.x0 - where.x, 0.0F, where.x - screen.x1});
    const float dy = std::max({screen.y0 - where.y, 0.0F, where.y - screen.y1});
    return (dx * dx) + (dy * dy);
  };
  std::size_t nearest = 0;
  for (std::size_t i = 0; i < screens.size(); i++) {
    if (screens[i].contains(where)) {
      return i;
    }
    if (distance(screens[i]) < distance(screens[nearest])) {
      nearest = i;
    }
  }
  return nearest;
}

}  // namespace ngui::platform::details
