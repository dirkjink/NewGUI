/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's BGradientLinear as far as the ported looks use it: stops with
// offsets 0 to 255, kept sorted the way BGradient::AddColor() keeps them,
// start and end in view coordinates. The CompatView turns it into a
// gfx::LinearGradient (specification 8, 17.2).

#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ngui::compat {

class GradientLinear {
 public:
  struct ColorStop {
    RgbColor color;
    float offset;
  };

  // Inserted before the first stop with a larger offset; -1 for an offset
  // outside 0 to 255.
  std::int32_t add_color(const RgbColor& color, float offset) {
    if (offset < 0.F || offset > 255.F) {
      return -1;
    }
    std::size_t index = 0;
    while (index < stops_.size() && stops_[index].offset <= offset) {
      index++;
    }
    stops_.insert(stops_.begin() + static_cast<std::ptrdiff_t>(index),
                  {color, offset});
    return static_cast<std::int32_t>(index);
  }

  bool set_color(std::int32_t index, const RgbColor& color) {
    if (index < 0 || static_cast<std::size_t>(index) >= stops_.size()) {
      return false;
    }
    stops_[static_cast<std::size_t>(index)].color = color;
    return true;
  }

  void make_empty() { stops_.clear(); }
  [[nodiscard]] std::int32_t count_color_stops() const {
    return static_cast<std::int32_t>(stops_.size());
  }
  [[nodiscard]] const std::vector<ColorStop>& color_stops() const {
    return stops_;
  }

  void set_start(const Point& start) { start_ = start; }
  [[nodiscard]] Point start() const { return start_; }
  void set_end(const Point& end) { end_ = end; }
  [[nodiscard]] Point end() const { return end_; }

 private:
  std::vector<ColorStop> stops_;
  Point start_;
  Point end_;
};

}  // namespace ngui::compat
