/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
 * (commit b1d497bb69), BControlLook resembling BeOS R5.
 *
 * Changes to the original:
 * - It draws on the canvas: rectangles are half-open, lines name their first
 *   and last pixel.
 * - The halo of labels on Haiku's desktop (glow, outline) comes with
 *   ControlState::label_halo (B_LABEL_HALO), which the caller sets (Haiku:
 *   views in its desktop window); it is always drawn then, without Haiku's
 *   mutable cache of the workspace's background settings (specification 18.3,
 *   L4).
 * - Flags(BControl*) comes with the controls (L8).
 * - B_OP_INVERT for the pressed button is replaced by a darkened, half
 *   transparent rectangle (specification 16).
 * - The slider bar in two colors, the splitter and the font of labels are
 *   shared with the other looks (shared_parts.hpp).
 * - The number of hash marks is limited to the pixels they are drawn on.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Marc Flerackers, mflerackers@androme.be
 *      François Revol, revol@free.fr
 *      John Scipione, jscipione@gmail.com
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 */

#include <libngui/look/be/private/be_control_look.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/pixel_line.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/decorator.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>

namespace ngui::look::details {

namespace {

constexpr float pop_up_indicator_width = 11;

const gfx::Color black = gfx::Color::from_rgba8(0, 0, 0);
const gfx::Color white = gfx::Color::from_rgba8(255, 255, 255);

// One line in \a color along each of \a borders; \a rect is what is left.
void add_border_lines(PixelLines& lines, gfx::Rect& rect,
                      const gfx::Color& color, BorderFlags borders) {
  if (borders.has(Border::left)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.bottom}, {at.left, at.top}, color);
    rect.x0++;
  }
  if (borders.has(Border::top)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.top}, {at.right, at.top}, color);
    rect.y0++;
  }
  if (borders.has(Border::right)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.right, at.top}, {at.right, at.bottom}, color);
    rect.x1--;
  }
  if (borders.has(Border::bottom)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.right, at.bottom}, {at.left, at.bottom}, color);
    rect.y1--;
  }
}

// Two lines along each of \a borders of \a rect, clipped to it.
void draw_two_borders(gfx::Canvas& canvas, gfx::Rect& rect,
                      const gfx::Color& outer, const gfx::Color& inner,
                      BorderFlags borders) {
  const ClipScope clip(canvas, rect);
  PixelLines lines;
  add_border_lines(lines, rect, outer, borders);
  add_border_lines(lines, rect, inner, borders);
  lines.draw(canvas);
}

// A frame one pixel wide in \a left_top and \a right_bottom; the bottom and
// the right cover the corners. \a rect is what is left.
void draw_bevel(gfx::Canvas& canvas, gfx::Rect& rect,
                const gfx::Color& left_top, const gfx::Color& right_bottom) {
  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  lines.add({left, bottom}, {right, bottom}, right_bottom);
  lines.add({right, top}, {right, bottom - 1}, right_bottom);
  lines.add({left, top}, {right - 1, top}, left_top);
  lines.add({left, bottom - 1}, {left, top + 1}, left_top);
  lines.draw(canvas);
  rect.inset_by(1, 1);
}

// The box of a check box: a shadow \a outer at the left and the top around a
// frame, dark at the left and the top. \a rect is the frame.
void draw_sunken_box(gfx::Canvas& canvas, gfx::Rect& rect,
                     const gfx::Color& outer, const gfx::Color& left_top,
                     const gfx::Color& right_bottom) {
  PixelLines lines;
  const EdgePixels at = edge_pixels(rect);
  lines.add({at.left, at.bottom}, {at.left, at.top}, outer);
  lines.add({at.left, at.top}, {at.right, at.top}, outer);

  rect.inset_by(1, 1);
  const auto [left, top, right, bottom] = edge_pixels(rect);
  lines.add({left, bottom}, {left, top}, left_top);
  lines.add({left, top}, {right, top}, left_top);
  lines.add({left + 1, bottom}, {right, bottom}, right_bottom);
  lines.add({right, bottom}, {right, top + 1}, right_bottom);
  lines.draw(canvas);
}

