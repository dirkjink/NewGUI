/*
 * Copyright 2006-2008, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief VectorIconRenderer, which turns vector icons into pixels, and
/// IconUtils with the system, type and file icons.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>

namespace ngui {
class MimeType;
}  // namespace ngui

namespace ngui::gfx {

class Bitmap;

/// Turns a vector icon into pixels: the interface of the icon renderer
/// (NewGUI). ngui_svg brings one for SVG (svg::LunaSvgRenderer); an application
/// installs it with set_default(), like the text system.
class LIBNGUI_EXPORT VectorIconRenderer {
 public:
  /// Default.
  VectorIconRenderer() = default;
  virtual ~VectorIconRenderer() = default;
  VectorIconRenderer(const VectorIconRenderer&) = delete;
  VectorIconRenderer& operator=(const VectorIconRenderer&) = delete;
  VectorIconRenderer(VectorIconRenderer&&) = delete;
  VectorIconRenderer& operator=(VectorIconRenderer&&) = delete;

  /// Draws \a icon into all of \a result, a valid ColorSpace::rgba32 bitmap:
  /// scaled evenly to fit, centered, transparent around it. bad_data for an
  /// icon it cannot read. Thread-safe.
  /// \param icon The icon's bytes, such as an SVG document.
  /// \param result The bitmap to draw into; its size sets the icon's size.
  /// \return Nothing on success; ErrorCode::bad_data for an icon the renderer
  /// cannot read.
  [[nodiscard]] virtual std::expected<void, Error> render(
      std::span<const std::byte> icon, Bitmap& result) const = 0;
  /// The size \a icon is meant to be drawn at, in pixels (an SVG's width and
  /// height). not_supported by default, bad_data for an icon the renderer
  /// cannot read. Thread-safe.
  /// \param icon The icon's bytes, such as an SVG document.
  /// \return The size in pixels; ErrorCode::not_supported if the renderer
  /// tells no sizes, ErrorCode::bad_data for an icon it cannot read.
  [[nodiscard]] virtual std::expected<gfx::Size, Error> intrinsic_size(
      std::span<const std::byte> icon) const;
  /// Where the center of the circle with the id \a id lies when render() draws
  /// \a icon into a bitmap of \a size, in that bitmap's pixels, with every
  /// transform on the way; nullopt if \a icon has no element \a id. A circle of
  /// radius 0, or one with a radius and no fill or stroke, draws nothing, so it
  /// can mark a point, such as a cursor's hot spot (Cursor::from_svg()).
  /// not_supported by default, bad_data for an icon the renderer cannot read
  /// or a center it cannot tell, such as that of a clipped circle or of an
  /// ellipse. Thread-safe.
  /// \param icon The icon's bytes, such as an SVG document.
  /// \param id The id of the circle element.
  /// \param size The size of the bitmap render() would draw into, in pixels.
  /// \return The center in the bitmap's pixels; std::nullopt if \a icon has
  /// no element \a id; ErrorCode::not_supported by default,
  /// ErrorCode::bad_data as above.
  [[nodiscard]] virtual std::expected<std::optional<gfx::Point>, Error>
  circle_center(std::span<const std::byte> icon, std::string_view id,
                gfx::Size size) const;

  /// The renderer of the process, nullptr if none was set.
  /// \return The default renderer, not owned; nullptr if none was set.
  [[nodiscard]] static const VectorIconRenderer* get_default();
  /// Replaces the default; nullptr removes it. The object must outlive its use.
  /// \param renderer The new default, or nullptr; not owned.
  static void set_default(const VectorIconRenderer* renderer);
};

/// Icons as bitmaps (Haiku's BIconUtils): vector icons drawn at the size of a
/// bitmap, and the system's icons by name.
///
/// Differences to Haiku: icons are SVG, not HVIF, drawn by
/// VectorIconRenderer::get_default(); there are no icon attributes of files, no
/// CMAP8 and no archived bitmaps. The system icons are Haiku's, converted to
/// SVG (data/icons/haiku/svg/): those NewGUI shows itself are built into the
/// library, the others are read from the icon directory
/// (set_system_icon_directory()), where an application installs the contents of
/// data/icons/haiku/svg/. An installed NewGUI brings them as the install
/// component libngui_icons; find_package(libngui) then sets LIBNGUI_ICON_DIR to
/// their directory.
class LIBNGUI_EXPORT IconUtils {
 public:
  /// Draws the vector icon \a icon into all of \a result, any color space
  /// (drawn in rgba32 and converted). invalid_argument for an invalid bitmap,
  /// not_supported without a renderer, bad_data for an icon that cannot be
  /// read. NewGUI: the bitmap is a reference, as for
  /// VectorIconRenderer::render() (Haiku: a pointer).
  /// \param icon The icon's bytes, such as an SVG document.
  /// \param result The bitmap to draw into; its size sets the icon's size.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a result is
  /// invalid, ErrorCode::not_supported without a renderer,
  /// ErrorCode::bad_data for an icon that cannot be read,
  /// ErrorCode::out_of_memory if the temporary rgba32 bitmap cannot be made.
  [[nodiscard]] static std::expected<void, Error> get_vector_icon(
      std::span<const std::byte> icon, Bitmap& result);
  /// Draws the system icon \a name, the name of Haiku's icon file without
  /// ".svg" ("Alert_Warning", "Folder_generic", "flags/DE Germany"), into
  /// \a result; not_found for an icon neither built in nor in the icon
  /// directory. Built in: Alert_Info, Alert_Idea, Alert_Warning, Alert_Stop
  /// (Alert), Notify_Notice, Notify_Achtung, Notify_Danger (Notification).
  /// \param name The icon's name, without ".svg".
  /// \param result The bitmap to draw into; its size sets the icon's size.
  /// \return Nothing on success; ErrorCode::not_found for an unknown \a name,
  /// else the errors of get_vector_icon().
  [[nodiscard]] static std::expected<void, Error> get_system_icon(
      std::string_view name, Bitmap& result);
  /// NewGUI: the icon of \a type as Tracker finds it
  /// (BNodeInfo::GetTrackerIcon()): the type's own (MimeType::get_icon()), else
  /// its supertype's; application/octet-stream so gets the generic file icon.
  /// not_found if neither has one; an icon that is there but cannot be drawn
  /// gives its error (NewGUI: as get_system_icon(); every failure was
  /// not_found before, API consistency finding 63).
  /// \param type The MIME type whose icon to draw.
  /// \param result The bitmap to draw into; its size sets the icon's size.
  /// \return Nothing on success; ErrorCode::not_found if neither the type nor
  /// its supertype has an icon, else the errors of get_vector_icon().
  [[nodiscard]] static std::expected<void, Error> get_type_icon(
      const MimeType& type, Bitmap& result);
  /// NewGUI: the icon of the file \a path (UTF-8) as Tracker shows it: a
  /// folder's, a volume's for the root of a file system, the target's for a
  /// link (the link's own if it leads nowhere); a file's by the type of its
  /// name (MimeType::guess_mime_type(), then get_type_icon()), a program's for
  /// a file of no known type that can be run (the owner may run it; on Windows
  /// .exe, .com, .bat, .cmd). not_found for a path that does not exist.
  /// \param path The file's path (NewGUI: UTF-8 text before, a path as the
  /// file functions take it; API consistency finding 69).
  /// \param result The bitmap to draw into; its size sets the icon's size.
  /// \return Nothing on success; ErrorCode::not_found for a path that does not
  /// exist, else the errors of get_type_icon().
  [[nodiscard]] static std::expected<void, Error> get_file_icon(
      const std::filesystem::path& path, Bitmap& result);
  /// NewGUI: the SVG of the system icon \a name, empty for an unknown one. An
  /// icon from the directory is read once and kept for the process; a name with
  /// "..", ".", an empty part, a backslash or colon is none.
  /// \param name The icon's name, without ".svg".
  /// \return The SVG bytes, valid for the lifetime of the process; empty for
  /// an unknown or invalid \a name.
  [[nodiscard]] static std::span<const std::byte> system_icon_data(
      std::string_view name);
  /// NewGUI: the directory of the system icons that are not built in, a copy of
  /// data/icons/haiku/svg/; overrides NGUI_ICON_DIR, an empty path returns to
  /// it.
  /// \param directory The icon directory; empty to use NGUI_ICON_DIR again.
  static void set_system_icon_directory(const std::filesystem::path& directory);
  /// NewGUI: the directory set_system_icon_directory() set, else the
  /// environment variable NGUI_ICON_DIR, else none (empty).
  /// \return The icon directory; empty if there is none.
  [[nodiscard]] static std::filesystem::path system_icon_directory();
};

}  // namespace ngui::gfx
