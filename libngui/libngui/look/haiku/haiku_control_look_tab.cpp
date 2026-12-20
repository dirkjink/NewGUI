/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the tabs: the tab frame,
 * the active and the inactive tab, and the splitter.
 *
 * The rest of the class is in haiku_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/layout_utils.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/shape.hpp>
#include <libngui/compat/private/string.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look_constants.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::compat {

void HaikuControlLook::draw_tab_frame(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags /* flags*/, look::BorderFlags borders,
    BorderStyle border_style, look::Border side) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  if (side == look::Border::top || side == look::Border::bottom) {
    // draw an inactive tab frame behind all tabs
    borders = look::Border::top | look::Border::bottom;
    if (border_style != BorderStyle::none) {
      borders |= look::Border::left | look::Border::right;
    }

    // DrawInactiveTab draws 2px border
    // draw tab frame wider to align B_PLAIN_BORDER with it
    if (border_style == BorderStyle::plain) {
      rect.inset_by(-1, 0);
    }
  } else if (side == look::Border::left || side == look::Border::right) {
    // draw an inactive tab frame behind all tabs
    borders = look::Border::left | look::Border::right;
    if (border_style != BorderStyle::none) {
      borders |= look::Border::top | look::Border::bottom;
    }

    // DrawInactiveTab draws 2px border
    // draw tab frame wider to align B_PLAIN_BORDER with it
    if (border_style == BorderStyle::plain) {
      rect.inset_by(0, -1);
    }
  }

  draw_inactive_tab(view, rect, rect, base, {}, borders, side);
}

