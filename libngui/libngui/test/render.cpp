/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/render.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/test/image.hpp>

#include <cmath>
#include <expected>
#include <optional>

namespace ngui::test {

std::expected<Image, Error> render_to_image(gfx::extension::Backend& backend,
                                            const gfx::DisplayList& list,
                                            float scale,
                                            const gfx::Color& clear) {
  const gfx::Rect bounds = list.bounds();
  if (!(scale > 0) || bounds.width() <= 0 || bounds.height() <= 0) {
    return failure(ErrorCode::invalid_argument, "empty bounds or scale");
  }
  const gfx::Size device = {std::round(bounds.width() * scale),
                            std::round(bounds.height() * scale)};
  const gfx::extension::SurfaceRef surface =
      backend.create_offscreen_surface(device, scale);
  if (surface == nullptr) {
    return failure(ErrorCode::not_supported, "no offscreen surface");
  }
  backend.begin_frame(*surface, clear);
  backend.render(list, {-bounds.x0, -bounds.y0});
  backend.end_frame(*surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface->pixels();
  if (!pixels.has_value()) {
    return failure(ErrorCode::not_supported, "the surface has no CPU pixels");
  }
  Image image = Image::from_cpu_pixels(*pixels);
  if (image.is_empty()) {
    return failure(ErrorCode::out_of_range, "surface too large");
  }
  return image;
}

}  // namespace ngui::test
