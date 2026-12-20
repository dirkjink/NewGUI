/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/FlatControlLook/
 * FlatControlLook.cpp (commit b1d497bb69), the flat control look derived
 * from HaikuControlLook, line by line over the internal compatibility layer
 * (specification 17, 23.2: M13-Flat). The adapter PortedLook makes an
 * ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - It is built into the toolkit, not an add-on: no instantiate_control_look().
 * - No parent view: a flat button takes its base color instead of the
 *   parent's low color, as in HaikuControlLook.
 * - ui_color() without a view reads the Palette given to the constructor.
 * - DrawSliderBar() fills each side of the thumb with its own color, as
 *   HaikuControlLook does; Haiku's flat look swaps them.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

// The flat control look of Haiku.

#include <libngui/look/flat/private/flat_control_look.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look_constants.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::compat {

FlatControlLook::FlatControlLook(const text::TextSystem& text,
                                 const look::Palette& palette)
    : HaikuControlLook(text, palette) {}

FlatControlLook::~FlatControlLook() = default;

RgbColor FlatControlLook::slider_bar_color(const RgbColor& base) {
  return base.is_light()
             ? tint_color(ui_color(look::ColorRole::panel_background), 1.05F)
             : tint_color(ui_color(look::ColorRole::panel_background), 0.95F);
}

void FlatControlLook::draw_slider_bar(
    CompatView* view, Rect rect, const Rect& update_rect, const RgbColor& base,
    RgbColor left_fill_color, RgbColor right_fill_color, float slider_scale,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // separate the bar in two sides
  float slider_position = 0.0F;
  Rect left_bar_side = rect;
  Rect right_bar_side = rect;

  if (orientation == layout::Orientation::horizontal) {
    slider_position =
        std::floor(rect.left + 2 + ((rect.width() - 2) * slider_scale));
    left_bar_side.right = slider_position - 1;
    right_bar_side.left = slider_position;
  } else {
    // NOTE: position is reverse of coords
    slider_position = std::floor(rect.top + 2 +
                                 ((rect.height() - 2) * (1.0F - slider_scale)));
    left_bar_side.top = slider_position;
    right_bar_side.bottom = slider_position - 1;
  }

  // fill the background for the corners, exclude the middle bar for now
  // NewGUI: each side in its own fill color, as HaikuControlLook does;
  // Haiku's flat look swaps them (the fill color right of the thumb).
  view->push_state();
  view->clip_to_rect(left_bar_side);

  draw_slider_bar(view, rect, update_rect, base, left_fill_color, flags,
                  orientation);

  view->pop_state();

  view->push_state();
  view->clip_to_rect(right_bar_side);

  draw_slider_bar(view, rect, update_rect, base, right_fill_color, flags,
                  orientation);

  // restore the clipping constraints of the view
  view->pop_state();
}