// Half a circle in the oval \a rect: at the left top, otherwise at the right
// bottom.
void stroke_half_circle(gfx::Canvas& canvas, const gfx::Rect& rect,
                        bool left_top, const gfx::Color& color) {
  canvas.stroke_arc(rect, -45, left_top ? -180.0F : 180.0F,
                    gfx::Paint{.color = color});
}

// The halo of a label in \a glow (B_LABEL_HALO): a glow around a dark label,
// otherwise an outline and a shadow.
void draw_label_halo(gfx::Canvas& canvas, const LabelFont& font,
                     std::string_view label, gfx::Point where,
                     gfx::Color glow) {
  const auto with_alpha = [&glow](int alpha) {
    glow.a = static_cast<float>(alpha) / 255.0F;
    return glow;
  };
  if (perceived_brightness(glow) > 127) {
    font.draw(canvas, label, where, with_alpha(30), 2);
    font.draw(canvas, label, where, with_alpha(65), 1);
  } else {
    font.draw(canvas, label, where, with_alpha(30), 1);
    font.draw(canvas, label, {where.x + 1, where.y + 1}, with_alpha(200), 0);
  }
}

}  // namespace

LookInfo BeControlLook::info() const {
  return {
      .id = "be",
      .display_name = "BeOS",
      .version = 1,
      .required = ConformanceLevel::c1,
      .extended_caps = {},
      // free fonts close to BeOS R5's Swis721 BT and Courier10 BT
      .fonts = {.plain = {.family = "Liberation Sans", .style = "Regular"},
                .bold = {.family = "Liberation Sans", .style = "Bold"},
                .fixed = {.family = "Liberation Mono", .style = "Regular"}}};
}

layout::Alignment BeControlLook::default_label_alignment() const {
  return layout::Alignment(layout::HorizontalAlignment::left,
                           layout::VerticalAlignment::middle);
}

float BeControlLook::default_label_spacing(const text::TextSystem& text) const {
  return std::ceil(text.font_size(text::FontRole::plain) / 2);
}

float BeControlLook::default_item_spacing(const text::TextSystem& text) const {
  return std::ceil(
      static_cast<float>(text.font_size(text::FontRole::plain) * 0.85));
}

std::unique_ptr<WindowDecorator> BeControlLook::create_window_decorator(
    const text::TextSystem& text) const {
  return make_decorator("be", text);
}

void BeControlLook::draw_check_box(DrawContext& context, gfx::Rect& rect,
                                   const gfx::Color& base,
                                   ControlStateFlags flags) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const bool is_enabled = !flags.has(ControlState::disabled);
  const gfx::Color darken1 = tint_color(base, darken1_tint);
  const gfx::Color darken2 = tint_color(base, darken2_tint);
  const gfx::Color darken4 = tint_color(base, darken4_tint);

  fill_rect(canvas, rect,
            tint_color(base, is_enabled ? lighten_max_tint : lighten1_tint));

  if (!is_enabled) {
    draw_sunken_box(canvas, rect, to_8_bits(base), darken2, darken1);
  } else if (flags.has(ControlState::clicked)) {
    stroke_rect(canvas, rect, tint_color(base, darken3_tint));

    rect.inset_by(1, 1);
    const auto [left, top, right, bottom] = edge_pixels(rect);
    PixelLines lines;
    lines.add({left, bottom}, {left, top}, darken2);
    lines.add({left, top}, {right, top}, darken2);
    lines.add({left, bottom}, {right, bottom}, darken4);
    lines.add({right, bottom}, {right, top}, darken4);
    lines.draw(canvas);
  } else {
    draw_sunken_box(canvas, rect, darken1, darken4, to_8_bits(base));
  }

  if (is_enabled && flags.has(ControlState::focused)) {
    stroke_rect(canvas, rect,
                role_color(context, ColorRole::keyboard_navigation));
  }

  // Checkmark
  if (flags.has(ControlState::activated)) {
    // The pen of two pixels covers the pixels left of and above the line; one
    // more at the right and the bottom gives the mark of R5.
    rect.inset_by(4, 4);
    rect.x1++;
    rect.y1++;
    const gfx::Color mark = role_color(context, ColorRole::control_mark);
    const gfx::Color color =
        is_enabled ? mark : tint_color(mark, disabled_mark_tint);
    const auto [left, top, right, bottom] = edge_pixels(rect);
    for (const gfx::Line& line :
         {gfx::details::pixel_line({left, top}, {right, bottom}, color),
          gfx::details::pixel_line({left, bottom}, {right, top}, color)}) {
      canvas.draw_lines({&line, 1}, 2, gfx::Paint::Cap::square);
    }
  }
}

