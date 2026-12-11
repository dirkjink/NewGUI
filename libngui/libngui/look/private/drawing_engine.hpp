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

inline void stroke_line(compat::CompatView& view, compat::BPoint start,
                        compat::BPoint end, compat::rgb_color color) {
  view.SetHighColor(color);
  view.StrokeLine(start, end);
}

inline void stroke_rect(compat::CompatView& view, compat::BRect rect,
                        compat::rgb_color color) {
  view.SetHighColor(color);
  view.StrokeRect(rect);
}

inline void fill_rect(compat::CompatView& view, compat::BRect rect,
                      compat::rgb_color color) {
  view.SetHighColor(color);
  view.FillRect(rect);
}

inline void fill_rect(compat::CompatView& view, compat::BRect rect,
                      const compat::BGradientLinear& gradient) {
  view.FillRect(rect, gradient);
}

inline void stroke_point(compat::CompatView& view, compat::BPoint point,
                         compat::rgb_color color) {
  view.SetHighColor(color);
  view.FillRect(compat::BRect(point, point));
}

}  // namespace ngui::look::details::decor