void FlatControlLook::draw_slider_bar(CompatView* view, Rect rect,
                                      const Rect& update_rect,
                                      const RgbColor& base, RgbColor fill_color,
                                      look::ControlStateFlags flags,
                                      layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // separate the rect into corners
  Rect left_corner(rect);
  Rect right_corner(rect);
  Rect bar_rect(rect);

  if (orientation == layout::Orientation::horizontal) {
    left_corner.right = left_corner.left + left_corner.height();
    right_corner.left = right_corner.right - right_corner.height();
    bar_rect.left += std::ceil(bar_rect.height() / 2);
    bar_rect.right -= std::ceil(bar_rect.height() / 2);
  } else {
    left_corner.bottom = left_corner.top + left_corner.width();
    right_corner.top = right_corner.bottom - right_corner.width();
    bar_rect.top += std::ceil(bar_rect.width() / 2);
    bar_rect.bottom -= std::ceil(bar_rect.width() / 2);
  }

  // fill the background for the corners, exclude the middle bar for now
  view->push_state();
  view->clip_to_rect(rect);
  view->clip_to_inverse_rect(bar_rect);

  if (!flags.has(look::ControlState::blend_frame)) {
    view->set_high_color(base);
    view->fill_rect(rect);
  }

  // figure out the tints to be used
  float edge_light_tint = 0.0F;
  float edge_shadow_tint = 0.0F;
  float frame_light_tint = 0.0F;
  float frame_shadow_tint = 0.0F;
  float fill_light_tint = 0.0F;
  float fill_shadow_tint = 0.0F;
  std::uint8_t edge_light_alpha = 0;
  std::uint8_t edge_shadow_alpha = 0;
  std::uint8_t frame_light_alpha = 0;
  std::uint8_t frame_shadow_alpha = 0;

  if (flags.has(look::ControlState::disabled)) {
    edge_light_tint = 1.0F;
    edge_shadow_tint = 1.0F;
    frame_light_tint = 1.05F;
    frame_shadow_tint = 1.05F;
    fill_light_tint = 0.8F;
    fill_shadow_tint = 0.8F;
    edge_light_alpha = 12;
    edge_shadow_alpha = 12;
    frame_light_alpha = 40;
    frame_shadow_alpha = 45;

    fill_color.red =
        static_cast<std::uint8_t>((static_cast<float>(fill_color.red) * 0.4F) +
                                  (static_cast<float>(base.red) * 0.6F));
    fill_color.green = static_cast<std::uint8_t>(
        (static_cast<float>(fill_color.green) * 0.4F) +
        (static_cast<float>(base.green) * 0.6F));
    fill_color.blue =
        static_cast<std::uint8_t>((static_cast<float>(fill_color.blue) * 0.4F) +
                                  (static_cast<float>(base.blue) * 0.6F));
  } else {
    edge_light_tint = 1.1F;
    edge_shadow_tint = 1.1F;
    if (base.is_dark()) {
      frame_light_tint = 0.8F;
      frame_shadow_tint = 0.8F;
    } else {
      frame_light_tint = 1.2F;
      frame_shadow_tint = 1.2F;
    }
    fill_light_tint = 0.85F;
    fill_shadow_tint = 0.9F;
    edge_light_alpha = 15;
    edge_shadow_alpha = 15;
    frame_light_alpha = 102;
    frame_shadow_alpha = 117;
  }

  RgbColor edge_light_color{};
  RgbColor edge_shadow_color{};
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  const RgbColor fill_light_color = tint_color(fill_color, fill_light_tint);
  const RgbColor fill_shadow_color = tint_color(fill_color, fill_shadow_tint);

  const DrawingMode old_mode = view->drawing_mode();

  if (flags.has(look::ControlState::blend_frame)) {
    edge_light_color = RgbColor{
        .red = 255, .green = 255, .blue = 255, .alpha = edge_light_alpha};
    edge_shadow_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = edge_shadow_alpha};
    frame_light_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = frame_light_alpha};
    frame_shadow_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = frame_shadow_alpha};

    view->set_drawing_mode(DrawingMode::alpha);
  } else {
    edge_light_color = tint_color(base, edge_light_tint);
    edge_shadow_color = tint_color(base, edge_shadow_tint);
    frame_light_color = tint_color(fill_color, frame_light_tint);
    frame_shadow_color = tint_color(fill_color, frame_shadow_tint);
  }

  if (orientation == layout::Orientation::horizontal) {
    draw_round_bar_corner(
        view, left_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 1.0F, 0.0F, -1.0F, orientation);

    draw_round_bar_corner(
        view, right_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 0.0F, 1.0F, -1.0F, -1.0F, orientation);
  } else {
    draw_round_bar_corner(
        view, left_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 1.0F, -1.0F, 0.0F, orientation);

    draw_round_bar_corner(
        view, right_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 0.0F, -1.0F, -1.0F, orientation);
  }

  view->pop_state();

  view->begin_line_array(4);
  if (orientation == layout::Orientation::horizontal) {
    view->add_line(bar_rect.left_top(), bar_rect.right_top(),
                   edge_shadow_color);
    view->add_line(bar_rect.left_bottom(), bar_rect.right_bottom(),
                   edge_light_color);
    bar_rect.inset_by(0, 1);
    view->add_line(bar_rect.left_top(), bar_rect.right_top(),
                   frame_shadow_color);
    view->add_line(bar_rect.left_bottom(), bar_rect.right_bottom(),
                   frame_light_color);
    bar_rect.inset_by(0, 1);
  } else {
    view->add_line(bar_rect.left_top(), bar_rect.left_bottom(),
                   edge_shadow_color);
    view->add_line(bar_rect.right_top(), bar_rect.right_bottom(),
                   edge_light_color);
    bar_rect.inset_by(1, 0);
    view->add_line(bar_rect.left_top(), bar_rect.left_bottom(),
                   frame_shadow_color);
    view->add_line(bar_rect.right_top(), bar_rect.right_bottom(),
                   frame_light_color);
    bar_rect.inset_by(1, 0);
  }
  view->end_line_array();

  view->set_drawing_mode(old_mode);

  fill_gradient(view, bar_rect, fill_color, fill_shadow_tint, fill_light_tint,
                orientation);
}

