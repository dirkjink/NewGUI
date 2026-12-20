/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), Haiku's default BControlLook, line by line over the internal
 * compatibility layer (specification 17, 23.2: M13-Haiku). The adapter
 * PortedLook makes an ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - The halo of labels on Haiku's desktop (glow, outline) comes with
 *   look::ControlState::label_halo (B_LABEL_HALO), which the caller sets
 *   (Haiku: views in its desktop window); it is always drawn then, without
 *   Haiku's mutable cache of the workspace's background settings (specification
 *   18.3, L4).
 * - Flags(BControl*) comes with the controls (L8).
 * - No parent view: a flat button takes its base color instead of the
 *   parent's low color.
 * - be_plain_font is the plain font of the TextSystem given to the
 *   constructor, _UiColor() reads the palette, and ComposeSpacing() uses
 *   this look instead of be_control_look.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/look/haiku/private/haiku_control_look.hpp>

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

constexpr RgbColor black = {.red = 0, .green = 0, .blue = 0, .alpha = 255};
constexpr RgbColor white = {
    .red = 255, .green = 255, .blue = 255, .alpha = 255};

namespace {

// Returns the edge color of a frame blended over its background.
RgbColor blended_edge_color(bool shadow, look::ControlStateFlags flags) {
  std::uint8_t alpha = 20;
  auto value = static_cast<std::uint8_t>(shadow ? 0 : 255);
  if (flags.has(look::ControlState::default_button)) {
    if (flags.has(look::ControlState::disabled)) {
      alpha = static_cast<std::uint8_t>(alpha * 0.3);
      value = static_cast<std::uint8_t>(value * 0.9);
    } else {
      alpha = static_cast<std::uint8_t>(alpha * 0.8);
    }
  } else {
    if (flags.has(look::ControlState::disabled)) {
      alpha = 0;
    }
  }

  return RgbColor{.red = value, .green = value, .blue = value, .alpha = alpha};
}

// Returns the edge color of a frame tinted from its base color.
RgbColor tinted_edge_color(const RgbColor& base, bool shadow,
                           look::ControlStateFlags flags) {
  float tint = shadow ? 1.0735F : 0.59F;
  if (flags.has(look::ControlState::default_button)) {
    if (flags.has(look::ControlState::disabled)) {
      tint = static_cast<float>(look::no_tint + ((tint - look::no_tint) * 0.3));
    } else {
      tint = (tint + 1.245F /* darken "< 2" */) / 2;
    }
  } else {
    if (flags.has(look::ControlState::disabled)) {
      tint = look::no_tint;
    }
  }

  return tint_color(base, tint);
}

}  // namespace

HaikuControlLook::HaikuControlLook(const text::TextSystem& text,
                                   const look::Palette& palette)
    : text_(text), palette_(palette) {}

HaikuControlLook::~HaikuControlLook() = default;

layout::Alignment HaikuControlLook::default_label_alignment() const {
  return layout::Alignment(layout::HorizontalAlignment::left,
                           layout::VerticalAlignment::middle);
}

float HaikuControlLook::default_label_spacing() const {
  return std::ceil(
      static_cast<float>(text_.font_size(text::FontRole::plain) / 2.0));
}

float HaikuControlLook::default_item_spacing() const {
  return std::ceil(
      static_cast<float>(text_.font_size(text::FontRole::plain) * 0.85));
}

// NewGUI: ui_color() reads the palette given to the constructor, the one
// of the DrawContext.
RgbColor HaikuControlLook::ui_color(look::ColorRole which) const {
  return to_rgb_color(palette_.get(which));
}

// NewGUI: ComposeSpacing() of this look, not of be_control_look; the look
// composes only B_USE_ITEM_SPACING. Flags(BControl*) comes with the controls
// (L8).
float HaikuControlLook::compose_spacing(float spacing) const {
  if (static_cast<std::int32_t>(spacing) == use_item_spacing) {
    return default_item_spacing();
  }
  return spacing;
}

