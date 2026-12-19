/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Color: sRGB components in [0, 1], not premultiplied.

#include <libngui/export.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace ngui::gfx {

/// A color: sRGB-encoded components in `[0, 1]`, **not** premultiplied
/// (specification 4.3). Replaces Haiku's rgb_color, which has 8 bits per
/// component; from_rgba8() converts.
///
/// Trivial and trivially copyable, as the DisplayList requires
/// (specification 5): `Color{r, g, b, a}`.
struct LIBNGUI_EXPORT Color {
  float r;  ///< Red.
  float g;  ///< Green.
  float b;  ///< Blue.
  float a;  ///< Alpha, 1 is opaque.

  /// Uninitialized, as a float is; `Color{}` is transparent black.
  constexpr Color() = default;
  /// The color with the components \a r, \a g, \a b and the alpha \a a.
  /// \param r Red, sRGB-encoded in `[0, 1]`.
  /// \param g Green, sRGB-encoded in `[0, 1]`.
  /// \param b Blue, sRGB-encoded in `[0, 1]`.
  /// \param a Alpha in `[0, 1]`; 1 is opaque.
  constexpr Color(float r, float g, float b, float a)
      : r(r), g(g), b(b), a(a) {}

  /// Converts 8-bit components, `value / 255`.
  /// \param red Red, sRGB-encoded in `[0, 255]`.
  /// \param green Green, sRGB-encoded in `[0, 255]`.
  /// \param blue Blue, sRGB-encoded in `[0, 255]`.
  /// \param alpha Alpha in `[0, 255]`; 255 (the default) is opaque.
  /// \return The color with components in `[0, 1]`.
  [[nodiscard]] static constexpr Color from_rgba8(std::uint8_t red,
                                                  std::uint8_t green,
                                                  std::uint8_t blue,
                                                  std::uint8_t alpha = 255);

  /// Exact comparison of all components.
  /// \param other The color to compare with.
  /// \return true if all four components are equal.
  constexpr bool operator==(const Color& other) const = default;

  /// Every component is a number in `[0, 1]`.
  /// \return true if all four components lie in `[0, 1]`; false if one is
  /// out of range or NaN.
  [[nodiscard]] bool is_valid() const;
  /// The nearest valid color: every component clamped to `[0, 1]`. Views and
  /// palettes keep their colors this way (View::set_view_color(),
  /// look::Palette::set()).
  /// \return The color with all four components in `[0, 1]`; std::nullopt if
  /// one is NaN, which has no nearest value.
  [[nodiscard]] std::optional<Color> normalized() const;

  /// The same color with the alpha \a alpha.
  /// \param alpha The new alpha in `[0, 1]`; 1 is opaque.
  /// \return A copy with \a alpha replacing the alpha; red, green and blue
  /// unchanged.
  [[nodiscard]] constexpr Color with_alpha(float alpha) const;
};

constexpr Color Color::from_rgba8(std::uint8_t red, std::uint8_t green,
                                  std::uint8_t blue, std::uint8_t alpha) {
  return {static_cast<float>(red) / 255.0F, static_cast<float>(green) / 255.0F,
          static_cast<float>(blue) / 255.0F,
          static_cast<float>(alpha) / 255.0F};
}

inline bool Color::is_valid() const {
  return std::ranges::all_of(std::array{r, g, b, a}, [](float component) {
    return component >= 0.0F && component <= 1.0F;
  });
}

inline std::optional<Color> Color::normalized() const {
  if (std::isnan(r) || std::isnan(g) || std::isnan(b) || std::isnan(a)) {
    return std::nullopt;
  }
  return Color{std::clamp(r, 0.0F, 1.0F), std::clamp(g, 0.0F, 1.0F),
               std::clamp(b, 0.0F, 1.0F), std::clamp(a, 0.0F, 1.0F)};
}

constexpr Color Color::with_alpha(float alpha) const {
  return {r, g, b, alpha};
}

}  // namespace ngui::gfx
