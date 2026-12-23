/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), Haiku's default BControlLook.
 *
 * Changes to the original:
 * - It draws on the canvas: rectangles are half-open, lines name their first
 *   and last pixel.
 * - The halo of labels on Haiku's desktop (glow, outline) is drawn for
 *   ControlState::label_halo, which the caller sets, without Haiku's mutable
 *   cache of the workspace's background settings (specification 18.3, L4).
 * - Flags(BControl*) comes with the controls (L8).
 * - No parent view: a flat button takes its base color instead of the
 *   parent's low color.
 * - be_plain_font is the plain font of the TextSystem, and ui_color() without
 *   a view reads the Palette, both of the DrawContext.
 * - What the look Flat draws alike is in haiku_shapes.hpp and haiku_parts.hpp,
 *   what the look Be does, too, in shared_parts.hpp.
 * - The number of hash marks and of the lines in a menu field is limited to the
 *   pixels they are drawn on.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/look/haiku/private/haiku_control_look.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_decorator.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/decorator.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::look::details {

namespace {

// The mark of a check box or radio button on \a base: paler while the button is
// disabled or pressed; nullopt without a mark.
std::optional<gfx::Color> mark_color(const DrawContext& context,
                                     const gfx::Color& base,
                                     ControlStateFlags flags) {
  if (!flags.has_any(ControlState::activated |
                     ControlState::partially_activated |
                     ControlState::clicked)) {
    return std::nullopt;
  }

  const gfx::Color mark = role_color(context, ColorRole::control_mark);
  float share = 1;
  if (flags.has(ControlState::disabled)) {
    share = 0.4F;
  } else if (flags.has(ControlState::clicked)) {
    // losing activation, or becoming activated (or losing partial activation)
    share = flags.has(ControlState::activated) ? 0.7F : 0.3F;
  }
  const auto mix = [share](float color, float background) {
    return static_cast<std::uint8_t>(
        (static_cast<float>(to_byte(color)) * share) +
        (to_byte(background) * (1.0 - share)));
  };
  return gfx::Color::from_rgba8(mix(mark.r, base.r), mix(mark.g, base.g),
                                mix(mark.b, base.b), to_byte(mark.a));
}

// The gradient of the surface of a check box or radio button.
PixelGradient box_gradient(const gfx::Rect& rect, const gfx::Color& base,
                           ControlStateFlags flags) {
  const bool is_disabled = flags.has(ControlState::disabled);
  return tinted_gradient(rect, base, is_disabled ? 0.4F : 0.15F,
                         is_disabled ? 0.2F : 0.0F,
                         layout::Orientation::horizontal);
}

}  // namespace

LookInfo HaikuControlLook::info() const {
  return {.id = "haiku",
          .display_name = "Haiku",
          .version = 1,
          .required = ConformanceLevel::c2,
          .extended_caps = {}};
}

layout::Alignment HaikuControlLook::default_label_alignment() const {
  return layout::Alignment(layout::HorizontalAlignment::left,
                           layout::VerticalAlignment::middle);
}

float HaikuControlLook::default_label_spacing(
    const text::TextSystem& text) const {
  return std::ceil(text.font_size(text::FontRole::plain) / 2);
}

float HaikuControlLook::default_item_spacing(
    const text::TextSystem& text) const {
  return std::ceil(
      static_cast<float>(text.font_size(text::FontRole::plain) * 0.85));
}

std::unique_ptr<WindowDecorator> HaikuControlLook::create_window_decorator(
    const text::TextSystem& text) const {
  return make_decorator<HaikuDecorator>(text);
}

void HaikuControlLook::draw_status_bar(DrawContext& context, gfx::Rect& rect,
                                       const gfx::Color& base,
                                       const gfx::Color& bar_color,
                                       float progress_position) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  draw_frame(canvas, rect, edge_colors(tint_color(base, 0.6F), {}),
             all_borders);

  gfx::Rect filled = rect;
  filled.x1 = progress_position;
  gfx::Rect empty = rect;
  empty.x0 = progress_position;
  const bool has_filled = filled.width() > 1;

  if (has_filled) {
    draw_frame(canvas, filled,
               LitColors{.left_top = tint_color(bar_color, 1.2F),
                         .right_bottom = tint_color(bar_color, 1.45F)},
               all_borders);
    fill_gradient(canvas, filled,
                  glossy_gradient(filled, bar_color,
                                  {.first = 0.55F,
                                   .before_middle = 0.68F,
                                   .after_middle = 0.76F,
                                   .last = 0.9F},
                                  layout::Orientation::horizontal));
  }

  if (empty.width() > 1) {
    const gfx::Color dark = tint_color(base, 1.3F);
    draw_frame(
        canvas, empty,
        LitColors{.left_top = dark, .right_bottom = tint_color(base, 1.2F)},
        Border::top | Border::bottom | Border::right);

    if (empty.width() > 1) {
      // shadow from fill bar, or left border
      const EdgePixels at = edge_pixels(empty);
      stroke_line(canvas, {at.left, at.top}, {at.left, at.bottom},
                  has_filled ? tint_color(base, 0.5F) : dark);
      empty.x0++;
    }

    fill_gradient(canvas, empty,
                  tinted_gradient(empty, base, 0.25F, 0.06F,
                                  layout::Orientation::horizontal));
  }
}