void HaikuControlLook::draw_status_bar(CompatView* view, Rect& rect,
                                       const Rect& update_rect,
                                       const RgbColor& base,
                                       const RgbColor& bar_color,
                                       float progress_position) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  draw_outer_resessed_frame(view, rect, tint_color(base, 0.6F));

  // colors
  const RgbColor dark1_border_color = tint_color(base, 1.3F);
  const RgbColor dark2_border_color = tint_color(base, 1.2F);
  const RgbColor dark1_filled_border_color = tint_color(bar_color, 1.20F);
  const RgbColor dark2_filled_border_color = tint_color(bar_color, 1.45F);

  Rect filled_rect(rect);
  filled_rect.right = progress_position - 1;

  Rect nonfilled_rect(rect);
  nonfilled_rect.left = progress_position;

  const bool filled_surface = filled_rect.width() > 0;
  const bool nonfilled_surface = nonfilled_rect.width() > 0;

  if (filled_surface) {
    draw_frame(view, filled_rect, dark1_filled_border_color,
               dark1_filled_border_color, dark2_filled_border_color,
               dark2_filled_border_color);

    fill_glossy_gradient(view, filled_rect, bar_color, 0.55F, 0.68F, 0.76F,
                         0.90F);
  }

  if (nonfilled_surface) {
    draw_frame(view, nonfilled_rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color,
               look::Border::top | look::Border::bottom | look::Border::right);

    if (nonfilled_rect.left < nonfilled_rect.right) {
      // shadow from fill bar, or left border
      RgbColor left_border = dark1_border_color;
      if (filled_surface) {
        left_border = tint_color(base, 0.50);
      }
      view->set_high_color(left_border);
      view->stroke_line(nonfilled_rect.left_top(),
                        nonfilled_rect.left_bottom());
      nonfilled_rect.left++;
    }

    fill_gradient(view, nonfilled_rect, base, 0.25F, 0.06F);
  }
}

void HaikuControlLook::draw_check_box(CompatView* view, Rect& rect,
                                      const Rect& update_rect,
                                      const RgbColor& base,
                                      look::ControlStateFlags flags) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor dark1_border_color{};
  RgbColor dark2_border_color{};
  const RgbColor navigation_color =
      ui_color(look::ColorRole::keyboard_navigation);

  if (flags.has(look::ControlState::disabled)) {
    draw_outer_resessed_frame(view, rect, base, flags);

    dark1_border_color = tint_color(base, 1.15F);
    dark2_border_color = tint_color(base, 1.15F);
  } else if (flags.has(look::ControlState::clicked)) {
    dark1_border_color = tint_color(base, 1.50);
    dark2_border_color = tint_color(base, 1.48F);

    draw_frame(view, rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color);

    dark2_border_color = dark1_border_color;
  } else {
    draw_outer_resessed_frame(view, rect, base, flags);

    dark1_border_color = tint_color(base, 1.40F);
    dark2_border_color = tint_color(base, 1.38F);
  }

  if (flags.has(look::ControlState::focused)) {
    dark1_border_color = navigation_color;
    dark2_border_color = navigation_color;
  }

  draw_frame(view, rect, dark1_border_color, dark1_border_color,
             dark2_border_color, dark2_border_color);

  if (flags.has(look::ControlState::disabled)) {
    fill_gradient(view, rect, base, 0.4F, 0.2F);
  } else {
    fill_gradient(view, rect, base, 0.15F, 0.0F);
  }

  RgbColor mark_color{};
  if (radio_button_and_check_box_mark_color(base, mark_color, flags)) {
    view->push_state();
    view->set_high_color(mark_color);

    Font font;
    font = view->font();
    const float inset = std::max(2.0F, std::round(font.size() / 6));
    rect.inset_by(inset, inset);

    const float pen_size = std::max(1.0F, std::ceil(rect.width() / 3.5F));
    if (pen_size > 1.0F && fmodf(pen_size, 2.0F) == 0.0F) {
      // Tweak ends to "include" the pixel at the index,
      // we need to do this in order to produce results like R5,
      // where coordinates were inclusive
      rect.right++;
      rect.bottom++;
    }

    view->set_drawing_mode(DrawingMode::over);
    view->set_pen_size(pen_size);
    if (flags.has(look::ControlState::partially_activated)) {
      const float x1 = rect.left;
      const float x2 = rect.right;
      const float y = (rect.top + rect.bottom) / 2;
      view->stroke_line(Point(x1, y), Point(x2, y));
    } else {
      view->stroke_line(rect.left_top(), rect.right_bottom());
      view->stroke_line(rect.left_bottom(), rect.right_top());
    }
    view->pop_state();
  }
}

