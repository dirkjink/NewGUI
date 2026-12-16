/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's BShape as far as the ported looks use it: straight lines only
// (specification 17.2); a shape with curves does not compile. The points
// are in view coordinates, offset by the pen location when drawn.

#include <libngui/compat/private/point.hpp>

#include <vector>

namespace ngui::compat {

class Shape {
 public:
  struct Figure {
    std::vector<Point> points;
    bool closed = false;
  };

  // A move_to() right after a move_to() replaces its point, as in Haiku.
  void move_to(Point point) {
    if (!figures_.empty() && figures_.back().points.size() == 1 &&
        !figures_.back().closed) {
      figures_.back().points.front() = point;
    } else {
      figures_.push_back({{point}, false});
    }
  }

  // A line without a figure starts at the origin, one after Close() at
  // the start of the closed figure (AGG's path semantics).
  void line_to(Point point) {
    if (figures_.empty()) {
      figures_.push_back({{Point(0, 0)}, false});
    } else if (figures_.back().closed) {
      figures_.push_back({{figures_.back().points.front()}, false});
    }
    figures_.back().points.push_back(point);
  }

  void close() {
    if (!figures_.empty()) {
      figures_.back().closed = true;
    }
  }

  void clear() { figures_.clear(); }
  [[nodiscard]] const std::vector<Figure>& figures() const { return figures_; }

 private:
  std::vector<Figure> figures_;
};

}  // namespace ngui::compat
