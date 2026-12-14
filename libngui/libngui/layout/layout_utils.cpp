/*
 * Copyright 2006-2013, Ingo Weinhold, ingo_weinhold@gmx.de.
 * Copyright 2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/LayoutUtils.cpp and Alignment.cpp
 * (commit b1d497bb69). NewGUI counts sizes in pixels (see LayoutUtils.h), so
 * the "+ 1" and "- 1" of add_distances() and subtract_distances() are gone;
 * the rectangle functions use the half-open gfx::Rect, whose width is the
 * pixel count, with Haiku's formulas. The layout tree dump is not ported.
 *
 * Authors (Haiku):
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 */

#include <algorithm>
#include <cstdint>
#include <libngui/layout/layout_utils.hpp>

#include <cmath>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <typeinfo>
#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <libngui/layout/private/view_layout_item.hpp>

namespace ngui::layout {

// add_sizes_int32
std::int32_t LayoutUtils::add_sizes_int32(std::int32_t a, std::int32_t b) {
  if (a >= (std::int32_t)size_unlimited - b) {
    return (std::int32_t)size_unlimited;
  }
  return a + b;
}

// add_sizes_int32
std::int32_t LayoutUtils::add_sizes_int32(std::int32_t a, std::int32_t b,
                                          std::int32_t c) {
  return add_sizes_int32(add_sizes_int32(a, b), c);
}

// add_distances
float LayoutUtils::add_distances(float a, float b) {
  const float sum = a + b;
  if (sum >= size_unlimited) {
    return size_unlimited;
  }

  return sum;
}

// add_distances
float LayoutUtils::add_distances(float a, float b, float c) {
  return add_distances(add_distances(a, b), c);
}

// subtract_sizes_int32
std::int32_t LayoutUtils::subtract_sizes_int32(std::int32_t a, std::int32_t b) {
  if (a < b) {
    return 0;
  }
  return a - b;
}

// subtract_distances
float LayoutUtils::subtract_distances(float a, float b) {
  if (a < b) {
    return 0;
  }
  return a - b;
}

// fix_size_constraints
void LayoutUtils::fix_size_constraints(float& min, float& max,
                                       float& preferred) {
  max = std::max(max, min);
  if (preferred < min) {
    preferred = min;
  } else if (preferred > max) {
    preferred = max;
  }
}

// fix_size_constraints
void LayoutUtils::fix_size_constraints(gfx::Size& min, gfx::Size& max,
                                       gfx::Size& preferred) {
  fix_size_constraints(min.w, max.w, preferred.w);
  fix_size_constraints(min.h, max.h, preferred.h);
}

// is_set
bool LayoutUtils::is_set(float size) { return size != size_unset; }

// compose_size
gfx::Size LayoutUtils::compose_size(gfx::Size size, gfx::Size layout_size) {
  if (!is_set(size.w)) {
    size.w = layout_size.w;
  }
  if (!is_set(size.h)) {
    size.h = layout_size.h;
  }

  return size;
}

// compose_alignment
layout::Alignment LayoutUtils::compose_alignment(
    layout::Alignment alignment, layout::Alignment layout_alignment) {
  if (alignment.horizontal == layout::HorizontalAlignment::unset) {
    alignment.horizontal = layout_alignment.horizontal;
  }
  if (alignment.vertical == layout::VerticalAlignment::unset) {
    alignment.vertical = layout_alignment.vertical;
  }

  return alignment;
}

// RelativeHorizontal
float LayoutUtils::relative_horizontal(layout::Alignment alignment) {
  return alignment.relative_horizontal();
}

// RelativeVertical
float LayoutUtils::relative_vertical(layout::Alignment alignment) {
  return alignment.relative_vertical();
}

}  // namespace ngui::layout

