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
 * - Two helpers are virtual, hooks of the flat look; the slider bar and the
 *   splitter share their code with the port of BeControlLook
 *   (compat/private/control_look.hpp).
 * - The numbers of hash marks and of separator lines are limited to the pixels
 *   they are drawn on.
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
#include <libngui/compat/private/size.hpp>
#include <libngui/compat/private/string.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look_constants.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ngui::compat {

constexpr RgbColor black = {.red = 0, .green = 0, .blue = 0, .alpha = 255};
constexpr RgbColor white = {
    .red = 255, .green = 255, .blue = 255, .alpha = 255};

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
