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

// \a color with the 8 bits per component that Haiku computes with.
[[nodiscard]] inline gfx::Color to_8_bits(const gfx::Color& color) {
  return gfx::Color::from_rgba8(to_byte(color.r), to_byte(color.g),
                                to_byte(color.b), to_byte(color.a));
}

// \a color with every component one step of 255 lighter; 255 stays (in Haiku it
// becomes 0, and a button on white black).
[[nodiscard]] inline gfx::Color one_lighter(const gfx::Color& color) {
  const auto step = [](float value) {
    return static_cast<std::uint8_t>(std::min(to_byte(value) + 1, 255));
  };
  return gfx::Color::from_rgba8(step(color.r), step(color.g), step(color.b),
                                to_byte(color.a));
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

// Whether the components of \a color add up to more than half: Haiku's lists
// and menus darken such a color for a disabled item and lighten any other.
[[nodiscard]] inline bool is_light_by_sum(const gfx::Color& color) {
  return to_byte(color.r) + to_byte(color.g) + to_byte(color.b) > 128 * 3;
}

// Haiku's disable_color(): \a enabled mixed with 185/255 of \a background, on
// 8-bit components, alpha included.
[[nodiscard]] inline gfx::Color disable_color(const gfx::Color& enabled,
                                              const gfx::Color& background) {
  constexpr int amount = 185;
  const auto mix = [](float from, float to) {
    const int start = to_byte(from);
    return static_cast<std::uint8_t>(start +
                                     (((to_byte(to) - start) * amount) / 255));
  };
  return gfx::Color::from_rgba8(
      mix(enabled.r, background.r), mix(enabled.g, background.g),
      mix(enabled.b, background.b), mix(enabled.a, background.a));
}

}  // namespace ngui::look::details
