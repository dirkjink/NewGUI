/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's BBitmap as far as the ported looks use it: an icon with Bounds(),
// over an ImageHandle of ImageRegistry::Default() (specification 9).

#include <libngui/compat/private/rect.hpp>
#include <libngui/gfx/image_registry.hpp>

#include <optional>

namespace ngui::compat {

class Bitmap {
 public:
  explicit Bitmap(gfx::ImageHandle handle) : handle_(handle) {}

  [[nodiscard]] gfx::ImageHandle handle() const { return handle_; }

  // Inclusive, as in Haiku: BRect(0, 0, width - 1, height - 1).
  [[nodiscard]] Rect bounds() const {
    const std::optional<gfx::Size> size =
        gfx::ImageRegistry::get_default().pixel_size(handle_);
    if (!size.has_value()) {
      return {};
    }
    return {0, 0, size->w - 1, size->h - 1};
  }

 private:
  gfx::ImageHandle handle_;
};

}  // namespace ngui::compat
