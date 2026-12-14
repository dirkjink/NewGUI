/*
 * Copyright 2003-2012, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Haiku's BLocaleRoster (headers/os/locale/LocaleRoster.h, commit
// b1d497bb69): the preferred languages and the application's catalog; see
// LocaleRoster.h for the differences.

#include <libngui/locale/locale_roster.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/locale/private/languages.hpp>
#include <libngui/private/utf8_path.hpp>

namespace ngui::locale {

LocaleRoster* LocaleRoster::get_default() {
  // never destroyed: LIBNGUI_TRANSLATE() may be used until the end
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  static auto* const roster = new LocaleRoster();
  return roster;
}

std::vector<std::string> LocaleRoster::preferred_languages() const {
  {
    const std::scoped_lock lock(lock_);
    if (languages_.has_value()) {
      return *languages_;
    }
  }
  return details::system_languages();
}

void
// The public API's signature.
// NOLINTNEXTLINE(performance-unnecessary-value-param)
LocaleRoster::set_preferred_languages(std::vector<std::string> languages) {
  const std::scoped_lock lock(lock_);
  if (languages.empty()) {
    languages_.reset();
  } else {
    languages_ = details::with_fallbacks(languages);
  }
}

std::shared_ptr<const Catalog> LocaleRoster::catalog() const {
  const std::scoped_lock lock(lock_);
  return catalog_;
}

void LocaleRoster::set_catalog(std::shared_ptr<const Catalog> catalog) {
  const std::scoped_lock lock(lock_);
  if (catalog_ != nullptr) {
    replaced_.push_back(std::move(catalog_));
  }
  catalog_ = std::move(catalog);
}

std::expected<void, Error> LocaleRoster::load_catalog(
    std::string_view domain, std::vector<std::string> directories) {
  if (directories.empty()) {
    directories = catalog_directories();
  }
  // a part the system cannot take is empty, and that file is not found
  const auto utf8_path = [](std::string_view text) {
    return ngui::details::path_from_utf8(text).value_or(
        std::filesystem::path());
  };
  for (const std::string& language : preferred_languages()) {
    if (language == "x-pseudo") {
      set_catalog(Catalog::pseudo());
      return {};
    }
    for (const std::string& directory : directories) {
      const std::filesystem::path file =
          utf8_path(directory) / utf8_path(language) / "LC_MESSAGES" /
          (utf8_path(domain).native() + utf8_path(".mo").native());
      std::error_code error;
      if (!std::filesystem::is_regular_file(file, error)) {
        continue;
      }
      const std::u8string path = file.u8string();
      if (auto catalog = Catalog::load(std::string(path.begin(), path.end()))) {
        set_catalog(std::move(*catalog));
        return {};
      }
    }
    // the texts are English
    if (language == "en" || language.starts_with("en_")) {
      set_catalog(nullptr);
      return {};
    }
  }
  set_catalog(nullptr);
  return failure(ErrorCode::not_found,
                 "no catalog for the preferred languages");
}

std::vector<std::string> LocaleRoster::catalog_directories() {
  const std::string executable = details::executable_directory();
  if (executable.empty()) {
    return {};
  }
  const std::optional<std::filesystem::path> utf8 =
      ngui::details::path_from_utf8(executable);
  if (!utf8.has_value()) {
    return {};
  }
  const std::filesystem::path& directory = *utf8;
  std::vector<std::string> directories;
  for (const std::filesystem::path& path :
       {directory / "locale",
        (directory / ".." / "share" / "locale").lexically_normal()}) {
    const std::u8string text = path.u8string();
    directories.emplace_back(text.begin(), text.end());
  }
  return directories;
}

const char* details::translate(const char* string, const char* context) {
  const std::shared_ptr<const Catalog> catalog =
      LocaleRoster::get_default()->catalog();
  return catalog != nullptr ? catalog->get_string(string, context) : string;
}

const char* details::translate_plural(const char* singular, const char* plural,
                                      std::uint64_t count,
                                      const char* context) {
  const std::shared_ptr<const Catalog> catalog =
      LocaleRoster::get_default()->catalog();
  if (catalog == nullptr) {
    return count == 1 ? singular : plural;
  }
  return catalog->get_plural_string(singular, plural, count, context);
}

}  // namespace ngui::locale