namespace ngui {

// Ported from Haiku: src/kits/interface/Alignment.cpp (commit b1d497bb69),
// which returned the enum's value for unset and full width.
float layout::Alignment::relative_horizontal() const {
  switch (horizontal) {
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

float layout::Alignment::relative_vertical() const {
  switch (vertical) {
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

}  // namespace ngui

namespace ngui::layout {

// AlignInFrame
// This method restricts the dimensions of the resulting rectangle according
// to the available size specified by max_size.
gfx::Rect LayoutUtils::align_in_frame(gfx::Rect frame, gfx::Size max_size,
                                      layout::Alignment alignment) {
  // align according to the given alignment
  if (max_size.w < frame.width() &&
      alignment.horizontal != layout::HorizontalAlignment::use_full_width) {
    frame.x0 += std::trunc((frame.width() - max_size.w) *
                           relative_horizontal(alignment));
    frame.x1 = frame.x0 + max_size.w;
  }
  if (max_size.h < frame.height() &&
      alignment.vertical != layout::VerticalAlignment::use_full_height) {
    frame.y0 += std::trunc((frame.height() - max_size.h) *
                           relative_vertical(alignment));
    frame.y1 = frame.y0 + max_size.h;
  }

  return frame;
}

// AlignInFrame
void LayoutUtils::align_in_frame(View* view, gfx::Rect frame) {
  gfx::Size max_size = view->max_size();
  layout::Alignment alignment = view->layout_alignment();
  if (view->has_height_for_width()) {
    // The view has height for width, so we do the horizontal alignment
    // ourselves and restrict the height max constraint respectively.
    if (max_size.w < frame.width() &&
        alignment.horizontal != layout::HorizontalAlignment::use_full_width) {
      const float offset = std::floor((frame.width() - max_size.w) *
                                      relative_horizontal(alignment));
      frame.x0 += offset;
      frame.x1 = frame.x0 + max_size.w;
    }
    alignment.horizontal = layout::HorizontalAlignment::use_full_width;
    float min_height = 0.0F;
    float max_height = 0.0F;
    float preferred_height = 0.0F;
    view->get_height_for_width(frame.width(), &min_height, &max_height,
                               &preferred_height);
    frame.y1 = frame.y0 + std::max(frame.height(), min_height);
    max_size.h = min_height;
  }
  frame = align_in_frame(frame, max_size, alignment);
  view->move_to(frame.left_top());
  view->resize_to(frame.width(), frame.height());
}

// AlignOnRect
// This method, unlike align_in_frame(), provides the possibility to return
// a rectangle with dimensions greater than the available size.
gfx::Rect LayoutUtils::align_on_rect(gfx::Rect rect, gfx::Size size,
                                     layout::Alignment alignment) {
  rect.x0 +=
      std::trunc((rect.width() - size.w) * relative_horizontal(alignment));
  rect.y0 +=
      std::trunc((rect.height() - size.h) * relative_vertical(alignment));
  rect.x1 = rect.x0 + size.w;
  rect.y1 = rect.y0 + size.h;

  return rect;
}

// Offsets a rectangle's location so that it lies fully in a given rectangular
// frame.
//
// If the rectangle is too wide/high to fully fit in the frame, its left/top
// edge is offset to 0. The rect's size always remains unchanged.
gfx::Rect LayoutUtils::move_into_frame(gfx::Rect rect, gfx::Size frame_size) {
  gfx::Point left_top = rect.left_top();

  // enforce horizontal limits; favor left edge
  if (rect.x1 > frame_size.w) {
    left_top.x -= rect.x1 - frame_size.w;
  }
  left_top.x = std::max<float>(left_top.x, 0);

  // enforce vertical limits; favor top edge
  if (rect.y1 > frame_size.h) {
    left_top.y -= rect.y1 - frame_size.h;
  }
  left_top.y = std::max<float>(left_top.y, 0);

  return {left_top.x, left_top.y, left_top.x + rect.width(),
          left_top.y + rect.height()};
}

// ComposeSpacing
// Haiku's BControlLook::ComposeSpacing() (src/kits/interface/ControlLook.cpp),
// with the look and the font given instead of be_control_look.
float LayoutUtils::compose_spacing(float spacing, const look::ControlLook& look,
                                   const text::TextSystem& text) {
  // NewGUI: only the constants are converted to int; NaN and huge values
  // stay as they are (the conversion is undefined for them)
  if (!(spacing >= use_border_spacing && spacing <= use_default_spacing)) {
    return spacing;
  }

  switch ((int)spacing) {
    case (int)use_default_spacing:
    case (int)use_item_spacing:
      return look.default_item_spacing(text);
    case (int)use_half_item_spacing:
      return std::ceil(look.default_item_spacing(text) * 0.5F);
    case (int)use_window_spacing:
      return look.default_item_spacing(text);
    case (int)use_small_spacing:
      return std::ceil(look.default_item_spacing(text) * 0.7F);
    case (int)use_corner_spacing:
      return std::ceil(look.default_item_spacing(text) * 1.272F);
    case (int)use_big_spacing:
      return std::ceil(look.default_item_spacing(text) * 1.8F);

    case (int)use_border_spacing:
      return std::max(1.0F,
                      std::floor(look.default_item_spacing(text) / 11.0F));

    default:
      break;
  }

  return spacing;
}

// ComposeSpacing
float LayoutUtils::compose_spacing(float spacing) {
  // only the constants need a look (NewGUI: NaN neither)
  if (!(spacing >= use_border_spacing && spacing <= use_default_spacing)) {
    return spacing;
  }

  return compose_spacing(spacing, *look::LookRegistry::default_look(),
                         text::TextSystem::get_default());
}

// #pragma mark - debugging

namespace {

// The class of \a object, readable where the compiler allows (Haiku's
// class_name()).
template <typename T>
std::string class_name(const T& object) {
  const char* name = typeid(object).name();
#if __has_include(<cxxabi.h>)
  int status = 0;
  char* demangled = abi::__cxa_demangle(name, nullptr, nullptr, &status);
  if (status == 0 && demangled != nullptr) {
    std::string result = demangled;
    // __cxa_demangle() returns memory of malloc()
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
    std::free(demangled);
    return result;
  }
#endif
  // MSVC: "class ngui::View"
  std::string result = name;
  for (const std::string_view prefix : {"class ", "struct "}) {
    if (result.starts_with(prefix)) {
      return result.substr(prefix.size());
    }
  }
  return result;
}

std::string sizes(const std::string& indent, gfx::Rect frame, gfx::Size min,
                  gfx::Size max, gfx::Size preferred) {
  return std::format(
      "{0}  frame: ({1:f}, {2:f}, {3:f}, {4:f})\n"
      "{0}  min:   ({5:f}, {6:f})\n"
      "{0}  max:   ({7:f}, {8:f})\n"
      "{0}  pref:  ({9:f}, {10:f})\n",
      indent, frame.x0, frame.y0, frame.x1, frame.y1, min.w, min.h, max.w,
      max.h, preferred.w, preferred.h);
}

void dump_item(LayoutItem* item, int level, bool is_view_layout,
               std::string& output);

void dump_view(View* view, int level, std::string& output) {
  const std::string indent(static_cast<std::size_t>(level) * 4, ' ');
  if (view == nullptr) {
    output += indent + "<null view>\n";
    return;
  }

  output += std::format("{}view {} ({} {}):\n", indent,
                        static_cast<const void*>(view), class_name(*view),
                        view->name());
  output += sizes(indent, view->frame(), view->min_size(), view->max_size(),
                  view->preferred_size());

  if (Layout* layout = view->get_layout()) {
    dump_item(layout, level, true, output);
    return;
  }

  for (std::int32_t i = 0; i < view->count_children(); i++) {
    output += indent + "    ---\n";
    dump_view(view->child_at(i), level + 1, output);
  }
}

void dump_item(LayoutItem* item, int level, bool is_view_layout,
               std::string& output) {
  if (auto* view_item = dynamic_cast<details::ViewLayoutItem*>(item)) {
    dump_view(view_item->view(), level, output);
    return;
  }

  const std::string indent(static_cast<std::size_t>(level) * 4, ' ');
  if (item == nullptr) {
    output += indent + "<null item>\n";
    return;
  }

  auto* layout = dynamic_cast<Layout*>(item);
  if (is_view_layout) {
    output +=
        std::format("{}  [layout {} ({})]\n", indent,
                    static_cast<const void*>(layout), class_name(*layout));
  } else {
    output += std::format("{}item {} ({}):\n", indent,
                          static_cast<const void*>(item), class_name(*item));
  }
  output += sizes(indent, item->frame(), item->min_size(), item->max_size(),
                  item->preferred_size());

  if (layout == nullptr) {
    return;
  }

  for (std::int32_t i = 0; i < layout->count_items(); i++) {
    output += indent + "    ---\n";
    dump_item(layout->item_at(i), level + 1, false, output);
  }
}

}  // namespace

/* static*/ std::string LayoutUtils::get_layout_tree_dump(View* view) {
  std::string result;
  dump_view(view, 0, result);
  return result;
}

/* static*/ std::string LayoutUtils::get_layout_tree_dump(LayoutItem* item) {
  std::string result;
  dump_item(item, 0, false, result);
  return result;
}

}  // namespace ngui::layout