void HaikuControlLook::draw_radio_button(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         look::ControlStateFlags flags) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor border_color{};
  RgbColor bevel_light{};
  RgbColor bevel_shadow{};
  const RgbColor navigation_color =
      ui_color(look::ColorRole::keyboard_navigation);

  if (flags.has(look::ControlState::disabled)) {
    border_color = tint_color(base, 1.15F);
    bevel_light = base;
    bevel_shadow = base;
  } else if (flags.has(look::ControlState::clicked)) {
    border_color = tint_color(base, 1.50);
    bevel_light = border_color;
    bevel_shadow = border_color;
  } else {
    border_color = tint_color(base, 1.45F);
    bevel_light = tint_color(base, 0.55F);
    bevel_shadow = tint_color(base, 1.11F);
  }

  if (flags.has(look::ControlState::focused)) {
    border_color = navigation_color;
  }

  GradientLinear bevel_gradient;
  bevel_gradient.add_color(bevel_shadow, 0);
  bevel_gradient.add_color(bevel_light, 255);
  bevel_gradient.set_start(rect.left_top());
  bevel_gradient.set_end(rect.right_bottom());

  view->fill_ellipse(rect, bevel_gradient);
  rect.inset_by(1, 1);

  bevel_gradient.make_empty();
  bevel_gradient.add_color(border_color, 0);
  bevel_gradient.add_color(tint_color(border_color, 0.8F), 255);
  view->fill_ellipse(rect, bevel_gradient);
  rect.inset_by(1, 1);

  float top_tint = 0.0F;
  float bottom_tint = 0.0F;
  if (flags.has(look::ControlState::disabled)) {
    top_tint = 0.4F;
    bottom_tint = 0.2F;
  } else {
    top_tint = 0.15F;
    bottom_tint = 0.0;
  }

  GradientLinear gradient;
  make_gradient(gradient, rect, base, top_tint, bottom_tint);
  view->fill_ellipse(rect, gradient);

  RgbColor mark_color{};
  if (radio_button_and_check_box_mark_color(base, mark_color, flags)) {
    view->set_high_color(mark_color);
    Font font;
    font = view->font();
    const float inset = std::round(font.size() / 4);
    rect.inset_by(inset, inset);
    view->fill_ellipse(rect);
  }
}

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

void HaikuControlLook::draw_border(CompatView* view, Rect& rect,
                                   const Rect& /* updateRect*/,
                                   const RgbColor& base,
                                   BorderStyle border_style,
                                   look::ControlStateFlags flags,
                                   look::BorderFlags borders) {
  if (border_style == BorderStyle::none) {
    return;
  }

  RgbColor scrollbar_frame_color = tint_color(base, look::darken2_tint);
  if (base.red + base.green + base.blue <= 128 * 3) {
    scrollbar_frame_color = tint_color(base, look::lighten1_tint);
  }

  if (flags.has(look::ControlState::focused)) {
    scrollbar_frame_color = ui_color(look::ColorRole::keyboard_navigation);
  }

  if (border_style == BorderStyle::fancy) {
    draw_outer_resessed_frame(view, rect, base, flags, borders);
  }

  draw_frame(view, rect, scrollbar_frame_color, scrollbar_frame_color,
             scrollbar_frame_color, scrollbar_frame_color, borders);
}

void HaikuControlLook::draw_raised_border(CompatView* view, Rect& rect,
                                          const Rect& /* updateRect*/,
                                          const RgbColor& base,
                                          look::ControlStateFlags flags,
                                          look::BorderFlags borders) {
  RgbColor light_color{};
  RgbColor shadow_color{};

  if (flags.has(look::ControlState::disabled)) {
    light_color = base;
    shadow_color = base;
  } else {
    light_color = tint_color(base, 0.85F);
    shadow_color = tint_color(base, 1.07F);
  }

  draw_frame(view, rect, light_color, light_color, shadow_color, shadow_color,
             borders);
}

void HaikuControlLook::draw_text_control_border(CompatView* view, Rect& rect,
                                                const Rect& update_rect,
                                                const RgbColor& base,
                                                look::ControlStateFlags flags,
                                                look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor dark1_border_color{};
  RgbColor dark2_border_color{};
  const RgbColor navigation_color =
      ui_color(look::ColorRole::keyboard_navigation);
  const RgbColor invalid_color = ui_color(look::ColorRole::failure);

  if (flags.has(look::ControlState::disabled)) {
    draw_outer_resessed_frame(view, rect, base, flags, borders);

    if (flags.has(look::ControlState::blend_frame)) {
      dark1_border_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 40};
    } else {
      dark1_border_color = tint_color(base, 1.15F);
    }
    dark2_border_color = dark1_border_color;
  } else if (flags.has(look::ControlState::clicked)) {
    dark1_border_color = tint_color(base, 1.50);
    dark2_border_color = tint_color(base, 1.49F);

    // BCheckBox uses this to indicate the clicked state...
    draw_frame(view, rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color);

    dark2_border_color = dark1_border_color;
  } else {
    draw_outer_resessed_frame(view, rect, base, flags, borders);

    if (flags.has(look::ControlState::blend_frame)) {
      dark1_border_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 102};
      dark2_border_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 97};
    } else {
      dark1_border_color = tint_color(base, 1.40F);
      dark2_border_color = tint_color(base, 1.38F);
    }
  }

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::focused)) {
    dark1_border_color = navigation_color;
    dark2_border_color = navigation_color;
  }

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::invalid)) {
    dark1_border_color = invalid_color;
    dark2_border_color = invalid_color;
  }

  if (flags.has(look::ControlState::blend_frame)) {
    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    draw_frame(view, rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color, borders);

    view->set_drawing_mode(old_mode);
  } else {
    draw_frame(view, rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color, borders);
  }
}