void FlatControlLook::draw_slider_thumb(CompatView* view, Rect& rect,
                                        const Rect& update_rect,
                                        const RgbColor& base,
                                        look::ControlStateFlags flags,
                                        layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor thumb_color =
      tint_color(ui_color(look::ColorRole::scroll_bar_thumb), 1.0F);

  // figure out frame color
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  RgbColor shadow_color{};

  if (base.is_light()) {
    shadow_color = tint_color(ui_color(look::ColorRole::control_text), 0.5F);
  } else {
    shadow_color = tint_color(ui_color(look::ColorRole::control_text), 1.55F);
  }

  if (flags.has(look::ControlState::focused)) {
    // focused
    frame_light_color = ui_color(look::ColorRole::keyboard_navigation);
    frame_shadow_color = frame_light_color;
  } else {
    // figure out the tints to be used
    float frame_light_tint = 0.0F;
    float frame_shadow_tint = 0.0F;

    if (flags.has(look::ControlState::disabled)) {
      frame_light_tint = 1.30F;
      frame_shadow_tint = 1.35F;
      shadow_color.alpha = 30;
    } else {
      frame_light_tint = 1.6F;
      frame_shadow_tint = 1.65F;
    }

    frame_light_color = tint_color(base, frame_light_tint);
    frame_shadow_color = tint_color(base, frame_shadow_tint);
  }

  rect.right--;
  rect.bottom--;

  draw_frame(view, rect, shadow_color, shadow_color, shadow_color,
             shadow_color);

  flags &= ~look::ControlStateFlags(look::ControlState::activated);
  flags &= ~look::ControlStateFlags(look::ControlState::flat);
  draw_scroll_bar_background(view, rect, update_rect, base, flags, orientation);

  // thumb edge
  if (orientation == layout::Orientation::horizontal) {
    rect.inset_by(0, std::floor(rect.height() / 4));
    rect.left = std::floor((rect.left + rect.right) / 2);
    rect.right = rect.left;
    shadow_color = tint_color(thumb_color, 1.5F);
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.left_bottom());
    const RgbColor light_color = tint_color(thumb_color, 1.0F);
    view->set_high_color(light_color);
    view->stroke_line(rect.right_top(), rect.right_bottom());
  } else {
    rect.inset_by(std::floor(rect.width() / 4), 0);
    rect.top = std::floor((rect.top + rect.bottom) / 2);
    rect.bottom = rect.top + 1;
    shadow_color = tint_color(thumb_color, 1.5F);
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.right_top());
    const RgbColor light_color = tint_color(thumb_color, 1.0F);
    view->set_high_color(light_color);
    view->stroke_line(rect.left_bottom(), rect.right_bottom());
  }

  view->set_drawing_mode(DrawingMode::copy);
}

void FlatControlLook::draw_active_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders, look::Border side,
    std::int32_t /*index*/, std::int32_t /*selected*/, std::int32_t /*first*/,
    std::int32_t /*last*/) {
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
  const float tint = (base.is_dark()) ? 0.8F : 1.3F;
  GradientLinear fill_gradient;
  fill_gradient.set_start(rect.left_top() + Point(3, 3));
  fill_gradient.set_end(rect.left_bottom() + Point(3, -3));

  if (flags.has(look::ControlState::disabled)) {
    edge_light_color = base;
    edge_shadow_color = base;
    frame_light_color = tint_color(base, 1.0F);
    frame_shadow_color = tint_color(base, 1.30F);
    bevel_light_color = tint_color(base, 0.8F);
    bevel_shadow_color = tint_color(base, 1.07F);
    fill_gradient.add_color(tint_color(base, 0.85F), 0);
    fill_gradient.add_color(base, 255);
  } else {
    edge_light_color = tint_color(base, 0.95F);
    edge_shadow_color = tint_color(base, 1.03F);
    frame_light_color = tint_color(base, tint);
    frame_shadow_color = tint_color(base, tint);
    bevel_light_color = tint_color(base, 1.0F);
    bevel_shadow_color = tint_color(base, 1.0F);
    fill_gradient.add_color(tint_color(base, 0.95F), 0);
    fill_gradient.add_color(tint_color(base, 1.0F), 155);
  }

  constexpr float round_corner_radius = default_radius;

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

void FlatControlLook::draw_splitter(CompatView* view, Rect& rect,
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

  const RgbColor light = tint_color(background, 1.9F);
  const RgbColor shadow = tint_color(background, 1.9F);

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
      view->stroke_line(dot, dot, Pattern::solid_low);
      view->set_high_color(col2);
      dot.x++;
      view->stroke_line(dot, dot, Pattern::solid_low);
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
      view->stroke_line(dot, dot, Pattern::solid_low);
      view->set_high_color(col2);
      dot.y++;
      view->stroke_line(dot, dot, Pattern::solid_low);
      dot.y -= 1.0F;
      // next pixel
      num++;
      drawn = dot.x;
      dot.x++;
    }
  }
}

