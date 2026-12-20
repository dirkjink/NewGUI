/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/color.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ngui::look::details {

// A float component as Haiku's 8-bit value. One that is not a number counts
// as 0: std::clamp() passes NaN on, and its conversion to an integer is
// undefined.
[[nodiscard]] inline std::uint8_t to_byte(float value) {
  const float clamped = value > 0.0F ? std::min(value, 1.0F) : 0.0F;
  return static_cast<std::uint8_t>(std::lround(clamped * 255.0F));
}

// Haiku's rgb_color::Brightness() of \a color: the perceived brightness
// (http://alienryderflex.com/hsp.html) of its 8-bit components, 0 to 255.
// Haiku's IsLight() is a brightness above 127, IsDark() one of at most 127.
[[nodiscard]] inline std::uint8_t perceived_brightness(
    const gfx::Color& color) {
  const auto component = [](float value) {
    return static_cast<float>(to_byte(value));
  };
  const float red = component(color.r);
  const float green = component(color.g);
  const float blue = component(color.b);
  return static_cast<std::uint8_t>(
      std::round(std::sqrt((0.299F * red * red) + (0.587F * green * green) +
                           (0.114F * blue * blue))));
}

}  // namespace ngui::look::details
