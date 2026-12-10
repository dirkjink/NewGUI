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

#include <algorithm>
#include <cmath>
#include <limits>

#include <libngui/layout/layout_utils.hpp>

namespace ngui::layout {

// constructor
LayoutInfo::LayoutInfo() {}

// destructor
LayoutInfo::~LayoutInfo() {}

// ElementRangeSize
float LayoutInfo::ElementRangeSize(int32 position, int32 length) {
  if (length == 1) {
    return ElementSize(position);
  }

  int lastIndex = position + length - 1;
  return ElementLocation(lastIndex) + ElementSize(lastIndex) -
         ElementLocation(position);
}

// #pragma mark -

// constructor
Layouter::Layouter() {}

// destructor
Layouter::~Layouter() {}

// #pragma mark -

int32 LayouterSize(float size, int32 notANumber) {
  if (std::isnan(size)) {
    return notANumber;
  }
  return (int32)std::clamp(size, 0.0f, kSizeUnlimited);
}

int32 LayouterSpacing(float spacing) {
  if (std::isnan(spacing)) {
    return 0;
  }
  return (int32)std::clamp(spacing, -kSizeUnlimited, kSizeUnlimited);
}

float LayouterWeight(float weight) {
  if (!(weight > 0)) {
    return 0;
  }
  return std::min(weight, std::numeric_limits<float>::max());
}

}  // namespace ngui::layout
