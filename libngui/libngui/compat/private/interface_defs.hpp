/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's names (CONVENTION.md, section N3).
// NOLINTBEGIN(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)

// Haiku's types and constants of InterfaceDefs.h and GraphicsDefs.h that the
// ported looks use, internal to the compatibility layer (specification 17,
// K2): here, and only here, Haiku's B_ constants exist; they map onto the
// vocabulary of NewGUI.

#include <cmath>
#include <cstdint>

#include <libngui/compat/private/support_defs.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/palette.hpp>

namespace ngui::compat {

// Haiku's rgb_color: 8 bits per component, not premultiplied.
struct rgb_color {
  uint8 red;
  uint8 green;
  uint8 blue;
  uint8 alpha;

  rgb_color& set_to(uint8 r, uint8 g, uint8 b, uint8 a = 255) {
    red = r;
    green = g;
    blue = b;
    alpha = a;
    return *this;
  }

  bool operator==(const rgb_color& other) const = default;

  // Ported from Haiku: src/kits/interface/GraphicsDefs.cpp and
  // headers/os/interface/GraphicsDefs.h (commit b1d497bb69).
  int32 Brightness() const {
    // From http://alienryderflex.com/hsp.html
    // Useful in particular to decide if the color is "light" or "dark"
    // by checking if the perceptual brightness is > 127.

    return (uint8)roundf(
        sqrtf(0.299f * static_cast<float>(red) * static_cast<float>(red) +
              0.587f * static_cast<float>(green) * static_cast<float>(green) +
              0.114f * static_cast<float>(blue) * static_cast<float>(blue)));
  }

  bool IsDark() const { return Brightness() <= 127; }

  bool IsLight() const { return Brightness() > 127; }
};

inline rgb_color make_color(uint8 red, uint8 green, uint8 blue,
                            uint8 alpha = 255) {
  return rgb_color{red, green, blue, alpha};
}

// The Color of the Canvas for an rgb_color, and back (exact for 8 bits).
inline gfx::Color ToColor(const rgb_color& color) {
  return gfx::Color::from_rgba8(color.red, color.green, color.blue,
                                color.alpha);
}

inline rgb_color ToRgbColor(const gfx::Color& color) {
  const auto byte = [](float value) {
    const float clamped = value < 0 ? 0 : (value > 1 ? 1 : value);
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): clamped is not negative
    return static_cast<uint8>(clamped * 255.0f + 0.5f);
  };
  return {byte(color.r), byte(color.g), byte(color.b), byte(color.a)};
}

// Haiku's tint_color(), on 8-bit components like the original.
inline rgb_color tint_color(rgb_color color, float tint) {
  return ToRgbColor(look::tint_color(ToColor(color), tint));
}

// Ported from Haiku: src/kits/interface/GraphicsDefs.cpp (commit
// b1d497bb69). Mix two colors without respect for their alpha values.
inline rgb_color mix_color(rgb_color color1, rgb_color color2, uint8 amount) {
  color1.red =
      (uint8)(((int16(color2.red) - int16(color1.red)) * amount) / 255 +
              color1.red);
  color1.green =
      (uint8)(((int16(color2.green) - int16(color1.green)) * amount) / 255 +
              color1.green);
  color1.blue =
      (uint8)(((int16(color2.blue) - int16(color1.blue)) * amount) / 255 +
              color1.blue);
  color1.alpha =
      (uint8)(((int16(color2.alpha) - int16(color1.alpha)) * amount) / 255 +
              color1.alpha);

  return color1;
}

inline rgb_color disable_color(rgb_color color, rgb_color background) {
  return mix_color(color, background, 185);
}

// The tints.
inline constexpr float B_LIGHTEN_MAX_TINT = look::lighten_max_tint;
inline constexpr float B_LIGHTEN_2_TINT = look::lighten2_tint;
inline constexpr float B_LIGHTEN_1_TINT = look::lighten1_tint;
inline constexpr float B_NO_TINT = look::no_tint;
inline constexpr float B_DARKEN_1_TINT = look::darken1_tint;
inline constexpr float B_DARKEN_2_TINT = look::darken2_tint;
inline constexpr float B_DARKEN_3_TINT = look::darken3_tint;
inline constexpr float B_DARKEN_4_TINT = look::darken4_tint;
inline constexpr float B_DARKEN_MAX_TINT = look::darken_max_tint;
inline constexpr float B_DISABLED_LABEL_TINT = look::disabled_label_tint;
inline constexpr float B_HIGHLIGHT_BACKGROUND_TINT =
    look::highlight_background_tint;
