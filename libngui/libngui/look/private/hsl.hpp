/*
 * Copyright 2024, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/private/shared/HSL.h (commit b1d497bb69)
 */
#pragma once

// Haiku's hsl_color (headers/private/shared/HSL.h, src/kits/shared/HSL.cpp):
// a color as hue, saturation and lightness, from and to 8-bit RGB as Haiku
// converts it (the components truncated to whole bytes).

#include <libngui/gfx/color.hpp>

namespace ngui::look::details {

struct HslColor {
  float hue = 0;
  float saturation = 0;
  float lightness = 0;

  static HslColor from_rgb(const gfx::Color& rgb);
  [[nodiscard]] gfx::Color to_rgb() const;

 private:
  static float hue_to_rgb(float p, float q, float t);
};

}  // namespace ngui::look::details
