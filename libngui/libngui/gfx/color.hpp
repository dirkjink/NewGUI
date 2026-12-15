/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Color: sRGB components in [0, 1], not premultiplied.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>

#include <libngui/export.hpp>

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
  constexpr Color(float r, float g, float b, float a)
      : r(r), g(g), b(b), a(a) {}

  /// Converts 8-bit components, `value / 255`.
  static constexpr Color from_rgba8(std::uint8_t red, std::uint8_t green,
                                    std::uint8_t blue,
                                    std::uint8_t alpha = 255);

  /// Exact comparison of all components.
  constexpr bool operator==(const Color& other) const = default;

  /// Every component is a number in `[0, 1]`.
  [[nodiscard]] bool is_valid() const;

  /// The same color with the alpha \a alpha.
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

constexpr Color Color::with_alpha(float alpha) const {
  return {r, g, b, alpha};
}

}  // namespace ngui::gfx
