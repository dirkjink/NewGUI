/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>

LIBNGUI_FUZZ_TARGET(SvgCursor) {
  // What is tested: Arbitrary bytes as the SVG of a cursor, drawn by
  // Cursor::from_svg() with the lunasvg renderer at a scale of 0.25 to 4
  // as the first byte says; the renderer's circle_center() of the same
  // bytes for the hot spot's id, at a size of 1 to 64 pixels.
  // Success criteria: No crash, hang or sanitizer report. from_svg() gives
  // a cursor or invalid_argument or bad_data; a cursor's image is at most
  // svg_max_size pixels each way, has all its bytes, and its hot spot lies
  // inside it on a whole pixel. circle_center() gives bad_data or a finite
  // point or none.
  // Why it matters: Cursor files come from themes and resources of any
  // origin; the hot spot's coordinates are parsed by NewGUI itself.
  //
  using namespace ngui;
  if (data.empty()) {
    return;
  }
  static const svg::LunaSvgRenderer renderer;
  const struct Installed {
    Installed() { gfx::VectorIconRenderer::set_default(&renderer); }
    ~Installed() { gfx::VectorIconRenderer::set_default(nullptr); }
    Installed(const Installed&) = delete;
    Installed& operator=(const Installed&) = delete;
    Installed(Installed&&) = delete;
    Installed& operator=(Installed&&) = delete;
  } installed;
  const float scale = 0.25F * static_cast<float>(1 + (data[0] % 16));
  const auto svg = std::as_bytes(data.subspan(1));

  const std::expected<Cursor, Error> cursor = Cursor::from_svg(svg, scale);
  if (cursor.has_value()) {
    const platform::extension::CursorImage* image = cursor->shape().image.get();
    LIBNGUI_FUZZ_CHECK(image != nullptr);
    LIBNGUI_FUZZ_CHECK(
        image->width >= 1 && image->height >= 1 &&
        image->width <= static_cast<std::int32_t>(Cursor::svg_max_size) &&
        image->height <= static_cast<std::int32_t>(Cursor::svg_max_size));
    LIBNGUI_FUZZ_CHECK(image->rgba.size() ==
                       static_cast<std::size_t>(image->width) *
                           static_cast<std::size_t>(image->height) * 4);
    LIBNGUI_FUZZ_CHECK(image->hotspot.x >= 0 && image->hotspot.y >= 0 &&
                       image->hotspot.x < static_cast<float>(image->width) &&
                       image->hotspot.y < static_cast<float>(image->height) &&
                       image->hotspot.x == std::floor(image->hotspot.x) &&
                       image->hotspot.y == std::floor(image->hotspot.y));
  } else {
    LIBNGUI_FUZZ_CHECK(cursor.error().code == ErrorCode::invalid_argument ||
                       cursor.error().code == ErrorCode::bad_data);
  }

  const auto side = static_cast<float>(1 + (data[0] % 64));
  const auto center =
      renderer.circle_center(svg, Cursor::svg_hotspot_id, {side, side});
  if (center.has_value()) {
    if (center->has_value()) {
      LIBNGUI_FUZZ_CHECK(std::isfinite((*center)->x) &&
                         std::isfinite((*center)->y));
    }
  } else {
    LIBNGUI_FUZZ_CHECK(center.error().code == ErrorCode::bad_data);
  }
}