void HaikuControlLook::draw_check_box(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      ControlStateFlags flags) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const bool is_disabled = flags.has(ControlState::disabled);

  LitColors border{};
  if (!is_disabled && flags.has(ControlState::clicked)) {
    border = {.left_top = tint_color(base, 1.5F),
              .right_bottom = tint_color(base, 1.48F)};
    draw_frame(canvas, rect, border, all_borders);
    border.right_bottom = border.left_top;
  } else {
    draw_frame(canvas, rect, edge_colors(base, flags), all_borders);
    border = {.left_top = tint_color(base, is_disabled ? 1.15F : 1.4F),
              .right_bottom = tint_color(base, is_disabled ? 1.15F : 1.38F)};
  }
  if (flags.has(ControlState::focused)) {
    const gfx::Color focus =
        role_color(context, ColorRole::keyboard_navigation);
    border = {.left_top = focus, .right_bottom = focus};
  }
  draw_frame(canvas, rect, border, all_borders);
  fill_gradient(canvas, rect, box_gradient(rect, base, flags));

  const std::optional<gfx::Color> mark = mark_color(context, base, flags);
  if (!mark.has_value()) {
    return;
  }

  const float inset = std::max(2.0F, std::round(LabelFont(context).size() / 6));
  rect.inset_by(inset, inset);
  const float pen_size = std::max(1.0F, std::ceil((rect.width() - 1) / 3.5F));
  if (pen_size > 1 && std::fmod(pen_size, 2.0F) == 0) {
    // An even pen covers the pixels left of and above the line; one more at the
    // right and the bottom gives the mark of R5.
    rect.x1++;
    rect.y1++;
  }

  const auto [left, top, right, bottom] = edge_pixels(rect);
  if (flags.has(ControlState::partially_activated)) {
    const float middle = (top + bottom) / 2;
    stroke_line(canvas, {left, middle}, {right, middle}, *mark, pen_size);
  } else {
    stroke_line(canvas, {left, top}, {right, bottom}, *mark, pen_size);
    stroke_line(canvas, {left, bottom}, {right, top}, *mark, pen_size);
  }
}

