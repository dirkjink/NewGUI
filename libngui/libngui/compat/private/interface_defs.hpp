/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's types and constants of InterfaceDefs.h and GraphicsDefs.h that the
// ported looks use, internal to the compatibility layer (specification 17,
// K2): here, and only here, Haiku's B_ constants exist; they map onto the
// vocabulary of NewGUI.

#include <libngui/gfx/color.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/palette.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ngui::compat {

// Haiku's rgb_color: 8 bits per component, not premultiplied.
struct RgbColor {
  std::uint8_t red;
  std::uint8_t green;
  std::uint8_t blue;
  std::uint8_t alpha;

  RgbColor& set_to(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                   std::uint8_t a = 255) {
    red = r;
    green = g;
    blue = b;
    alpha = a;
    return *this;
  }

  bool operator==(const RgbColor& other) const = default;

  // Ported from Haiku: src/kits/interface/GraphicsDefs.cpp and
  // headers/os/interface/GraphicsDefs.h (commit b1d497bb69).
  [[nodiscard]] std::int32_t brightness() const {
    // From http://alienryderflex.com/hsp.html
    // Useful in particular to decide if the color is "light" or "dark"
    // by checking if the perceptual brightness is > 127.

    return static_cast<std::uint8_t>(roundf(
        sqrtf((0.299F * static_cast<float>(red) * static_cast<float>(red)) +
              (0.587F * static_cast<float>(green) * static_cast<float>(green)) +
              (0.114F * static_cast<float>(blue) * static_cast<float>(blue)))));
  }

  [[nodiscard]] bool is_dark() const { return brightness() <= 127; }

  [[nodiscard]] bool is_light() const { return brightness() > 127; }
};

inline RgbColor make_color(std::uint8_t red, std::uint8_t green,
                           std::uint8_t blue, std::uint8_t alpha = 255) {
  return RgbColor{.red = red, .green = green, .blue = blue, .alpha = alpha};
}

// The Color of the Canvas for an rgb_color, and back (exact for 8 bits).
inline gfx::Color to_color(const RgbColor& color) {
  return gfx::Color::from_rgba8(color.red, color.green, color.blue,
                                color.alpha);
}

inline RgbColor to_rgb_color(const gfx::Color& color) {
  // a component that is not a number counts as 0: std::clamp() passes NaN
  // on, and its conversion to an integer is undefined
  const auto byte = [](float value) {
    const float clamped = value > 0.0F ? std::min(value, 1.0F) : 0.0F;
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): clamped is not negative
    return static_cast<std::uint8_t>((clamped * 255.0F) + 0.5F);
  };
  return {.red = byte(color.r),
          .green = byte(color.g),
          .blue = byte(color.b),
          .alpha = byte(color.a)};
}

// Haiku's tint_color(), on 8-bit components like the original.
inline RgbColor tint_color(RgbColor color, float tint) {
  return to_rgb_color(look::tint_color(to_color(color), tint));
}

// Ported from Haiku: src/kits/interface/GraphicsDefs.cpp (commit
// b1d497bb69). Mix two colors without respect for their alpha values.
inline RgbColor mix_color(RgbColor color1, RgbColor color2,
                          std::uint8_t amount) {
  color1.red =
      static_cast<std::uint8_t>((((static_cast<std::int16_t>(color2.red) -
                                   static_cast<std::int16_t>(color1.red)) *
                                  amount) /
                                 255) +
                                color1.red);
  color1.green =
      static_cast<std::uint8_t>((((static_cast<std::int16_t>(color2.green) -
                                   static_cast<std::int16_t>(color1.green)) *
                                  amount) /
                                 255) +
                                color1.green);
  color1.blue =
      static_cast<std::uint8_t>((((static_cast<std::int16_t>(color2.blue) -
                                   static_cast<std::int16_t>(color1.blue)) *
                                  amount) /
                                 255) +
                                color1.blue);
  color1.alpha =
      static_cast<std::uint8_t>((((static_cast<std::int16_t>(color2.alpha) -
                                   static_cast<std::int16_t>(color1.alpha)) *
                                  amount) /
                                 255) +
                                color1.alpha);

  return color1;
}

inline RgbColor disable_color(RgbColor color, RgbColor background) {
  return mix_color(color, background, 185);
}

// Haiku's tints are look::no_tint ... and its system colors look::ColorRole;
// ui_color() is CompatView::ui_color(), which reads the palette of the
// DrawContext.

// Patterns: only the solid ones exist; the Canvas has no patterns.
enum class Pattern : std::uint8_t { solid_high, solid_low };

// How alpha blends with B_OP_ALPHA (Haiku's source_alpha and alpha_function);
// the layer always blends the high color's alpha over (SrcOver).
enum class SourceAlpha : std::uint8_t { pixel, constant };

enum class AlphaFunction : std::uint8_t {
  overlay,
  composite,
  composite_source_in,
  composite_source_out,
  composite_destination_in,
  composite_destination_out,
  composite_destination_atop,
  composite_xor,
  composite_clear,
  composite_difference,
  composite_lighten,
  composite_darken
};

// Drawing modes (Haiku's B_OP_*): everything is SrcOver (specification 4.3);
// DrawingMode::invert is not supported (16) and warned about in debug builds.
enum class DrawingMode : std::uint8_t {
  copy,
  over,
  erase,
  invert,
  add,
  subtract,
  blend,
  min,
  max,
  select,
  alpha
};

// Line caps and joins are gfx::Paint::Cap and Join; orientation, border style
// and alignment the enums of layout and ngui. The part of a font that
// set_font() sets (Haiku's B_FONT_FAMILY_AND_STYLE ...) is a
// text::FontModeFlags; the layer sets the whole font, which the ported code
// took from font() first.

// View flags (Haiku's B_SUBPIXEL_PRECISE); only subpixel_precise has an effect
// (CompatView::set_flags()).
enum class CompatViewFlag : std::uint32_t { subpixel_precise = 0x01000000U };
LIBNGUI_FLAG_ENUM(CompatViewFlag)

/// A set of CompatViewFlag values.
using CompatViewFlags = Flags<CompatViewFlag>;

}  // namespace ngui::compat