inline constexpr float B_DISABLED_MARK_TINT = look::disabled_mark_tint;

// The system colors; ui_color() is CompatView::UiColor(), which reads the
// palette of the DrawContext.
using color_which = look::ColorRole;

inline constexpr color_which B_PANEL_BACKGROUND_COLOR =
    look::ColorRole::panel_background;
inline constexpr color_which B_PANEL_TEXT_COLOR = look::ColorRole::panel_text;
inline constexpr color_which B_DOCUMENT_BACKGROUND_COLOR =
    look::ColorRole::document_background;
inline constexpr color_which B_DOCUMENT_TEXT_COLOR =
    look::ColorRole::document_text;
inline constexpr color_which B_CONTROL_BACKGROUND_COLOR =
    look::ColorRole::control_background;
inline constexpr color_which B_CONTROL_TEXT_COLOR =
    look::ColorRole::control_text;
inline constexpr color_which B_CONTROL_BORDER_COLOR =
    look::ColorRole::control_border;
inline constexpr color_which B_CONTROL_HIGHLIGHT_COLOR =
    look::ColorRole::control_highlight;
inline constexpr color_which B_CONTROL_MARK_COLOR =
    look::ColorRole::control_mark;
inline constexpr color_which B_NAVIGATION_BASE_COLOR =
    look::ColorRole::keyboard_navigation;
inline constexpr color_which B_KEYBOARD_NAVIGATION_COLOR =
    look::ColorRole::keyboard_navigation;
inline constexpr color_which B_NAVIGATION_PULSE_COLOR =
    look::ColorRole::navigation_pulse;
inline constexpr color_which B_SHINE_COLOR = look::ColorRole::shine;
inline constexpr color_which B_SHADOW_COLOR = look::ColorRole::shadow;
inline constexpr color_which B_MENU_BACKGROUND_COLOR =
    look::ColorRole::menu_background;
inline constexpr color_which B_MENU_SELECTED_BACKGROUND_COLOR =
    look::ColorRole::menu_selected_background;
inline constexpr color_which B_MENU_ITEM_TEXT_COLOR =
    look::ColorRole::menu_item_text;
inline constexpr color_which B_MENU_SELECTED_ITEM_TEXT_COLOR =
    look::ColorRole::menu_selected_item_text;
inline constexpr color_which B_MENU_SELECTED_BORDER_COLOR =
    look::ColorRole::menu_selected_border;
inline constexpr color_which B_LIST_BACKGROUND_COLOR =
    look::ColorRole::list_background;
inline constexpr color_which B_LIST_SELECTED_BACKGROUND_COLOR =
    look::ColorRole::list_selected_background;
inline constexpr color_which B_LIST_ITEM_TEXT_COLOR =
    look::ColorRole::list_item_text;
inline constexpr color_which B_LIST_SELECTED_ITEM_TEXT_COLOR =
    look::ColorRole::list_selected_item_text;
inline constexpr color_which B_SCROLL_BAR_THUMB_COLOR =
    look::ColorRole::scroll_bar_thumb;
inline constexpr color_which B_TOOL_TIP_BACKGROUND_COLOR =
    look::ColorRole::tool_tip_background;
inline constexpr color_which B_TOOL_TIP_TEXT_COLOR =
    look::ColorRole::tool_tip_text;
inline constexpr color_which B_STATUS_BAR_COLOR = look::ColorRole::status_bar;
inline constexpr color_which B_SUCCESS_COLOR = look::ColorRole::success;
inline constexpr color_which B_FAILURE_COLOR = look::ColorRole::failure;
inline constexpr color_which B_DESKTOP_COLOR = look::ColorRole::desktop;
inline constexpr color_which B_WINDOW_TAB_COLOR = look::ColorRole::window_tab;

// Patterns: only the solid ones exist; the Canvas has no patterns.
enum pattern_kind { B_SOLID_HIGH, B_SOLID_LOW };

// Drawing modes: everything is SrcOver (specification 4.3); B_OP_INVERT is
// not supported (16) and warned about in debug builds.
// Which parts of a font BView::SetFont() sets (Haiku's B_FONT_FAMILY_AND_STYLE
// ...); the layer sets the whole font, which the ported code took from
// GetFont() first.
inline constexpr uint32 B_FONT_FALSE_BOLD_WIDTH = 0x00000400;
inline constexpr uint32 B_FONT_ALL = 0x00001fff;

