// SPDX-FileCopyrightText: 2003-2023 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: DarkWyrm <bpmagic@columbus.rr.com>
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: François Revol <revol@free.fr>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
// SPDX-FileContributor: Clemens Zeidler <haiku@clemens-zeidler.de>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
// (commit b1d497bb69), the part of BeControlLook that draws the tabs: the tab
// frame, the active and the inactive tab, and the splitter.
//
// The rest of the class is in be_control_look.cpp, whose header lists the
// changes to the original.

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

#include <cstdint>

namespace ngui::look::details {

namespace {

// Which ends of a tab's outline are drawn: they run out into the line of the
// tab frame, below the tab beside it.
struct TabEnds {
  bool first;
  bool last;
  bool corner;
};

// The outline of a tab at the top or the bottom. \a base_row is the row of the
// tab frame, \a far_row the one opposite; the rows between count from
// far_row down, at the bottom, too, as in Haiku.
void add_upright_outline(PixelLines& lines, float left, float right,
                         float base_row, float far_row, TabEnds ends,
                         const gfx::Color& light, const gfx::Color& dark) {
  if (ends.first) {
    // before going up
    lines.add_pixel({left - 1, base_row - 1}, light);
    lines.add({left, base_row - 2}, {left, base_row - 3}, light);
  }

  // going up
  lines.add({left + 1, base_row - 4}, {left + 1, far_row + 5}, light);

  // before going right
  lines.add({left + 2, far_row + 4}, {left + 2, far_row + 2}, light);
  lines.add({left + 3, far_row + 1}, {left + 4, far_row + 1}, light);

  // going right
  lines.add({left + 5, far_row}, {right - 5, far_row}, light);

  // after going right
  lines.add({right - 4, far_row + 1}, {right - 3, far_row + 1}, light);
  lines.add({right - 2, far_row + 2}, {right - 2, far_row + 3}, dark);

  // going down
  lines.add({right - 1, far_row + 4}, {right - 1, base_row - 4}, dark);

  if (ends.last) {
    // after going down
    lines.add({right, base_row - 3}, {right, base_row - 2}, dark);
    lines.add_pixel({right + 1, base_row - 1}, dark);
  }
  if (ends.corner) {
    lines.add_pixel({right + 2, base_row}, dark);
  }
}

// The same for a tab at the left or the right, with columns for rows.
void add_sideways_outline(PixelLines& lines, float top, float bottom,
                          float base_column, float far_column, TabEnds ends,
                          const gfx::Color& light, const gfx::Color& dark) {
  if (ends.first) {
    // before going left
    lines.add_pixel({base_column - 1, top - 1}, light);
    lines.add({base_column - 2, top}, {base_column - 3, top}, light);
  }

  // going left
  lines.add({base_column - 4, top + 1}, {far_column + 5, top + 1}, light);

  // before going down
  lines.add({far_column + 2, top + 2}, {far_column + 4, top + 2}, light);
  lines.add({far_column + 1, top + 3}, {far_column + 1, top + 4}, light);

  // going down
  lines.add({far_column, top + 5}, {far_column, bottom - 5}, light);

  // after going down
  lines.add({far_column + 1, bottom - 4}, {far_column + 1, bottom - 3}, light);
  lines.add({far_column + 2, bottom - 2}, {far_column + 3, bottom - 2}, dark);

  // going right
  lines.add({far_column + 4, bottom - 1}, {base_column - 4, bottom - 1}, dark);

  if (ends.last) {
    // after going right
    lines.add({base_column - 3, bottom}, {base_column - 2, bottom}, dark);
    lines.add_pixel({base_column - 1, bottom + 1}, dark);
  }
  if (ends.corner) {
    lines.add_pixel({base_column, bottom + 2}, dark);
  }
}

void draw_outline(gfx::Canvas& canvas, const gfx::Rect& rect, Border side,
                  TabEnds ends, const gfx::Color& base) {
  const gfx::Color light = tint_color(base, lighten_max_tint);
  const gfx::Color dark = tint_color(base, darken4_tint);
  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  switch (side) {
    case Border::left:
      add_sideways_outline(lines, top, bottom, right, left, ends, light, dark);
      break;
    case Border::right:
      add_sideways_outline(lines, top, bottom, left, right, ends, light, dark);
      break;
    case Border::top:
      add_upright_outline(lines, left, right, bottom, top, ends, light, dark);
      break;
    case Border::bottom:
      add_upright_outline(lines, left, right, top, bottom, ends, light, dark);
      break;
  }
  lines.draw(canvas);
}

// The line of the tab frame along \a rect, a tab or the whole frame on
// \a side of the contents, \a beyond pixels longer at both ends.
void draw_frame_line(gfx::Canvas& canvas, const gfx::Rect& rect, Border side,
                     float beyond, const gfx::Color& color) {
  const auto [left, top, right, bottom] = edge_pixels(rect);
  if (side == Border::left || side == Border::right) {
    const float x = side == Border::left ? right : left;
    stroke_line(canvas, {x, top - beyond}, {x, bottom + beyond}, color);
  } else {
    const float y = side == Border::top ? bottom : top;
    stroke_line(canvas, {left - beyond, y}, {right + beyond, y}, color);
  }
}

}  // namespace

void BeControlLook::draw_tab_frame(DrawContext& context, gfx::Rect& rect,
                                   const gfx::Color& base,
                                   ControlStateFlags /* flags*/,
                                   BorderFlags /* borders*/,
                                   BorderStyle /* border_style*/,
                                   Border side) const {
  fill_rect(context.canvas, rect, to_8_bits(base));
  draw_frame_line(context.canvas, rect, side, 0,
                  tint_color(base, lighten_max_tint));
}

void BeControlLook::draw_active_tab(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags /* flags*/, BorderFlags /* borders*/, Border side,
    std::int32_t /* index*/, std::int32_t /* selected*/,
    std::int32_t /* first*/, std::int32_t /* last*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  // clip draw rect to rect plus 2px
  const ClipScope clip(context.canvas, rect.inset_by_copy(-2, -2));
  draw_outline(context.canvas, rect, side,
               {.first = true, .last = true, .corner = true}, base);

  // undraw white line
  draw_frame_line(context.canvas, rect, side, 1, to_8_bits(base));

  // inset rect for view contents
  rect.inset_by(2, 2);
}

void BeControlLook::draw_inactive_tab(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      ControlStateFlags /* flags*/,
                                      BorderFlags /* borders*/, Border side,
                                      std::int32_t index, std::int32_t selected,
                                      std::int32_t first,
                                      std::int32_t /* last*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  // clip draw rect to rect plus 2px
  const ClipScope clip(context.canvas, rect.inset_by_copy(-2, -2));

  // the beginning only for the first tab, the end not before the selected tab
  // (not `selected - 1`, which overflows for the least int32)
  const bool is_before_selected = static_cast<std::int64_t>(index) + 1 ==
                                  static_cast<std::int64_t>(selected);
  draw_outline(
      context.canvas, rect, side,
      {.first = index == first, .last = !is_before_selected, .corner = false},
      base);

  // inset rect for view contents
  rect.inset_by(2, 2);
}

void BeControlLook::draw_splitter(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  layout::Orientation orientation,
                                  ControlStateFlags flags,
                                  BorderFlags borders) const {
  const gfx::Color background = splitter_background(base, flags);
  draw_dotted_splitter(*this, context, rect, background,
                       sunken_dots(background), orientation, flags, borders);
}

}  // namespace ngui::look::details