void HaikuControlLook::draw_group_frame(CompatView* view, Rect& rect,
                                        const Rect& /* updateRect*/,
                                        const RgbColor& base,
                                        look::BorderFlags borders) {
  const RgbColor frame_color = tint_color(base, 1.30F);
  const RgbColor bevel_light = tint_color(base, 0.8F);
  const RgbColor bevel_shadow = tint_color(base, 1.03F);

  draw_frame(view, rect, bevel_shadow, bevel_shadow, bevel_light, bevel_light,
             borders);

  draw_frame(view, rect, frame_color, frame_color, frame_color, frame_color,
             borders);

  draw_frame(view, rect, bevel_light, bevel_light, bevel_shadow, bevel_shadow,
             borders);
}

void HaikuControlLook::draw_label(CompatView* view, const char* label,
                                  Rect rect, const Rect& update_rect,
                                  const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  const RgbColor* text_color) {
  draw_label(view, label, nullptr, rect, update_rect, base, flags,
             default_label_alignment(), text_color);
}

void HaikuControlLook::draw_label(CompatView* view, const char* label,
                                  Rect rect, const Rect& update_rect,
                                  const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  const layout::Alignment& alignment,
                                  const RgbColor* text_color) {
  draw_label(view, label, nullptr, rect, update_rect, base, flags, alignment,
             text_color);
}

void HaikuControlLook::draw_label(CompatView* view, const char* label,
                                  const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  const Point& where,
                                  const RgbColor* text_color) {
  // setup the text color

  // NewGUI: the halo by look::ControlState::label_halo, with \a base the color
  // of the background (Haiku: a view in its desktop window, the parent's
  // view color); no parent view, so no parent's high color.
  const bool is_desktop = flags.has(look::ControlState::label_halo) &&
                          !flags.has(look::ControlState::ignore_outline);

  RgbColor low{};
  RgbColor color{};
  RgbColor glow_color{};

  if (text_color != nullptr) {
    glow_color = *text_color;
  } else if (flags.has(look::ControlState::is_control)) {
    glow_color = ui_color(look::ColorRole::control_text);
  } else {
    glow_color = ui_color(look::ColorRole::panel_text);
  }

  color = glow_color;

  low = base;

  view->push_state();

  if (is_desktop) {
    // enforce proper use of desktop label colors
    if (low.brightness() <= ui_color(look::ColorRole::desktop).brightness()) {
      color = white;
      glow_color = black;
    } else {
      color = black;
      glow_color = white;
    }

    // NewGUI: the outline is always wanted (Haiku asked the background
    // settings of the current workspace, cached in a mutable member)
    {
      Font font;
      font = view->font();

      view->set_drawing_mode(DrawingMode::alpha);
      view->set_blending_mode(SourceAlpha::constant, AlphaFunction::overlay);

      // Draw glow or outline
      if (glow_color.is_light()) {
        font.set_false_bold_width(2.0);
        view->set_font(&font, text::FontMode::false_bold_width);

        glow_color.alpha = 30;
        view->set_high_color(glow_color);
        view->draw_string(label, where);

        font.set_false_bold_width(1.0);
        view->set_font(&font, text::FontMode::false_bold_width);

        glow_color.alpha = 65;
        view->set_high_color(glow_color);
        view->draw_string(label, where);

        font.set_false_bold_width(0.0);
        view->set_font(&font, text::FontMode::false_bold_width);
      } else {
        font.set_false_bold_width(1.0);
        view->set_font(&font, text::FontMode::false_bold_width);

        glow_color.alpha = 30;
        view->set_high_color(glow_color);
        view->draw_string(label, where);

        font.set_false_bold_width(0.0);
        view->set_font(&font, text::FontMode::false_bold_width);

        glow_color.alpha = 200;
        view->set_high_color(glow_color);
        view->draw_string(label, Point(where.x + 1, where.y + 1));
      }
    }
  }

  if (flags.has(look::ControlState::disabled)) {
    color = disable_color(color, low);
  }

  view->set_high_color(color);
  view->set_drawing_mode(DrawingMode::over);
  view->draw_string(label, where);
  view->pop_state();
}