// How alpha blends with B_OP_ALPHA (Haiku's source_alpha and alpha_function);
// the layer always blends the high color's alpha over (SrcOver).
enum source_alpha { B_PIXEL_ALPHA = 0, B_CONSTANT_ALPHA };

enum alpha_function {
  B_ALPHA_OVERLAY = 0,
  B_ALPHA_COMPOSITE,
  B_ALPHA_COMPOSITE_SOURCE_IN,
  B_ALPHA_COMPOSITE_SOURCE_OUT,
  B_ALPHA_COMPOSITE_DESTINATION_IN,
  B_ALPHA_COMPOSITE_DESTINATION_OUT,
  B_ALPHA_COMPOSITE_DESTINATION_ATOP,
  B_ALPHA_COMPOSITE_XOR,
  B_ALPHA_COMPOSITE_CLEAR,
  B_ALPHA_COMPOSITE_DIFFERENCE,
  B_ALPHA_COMPOSITE_LIGHTEN,
  B_ALPHA_COMPOSITE_DARKEN
};

enum drawing_mode {
  B_OP_COPY,
  B_OP_OVER,
  B_OP_ERASE,
  B_OP_INVERT,
  B_OP_ADD,
  B_OP_SUBTRACT,
  B_OP_BLEND,
  B_OP_MIN,
  B_OP_MAX,
  B_OP_SELECT,
  B_OP_ALPHA
};

// Line modes of BView::SetLineMode().
enum cap_mode { B_ROUND_CAP, B_BUTT_CAP, B_SQUARE_CAP };

enum join_mode {
  B_ROUND_JOIN,
  B_MITER_JOIN,
  B_BEVEL_JOIN,
  B_BUTT_JOIN,
  B_SQUARE_JOIN
};

// Orientation, border style and alignment, as the ported code spells them.
using orientation = layout::Orientation;
using border_style = BorderStyle;

enum hash_mark_location {
  B_HASH_MARKS_NONE = 0,
  B_HASH_MARKS_TOP = 1,
  B_HASH_MARKS_LEFT = 1,
  B_HASH_MARKS_BOTTOM = 2,
  B_HASH_MARKS_RIGHT = 2,
  B_HASH_MARKS_BOTH = 3
};

// View flags: only B_SUBPIXEL_PRECISE has an effect (CompatView::SetFlags()).
inline constexpr uint32 B_SUBPIXEL_PRECISE = 0x01000000UL;

inline constexpr layout::Orientation B_HORIZONTAL =
    layout::Orientation::horizontal;
inline constexpr layout::Orientation B_VERTICAL = layout::Orientation::vertical;
inline constexpr BorderStyle B_PLAIN_BORDER = BorderStyle::plain;
inline constexpr BorderStyle B_FANCY_BORDER = BorderStyle::fancy;
inline constexpr BorderStyle B_NO_BORDER = BorderStyle::none;
inline constexpr layout::HorizontalAlignment B_ALIGN_LEFT =
    layout::HorizontalAlignment::left;
inline constexpr layout::HorizontalAlignment B_ALIGN_RIGHT =
    layout::HorizontalAlignment::right;
inline constexpr layout::HorizontalAlignment B_ALIGN_CENTER =
    layout::HorizontalAlignment::center;
inline constexpr layout::HorizontalAlignment B_ALIGN_HORIZONTAL_CENTER =
    layout::HorizontalAlignment::center;
inline constexpr layout::HorizontalAlignment B_ALIGN_HORIZONTAL_UNSET =
    layout::HorizontalAlignment::unset;
inline constexpr layout::HorizontalAlignment B_ALIGN_USE_FULL_WIDTH =
    layout::HorizontalAlignment::use_full_width;
inline constexpr layout::VerticalAlignment B_ALIGN_TOP =
    layout::VerticalAlignment::top;
inline constexpr layout::VerticalAlignment B_ALIGN_MIDDLE =
    layout::VerticalAlignment::middle;
inline constexpr layout::VerticalAlignment B_ALIGN_BOTTOM =
    layout::VerticalAlignment::bottom;
inline constexpr layout::VerticalAlignment B_ALIGN_VERTICAL_CENTER =
    layout::VerticalAlignment::middle;
inline constexpr layout::VerticalAlignment B_ALIGN_VERTICAL_UNSET =
    layout::VerticalAlignment::unset;
inline constexpr layout::VerticalAlignment B_ALIGN_USE_FULL_HEIGHT =
    layout::VerticalAlignment::use_full_height;

}  // namespace ngui::compat

// NOLINTEND(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)
