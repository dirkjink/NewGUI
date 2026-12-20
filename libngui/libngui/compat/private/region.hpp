/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's BRegion as far as the ported looks use it, over gfx::Region:
// inclusive BRects in, inclusive BRects out, converted the way Haiku's
// BRegion converts them internally (floor of left and top, ceil of right and
// bottom plus one).

#include <libngui/compat/private/rect.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/region.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ngui::compat {

class Region {
 public:
  Region() = default;
  explicit Region(Rect rect);

  void set(Rect rect);
  void include(Rect rect);
  void exclude(Rect rect);
  void make_empty();

  [[nodiscard]] std::int32_t count_rects() const;
  [[nodiscard]] Rect rect_at(std::int32_t index) const;
  [[nodiscard]] Rect frame() const;

  [[nodiscard]] const gfx::Region& region() const;

  static gfx::IntRect to_int_rect(Rect rect);

 private:
  gfx::Region region_;
};

inline Region::Region(Rect rect) { set(rect); }

inline gfx::IntRect Region::to_int_rect(Rect rect) {
  if (!rect.is_valid()) {
    return {.x0 = 0, .y0 = 0, .x1 = 0, .y1 = 0};
  }
  // NewGUI: kept within 2^30 before the conversion, which would be
  // undefined for the huge update rectangle the looks get
  // (look::details::update_all); Haiku converts unchecked.
  static constexpr auto limit = static_cast<float>(1 << 30);
  const auto edge = [](float value) {
    return static_cast<std::int32_t>(std::clamp(value, -limit, limit));
  };
  return {.x0 = edge(std::floor(rect.left)),
          .y0 = edge(std::floor(rect.top)),
          .x1 = edge(std::ceil(rect.right)) + 1,
          .y1 = edge(std::ceil(rect.bottom)) + 1};
}

inline void Region::set(Rect rect) { region_.set(to_int_rect(rect)); }

inline void Region::include(Rect rect) { region_.include(to_int_rect(rect)); }

inline void Region::exclude(Rect rect) { region_.exclude(to_int_rect(rect)); }

inline void Region::make_empty() { region_.make_empty(); }

inline std::int32_t Region::count_rects() const {
  return region_.count_rects();
}

inline Rect Region::rect_at(std::int32_t index) const {
  if (index < 0 || index >= region_.count_rects()) {
    return {};
  }
  const gfx::IntRect rect = region_.rect_at(index);
  return {static_cast<float>(rect.x0), static_cast<float>(rect.y0),
          static_cast<float>(rect.x1 - 1), static_cast<float>(rect.y1 - 1)};
}

inline Rect Region::frame() const {
  if (region_.is_empty()) {
    return {};
  }
  const gfx::IntRect frame = region_.bounds();
  return {static_cast<float>(frame.x0), static_cast<float>(frame.y0),
          static_cast<float>(frame.x1 - 1), static_cast<float>(frame.y1 - 1)};
}

inline const gfx::Region& Region::region() const { return region_; }

}  // namespace ngui::compat
