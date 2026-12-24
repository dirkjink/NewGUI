/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/point.hpp>

#include <cmath>

namespace ngui::widgets::details {

// Where an icon meant for \a x, \a y is drawn: on whole pixels of the device
// (\a scale of them per logical pixel), so that its pixels are not mixed.
inline gfx::Point icon_place(float x, float y, float scale) {
  if (!(scale > 0)) {
    return {x, y};
  }
  return {std::round(x * scale) / scale, std::round(y * scale) / scale};
}

}  // namespace ngui::widgets::details
