/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The pictures of a window (specification 19): snapshots rendered anew, the
// frame shown last, and what it records for an export or a print job. A
// friend of Window, so that these steps live outside window.hpp, which most
// of the library includes; window_surface.cpp defines them. On the window's
// thread.

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <expected>

namespace ngui::details {

struct WindowPictures {
  /// \a window, or \a view and its children, rendered anew into an offscreen
  /// CPU surface (specification 19.1, level a).
  [[nodiscard]] static std::expected<gfx::Bitmap, Error> snapshot(
      Window& window, const SnapshotOptions& options, View* view);
  /// The frame \a window showed last (specification 19.1, level b).
  [[nodiscard]] static std::expected<gfx::Bitmap, Error> shown_frame(
      Window& window);
  /// \a window, or \a view and its children, recorded for an export
  /// (specification 19): with the capabilities of the options' backend.
  [[nodiscard]] static std::expected<gfx::DisplayListRef, Error>
  record_for_export(Window& window, const SnapshotOptions& options, View* view);
  /// \a view and its children (\a window's views if nullptr) recorded for a
  /// print job: drawn anew while View::is_printing() is true, and anew for
  /// the screen afterwards.
  [[nodiscard]] static std::expected<gfx::DisplayListRef, Error>
  record_for_print(Window& window, const SnapshotOptions& options, View* view);

 private:
  // \a window, or \a view and its children, recorded anew over the area of
  // \a options with \a caps at \a scale, after pending layout and drawing
  // (S1); on the panel background if \a background.
  [[nodiscard]] static std::expected<gfx::DisplayListRef, Error> record(
      Window& window, const SnapshotOptions& options, View* view,
      const gfx::extension::Caps& caps, float scale, bool background);
};

}  // namespace ngui::details
