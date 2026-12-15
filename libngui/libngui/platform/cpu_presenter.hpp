/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The core of the CPU presenter: copies a CPU surface's pixels into a
/// window's PixelTarget.

#include <cstddef>
#include <cstdint>
#include <span>

#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>

namespace ngui::platform {

/// Writable pixels of a window, e.g. the window surface of SDL.
struct PixelTarget {
  std::int32_t width = 0;   ///< Width in device pixels.
  std::int32_t height = 0;  ///< Height in device pixels.
  std::size_t stride = 0;   ///< Bytes per row.
  /// Byte order; the alpha byte is written as it is.
  gfx::extension::PixelFormat format =
      gfx::extension::PixelFormat::bgra8_premul;
  std::span<std::byte> bytes;  ///< The pixels.
};

/// The core of the CPU presenter (specification 12): copies the \a regions of
/// \a source, device pixels clipped to both images, to \a target, swapping red
/// and blue if the byte orders differ. Returns the number of pixels copied; 0
/// if a buffer is smaller than its size and stride say.
/// \param source The CPU surface to read from.
/// \param target The window pixels to write to.
/// \param regions The areas to copy, in device pixels; each is clipped to both
/// images. An empty span copies nothing.
/// \return The number of pixels copied, summed over \a regions (overlapping
/// regions count twice); 0 if a buffer is smaller than its size and stride say.
LIBNGUI_EXPORT
std::int64_t copy_pixels(const gfx::extension::CpuPixels& source,
                         const PixelTarget& target,
                         std::span<const gfx::IntRect> regions);

}  // namespace ngui::platform
