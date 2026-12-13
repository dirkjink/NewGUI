/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/rrect.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace ngui::gfx {

namespace {

// A negative, NaN or infinite radius means "no rounding", as in Skia.
float sanitized_radius(float radius) {
  return std::isfinite(radius) && radius > 0.0F ? radius : 0.0F;
}

// The largest factor <= 1 for which two adjacent radii fit their edge. In
// double, so that the sum of two large radii cannot overflow.
double fit_factor(float edge, float first, float second) {
  const double sum = static_cast<double>(first) + second;
  return sum > edge ? edge / sum : 1.0;
}

}  // namespace

RRect RRect::normalized() const {
  if (rect.is_empty()) {
    return {.rect = rect,
            .radii = {.tl = 0.0F, .tr = 0.0F, .br = 0.0F, .bl = 0.0F}};
  }

  Radii fitted = {.tl = sanitized_radius(radii.tl),
                  .tr = sanitized_radius(radii.tr),
                  .br = sanitized_radius(radii.br),
                  .bl = sanitized_radius(radii.bl)};

  const float width = rect.width();
  const float height = rect.height();

  const double factor = std::min({fit_factor(width, fitted.tl, fitted.tr),
                                  fit_factor(height, fitted.tr, fitted.br),
                                  fit_factor(width, fitted.br, fitted.bl),
                                  fit_factor(height, fitted.bl, fitted.tl)});
  // Halving a subnormal extent rounds and may round up; then two radii at
  // the limit would exceed their edge (found by the fuzz target Rect).
  const float shorter = std::min(width, height);
  float limit = shorter / 2.0F;
  if (limit + limit > shorter) {
    limit = std::nextafter(limit, 0.0F);
  }

  for (float* radius : {&fitted.tl, &fitted.tr, &fitted.br, &fitted.bl}) {
    *radius = std::min(static_cast<float>(*radius * factor), limit);
  }

  return {.rect = rect, .radii = fitted};
}

}  // namespace ngui::gfx