void FlatControlLook::draw_border(CompatView* view, Rect& rect,
                                  const Rect& /* updateRect*/,
                                  const RgbColor& base,
                                  BorderStyle border_style,
                                  look::ControlStateFlags /* flags*/,
                                  look::BorderFlags borders) {
  if (border_style == BorderStyle::none) {
    return;
  }

  const RgbColor scrollbar_frame_color = tint_color(base, 1.0F);

  draw_frame(view, rect, scrollbar_frame_color, scrollbar_frame_color,
             scrollbar_frame_color, scrollbar_frame_color, borders);
}

void FlatControlLook::draw_raised_border(CompatView* view, Rect& rect,
                                         const Rect& /* updateRect*/,
                                         const RgbColor& base,
                                         look::ControlStateFlags /* flags*/,
                                         look::BorderFlags borders) {
  draw_frame(view, rect, base, base, base, base, borders);
}

void FlatControlLook::draw_text_control_border(CompatView* view, Rect& rect,
                                               const Rect& update_rect,
                                               const RgbColor& base,
                                               look::ControlStateFlags flags,
                                               look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor invalid_color = ui_color(look::ColorRole::failure);
  RgbColor document_background = ui_color(look::ColorRole::document_background);

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::focused)) {
    if (base.is_dark()) {
      document_background = tint_color(document_background, 0.9F);
    } else {
      document_background = tint_color(document_background, 1.5F);
    }
  }

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::invalid)) {
    document_background = tint_color(invalid_color, 0.5F);
  }

  if (flags.has(look::ControlState::blend_frame)) {
    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    // The document's background is the base, as in Haiku.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_button_frame_with_radii(
        view, rect, update_rect, default_radius, default_radius, default_radius,
        default_radius, document_background, base, 0.0F, 0.0F, flags, borders);

    view->set_drawing_mode(old_mode);
  } else {
    // The document's background is the base, as in Haiku.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_button_frame_with_radii(
        view, rect, update_rect, default_radius, default_radius, default_radius,
        default_radius, document_background, base, 0.0F, 0.0F, flags, borders);
  }
}

void FlatControlLook::draw_group_frame(CompatView* view, Rect& rect,
                                       const Rect& /* updateRect*/,
                                       const RgbColor& base,
                                       look::BorderFlags borders) {
  RgbColor frame_color = tint_color(base, 1.1F);

  if (base.is_dark()) {
    frame_color = tint_color(base, 0.9F);
  }

  // Draws only one flat frame:
  draw_frame(view, rect, frame_color, frame_color, frame_color, frame_color,
             borders);
}

RgbColor FlatControlLook::bevel_light_color(
    const RgbColor& base, look::ControlStateFlags /* flags*/) {
  RgbColor bevel_light_color = tint_color(base, 1.0F);
  return bevel_light_color;
}

RgbColor FlatControlLook::bevel_shadow_color(
    const RgbColor& base, look::ControlStateFlags /* flags*/) {
  RgbColor bevel_shadow_color = tint_color(base, 1.0F);
  return bevel_shadow_color;
}

void FlatControlLook::make_gradient(GradientLinear& gradient, const Rect& rect,
                                    const RgbColor& base, float /* topTint*/,
                                    float /* bottomTint*/,
                                    layout::Orientation orientation) {
  gradient.add_color(tint_color(base, 0.97F), 0);
  gradient.add_color(tint_color(base, 1.0F), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void FlatControlLook::make_glossy_gradient(
    GradientLinear& gradient, const Rect& rect, const RgbColor& base,
    float top_tint, float /* middle1Tint*/, float /* middle2Tint*/,
    float bottom_tint, layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void FlatControlLook::make_button_gradient(GradientLinear& gradient, Rect& rect,
                                           const RgbColor& base,
                                           look::ControlStateFlags flags,
                                           layout::Orientation orientation) {
  float top_tint = 0.99F;
  float middle_tint1 = 1.0F;
  float middle_tint2 = 1.0F;
  float bottom_tint = 1.1F;

  if (flags.has(look::ControlState::activated)) {
    top_tint = 1.1F;
    bottom_tint = 1.1F;
  }

  if (flags.has(look::ControlState::disabled)) {
    top_tint = (top_tint + look::no_tint) / 2;
    middle_tint1 = (middle_tint1 + look::no_tint) / 2;
    middle_tint2 = (middle_tint2 + look::no_tint) / 2;
    bottom_tint = (bottom_tint + look::no_tint) / 2;
  } else if (flags.has(look::ControlState::hover)) {
    top_tint = 1.0F;
    middle_tint1 = 1.0F;
    middle_tint2 = 1.0F;
    bottom_tint = 1.0F;
  }

  if (flags.has(look::ControlState::activated)) {
    make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  } else {
    make_glossy_gradient(gradient, rect, base, top_tint, middle_tint1,
                         middle_tint2, bottom_tint, orientation);
  }
}

}  // namespace ngui::compat

// NewGUI: built into the toolkit (CreateFlatLook()), so no
// instantiate_control_look() for the add-on loader.
