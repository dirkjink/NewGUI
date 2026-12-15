/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/point.hpp>

namespace {

using ngui::gfx::GradientStop;
using ngui::gfx::LinearGradient;
using ngui::gfx::Point;

// Reads the next float from the input; missing bytes count as zero.
float next_float(std::span<const std::uint8_t>& data) {
  std::array<std::uint8_t, sizeof(float)> bytes{};
  const std::size_t count = std::min(data.size(), sizeof(float));
  std::copy_n(data.begin(), count, bytes.begin());
  data = data.subspan(count);

  float value = 0.0F;
  std::memcpy(&value, bytes.data(), sizeof(value));
  return value;
}

}  // namespace

LIBNGUI_FUZZ_TARGET(Gradient) {
  // What is tested: create() and color_at() of LinearGradient for arbitrary
  // points and stops.
  // Success criteria: Whenever create() succeeds, color_at() gives a valid
  // color for every finite point, and exactly the first stop's color before
  // p0 and the last stop's after p1.
  // Why it matters: The gradient formula (specification 8) runs for every
  // pixel of a gradient fill; extreme but finite coordinates must not turn
  // into NaN or colors outside [0, 1].
  //
  // Given
  std::span<const std::uint8_t> input = data;
  const Point p0 = {next_float(input), next_float(input)};
  const Point p1 = {next_float(input), next_float(input)};
  const Point q = {next_float(input), next_float(input)};
  std::array<GradientStop, 4> stops{};
  for (GradientStop& stop : stops) {
    stop.offset = next_float(input);
    stop.color = {next_float(input), next_float(input), next_float(input),
                  next_float(input)};
  }
  const std::size_t count = 2 + (input.empty() ? 0 : input.front() % 3);

  // When
  const auto gradient =
      LinearGradient::create(p0, p1, std::span(stops).first(count));
  if (!gradient.has_value() || !q.is_finite()) {
    return;
  }

  // Then
  LIBNGUI_FUZZ_CHECK(gradient->color_at(q).is_valid());
  const Point before = p0 - (p1 - p0);
  const Point after = p1 + (p1 - p0);
  if (p0 != p1 && before.is_finite() && after.is_finite() && before != p0 &&
      after != p1) {
    LIBNGUI_FUZZ_CHECK(gradient->color_at(before) == stops.front().color);
    LIBNGUI_FUZZ_CHECK(gradient->color_at(after) ==
                       std::span(stops).first(count).back().color);
  }
}
