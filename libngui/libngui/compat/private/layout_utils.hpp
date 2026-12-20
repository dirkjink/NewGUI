/*
 * Copyright 2006-2013, Ingo Weinhold, ingo_weinhold@gmx.de.
 * Copyright 2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/LayoutUtils.cpp and
 * src/kits/interface/Alignment.cpp (commit b1d497bb69), only the alignment
 * of rectangles the looks use. Internal to the compatibility layer
 * (specification 17).
 *
 * Authors (Haiku):
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 */
#pragma once

#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/size.hpp>
#include <libngui/interface_defs.hpp>

#include <cmath>

namespace ngui::compat {

// Haiku casts with (int), which truncates; truncf() is the same without
// the conversion back to float.

// BAlignment::RelativeHorizontal() and RelativeVertical(); the unset and
// full values are Haiku's -1 and -2.
inline float relative_horizontal(const layout::Alignment& alignment) {
  switch (alignment.horizontal) {
    case layout::HorizontalAlignment::left:
      return 0;
    case layout::HorizontalAlignment::right:
      return 1;
    case layout::HorizontalAlignment::center:
      return 0.5F;
    case layout::HorizontalAlignment::unset:
      return -1;
    case layout::HorizontalAlignment::use_full_width:
      return -2;
  }
  return 0;
}

inline float relative_vertical(const layout::Alignment& alignment) {
  switch (alignment.vertical) {
    case layout::VerticalAlignment::top:
      return 0;
    case layout::VerticalAlignment::bottom:
      return 1;
    case layout::VerticalAlignment::middle:
      return 0.5F;
    case layout::VerticalAlignment::unset:
      return -1;
    case layout::VerticalAlignment::use_full_height:
      return -2;
  }
  return 0;
}

class LayoutUtils {
 public:
  static Rect align_in_frame(Rect frame, Size max_size,
                             layout::Alignment alignment);
  static Rect align_on_rect(Rect rect, Size size, layout::Alignment alignment);
};

inline Rect LayoutUtils::align_in_frame(Rect frame, Size max_size,
                                        layout::Alignment alignment) {
  // align according to the given alignment
  if (max_size.width < frame.width() &&
      alignment.horizontal != layout::HorizontalAlignment::use_full_width) {
    frame.left += std::trunc((frame.width() - max_size.width) *
                             relative_horizontal(alignment));
    frame.right = frame.left + max_size.width;
  }
  if (max_size.height < frame.height() &&
      alignment.vertical != layout::VerticalAlignment::use_full_height) {
    frame.top += std::trunc((frame.height() - max_size.height) *
                            relative_vertical(alignment));
    frame.bottom = frame.top + max_size.height;
  }

  return frame;
}

inline Rect LayoutUtils::align_on_rect(Rect rect, Size size,
                                       layout::Alignment alignment) {
  rect.left +=
      std::trunc((rect.width() - size.width) * relative_horizontal(alignment));
  rect.top += std::trunc(((rect.height() - size.height)) *
                         relative_vertical(alignment));
  rect.right = rect.left + size.width;
  rect.bottom = rect.top + size.height;

  return rect;
}

}  // namespace ngui::compat