void HaikuControlLook::draw_radio_button(DrawContext& context, gfx::Rect& rect,
                                         const gfx::Color& base,
                                         ControlStateFlags flags) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;

  gfx::Color border{};
  LitColors bevel{};
  if (flags.has(ControlState::disabled)) {
    border = tint_color(base, 1.15F);
    bevel = {.left_top = to_8_bits(base), .right_bottom = to_8_bits(base)};
  } else if (flags.has(ControlState::clicked)) {
    border = tint_color(base, 1.5F);
    bevel = {.left_top = border, .right_bottom = border};
  } else {
    border = tint_color(base, 1.45F);
    bevel = {.left_top = tint_color(base, 1.11F),
             .right_bottom = tint_color(base, 0.55F)};
  }
  if (flags.has(ControlState::focused)) {
    border = role_color(context, ColorRole::keyboard_navigation);
  }

  // from the left top to the right bottom of the outer circle
  const auto [left, top, right, bottom] = edge_pixels(rect);
  const auto draw_circle = [&, first = gfx::Point{left, top},
                            last = gfx::Point{right, bottom}](
                               const gfx::Color& from, const gfx::Color& to) {
    fill_oval(canvas, rect,
              PixelGradient{.first = first,
                            .last = last,
                            .stops = {{.offset = 0, .color = from},
                                      {.offset = 1, .color = to}}});
    rect.inset_by(1, 1);
  };
  draw_circle(bevel.left_top, bevel.right_bottom);
  draw_circle(border, tint_color(border, 0.8F));
  fill_oval(canvas, rect, box_gradient(rect, base, flags));

  if (const std::optional<gfx::Color> mark = mark_color(context, base, flags)) {
    const float inset = std::round(LabelFont(context).size() / 4);
    rect.inset_by(inset, inset);
    fill_oval(canvas, rect, *mark);
  }
}

void HaikuControlLook::draw_border(DrawContext& context, gfx::Rect& rect,
                                   const gfx::Color& base,
                                   BorderStyle border_style,
                                   ControlStateFlags flags,
                                   BorderFlags borders) const {
  if (border_style == BorderStyle::none) {
    return;
  }

  if (border_style == BorderStyle::fancy) {
    draw_frame(context.canvas, rect, edge_colors(base, flags), borders);
  }
  draw_frame(context.canvas, rect,
             flags.has(ControlState::focused)
                 ? role_color(context, ColorRole::keyboard_navigation)
                 : tint_color(base, is_light_by_sum(base) ? darken2_tint
                                                          : lighten1_tint),
             borders);
}

void HaikuControlLook::draw_raised_border(DrawContext& context, gfx::Rect& rect,
                                          const gfx::Color& base,
                                          ControlStateFlags flags,
                                          BorderFlags borders) const {
  const bool is_disabled = flags.has(ControlState::disabled);
  draw_frame(context.canvas, rect,
             LitColors{.left_top = is_disabled ? to_8_bits(base)
                                               : tint_color(base, 0.85F),
                       .right_bottom = is_disabled ? to_8_bits(base)
                                                   : tint_color(base, 1.07F)},
             borders);
}

void HaikuControlLook::draw_text_control_border(DrawContext& context,
                                                gfx::Rect& rect,
                                                const gfx::Color& base,
                                                ControlStateFlags flags,
                                                BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const bool is_disabled = flags.has(ControlState::disabled);
  const bool is_blended = flags.has(ControlState::blend_frame);

  LitColors border{};
  if (!is_disabled && flags.has(ControlState::clicked)) {
    border = {.left_top = tint_color(base, 1.5F),
              .right_bottom = tint_color(base, 1.49F)};
    // a check box shows the clicked state this way
    draw_frame(canvas, rect, border, all_borders);
    border.right_bottom = border.left_top;
  } else {
    draw_frame(canvas, rect, edge_colors(base, flags), borders);
    if (is_blended) {
      border = {
          .left_top = gfx::Color::from_rgba8(
              0, 0, 0, is_disabled ? std::uint8_t{40} : std::uint8_t{102}),
          .right_bottom = gfx::Color::from_rgba8(
              0, 0, 0, is_disabled ? std::uint8_t{40} : std::uint8_t{97})};
    } else {
      border = {.left_top = tint_color(base, is_disabled ? 1.15F : 1.4F),
                .right_bottom = tint_color(base, is_disabled ? 1.15F : 1.38F)};
    }
  }

  if (!is_disabled &&
      flags.has_any(ControlState::focused | ControlState::invalid)) {
    const gfx::Color color =
        role_color(context, flags.has(ControlState::invalid)
                                ? ColorRole::failure
                                : ColorRole::keyboard_navigation);
    border = {.left_top = color, .right_bottom = color};
  }
  draw_frame(canvas, rect, border, borders);
}