void HaikuControlLook::draw_label(CompatView* view, const char* label,
                                  const Bitmap* icon, Rect rect,
                                  const Rect& update_rect, const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  const layout::Alignment& alignment,
                                  const RgbColor* text_color) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  if (label == nullptr && icon == nullptr) {
    return;
  }

  if (label == nullptr) {
    // icon only
    const Rect aligned_rect =
        LayoutUtils::align_in_frame(rect, icon->bounds().size(), alignment);
    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::over);
    view->draw_bitmap(icon, aligned_rect.left_top());
    view->set_drawing_mode(old_mode);
    return;
  }

  // label, possibly with icon
  float available_width = rect.width() + 1;
  float width = 0;
  float text_offset = 0;
  float height = 0;

  if (icon != nullptr) {
    width = icon->bounds().width() + default_label_spacing() + 1;
    height = icon->bounds().height() + 1;
    text_offset = width;
    available_width -= text_offset;
  }

  // truncate the label if necessary and get the width and height
  String truncated_label(label);

  Font font;
  font = view->font();

  truncated_label = String(font.truncate_string(
      truncated_label, text::TruncationMode::end, available_width));
  width += std::ceil(font.string_width(truncated_label.c_string()));

  FontHeight font_height{};
  font_height = font.height();
  const float text_height =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);
  height = std::max(height, text_height);

  // handle alignment
  const Rect aligned_rect(
      LayoutUtils::align_on_rect(rect, Size(width - 1, height - 1), alignment));

  if (icon != nullptr) {
    Point location(aligned_rect.left_top());
    if (icon->bounds().height() + 1 < height) {
      location.y += std::ceil((height - icon->bounds().height() - 1) / 2);
    }

    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::over);
    view->draw_bitmap(icon, location);
    view->set_drawing_mode(old_mode);
  }

  Point location(aligned_rect.left + text_offset,
                 aligned_rect.top + std::ceil(font_height.ascent));
  if (text_height < height) {
    location.y += std::ceil((height - text_height) / 2);
  }

  draw_label(view, truncated_label.c_string(), base, flags, location,
             text_color);
}

void HaikuControlLook::get_frame_insets(look::FrameType frame_type,
                                        look::ControlStateFlags flags,
                                        float& left, float& top, float& right,
                                        float& bottom) {
  // All frames have the same inset on each side.
  float inset = 0;

  switch (frame_type) {
    case look::FrameType::button:
      inset = flags.has(look::ControlState::default_button) ? 5.0F : 2.0F;
      break;
    case look::FrameType::group:
    case look::FrameType::menu_field:
      inset = 3;
      break;
    case look::FrameType::scroll_view:
    case look::FrameType::text_control:
      inset = 2;
      break;
  }

  inset = std::ceil(inset * (text_.font_size(text::FontRole::plain) / 12.0F));

  left = inset;
  top = inset;
  right = inset;
  bottom = inset;
}

void HaikuControlLook::get_background_insets(
    look::BackgroundType background_type, look::ControlStateFlags /* flags*/,
    float& left, float& top, float& right, float& bottom) {
  // Most backgrounds have the same inset on each side.
  float inset = 0;

  switch (background_type) {
    case look::BackgroundType::button:
    case look::BackgroundType::menu:
    case look::BackgroundType::menu_bar:
    case look::BackgroundType::menu_field:
    case look::BackgroundType::menu_item:
      inset = 1;
      break;
    case look::BackgroundType::button_with_pop_up:
      left = 1;
      top = 1;
      right = 1 + compose_spacing(button_pop_up_indicator_width);
      bottom = 1;
      return;
    case look::BackgroundType::horizontal_scroll_bar:
      left = 2;
      top = 0;
      right = 1;
      bottom = 0;
      return;
    case look::BackgroundType::vertical_scroll_bar:
      left = 0;
      top = 2;
      right = 0;
      bottom = 1;
      return;
  }

  left = inset;
  top = inset;
  right = inset;
  bottom = inset;
}

void HaikuControlLook::draw_outer_resessed_frame(CompatView* view, Rect& rect,
                                                 const RgbColor& base,
                                                 look::ControlStateFlags flags,
                                                 look::BorderFlags borders) {
  const RgbColor edge_light_color = edge_color(base, false, flags);
  const RgbColor edge_shadow_color = edge_color(base, true, flags);

  if (flags.has(look::ControlState::blend_frame)) {
    // assumes the background has already been painted
    const DrawingMode old_drawing_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    draw_frame(view, rect, edge_shadow_color, edge_shadow_color,
               edge_light_color, edge_light_color, borders);

    view->set_drawing_mode(old_drawing_mode);
  } else {
    draw_frame(view, rect, edge_shadow_color, edge_shadow_color,
               edge_light_color, edge_light_color, borders);
  }
}

