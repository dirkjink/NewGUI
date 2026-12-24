/*
 * Copyright 2002-2006, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Haiku's BMimeType (src/kits/storage/MimeType.cpp, commit b1d497bb69): the
// validity of a type, its supertype and equality as there; the database is
// Haiku's src/data/mime_db as a table (details::mime_table). The class block
// of MimeType says the differences.

#include <libngui/mime_type.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/private/foundation/mime_table.hpp>

#include <cstddef>
#include <expected>
#include <vector>

namespace ngui {

namespace {

// B_MIME_TYPE_LENGTH: B_ATTR_NAME_LENGTH (255) - 15
constexpr std::size_t mime_type_length = 240;

// Haiku's isValidMimeChar(): no white space, controls or separators
bool is_valid_mime_char(char c) {
  const auto value = static_cast<unsigned char>(c);
  if (value <= 32 || value >= 127) {
    return false;
  }
  return std::string_view("/<>@,;:\"()[]?=\\").find(c) ==
         std::string_view::npos;
}

char lower(char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool equals_ignoring_case(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); i++) {
    if (lower(a[i]) != lower(b[i])) {
      return false;
    }
  }
  return true;
}

const details::MimeTableEntry* find(std::string_view type) {
  for (const details::MimeTableEntry& entry : details::mime_table) {
    if (equals_ignoring_case(entry.type, type)) {
      return &entry;
    }
  }
  return nullptr;
}

// The words of \a text, separated by spaces.
template <typename Each>
void for_each_word(std::string_view text, Each each) {
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find(' ', start);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    if (end > start) {
      each(text.substr(start, end - start));
    }
    start = end + 1;
  }
}

}  // namespace

MimeType::MimeType(std::string_view type) { (void)set_to(type); }

std::expected<void, Error> MimeType::set_to(std::string_view type) {
  if (!is_valid(type)) {
    type_.clear();
    invalid_ = true;
    return failure(ErrorCode::invalid_argument, "not a valid MIME type");
  }
  type_ = type;
  invalid_ = false;
  return {};
}

void MimeType::unset() {
  type_.clear();
  invalid_ = false;
}

std::expected<void, Error> MimeType::init_check() const {
  if (type_.empty()) {
    return failure(ErrorCode::invalid_argument,
                   invalid_ ? "not a valid MIME type" : "no MIME type");
  }
  return {};
}

const std::string& MimeType::type() const { return type_; }

bool MimeType::is_valid() const { return !type_.empty(); }

bool MimeType::is_supertype_only() const {
  return !type_.empty() && type_.find('/') == std::string::npos;
}

std::expected<MimeType, Error> MimeType::get_supertype() const {
  const std::size_t slash = type_.find('/');
  if (type_.empty() || slash == std::string::npos) {
    return failure(ErrorCode::invalid_argument, "no supertype");
  }
  return MimeType(std::string_view(type_).substr(0, slash));
}

bool MimeType::contains(const MimeType& type) const {
  if (*this == type) {
    return true;
  }
  const auto super = type.get_supertype();
  return super.has_value() && *this == *super;
}

bool MimeType::is_installed() const {
  return !type_.empty() && find(type_) != nullptr;
}

std::string MimeType::short_description() const {
  const details::MimeTableEntry* entry = type_.empty() ? nullptr : find(type_);
  return entry != nullptr ? std::string(entry->short_description)
                          : std::string();
}

std::vector<std::string> MimeType::file_extensions() const {
  std::vector<std::string> extensions;
  const details::MimeTableEntry* entry = type_.empty() ? nullptr : find(type_);
  if (entry != nullptr) {
    for_each_word(entry->extensions, [&extensions](std::string_view word) {
      extensions.emplace_back(word);
    });
  }
  return extensions;
}

std::string_view MimeType::icon_name() const {
  const details::MimeTableEntry* entry = type_.empty() ? nullptr : find(type_);
  return entry != nullptr ? std::string_view(entry->icon) : std::string_view();
}

std::expected<void, Error> MimeType::get_icon(gfx::Bitmap& icon) const {
  const std::string_view name = icon_name();
  if (name.empty()) {
    return failure(ErrorCode::not_found, "the type has no icon");
  }
  return gfx::IconUtils::get_system_icon(name, icon);
}

bool MimeType::is_valid(std::string_view type) {
  if (type.empty() || type.size() >= mime_type_length) {
    return false;
  }
  bool found_slash = false;
  for (std::size_t i = 0; i < type.size(); i++) {
    if (type[i] == '/') {
      if (found_slash || i == 0 || i == type.size() - 1) {
        return false;
      }
      found_slash = true;
    } else if (!is_valid_mime_char(type[i])) {
      return false;
    }
  }
  return true;
}

MimeType MimeType::guess_mime_type(std::string_view filename) {
  // the extension: after the last dot of the last part of the path
  const std::size_t slash = filename.find_last_of("/\\");
  const std::string_view name =
      slash == std::string_view::npos ? filename : filename.substr(slash + 1);
  const std::size_t dot = name.rfind('.');
  if (dot != std::string_view::npos && dot + 1 < name.size()) {
    const std::string_view extension = name.substr(dot + 1);
    for (const details::MimeTableEntry& entry : details::mime_table) {
      bool found = false;
      for_each_word(entry.extensions, [&](std::string_view word) {
        found = found || equals_ignoring_case(word, extension);
      });
      if (found) {
        return MimeType(entry.type);
      }
    }
  }
  return MimeType(file_mime_type);
}

bool MimeType::operator==(const MimeType& other) const {
  return equals_ignoring_case(type_, other.type_);
}

bool MimeType::operator==(std::string_view type) const {
  return *this == MimeType(type);
}

}  // namespace ngui