void BeControlLook::draw_radio_button(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& /* base*/,
                                      ControlStateFlags flags) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const bool is_enabled = !flags.has(ControlState::disabled);

  const gfx::Color background =
      role_color(context, ColorRole::panel_background);
  const gfx::Color light =
      tint_color(background, is_enabled ? lighten_max_tint : lighten2_tint);

  rect.inset_by(2, 2);

  // dot
  if (flags.has(ControlState::activated)) {
    // full
    const gfx::Color mark = role_color(context, ColorRole::control_mark);
    canvas.fill_ellipse(
        rect, gfx::Paint{.color = tint_color(
                             mark, is_enabled ? darken3_tint : lighten1_tint)});
    canvas.fill_ellipse(
        {rect.x0 + 2, rect.y0 + 2, rect.x1 - 3, rect.y1 - 3},
        gfx::Paint{.color =
                       is_enabled ? mark : tint_color(mark, lighten2_tint)});
    canvas.fill_ellipse(
        {rect.x0 + 3, rect.y0 + 3, rect.x1 - 5, rect.y1 - 5},
        gfx::Paint{.color = tint_color(
                       mark, is_enabled
                                 ? 0.15F
                                 : (lighten2_tint + lighten_max_tint) / 2)});
  } else {
    // empty
    canvas.fill_ellipse(rect, gfx::Paint{.color = light});
  }

  rect.inset_by(-1, -1);

  // outer circle
  if (flags.has(ControlState::focused)) {
    // indicating "about to change value"
    canvas.stroke_arc(
        rect.inset_by_copy(1, 1), 0, 360,
        gfx::Paint{.color = role_color(context, ColorRole::keyboard_navigation),
                   .stroke_width = 2});
  } else {
    stroke_half_circle(
        canvas, rect, true,
        is_enabled ? tint_color(background, darken1_tint) : background);
    stroke_half_circle(canvas, rect, false, light);
  }

  // inner circle
  stroke_half_circle(
      canvas, rect, true,
      tint_color(background, is_enabled ? darken3_tint : darken2_tint));
  stroke_half_circle(canvas, rect, false, background);
}

void BeControlLook::draw_status_bar(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Color& base,
                                    const gfx::Color& bar_color,
                                    float progress_position) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  fill_rect(canvas, rect, to_8_bits(base));

  // draw frame around bar
  draw_text_control_border(context, rect, tint_color(base, darken1_tint), {},
                           all_borders);

  gfx::Rect filled = rect;
  filled.x1 = progress_position;
  gfx::Rect empty = rect;
  empty.x0 = progress_position;

  if (filled.width() > 1) {
    draw_bevel(canvas, filled, tint_color(bar_color, 0.6F),
               tint_color(bar_color, 1.4F));
    fill_rect(canvas, filled, to_8_bits(bar_color));
  }

  if (empty.width() > 1) {
    fill_rect(canvas, empty,
              role_color(context, ColorRole::control_background));
  }
}