void HaikuControlLook::draw_frame(CompatView* view, Rect& rect,
                                  const RgbColor& left, const RgbColor& top,
                                  const RgbColor& right, const RgbColor& bottom,
                                  look::BorderFlags borders) {
  view->begin_line_array(4);

  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                   left);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                   top);
    rect.top++;
  }
  if (borders.has(look::Border::right)) {
    view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.bottom),
                   right);
    rect.right--;
  }
  if (borders.has(look::Border::bottom)) {
    view->add_line(Point(rect.left, rect.bottom),
                   Point(rect.right, rect.bottom), bottom);
    rect.bottom--;
  }

  view->end_line_array();
}

void HaikuControlLook::draw_frame(CompatView* view, Rect& rect,
                                  const RgbColor& left, const RgbColor& top,
                                  const RgbColor& right, const RgbColor& bottom,
                                  const RgbColor& right_top,
                                  const RgbColor& left_bottom,
                                  look::BorderFlags borders) {
  view->begin_line_array(6);

  if (borders.has(look::Border::top)) {
    if (borders.has(look::Border::right)) {
      view->add_line(Point(rect.left, rect.top),
                     Point(rect.right - 1, rect.top), top);
      view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.top),
                     right_top);
    } else {
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     top);
    }
    rect.top++;
  }

  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.top),
                   Point(rect.left, rect.bottom - 1), left);
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.bottom),
                   left_bottom);
    rect.left++;
  }

  if (borders.has(look::Border::bottom)) {
    view->add_line(Point(rect.left, rect.bottom),
                   Point(rect.right, rect.bottom), bottom);
    rect.bottom--;
  }

  if (borders.has(look::Border::right)) {
    view->add_line(Point(rect.right, rect.bottom), Point(rect.right, rect.top),
                   right);
    rect.right--;
  }

  view->end_line_array();
}

