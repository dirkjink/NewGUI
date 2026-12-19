/*
 * Copyright 2003-2012, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief LocaleRoster: the user's languages and the application's catalog.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/locale/catalog.hpp>

#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::locale {

/// The languages of the user and the catalog of the application (Haiku's
/// LocaleRoster): LIBNGUI_TRANSLATE() translates with Catalog().
///
/// preferred_languages() come from the environment: NGUI_LANGUAGE (a list
/// separated by ":", e.g. "x-pseudo" for pseudo-localization), then as gettext
/// does LANGUAGE (unless the locale is "C"), LC_ALL, LC_MESSAGES and LANG;
/// under Windows the user's display languages. Each in gettext's form ("de_DE",
/// from "de-DE.UTF-8") and followed by its language alone ("de").
///
/// Differences to Haiku: no BLocale, BCountry or formatting conventions here
/// (NumberFormat and DateFormat write as the user's locale does), no
/// catalogs of add-ons; an
/// application loads its catalog with load_catalog(), from gettext's layout
/// \<directory\>/\<language\>/LC_MESSAGES/\<domain\>.mo. A catalog that is
/// replaced stays alive until the roster goes, since the texts of
/// LIBNGUI_TRANSLATE() point into it. Thread-safe.
class LIBNGUI_EXPORT LocaleRoster {
 public:
  /// The roster of the process.
  /// \return The roster; never destroyed (NewGUI: a reference, as the
  /// registries and TextSystem::get_default() give theirs; a pointer that was
  /// never nullptr before, API consistency finding 69).
  [[nodiscard]] static LocaleRoster& get_default();

  /// The user's languages, the most preferred first (see the class), or those
  /// set.
  /// \return The language codes in gettext's form, each followed by its
  /// language alone; empty if the system names none.
  [[nodiscard]] std::vector<std::string> preferred_languages() const;
  /// Uses \a languages (in gettext's form or as BCP 47 tags) instead of the
  /// system's; empty for the system's again.
  /// \param languages The languages, the most preferred first; each gets its
  /// language alone added after it. Empty returns to the system's.
  void set_preferred_languages(std::vector<std::string> languages);

  /// The catalog of LIBNGUI_TRANSLATE(); nullptr: none, the texts stay as they
  /// are.
  /// \return The catalog, shared; nullptr if none is set.
  [[nodiscard]] std::shared_ptr<const Catalog> catalog() const;
  /// Makes \a catalog the one of LIBNGUI_TRANSLATE().
  /// \param catalog The new catalog, shared with the roster; nullptr for none.
  /// The one it replaces is kept alive.
  void set_catalog(std::shared_ptr<const Catalog> catalog);
  /// Makes the catalog of \a domain for the first
  /// preferred language that has one the catalog of
  /// LIBNGUI_TRANSLATE(): \<directory\>/\<language\>/LC_MESSAGES/
  /// \<domain\>.mo in \a directories (by default those of
  /// catalog_directories()). "x-pseudo" takes pseudo(); an
  /// English language before any catalog takes none (the
  /// texts are English). not_found, and no catalog, if
  /// none is there.
  /// \param domain The catalog's name, the file name without ".mo".
  /// \param directories The directories to search, in order; empty for
  /// catalog_directories() (NewGUI: std::filesystem::path, as every path of
  /// the toolkit; UTF-8 strings before, API consistency finding 69).
  /// \return Nothing if a catalog was set (or none is needed for English);
  /// ErrorCode::not_found if no preferred language has a catalog, and then the
  /// catalog is unset.
  [[nodiscard]] std::expected<void, Error> load_catalog(
      std::string_view domain,
      std::vector<std::filesystem::path> directories = {});

  /// Where load_catalog() looks by default: "locale" beside the executable and
  /// "../share/locale" from it.
  /// \return The two directories; empty if the executable's directory is
  /// unknown.
  [[nodiscard]] static std::vector<std::filesystem::path> catalog_directories();

 private:
  LocaleRoster() = default;

  mutable std::mutex lock_;
  std::optional<std::vector<std::string>> languages_;
  std::shared_ptr<const Catalog> catalog_;
  std::vector<std::shared_ptr<const Catalog>> replaced_;
};

}  // namespace ngui::locale
