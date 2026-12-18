/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>

LIBNGUI_FUZZ_TARGET(VectorIcon) {
  // What is tested: Arbitrary bytes as an SVG icon, drawn with the lunasvg
  // renderer by IconUtils::get_vector_icon() into a bitmap of 1 to 64 × 1
  // to 64 pixels in B_RGBA32 or another color space, as the first three
  // bytes say.
  // Success criteria: No crash, hang or sanitizer report. The result is
  // either drawn or bad_data (the bitmap is valid and a renderer is
  // installed). A drawn B_RGBA32 bitmap has no color where it is fully
  // transparent (alpha 0 means 0, 0, 0, as the renderer writes it).
  // Why it matters: Icons may come from files and resources of any
  // origin; lunasvg reads them in the application's process.
  //
  if (data.size() < 3) {
    return;
  }
  // installed for this input only: in the regression test other tests
  // follow
  static const ngui::svg::LunaSvgRenderer renderer;
  const struct Installed {
    Installed() { ngui::gfx::VectorIconRenderer::set_default(&renderer); }
    ~Installed() { ngui::gfx::VectorIconRenderer::set_default(nullptr); }
    Installed(const Installed&) = delete;
    Installed& operator=(const Installed&) = delete;
    Installed(Installed&&) = delete;
    Installed& operator=(Installed&&) = delete;
  } installed;
  const auto width = static_cast<float>(1 + (data[0] % 64));
  const auto height = static_cast<float>(1 + (data[1] % 64));
  // rgba32 mostly, every other color space sometimes
  const auto space =
      data[2] < 192 ? ngui::gfx::ColorSpace::rgba32
                    : static_cast<ngui::gfx::ColorSpace>(1 + (data[2] % 14));
  ngui::gfx::Bitmap bitmap({0, 0, width, height}, space);
  LIBNGUI_FUZZ_CHECK(bitmap.is_valid());

  const auto result = ngui::gfx::IconUtils::get_vector_icon(
      std::as_bytes(data.subspan(3)), bitmap);
  LIBNGUI_FUZZ_CHECK(result.has_value() ||
                     result.error().code == ngui::ErrorCode::bad_data);
  if (result.has_value() && space == ngui::gfx::ColorSpace::rgba32) {
    const std::span<const std::uint8_t> bits = bitmap.bits();
    for (std::size_t i = 0; i + 3 < bits.size(); i += 4) {
      if (bits[i + 3] == 0) {
        LIBNGUI_FUZZ_CHECK(bits[i] == 0 && bits[i + 1] == 0 &&
                           bits[i + 2] == 0);
      }
    }
  }
}
