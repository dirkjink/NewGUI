/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/layout/layout_utils.hpp>

#include <algorithm>
#include <cmath>

namespace ngui::layout::details {

// NewGUI: a spacing as the layouts keep it: a spacing constant, or pixels
// within the range the layouters count in; \a otherwise for NaN (ADR-138: a
// value outside its domain is normalized, NaN keeps the old value).
inline float normalized_spacing(float spacing, float otherwise) {
  if (std::isnan(spacing)) {
    return otherwise;
  }
  return std::clamp(spacing, -size_unlimited, size_unlimited);
}

}  // namespace ngui::layout::details
