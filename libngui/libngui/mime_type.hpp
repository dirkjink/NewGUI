/*
 * Copyright 2002-2006, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief MimeType: a MIME type, with what the MIME database says of it.

#include <libngui/error.hpp>
#include <libngui/export.hpp>

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace ngui {

namespace gfx {
class Bitmap;
}

/// A MIME type, "supertype/subtype" or a supertype alone (Haiku's MimeType),
/// with what Haiku's MIME database says of it: a short description, the file
/// extensions, the icon.
///
/// The database is Haiku's own (src/data/mime_db), built into the library (177
/// types); the icons are Haiku's, from the icon directory
/// (IconUtils::set_system_icon_directory()).
///
/// Differences to Haiku: the database is fixed, there is no registrar: nothing
/// is installed, deleted, set or watched, and there are no preferred or
/// supporting applications, attribute infos or sniffer rules. A file's type is
/// guessed by its name only (guess_mime_type()), not by its content. Types are
/// compared without regard to case, as in Haiku.
class LIBNGUI_EXPORT MimeType {
 public:
  /// No type.
  MimeType() = default;
  /// \a type, if is_valid(type); else no type, and init_check() fails.
  /// \param type The type, "supertype/subtype" or a supertype alone; kept as
  /// given (case included).
  explicit MimeType(std::string_view type);

  /// \a type; invalid_argument and no type for an invalid one.
  /// \param type The new type, "supertype/subtype" or a supertype alone; kept
  /// as given (case included).
  /// \return Nothing on success; ErrorCode::invalid_argument if
  /// is_valid(\a type) is false, which leaves no type.
  [[nodiscard]] std::expected<void, Error> set_to(std::string_view type);
  /// No type.
  void unset();
  /// invalid_argument without a type (Haiku: B_NO_INIT, B_BAD_VALUE after an
  /// invalid one).
  /// \return Nothing if it holds a type; ErrorCode::invalid_argument without
  /// one, whether never set, unset() or set to an invalid type.
  [[nodiscard]] std::expected<void, Error> init_check() const;

  /// The type as given, empty for none.
  /// \return The type as given, case included; empty for none.
  [[nodiscard]] const std::string& type() const;
  /// Whether it holds a type.
  /// \return true if it holds a type, false if not.
  [[nodiscard]] bool is_valid() const;
  /// Whether the type has no "/" ("image").
  /// \return true if it holds a type without "/"; false for "supertype/subtype"
  /// or no type.
  [[nodiscard]] bool is_supertype_only() const;
  /// "image" for "image/png"; invalid_argument for a supertype or no type.
  /// \return The part before the "/"; ErrorCode::invalid_argument for a
  /// supertype alone or no type.
  [[nodiscard]] std::expected<MimeType, Error> get_supertype() const;
  /// Whether \a type is this one or this one is its supertype.
  /// \param type The type to test.
  /// \return true if \a type equals this one (without regard to case) or its
  /// supertype is this one; false otherwise.
  [[nodiscard]] bool contains(const MimeType& type) const;

  /// Whether the database knows the type.
  /// \return true if the built-in database has the type; false for an unknown
  /// type or none.
  [[nodiscard]] bool is_installed() const;
  /// META:S:DESC ("PNG image"), empty if none.
  /// \return The database's description, e.g. "PNG image"; empty for a type the
  /// database does not know, or no type.
  [[nodiscard]] std::string short_description() const;
  /// The extensions without the dot ("png").
  /// \return The extensions in the database's order, e.g. {"png"}; empty for a
  /// type the database does not know, or no type.
  [[nodiscard]] std::vector<std::string> file_extensions() const;
  /// NewGUI: the name of the type's own icon among the system icons, for
  /// gfx::Icon::system(); gfx::Icon::of_type() falls back as Tracker does.
  /// \return The name, without ".svg", valid for the lifetime of the process;
  /// empty for a type without an icon in the database, or no type.
  [[nodiscard]] std::string_view icon_name() const;
  /// Draws the type's own icon into all of \a icon
  /// (IconUtils::get_vector_icon()); not_found for a type without one.
  /// IconUtils::get_type_icon() falls back as Tracker does.
  /// \param icon The bitmap to draw into; its size sets the icon's size
  /// (NewGUI: a reference, Haiku takes a pointer).
  /// \return Nothing on success; ErrorCode::not_found for a type without an
  /// icon in the database (or no type), else the errors of
  /// IconUtils::get_system_icon().
  [[nodiscard]] std::expected<void, Error> get_icon(gfx::Bitmap& icon) const;

  /// Haiku's rules: 1 to 239 characters, printable ASCII without
  /// ()<>@,;:\\"[]?= and spaces, at most one "/", neither first nor last.
  /// \param type The text to check.
  /// \return true if \a type follows these rules, false otherwise (also for an
  /// empty one).
  [[nodiscard]] static bool is_valid(std::string_view type);
  /// The type the database gives the extension of \a filename (without regard
  /// to case), else application/octet-stream (B_FILE_MIME_TYPE). By the name
  /// only, the file need not exist.
  /// \param filename A file name or path; "/" and "\\" separate directories,
  /// the extension follows the last dot of the last part.
  /// \return The first type of the database with that extension;
  /// MimeType(file_mime_type) for a name without an extension or with an
  /// unknown one.
  [[nodiscard]] static MimeType guess_mime_type(std::string_view filename);

  /// Equal without regard to case; two without a type are equal.
  /// \param other The type to compare with.
  /// \return true if both types are equal without regard to case, or both hold
  /// no type.
  bool operator==(const MimeType& other) const;
  /// Equal to MimeType(\a type).
  /// \param type The type to compare with, as text; an invalid one counts as no
  /// type.
  /// \return true if this equals MimeType(\a type).
  bool operator==(std::string_view type) const;

 private:
  std::string type_;
  bool invalid_ = false;
};

/// B_FILE_MIME_TYPE: a file of no known type.
inline constexpr std::string_view file_mime_type = "application/octet-stream";
/// B_DIRECTORY_MIME_TYPE
inline constexpr std::string_view directory_mime_type =
    "application/x-vnd.Be-directory";
/// B_SYMLINK_MIME_TYPE
inline constexpr std::string_view symlink_mime_type =
    "application/x-vnd.Be-symlink";
/// B_APP_MIME_TYPE: an executable program.
inline constexpr std::string_view app_mime_type =
    "application/x-vnd.Be-elfexecutable";

}  // namespace ngui
