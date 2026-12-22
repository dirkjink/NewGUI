/*
 * Copyright 2024, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/shared/HSL.cpp (commit b1d497bb69)
 */

#include <libngui/look/private/hsl.hpp>

#include <libngui/gfx/color.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ngui::look::details {

namespace {

// A component as Haiku's 8-bit value.
float byte(float value) {
  return std::round(std::clamp(value, 0.0F, 1.0F) * 255.0F);
}

}  // namespace

HslColor HslColor::from_rgb(const gfx::Color& rgb) {
  HslColor result;

  const float r = byte(rgb.r) / 255.0F;
  const float g = byte(rgb.g) / 255.0F;
  const float b = byte(rgb.b) / 255.0F;

  const float max = std::max({r, g, b});
  const float min = std::min({r, g, b});

  result.hue = result.saturation = result.lightness = (max + min) / 2;

  if (max == min) {
    // grayscale
    result.hue = result.saturation = 0;
  } else {
    const float diff = max - min;
    result.saturation = (result.lightness > 0.5F) ? (diff / (2 - max - min))
                                                  : (diff / (max + min));

    if (max == r) {
      result.hue = (g - b) / diff + (g < b ? 6.0F : 0.0F);
    } else if (max == g) {
      result.hue = (b - r) / diff + 2;
    } else {
      result.hue = (r - g) / diff + 4;
    }

    result.hue /= 6;
  }

  return result;
}

gfx::Color HslColor::to_rgb() const {
  // uint8(x * 255): truncated, as Haiku's to_rgb()
  // NewGUI: a value that is not a number counts as 0 (std::clamp() passes
  // NaN on, and its conversion to an integer is undefined)
  const auto byte = [](float value) {
    const float clamped = value > 0.0F ? std::min(value, 1.0F) : 0.0F;
    return static_cast<std::uint8_t>(clamped * 255);
  };
  if (saturation == 0) {
    // grayscale
    const std::uint8_t gray = byte(lightness);
    return gfx::Color::from_rgba8(gray, gray, gray, 255);
  }
  const float q = lightness < 0.5F
                      ? (lightness * (1 + saturation))
                      : (lightness + saturation - (lightness * saturation));
  const float p = (2 * lightness) - q;
  return gfx::Color::from_rgba8(byte(hue_to_rgb(p, q, hue + (1.0F / 3))),
                                byte(hue_to_rgb(p, q, hue)),
                                byte(hue_to_rgb(p, q, hue - (1.0F / 3))), 255);
}

// reference:
// https://en.wikipedia.org/wiki/HSL_and_HSV#Color_conversion_formulae
// (from_rgb() and to_rgb() are derived from the same)
float HslColor::hue_to_rgb(float p, float q, float t) {
  if (t < 0) {
    t += 1;
  }
  if (t > 1) {
    t -= 1;
  }
  if (t < 1.0F / 6) {
    return p + ((q - p) * 6 * t);
  }
  if (t < 1.0F / 2) {
    return q;
  }
  if (t < 2.0F / 3) {
    return p + ((q - p) * (2.0F / 3 - t) * 6);
  }

  return p;
}

}  // namespace ngui::look::details