void BeControlLook::draw_border(DrawContext& context, gfx::Rect& rect,
                                const gfx::Color& base,
                                BorderStyle border_style,
                                ControlStateFlags /* flags*/,
                                BorderFlags borders) const {
  if (border_style == BorderStyle::none || !has_pixels(rect)) {
    return;
  }

  const bool is_light = perceived_brightness(base) > 127;
  draw_two_borders(context.canvas, rect,
                   tint_color(base, is_light ? lighten2_tint : darken3_tint),
                   tint_color(base, is_light ? darken2_tint : lighten_max_tint),
                   borders);
}

void BeControlLook::draw_raised_border(DrawContext& context, gfx::Rect& rect,
                                       const gfx::Color& base,
                                       ControlStateFlags flags,
                                       BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  const bool is_enabled = !flags.has(ControlState::disabled);
  draw_two_borders(context.canvas, rect,
                   is_enabled ? tint_color(base, 0.85F) : to_8_bits(base),
                   is_enabled ? tint_color(base, 1.07F) : to_8_bits(base),
                   borders);
}

void BeControlLook::draw_text_control_border(DrawContext& context,
                                             gfx::Rect& rect,
                                             const gfx::Color& base,
                                             ControlStateFlags flags,
                                             BorderFlags /* borders*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);

  const bool is_enabled = !flags.has(ControlState::disabled);

  // outer bevel
  draw_bevel(canvas, rect,
             tint_color(base, is_enabled ? darken1_tint : darken2_tint),
             tint_color(base, is_enabled ? lighten_max_tint : lighten2_tint));

  // inner bevel
  if (is_enabled && flags.has(ControlState::focused)) {
    stroke_rect(canvas, rect,
                role_color(context, ColorRole::keyboard_navigation));
    rect.inset_by(1, 1);
  } else {
    draw_bevel(canvas, rect,
               tint_color(base, is_enabled ? darken4_tint : lighten2_tint),
               to_8_bits(base));
  }
}

void BeControlLook::draw_group_frame(DrawContext& context, gfx::Rect& rect,
                                     const gfx::Color& base,
                                     BorderFlags borders) const {
  draw_border(context, rect, base, BorderStyle::fancy, {}, borders);
}

void BeControlLook::draw_label(DrawContext& context, std::string_view label,
                               gfx::Rect rect, const gfx::Color& base,
                               ControlStateFlags flags,
                               const gfx::Color* text_color) const {
  draw_label(context, label, 0, rect, base, flags, default_label_alignment(),
             text_color);
}

void BeControlLook::draw_label(DrawContext& context, std::string_view label,
                               gfx::Rect rect, const gfx::Color& base,
                               ControlStateFlags flags,
                               const layout::Alignment& alignment,
                               const gfx::Color* text_color) const {
  draw_label(context, label, 0, rect, base, flags, alignment, text_color);
}

void BeControlLook::draw_label(DrawContext& context, std::string_view label,
                               const gfx::Color& base, ControlStateFlags flags,
                               const gfx::Point& where,
                               const gfx::Color* text_color) const {
  const LabelFont font(context);

  // the halo by ControlState::label_halo, with \a base the color of the
  // background (Haiku: a view in its desktop window, the parent's view color)
  const bool has_halo = flags.has(ControlState::label_halo) &&
                        !flags.has(ControlState::ignore_outline);

  gfx::Color color{};
  if (text_color != nullptr) {
    color = to_8_bits(*text_color);
  } else {
    color = role_color(context, flags.has(ControlState::is_control)
                                    ? ColorRole::control_text
                                    : ColorRole::panel_text);
  }

  if (has_halo) {
    // enforce proper use of desktop label colors
    const bool is_dark =
        perceived_brightness(base) <=
        perceived_brightness(context.palette.get(ColorRole::desktop));
    color = is_dark ? white : black;
    draw_label_halo(context.canvas, font, label, where,
                    is_dark ? black : white);
  }

  if (flags.has(ControlState::disabled)) {
    color = disable_color(color, base);
  } else if (flags.has(ControlState::activated) &&
             flags.has_any(ControlState::flat | ControlState::hover |
                           ControlState::default_button)) {
    // inverted on a pressed button
    color = {1 - color.r, 1 - color.g, 1 - color.b, color.a};
  }

  font.draw(context.canvas, label, where, color,
            has_halo ? 0.0F : font.false_bold_width());
}

void BeControlLook::draw_label(DrawContext& context, std::string_view label,
                               gfx::ImageHandle icon, gfx::Rect rect,
                               const gfx::Color& base, ControlStateFlags flags,
                               const layout::Alignment& alignment,
                               const gfx::Color* text_color) const {
  if (!has_pixels(rect) || (label.empty() && icon == 0)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const gfx::Size icon_box = icon != 0 ? icon_size(icon) : gfx::Size{0, 0};

  if (label.empty()) {
    // icon only
    draw_icon(canvas, icon,
              aligned_in(rect.offset_by_copy(-2, -2), icon_box, alignment));
    return;
  }

  // move text over to fit icon
  const float text_offset =
      icon != 0 ? icon_box.w + default_label_spacing(context.text) : 0;

  // truncate the label if necessary and get the width and height
  const LabelFont font(context);
  const std::string shown = font.truncate(label, rect.width() - text_offset);
  const float text_width = font.string_width(shown);
  const text::FontHeight font_height = font.height();
  const float text_height =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);
  const float height = std::max(icon_box.h, text_height);

  // handle alignment
  const gfx::Point start = aligned_on(
      rect, {text_offset + std::ceil(text_width), height}, alignment);

  if (icon != 0) {
    draw_icon(canvas, icon,
              {start.x, start.y + std::ceil((height - icon_box.h) / 2)});
  }

  const gfx::Point where{start.x + text_offset,
                         start.y + std::ceil(font_height.ascent) +
                             std::ceil((height - text_height) / 2)};

  if (flags.has(ControlState::focused)) {
    // draw underline under label
    const float y = where.y + std::ceil(font_height.descent);
    stroke_line(canvas, {where.x, y}, {where.x + text_width, y},
                role_color(context, ColorRole::keyboard_navigation));
  }

  draw_label(context, shown, base, flags, where, text_color);
}

Insets BeControlLook::frame_insets(const text::TextSystem& /* text*/,
                                   FrameType frame_type,
                                   ControlStateFlags flags) const {
  // All frames have the same inset on each side.
  float inset = 0;
  switch (frame_type) {
    case FrameType::button:
      inset = flags.has(ControlState::default_button) ? 5.0F : 2.0F;
      break;

    case FrameType::group:
    case FrameType::menu_field:
      inset = 3;
      break;

    case FrameType::scroll_view:
    case FrameType::text_control:
      inset = 2;
      break;
  }
  return {.left = inset, .top = inset, .right = inset, .bottom = inset};
}

Insets BeControlLook::background_insets(const text::TextSystem& /* text*/,
                                        BackgroundType background_type,
                                        ControlStateFlags /* flags*/) const {
  switch (background_type) {
    case BackgroundType::button:
    case BackgroundType::menu:
    case BackgroundType::menu_bar:
    case BackgroundType::menu_field:
    case BackgroundType::menu_item:
      return {.left = 1, .top = 1, .right = 1, .bottom = 1};
    case BackgroundType::button_with_pop_up:
      return {.left = 1,
              .top = 1,
              .right = 1 + pop_up_indicator_width,
              .bottom = 1};
    case BackgroundType::horizontal_scroll_bar:
      return {.left = 2, .top = 0, .right = 1, .bottom = 0};
    case BackgroundType::vertical_scroll_bar:
      return {.left = 0, .top = 2, .right = 0, .bottom = 1};
  }
  return {};
}

}  // namespace ngui::look::details
