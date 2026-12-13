/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The calls of Haiku's DrawingEngine that the decorators make, with a color
// each, on the compatibility layer, so that their code ports line by line.

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/gradient.hpp>

namespace ngui::look::details::decor {

inline void stroke_line(compat::CompatView& view, compat::Point start,
                        compat::Point end, compat::RgbColor color) {
  view.set_high_color(color);
  view.stroke_line(start, end);
}

inline void stroke_rect(compat::CompatView& view, compat::Rect rect,
                        compat::RgbColor color) {
  view.set_high_color(color);
  view.stroke_rect(rect);
}

inline void fill_rect(compat::CompatView& view, compat::Rect rect,
                      compat::RgbColor color) {
  view.set_high_color(color);
  view.fill_rect(rect);
}

inline void fill_rect(compat::CompatView& view, compat::Rect rect,
                      const compat::GradientLinear& gradient) {
  view.fill_rect(rect, gradient);
}

inline void stroke_point(compat::CompatView& view, compat::Point point,
                         compat::RgbColor color) {
  view.set_high_color(color);
  view.fill_rect(compat::Rect(point, point));
}

}  // namespace ngui::look::details::decor
