/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Icon, a vector icon of a size in logical pixels, drawn for the
/// scale of the window it is in.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>

#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <string_view>

namespace ngui {
class MimeType;
}

namespace ngui::gfx {

class Bitmap;
class Canvas;

/// A vector icon and the size it has on the screen, in logical pixels
/// (NewGUI). A Bitmap has a fixed number of pixels, so on a window of scale 2
/// it is enlarged; an Icon gives a bitmap for each scale, drawn once by
/// VectorIconRenderer::get_default() and kept. Control::set_icon() and
/// widgets::BitmapField take one beside a bitmap; widgets::StringItem and
/// widgets::StringField show one before their text.
///
/// Copies share what they have drawn; two icons made from the same name do
/// not. For many rows with few icons, make each icon once and give the rows
/// copies. Thread-safe.
class LIBNGUI_EXPORT Icon {
 public:
  /// The system icon \a name (IconUtils::get_system_icon()) at \a size.
  /// \param name The icon's name, without ".svg", e.g. "Folder_generic".
  /// \param size Its size, in logical pixels.
  /// \return The icon. Whether there is one of that name shows bitmap().
  [[nodiscard]] static Icon system(std::string_view name, Size size);
  /// The icon of the file type \a type at \a size, as
  /// IconUtils::get_type_icon() finds it: the type's own
  /// (MimeType::icon_name()), else its supertype's.
  /// \param type The MIME type, such as MimeType::guess_mime_type() of a file's
  /// name.
  /// \param size Its size, in logical pixels.
  /// \return The icon; one without a bitmap() if neither has an icon that is
  /// built in or in the icon directory (IconUtils::system_icon_data()).
  [[nodiscard]] static Icon of_type(const MimeType& type, Size size);
  /// The icon \a svg at \a size.
  /// \param svg The icon's bytes, such as an SVG document; copied.
  /// \param size Its size, in logical pixels.
  /// \return The icon. Whether it can be read shows bitmap().
  [[nodiscard]] static Icon from_svg(std::span<const std::byte> svg, Size size);

  /// Its size on the screen.
  /// \return The size, in logical pixels.
  [[nodiscard]] Size size() const;
  /// The icon in the pixels of \a scale: size() times \a scale, rounded up,
  /// in ColorSpace::rgba32. Its Bitmap::logical_size() is size().
  /// \param scale Device pixels per logical pixel (look::DrawContext::scale);
  /// one that is not positive and finite counts as 1.
  /// \return The bitmap, valid while a copy of this icon is there; the errors
  /// of IconUtils::get_system_icon() or IconUtils::get_vector_icon(), as
  /// ErrorCode::not_found for an unknown name and ErrorCode::not_supported
  /// without a renderer.
  [[nodiscard]] std::expected<const Bitmap*, Error> bitmap(float scale) const;
  /// Draws it with its top left at \a where; nothing if bitmap() has none.
  /// \param canvas The canvas to draw on.
  /// \param where Its top left, in the canvas's coordinates.
  /// \param scale The scale of the drawing, as bitmap() takes it.
  /// \param alpha Its opacity, from 0 to 1.
  void draw(Canvas& canvas, Point where, float scale, float alpha = 1.0F) const;

 private:
  struct State;
  explicit Icon(std::shared_ptr<State> state);

  std::shared_ptr<State> state_;
};

}  // namespace ngui::gfx
