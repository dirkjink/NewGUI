/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The rules of the backends that say which device pixels an operation covers
// (specification, rule A1 and 13.1), without a type of a drawing library.

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>

#include <algorithm>
#include <cmath>

namespace ngui::gfx::details {

// Whole device pixels, from (x0, y0) up to but without (x1, y1).
struct DeviceBox {
  int x0{0};
  int y0{0};
  int x1{0};
  int y1{0};
};

// A device coordinate as an int: lists may hold any finite number, the drawing
// libraries take coordinates up to about 2^29. NaN, which std::clamp() passes
// on, becomes 0.
inline int device_int(float device) {
  constexpr auto limit = static_cast<float>(1 << 29);
  if (std::isnan(device)) {
    return 0;
  }
  return static_cast<int>(std::clamp(device, -limit, limit));
}

// Rule A1: a length or an edge rounded to whole device pixels after scaling.
inline int device_edge(float logical, float scale) {
  return device_int(std::floor((logical * scale) + 0.5F));
}

// The pixels of \a rect, shifted by \a offset and then scaled.
inline DeviceBox device_box(const Rect& rect, Point offset, float scale) {
  return {.x0 = device_edge(rect.x0 + offset.x, scale),
          .y0 = device_edge(rect.y0 + offset.y, scale),
          .x1 = device_edge(rect.x1 + offset.x, scale),
          .y1 = device_edge(rect.y1 + offset.y, scale)};
}

// Calls \a fill for each box of the frame of \a width pixels inside \a outer:
// top, bottom, left and right, which do not overlap; for all of \a outer if
// the frame leaves nothing free.
template <typename Fill>
void for_each_frame_box(const DeviceBox& outer, int width, const Fill& fill) {
  if (width <= 0) {
    return;
  }
  if (2 * width >= outer.x1 - outer.x0 || 2 * width >= outer.y1 - outer.y0) {
    fill(outer);
    return;
  }
  const int top = outer.y0 + width;
  const int bottom = outer.y1 - width;
  fill(DeviceBox{.x0 = outer.x0, .y0 = outer.y0, .x1 = outer.x1, .y1 = top});
  fill(DeviceBox{.x0 = outer.x0, .y0 = bottom, .x1 = outer.x1, .y1 = outer.y1});
  fill(DeviceBox{
      .x0 = outer.x0, .y0 = top, .x1 = outer.x0 + width, .y1 = bottom});
  fill(DeviceBox{
      .x0 = outer.x1 - width, .y0 = top, .x1 = outer.x1, .y1 = bottom});
}

// The middle of a frame of \a width inside \a rrect, on which it is stroked.
inline RRect frame_center(const RRect& rrect, float width) {
  const float half = width / 2;
  return {.rect = rrect.rect.inset_by_copy(half, half),
          .radii = {.tl = std::max(0.0F, rrect.radii.tl - half),
                    .tr = std::max(0.0F, rrect.radii.tr - half),
                    .br = std::max(0.0F, rrect.radii.br - half),
                    .bl = std::max(0.0F, rrect.radii.bl - half)}};
}

}  // namespace ngui::gfx::details