void HaikuControlLook::draw_round_corner_left_top(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color, const RgbColor& bevel_color,
    const GradientLinear& fill_gradient) {
  draw_round_corner_frame_left_top(view, corner_rect, update_rect, background,
                                   edge_color, frame_color);
  draw_round_corner_background_left_top(view, corner_rect, update_rect,
                                        bevel_color, fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_left_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  view->set_high_color(edge_color);
  view->fill_ellipse(ellipse_rect);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.left++;
  corner_rect.top++;
  view->set_high_color(frame_color);
  view->fill_ellipse(ellipse_rect);

  // prepare for bevel
  corner_rect.left++;
  corner_rect.top++;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_left_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_color, const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  // bevel
  view->set_high_color(bevel_color);
  view->fill_ellipse(ellipse_rect);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_right_top(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_top_color,
    const RgbColor& edge_right_color, const RgbColor& frame_top_color,
    const RgbColor& frame_right_color, const RgbColor& bevel_top_color,
    const RgbColor& bevel_right_color, const GradientLinear& fill_gradient) {
  draw_round_corner_frame_right_top(view, corner_rect, update_rect, background,
                                    edge_top_color, edge_right_color,
                                    frame_top_color, frame_right_color);
  draw_round_corner_background_right_top(view, corner_rect, update_rect,
                                         bevel_top_color, bevel_right_color,
                                         fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_right_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_top_color,
    const RgbColor& edge_right_color, const RgbColor& frame_top_color,
    const RgbColor& frame_right_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  GradientLinear gradient;
  gradient.add_color(edge_top_color, 0);
  gradient.add_color(edge_right_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.right--;
  corner_rect.top++;
  if (frame_top_color == frame_right_color) {
    view->set_high_color(frame_top_color);
    view->fill_ellipse(ellipse_rect);
  } else {
    gradient.set_color(0, frame_top_color);
    gradient.set_color(1, frame_right_color);
    gradient.set_start(corner_rect.left_top());
    gradient.set_end(corner_rect.right_bottom());
    view->fill_ellipse(ellipse_rect, gradient);
  }

  // prepare for bevel
  corner_rect.right--;
  corner_rect.top++;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_right_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_top_color, const RgbColor& bevel_right_color,
    const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  // bevel
  GradientLinear gradient;
  gradient.add_color(bevel_top_color, 0);
  gradient.add_color(bevel_right_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_left_color,
    const RgbColor& edge_bottom_color, const RgbColor& frame_left_color,
    const RgbColor& frame_bottom_color, const RgbColor& bevel_left_color,
    const RgbColor& bevel_bottom_color, const GradientLinear& fill_gradient) {
  draw_round_corner_frame_left_bottom(
      view, corner_rect, update_rect, background, edge_left_color,
      edge_bottom_color, frame_left_color, frame_bottom_color);
  draw_round_corner_background_left_bottom(view, corner_rect, update_rect,
                                           bevel_left_color, bevel_bottom_color,
                                           fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_left_color,
    const RgbColor& edge_bottom_color, const RgbColor& frame_left_color,
    const RgbColor& frame_bottom_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  GradientLinear gradient;
  gradient.add_color(edge_left_color, 0);
  gradient.add_color(edge_bottom_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.left++;
  corner_rect.bottom--;
  if (frame_left_color == frame_bottom_color) {
    view->set_high_color(frame_left_color);
    view->fill_ellipse(ellipse_rect);
  } else {
    gradient.set_color(0, frame_left_color);
    gradient.set_color(1, frame_bottom_color);
    gradient.set_start(corner_rect.left_top());
    gradient.set_end(corner_rect.right_bottom());
    view->fill_ellipse(ellipse_rect, gradient);
  }

  // prepare for bevel
  corner_rect.left++;
  corner_rect.bottom--;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_left_color, const RgbColor& bevel_bottom_color,
    const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  // bevel
  GradientLinear gradient;
  gradient.add_color(bevel_left_color, 0);
  gradient.add_color(bevel_bottom_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color, const RgbColor& bevel_color,
    const GradientLinear& fill_gradient) {
  draw_round_corner_frame_right_bottom(view, corner_rect, update_rect,
                                       background, edge_color, frame_color);
  draw_round_corner_background_right_bottom(view, corner_rect, update_rect,
                                            bevel_color, fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  view->set_high_color(edge_color);
  view->fill_ellipse(ellipse_rect);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.right--;
  corner_rect.bottom--;
  view->set_high_color(frame_color);
  view->fill_ellipse(ellipse_rect);

  // prepare for bevel
  corner_rect.right--;
  corner_rect.bottom--;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_color, const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  // bevel
  view->set_high_color(bevel_color);
  view->fill_ellipse(ellipse_rect);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

RgbColor HaikuControlLook::edge_color(const RgbColor& base, bool shadow,
                                      look::ControlStateFlags flags) {
  RgbColor edge_color{};

  if (flags.has(look::ControlState::blend_frame)) {
    edge_color = blended_edge_color(shadow, flags);
  } else {
    edge_color = tinted_edge_color(base, shadow, flags);
  }

  return edge_color;
}

RgbColor HaikuControlLook::frame_light_color(const RgbColor& base,
                                             look::ControlStateFlags flags) {
  if (flags.has(look::ControlState::focused)) {
    return ui_color(look::ColorRole::keyboard_navigation);
  }

  if (flags.has(look::ControlState::activated)) {
    return frame_shadow_color(
        base, flags & ~look::ControlStateFlags(look::ControlState::activated));
  }

  RgbColor frame_light_color{};

  if (flags.has(look::ControlState::disabled)) {
    // a disabled frame is not blended (blend_frame is ignored, as in Haiku)
    frame_light_color = tint_color(base, 1.145F);

    if (flags.has(look::ControlState::default_button)) {
      frame_light_color = tint_color(frame_light_color, 1.14F);
    }
  } else {
    if (flags.has(look::ControlState::blend_frame)) {
      frame_light_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 75};
    } else {
      frame_light_color = tint_color(base, 1.35F);
    }

    if (flags.has(look::ControlState::default_button)) {
      frame_light_color = tint_color(frame_light_color, 1.35F);
    }
  }

  return frame_light_color;
}

RgbColor HaikuControlLook::frame_shadow_color(const RgbColor& base,
                                              look::ControlStateFlags flags) {
  if (flags.has(look::ControlState::focused)) {
    return ui_color(look::ColorRole::keyboard_navigation);
  }

  if (flags.has(look::ControlState::activated)) {
    return frame_light_color(
        base, flags & ~look::ControlStateFlags(look::ControlState::activated));
  }

  RgbColor frame_shadow_color{};

  if (flags.has(look::ControlState::disabled)) {
    // a disabled frame is not blended (blend_frame is ignored, as in Haiku)
    frame_shadow_color = tint_color(base, 1.26F);

    if (flags.has(look::ControlState::default_button)) {
      frame_shadow_color = tint_color(base, 1.145F);
      frame_shadow_color = tint_color(frame_shadow_color, 1.12F);
    }
  } else {
    if (flags.has(look::ControlState::default_button)) {
      if (flags.has(look::ControlState::blend_frame)) {
        frame_shadow_color =
            RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 75};
      } else {
        frame_shadow_color = tint_color(base, 1.33F);
      }

      frame_shadow_color = tint_color(frame_shadow_color, 1.5);
    } else {
      if (flags.has(look::ControlState::blend_frame)) {
        frame_shadow_color =
            RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 95};
      } else {
        frame_shadow_color = tint_color(base, 1.485F);
      }
    }
  }

  return frame_shadow_color;
}

RgbColor HaikuControlLook::bevel_light_color(const RgbColor& base,
                                             look::ControlStateFlags flags) {
  RgbColor bevel_light_color{};

  if (flags.has(look::ControlState::activated)) {
    bevel_light_color = tint_color(base, 1.17F);
  } else if (flags.has(look::ControlState::disabled)) {
    bevel_light_color = tint_color(base, look::lighten1_tint);
  } else {
    bevel_light_color = tint_color(base, 0.2F);
  }

  return bevel_light_color;
}

RgbColor HaikuControlLook::bevel_shadow_color(const RgbColor& base,
                                              look::ControlStateFlags flags) {
  RgbColor bevel_shadow_color{};

  if (flags.has(look::ControlState::activated)) {
    bevel_shadow_color = tint_color(base, 1.17F);
  } else if (flags.has(look::ControlState::disabled)) {
    bevel_shadow_color = base;
  } else {
    bevel_shadow_color = tint_color(base, 1.105F);
  }

  return bevel_shadow_color;
}

void HaikuControlLook::fill_gradient(CompatView* view, const Rect& rect,
                                     const RgbColor& base, float top_tint,
                                     float bottom_tint,
                                     layout::Orientation orientation) {
  GradientLinear gradient;
  make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  view->fill_rect(rect, gradient);
}

void HaikuControlLook::fill_glossy_gradient(CompatView* view, const Rect& rect,
                                            const RgbColor& base,
                                            float top_tint, float middle1_tint,
                                            float middle2_tint,
                                            float bottom_tint,
                                            layout::Orientation orientation) {
  GradientLinear gradient;
  make_glossy_gradient(gradient, rect, base, top_tint, middle1_tint,
                       middle2_tint, bottom_tint, orientation);
  view->fill_rect(rect, gradient);
}

void HaikuControlLook::make_gradient(GradientLinear& gradient, const Rect& rect,
                                     const RgbColor& base, float top_tint,
                                     float bottom_tint,
                                     layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void HaikuControlLook::make_glossy_gradient(
    GradientLinear& gradient, const Rect& rect, const RgbColor& base,
    float top_tint, float middle1_tint, float middle2_tint, float bottom_tint,
    layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, middle1_tint), 132);
  gradient.add_color(tint_color(base, middle2_tint), 136);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void HaikuControlLook::make_button_gradient(GradientLinear& gradient,
                                            Rect& rect, const RgbColor& base,
                                            look::ControlStateFlags flags,
                                            layout::Orientation orientation) {
  float top_tint = 0.6F;
  float middle_tint1 = 0.75;
  float middle_tint2 = 0.9F;
  float bottom_tint = 1.01F;

  if (flags.has(look::ControlState::activated)) {
    top_tint = 1.135F;
    bottom_tint = 1.105F;
  }

  if (flags.has(look::ControlState::disabled)) {
    top_tint = (top_tint + look::no_tint) / 2;
    middle_tint1 = (middle_tint1 + look::no_tint) / 2;
    middle_tint2 = (middle_tint2 + look::no_tint) / 2;
    bottom_tint = (bottom_tint + look::no_tint) / 2;
  } else if (flags.has(look::ControlState::hover)) {
    top_tint *= hover_tint_factor;
    middle_tint1 *= hover_tint_factor;
    middle_tint2 *= hover_tint_factor;
    bottom_tint *= hover_tint_factor;
  }

  if (flags.has(look::ControlState::activated)) {
    make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  } else {
    make_glossy_gradient(gradient, rect, base, top_tint, middle_tint1,
                         middle_tint2, bottom_tint, orientation);
  }
}

bool HaikuControlLook::radio_button_and_check_box_mark_color(
    const RgbColor& base, RgbColor& color,
    look::ControlStateFlags flags) const {
  if (!flags.has_any((look::ControlState::activated |
                      look::ControlState::partially_activated |
                      look::ControlState::clicked))) {
    // no mark to be drawn at all
    return false;
  }

  color = ui_color(look::ColorRole::control_mark);

  float mix = 1.0;

  if (flags.has(look::ControlState::disabled)) {
    // activated, but disabled
    mix = 0.4F;
  } else if (flags.has(look::ControlState::clicked)) {
    if (flags.has(look::ControlState::activated)) {
      // losing activation
      mix = 0.7F;
    } else {
      // becoming activated (or losing partial activation)
      mix = 0.3F;
    }
  } else {
    // simply activated or partially activated
  }

  color.red = static_cast<std::uint8_t>((static_cast<float>(color.red) * mix) +
                                        (base.red * (1.0 - mix)));
  color.green = static_cast<std::uint8_t>(
      (static_cast<float>(color.green) * mix) + (base.green * (1.0 - mix)));
  color.blue = static_cast<std::uint8_t>(
      (static_cast<float>(color.blue) * mix) + (base.blue * (1.0 - mix)));

  return true;
}

}  // namespace ngui::compat
