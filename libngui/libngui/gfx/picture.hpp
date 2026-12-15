/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Picture: a recorded drawing that can be drawn again.

#include <libngui/export.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

namespace ngui::gfx {

class Bitmap;

/// A recorded drawing that can be drawn again (Haiku's BPicture), for instance
/// one of the pictures of a PictureButton. In NewGUI it is a gfx::DisplayList:
/// recorded with a gfx::Canvas (vectors, text, images) or made from a Bitmap. A
/// picture is a value: copies share the same immutable recording.
///
/// Differences to Haiku: there is no BView::BeginPicture() and EndPicture()
/// (views draw only in draw(), through a Canvas): a picture is recorded on a
/// Canvas of its own or made from a bitmap. The images it draws live as long as
/// the picture (a DisplayList holds a reference to each), also when their
/// bitmaps change or are gone. No Play() with callbacks, no archiving and
/// flattening (gfx::DisplayList::serialize() writes the recording without the
/// pixels of its images).
class LIBNGUI_EXPORT Picture {
 public:
  /// An empty picture: it draws nothing.
  Picture();
  /// The drawing of \a recording (gfx::Canvas::finish()); empty for nullptr.
  /// \param recording The recording, shared with the caller; nullptr for an
  /// empty picture.
  explicit Picture(gfx::DisplayListRef recording);
  /// \a bitmap at 0, 0, one pixel per unit; empty for an invalid bitmap.
  /// \param bitmap The bitmap to draw; an invalid one gives an empty picture.
  explicit Picture(const Bitmap& bitmap);

  /// It has a drawing.
  /// \return true if it has a recording, false for an empty picture.
  [[nodiscard]] bool is_valid() const;
  /// The recording, nullptr for an empty picture.
  /// \return The shared recording; nullptr for an empty picture.
  [[nodiscard]] const gfx::DisplayListRef& display_list() const;
  /// The bounds it was recorded in; empty for an empty picture.
  /// \return The recording's bounds, in the picture's coordinates; an empty
  /// rectangle for an empty picture.
  [[nodiscard]] gfx::Rect bounds() const;

  /// Draws it with its origin at \a where (Haiku's BView::DrawPicture()).
  /// \param canvas The canvas to draw on.
  /// \param where Where its origin goes, in the canvas's coordinates.
  void draw(gfx::Canvas& canvas, gfx::Point where = {0, 0}) const;

 private:
  gfx::DisplayListRef recording_;
};

}  // namespace ngui::gfx