void HaikuControlLook::draw_group_frame(DrawContext& context, gfx::Rect& rect,
                                        const gfx::Color& base,
                                        BorderFlags borders) const {
  const gfx::Color light = tint_color(base, 0.8F);
  const gfx::Color shadow = tint_color(base, 1.03F);
  draw_frame(context.canvas, rect,
             LitColors{.left_top = shadow, .right_bottom = light}, borders);
  draw_frame(context.canvas, rect, tint_color(base, 1.3F), borders);
  draw_frame(context.canvas, rect,
             LitColors{.left_top = light, .right_bottom = shadow}, borders);
}

void HaikuControlLook::draw_label(DrawContext& context, std::string_view label,
                                  gfx::Rect rect, const gfx::Color& base,
                                  ControlStateFlags flags,
                                  const gfx::Color* text_color) const {
  draw_label(context, label, 0, rect, base, flags, default_label_alignment(),
             text_color);
}

void HaikuControlLook::draw_label(DrawContext& context, std::string_view label,
                                  gfx::Rect rect, const gfx::Color& base,
                                  ControlStateFlags flags,
                                  const layout::Alignment& alignment,
                                  const gfx::Color* text_color) const {
  draw_label(context, label, 0, rect, base, flags, alignment, text_color);
}

void HaikuControlLook::draw_label(DrawContext& context, std::string_view label,
                                  const gfx::Color& base,
                                  ControlStateFlags flags,
                                  const gfx::Point& where,
                                  const gfx::Color* text_color) const {
  const LabelFont font(context);

  // the halo by ControlState::label_halo, with \a base the color of the
  // background (Haiku: a view in its desktop window, the parent's view color)
  const bool has_halo = flags.has(ControlState::label_halo) &&
                        !flags.has(ControlState::ignore_outline);
  gfx::Color color = has_halo
                         ? draw_label_halo(context, font, label, where, base)
                         : label_color(context, flags, text_color);
  if (flags.has(ControlState::disabled)) {
    color = disable_color(color, base);
  }
  font.draw(context.canvas, label, where, color,
            has_halo ? 0.0F : font.false_bold_width());
}

void HaikuControlLook::draw_label(DrawContext& context, std::string_view label,
                                  gfx::ImageHandle icon, gfx::Rect rect,
                                  const gfx::Color& base,
                                  ControlStateFlags flags,
                                  const layout::Alignment& alignment,
                                  const gfx::Color* text_color) const {
  if (!has_pixels(rect) || (label.empty() && icon == 0)) {
    return;
  }

  if (label.empty()) {
    draw_icon(context.canvas, icon,
              aligned_in(rect, icon_size(icon), alignment));
    return;
  }

  const LabelLayout layout = lay_out_label(
      LabelFont(context), label, icon, rect, alignment,
      default_label_spacing(context.text), text::TruncationMode::end);
  if (icon != 0) {
    draw_icon(context.canvas, icon, layout.icon);
  }
  draw_label(context, layout.shown, base, flags, layout.text, text_color);
}

Insets HaikuControlLook::frame_insets(const text::TextSystem& text,
                                      FrameType frame_type,
                                      ControlStateFlags flags) const {
  // All frames have the same inset on each side, larger with a larger font.
  const float inset = std::ceil(frame_inset_for(frame_type, flags) *
                                (text.font_size(text::FontRole::plain) / 12));
  return {.left = inset, .top = inset, .right = inset, .bottom = inset};
}

Insets HaikuControlLook::background_insets(const text::TextSystem& text,
                                           BackgroundType background_type,
                                           ControlStateFlags /* flags*/) const {
  return background_insets_for(background_type, default_item_spacing(text));
}

}  // namespace ngui::look::details
