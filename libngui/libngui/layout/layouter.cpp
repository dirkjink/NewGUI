/*
 * Copyright 2006, Ingo Weinhold <bonefish@cs.tu-berlin.de>.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/layouter/Layouter.cpp (commit
 * b1d497bb69).
 */

#include <libngui/layout/private/layouter.hpp>

#include <libngui/layout/layout_utils.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::layout::details {

// constructor
LayoutInfo::LayoutInfo() = default;

// destructor
LayoutInfo::~LayoutInfo() = default;

// element_range_size
float LayoutInfo::element_range_size(std::int32_t position,
                                     std::int32_t length) {
  if (length == 1) {
    return element_size(position);
  }

  const int last_index = position + length - 1;
  return element_location(last_index) + element_size(last_index) -
         element_location(position);
}

// #pragma mark -

// constructor
Layouter::Layouter() = default;

// destructor
Layouter::~Layouter() = default;

// #pragma mark -

std::int32_t layouter_size(float size, std::int32_t not_a_number) {
  if (std::isnan(size)) {
    return not_a_number;
  }
  return (std::int32_t)std::clamp(size, 0.0F, size_unlimited);
}

std::int32_t layouter_spacing(float spacing) {
  if (std::isnan(spacing)) {
    return 0;
  }
  return (std::int32_t)std::clamp(spacing, -size_unlimited, size_unlimited);
}

float layouter_weight(float weight) {
  if (!(weight > 0)) {
    return 0;
  }
  return std::min(weight, std::numeric_limits<float>::max());
}

}  // namespace ngui::layout::details