void HaikuControlLook::draw_active_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders, look::Border side,
    std::int32_t /*unused*/, std::int32_t /*unused*/, std::int32_t /*unused*/,
    std::int32_t /*unused*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // Snap the rectangle to pixels to avoid rounding errors.
  rect.left = std::floor(rect.left);
  rect.right = std::floor(rect.right);
  rect.top = std::floor(rect.top);
  rect.bottom = std::floor(rect.bottom);

  // save the clipping constraints of the view
  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  RgbColor edge_shadow_color{};
  RgbColor edge_light_color{};
  RgbColor frame_shadow_color{};
  RgbColor frame_light_color{};
  RgbColor bevel_shadow_color{};
  RgbColor bevel_light_color{};
  GradientLinear fill_gradient;
  fill_gradient.set_start(rect.left_top() + Point(3, 3));
  fill_gradient.set_end(rect.left_bottom() + Point(3, -3));

  if (flags.has(look::ControlState::disabled)) {
    edge_light_color = base;
    edge_shadow_color = base;
    frame_light_color = tint_color(base, 1.25);
    frame_shadow_color = tint_color(base, 1.30F);
    bevel_light_color = tint_color(base, 0.8F);
    bevel_shadow_color = tint_color(base, 1.07F);
    fill_gradient.add_color(tint_color(base, 0.85F), 0);
    fill_gradient.add_color(base, 255);
  } else {
    edge_light_color = tint_color(base, 0.80F);
    edge_shadow_color = tint_color(base, 1.03F);
    frame_light_color = tint_color(base, 1.30F);
    frame_shadow_color = tint_color(base, 1.30F);
    bevel_light_color = tint_color(base, 0.6F);
    bevel_shadow_color = tint_color(base, 1.07F);
    fill_gradient.add_color(tint_color(base, 0.75), 0);
    fill_gradient.add_color(tint_color(base, 1.03F), 255);
  }

  constexpr float round_corner_radius = 4.0F;

  // left top corner dimensions
  Rect left_top_corner(rect);
  left_top_corner.right =
      std::floor(left_top_corner.left + round_corner_radius);
  left_top_corner.bottom = std::floor(rect.top + round_corner_radius);

  // right top corner dimensions
  Rect right_top_corner(rect);
  right_top_corner.left =
      std::floor(right_top_corner.right - round_corner_radius);
  right_top_corner.bottom = std::floor(rect.top + round_corner_radius);

  // left bottom corner dimensions
  Rect left_bottom_corner(rect);
  left_bottom_corner.right =
      std::floor(left_bottom_corner.left + round_corner_radius);
  left_bottom_corner.top = std::floor(rect.bottom - round_corner_radius);

  // right bottom corner dimensions
  Rect right_bottom_corner(rect);
  right_bottom_corner.left =
      std::floor(right_bottom_corner.right - round_corner_radius);
  right_bottom_corner.top = std::floor(rect.bottom - round_corner_radius);

  std::array<Rect, 2> round_corner;

  switch (side) {
    case look::Border::top:
      round_corner[0] = left_top_corner;
      round_corner[1] = right_top_corner;

      // draw the left top corner
      draw_round_corner_left_top(view, left_top_corner, update_rect, base,
                                 edge_shadow_color, frame_light_color,
                                 bevel_light_color, fill_gradient);
      // draw the right top corner
      // Light top and left, shadow right and bottom, as in Haiku.
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      draw_round_corner_right_top(
          view, right_top_corner, update_rect, base, edge_shadow_color,
          edge_light_color, frame_light_color, frame_shadow_color,
          bevel_light_color, bevel_shadow_color, fill_gradient);
      break;
    case look::Border::bottom:
      round_corner[0] = left_bottom_corner;
      round_corner[1] = right_bottom_corner;

      // draw the left bottom corner
      // Light top and left, shadow right and bottom, as in Haiku.
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      draw_round_corner_left_bottom(
          view, left_bottom_corner, update_rect, base, edge_shadow_color,
          edge_light_color, frame_light_color, frame_shadow_color,
          bevel_light_color, bevel_shadow_color, fill_gradient);
      // draw the right bottom corner
      draw_round_corner_right_bottom(view, right_bottom_corner, update_rect,
                                     base, edge_light_color, frame_shadow_color,
                                     bevel_shadow_color, fill_gradient);
      break;
    case look::Border::left:
      round_corner[0] = left_top_corner;
      round_corner[1] = left_bottom_corner;

      // draw the left top corner
      draw_round_corner_left_top(view, left_top_corner, update_rect, base,
                                 edge_shadow_color, frame_light_color,
                                 bevel_light_color, fill_gradient);
      // draw the left bottom corner
      // Light top and left, shadow right and bottom, as in Haiku.
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      draw_round_corner_left_bottom(
          view, left_bottom_corner, update_rect, base, edge_shadow_color,
          edge_light_color, frame_light_color, frame_shadow_color,
          bevel_light_color, bevel_shadow_color, fill_gradient);
      break;
    case look::Border::right:
      round_corner[0] = right_top_corner;
      round_corner[1] = right_bottom_corner;

      // draw the right top corner
      // Light top and left, shadow right and bottom, as in Haiku.
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      draw_round_corner_right_top(
          view, right_top_corner, update_rect, base, edge_shadow_color,
          edge_light_color, frame_light_color, frame_shadow_color,
          bevel_light_color, bevel_shadow_color, fill_gradient);
      // draw the right bottom corner
      draw_round_corner_right_bottom(view, right_bottom_corner, update_rect,
                                     base, edge_light_color, frame_shadow_color,
                                     bevel_shadow_color, fill_gradient);
      break;
    default:
      break;
  }

  // clip out the corners
  view->clip_to_inverse_rect(round_corner[0]);
  view->clip_to_inverse_rect(round_corner[1]);

  look::BorderFlags borders_to_draw;
  switch (side) {
    case look::Border::top:
      borders_to_draw =
          (look::Border::left | look::Border::top | look::Border::right);
      break;
    case look::Border::bottom:
      borders_to_draw =
          (look::Border::left | look::Border::bottom | look::Border::right);
      break;
    case look::Border::left:
      borders_to_draw =
          (look::Border::left | look::Border::bottom | look::Border::top);
      break;
    case look::Border::right:
      borders_to_draw =
          (look::Border::right | look::Border::bottom | look::Border::top);
      break;
    default:
      break;
  }

  // draw the rest of frame and fill
  draw_frame(view, rect, edge_shadow_color, edge_shadow_color, edge_light_color,
             edge_light_color, borders);
  if (side == look::Border::top || side == look::Border::bottom) {
    if (!borders.has(look::Border::left)) {
      rect.left++;
    }
    if (!borders.has(look::Border::right)) {
      rect.right--;
    }
  } else if (side == look::Border::left || side == look::Border::right) {
    if (!borders.has(look::Border::top)) {
      rect.top++;
    }
    if (!borders.has(look::Border::bottom)) {
      rect.bottom--;
    }
  }

  draw_frame(view, rect, frame_light_color, frame_light_color,
             frame_shadow_color, frame_shadow_color, borders_to_draw);

  draw_frame(view, rect, bevel_light_color, bevel_light_color,
             bevel_shadow_color, bevel_shadow_color);

  view->fill_rect(rect, fill_gradient);

  // restore the clipping constraints of the view
  view->pop_state();
}

void HaikuControlLook::draw_inactive_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders, look::Border side,
    std::int32_t /*unused*/, std::int32_t /*unused*/, std::int32_t /*unused*/,
    std::int32_t /*unused*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor edge_shadow_color{};
  RgbColor edge_light_color{};
  RgbColor frame_shadow_color{};
  RgbColor frame_light_color{};
  RgbColor bevel_shadow_color{};
  RgbColor bevel_light_color{};
  GradientLinear fill_gradient;
  fill_gradient.set_start(rect.left_top() + Point(3, 3));
  fill_gradient.set_end(rect.left_bottom() + Point(3, -3));

  if (flags.has(look::ControlState::disabled)) {
    edge_light_color = base;
    edge_shadow_color = base;
    frame_light_color = tint_color(base, 1.25);
    frame_shadow_color = tint_color(base, 1.30F);
    bevel_light_color = tint_color(base, 0.8F);
    bevel_shadow_color = tint_color(base, 1.07F);
    fill_gradient.add_color(tint_color(base, 0.85F), 0);
    fill_gradient.add_color(base, 255);
  } else {
    if (base.is_light()) {
      edge_light_color = tint_color(base, 0.80F);
      edge_shadow_color = tint_color(base, 1.03F);
      frame_light_color = tint_color(base, 1.30F);
      frame_shadow_color = tint_color(base, 1.30F);
      bevel_light_color = tint_color(base, 1.10F);
      bevel_shadow_color = tint_color(base, 1.17F);
      fill_gradient.add_color(tint_color(base, 1.12F), 0);
      fill_gradient.add_color(tint_color(base, 1.08F), 255);
    } else {
      edge_light_color = tint_color(base, 1.20F);
      edge_shadow_color = tint_color(base, 0.95F);
      frame_light_color = tint_color(base, 1.08F);
      frame_shadow_color = tint_color(base, 0.94F);
      bevel_light_color = tint_color(base, 1.04F);
      bevel_shadow_color = tint_color(base, 0.92F);
      fill_gradient.add_color(tint_color(base, 0.89F), 0);
      fill_gradient.add_color(tint_color(base, 0.85F), 255);
    }
  }
  Rect background = rect;
  bool is_vertical = false;
  switch (side) {
    default:
    case look::Border::top:
      rect.top += 4;
      background.bottom = rect.top;
      is_vertical = false;
      break;

    case look::Border::bottom:
      rect.bottom -= 4;
      background.top = rect.bottom;
      is_vertical = false;
      break;

    case look::Border::left:
      rect.left += 4;
      background.right = rect.left;
      is_vertical = true;
      break;

    case look::Border::right:
      rect.right -= 4;
      background.left = rect.right;
      is_vertical = true;
      break;
  }

  // active tabs stand out at the top, but this is an inactive tab
  view->set_high_color(base);
  view->fill_rect(background);

  // frame and fill
  // Note that _DrawFrame also insets the rect, so each of the calls here
  // operate on a smaller rect than the previous ones
  draw_frame(view, rect, edge_shadow_color, edge_shadow_color, edge_light_color,
             edge_light_color, borders);

  draw_frame(view, rect, frame_light_color, frame_light_color,
             frame_shadow_color, frame_shadow_color, borders);

  if (rect.is_valid()) {
    if (is_vertical) {
      draw_frame(view, rect, bevel_shadow_color, bevel_shadow_color,
                 bevel_light_color, bevel_light_color,
                 look::BorderFlags(look::Border::top) & ~borders);
    } else {
      draw_frame(view, rect, bevel_shadow_color, bevel_shadow_color,
                 bevel_light_color, bevel_light_color,
                 look::BorderFlags(look::Border::left) & ~borders);
    }
  } else {
    if (is_vertical) {
      if (!borders.has(look::Border::left)) {
        rect.left++;
      }
    } else {
      if (!borders.has(look::Border::top)) {
        rect.top++;
      }
    }
  }

  view->fill_rect(rect, fill_gradient);
}

void HaikuControlLook::draw_splitter(CompatView* view, Rect& rect,
                                     const Rect& update_rect,
                                     const RgbColor& base,
                                     layout::Orientation orientation,
                                     look::ControlStateFlags flags,
                                     look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor background{};
  if (flags.has_any(
          (look::ControlState::clicked | look::ControlState::activated))) {
    background = tint_color(base, look::darken1_tint);
  } else {
    background = base;
  }

  const RgbColor light = tint_color(background, 0.6F);
  const RgbColor shadow = tint_color(background, 1.21F);

  // frame
  if (!borders.is_empty() && rect.width() > 3 && rect.height() > 3) {
    draw_raised_border(view, rect, update_rect, background, flags, borders);
  }

  // dots and rest of background
  if (orientation == layout::Orientation::horizontal) {
    if (rect.width() > 2) {
      // background on left/right
      Region region(rect);
      rect.left = std::floor(((rect.left + rect.right) / 2.0F) - 0.5F);
      rect.right = rect.left + 1;
      region.exclude(rect);
      view->set_high_color(background);
      view->fill_region(&region);
    }

    Point dot = rect.left_top();
    const Point stop = rect.left_bottom();
    std::int32_t num = 1;
    // NewGUI: from 2^24 on a float has no next whole number; adding 1 leaves
    // the position where it is, and the dots end there
    float drawn = -std::numeric_limits<float>::infinity();
    while (dot.y <= stop.y && dot.y > drawn) {
      RgbColor col1{};
      RgbColor col2{};
      switch (num) {
        case 1:
          col1 = background;
          col2 = background;
          break;
        case 2:
          col1 = shadow;
          col2 = background;
          break;
        case 3:
        default:
          col1 = background;
          col2 = light;
          num = 0;
          break;
      }
      view->set_high_color(col1);
      view->stroke_line(dot, dot, Pattern::solid_high);
      view->set_high_color(col2);
      dot.x++;
      view->stroke_line(dot, dot, Pattern::solid_high);
      dot.x -= 1.0F;
      // next pixel
      num++;
      drawn = dot.y;
      dot.y++;
    }
  } else {
    if (rect.height() > 2) {
      // background on left/right
      Region region(rect);
      rect.top = std::floor(((rect.top + rect.bottom) / 2.0F) - 0.5F);
      rect.bottom = rect.top + 1;
      region.exclude(rect);
      view->set_high_color(background);
      view->fill_region(&region);
    }

    Point dot = rect.left_top();
    const Point stop = rect.right_top();
    std::int32_t num = 1;
    // NewGUI: from 2^24 on a float has no next whole number; adding 1 leaves
    // the position where it is, and the dots end there
    float drawn = -std::numeric_limits<float>::infinity();
    while (dot.x <= stop.x && dot.x > drawn) {
      RgbColor col1{};
      RgbColor col2{};
      switch (num) {
        case 1:
          col1 = background;
          col2 = background;
          break;
        case 2:
          col1 = shadow;
          col2 = background;
          break;
        case 3:
        default:
          col1 = background;
          col2 = light;
          num = 0;
          break;
      }
      view->set_high_color(col1);
      view->stroke_line(dot, dot, Pattern::solid_high);
      view->set_high_color(col2);
      dot.y++;
      view->stroke_line(dot, dot, Pattern::solid_high);
      dot.y -= 1.0F;
      // next pixel
      num++;
      drawn = dot.x;
      dot.x++;
    }
  }
}

}  // namespace ngui::compat
