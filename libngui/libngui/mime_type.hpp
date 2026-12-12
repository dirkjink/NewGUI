/*
 * Copyright 2002-2006, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>

namespace ngui {

namespace gfx {
class Bitmap;
}

/*! A MIME type, "supertype/subtype" or a supertype alone (Haiku's
    MimeType), with what Haiku's MIME database says of it: a short
    description, the file extensions, the icon.

    The database is Haiku's own (src/data/mime_db), built into the library
    (177 types); the icons are Haiku's, from the icon directory
    (IconUtils::set_system_icon_directory()).

    Differences to Haiku: the database is fixed, there is no registrar:
    nothing is installed, deleted, set or watched, and there are no preferred
    or supporting applications, attribute infos or sniffer rules. A file's
    type is guessed by its name only (guess_mime_type()), not by its content.
    Types are compared without regard to case, as in Haiku.
*/
class LIBNGUI_EXPORT MimeType {
 public:
  MimeType() = default;
  /*!< No type. */
  explicit MimeType(std::string_view type);
  /*!< \a type, if is_valid(type); else no type, and
       init_check() fails. */

  std::expected<void, Error> set_to(std::string_view type);
  /*!< \a type; invalid_argument and no type for an invalid
       one. */
  void unset();
  /*!< No type. */
  std::expected<void, Error> init_check() const;
  /*!< invalid_argument without a type (Haiku: B_NO_INIT,
       B_BAD_VALUE after an invalid one). */

  const std::string& type() const;
  /*!< The type as given, empty for none. */
  bool is_valid() const;
  /*!< Whether it holds a type. */
  bool is_supertype_only() const;
  /*!< Whether the type has no "/" ("image"). */
  std::expected<MimeType, Error> get_supertype() const;
  /*!< "image" for "image/png"; invalid_argument for a
       supertype or no type. */
  bool contains(const MimeType& type) const;
  /*!< Whether \a type is this one or this one is its
       supertype. */

  bool is_installed() const;
  /*!< Whether the database knows the type. */
  std::string short_description() const;
  /*!< META:S:DESC ("PNG image"), empty if none. */
  std::vector<std::string> file_extensions() const;
  /*!< The extensions without the dot ("png"). */
  std::expected<void, Error> get_icon(gfx::Bitmap* icon) const;
  /*!< Draws the type's own icon into all of \a icon
       (IconUtils::get_vector_icon()); not_found for a type
       without one. IconUtils::get_type_icon() falls back
       as Tracker does. */

  static bool is_valid(std::string_view type);
  /*!< Haiku's rules: 1 to 239 characters, printable
       ASCII without ()<>@,;:\\"[]?= and spaces, at most
       one "/", neither first nor last. */
  static MimeType guess_mime_type(std::string_view filename);
  /*!< The type the database gives the extension of
       \a filename (without regard to case), else
       application/octet-stream (B_FILE_MIME_TYPE). By the
       name only, the file need not exist. */

  bool operator==(const MimeType& other) const;
  /*!< Equal without regard to case; two without a type
       are equal. */
  bool operator==(std::string_view type) const;
  /*!< Equal to MimeType(\a type). */

 private:
  std::string type_;
  bool invalid_ = false;
};

inline constexpr std::string_view file_mime_type = "application/octet-stream";
/*!< B_FILE_MIME_TYPE: a file of no known type. */
inline constexpr std::string_view directory_mime_type =
    "application/x-vnd.Be-directory";
/*!< B_DIRECTORY_MIME_TYPE */
inline constexpr std::string_view symlink_mime_type =
    "application/x-vnd.Be-symlink";
/*!< B_SYMLINK_MIME_TYPE */
inline constexpr std::string_view app_mime_type =
    "application/x-vnd.Be-elfexecutable";
/*!< B_APP_MIME_TYPE: an executable program. */

}  // namespace ngui
