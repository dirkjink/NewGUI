/*
 * Copyright 2003-2017, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Catalog: the translations of an application, from a gettext catalog.

#include <libngui/error.hpp>
#include <libngui/export.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

namespace ngui::locale {

/// The translations of an application (Haiku's BCatalog), from a
/// gettext catalog (.mo file): get_string() gives the translation of a text in
/// a context, get_plural_string() the form of a plural message for a count, by
/// the catalog's rule ("Plural-Forms" in its header). Texts the catalog does
/// not have come back as they are.
///
/// Differences to Haiku: the catalogs are gettext's (xgettext, msgfmt, Poedit),
/// not Haiku's catkeys; a context is gettext's msgctxt, and a text without a
/// translation in its context is looked up without one, so that catalogs made
/// by xgettext from LIBNGUI_TRANSLATE() (which cannot see
/// translation_context) work. Plural messages are gettext's (ngettext), with
/// LIBNGUI_TRANSLATE_PLURAL(), instead of BStringFormat's ICU patterns.
/// pseudo() makes a catalog for pseudo-localization (specification 20.6).
/// Immutable and thread-safe; the strings it returns live as long as it.
class LIBNGUI_EXPORT Catalog {
 public:
  /// The catalog of the .mo file \a data (copied); bad_data if it is none or is
  /// broken, also if its entries share so many bytes that their copies would
  /// take more than four times its size.
  /// \param data The bytes of a .mo file; copied, so they need not outlive
  /// the call.
  /// \return The catalog, shared; ErrorCode::bad_data as above.
  [[nodiscard]] static std::expected<std::shared_ptr<const Catalog>, Error>
  from_data(std::span<const std::byte> data);
  /// The catalog of the .mo file at \a path; io_error if it cannot be read, is
  /// no regular file (a directory, a device, a FIFO) or holds more than 64 MiB.
  /// \param path The file's path (NewGUI: std::filesystem::path, as every path
  /// of the toolkit; a UTF-8 string before, API consistency finding 69).
  /// \return The catalog, shared; ErrorCode::io_error if the file cannot be
  /// read, is no regular file or holds more than 64 MiB, ErrorCode::bad_data if
  /// it is no valid .mo file.
  [[nodiscard]] static std::expected<std::shared_ptr<const Catalog>, Error>
  load(const std::filesystem::path& path);
  /// A catalog that translates every text into a longer, accented form of
  /// itself ("Open" becomes "[Ópéñ~~]"), keeping printf conversions and {...}
  /// placeholders, so that a layout shows where it is too tight or a text is
  /// not translated. Language "x-pseudo", English plural rule.
  /// \return A new pseudo-localization catalog, shared.
  [[nodiscard]] static std::shared_ptr<const Catalog> pseudo();

  /// Frees the translations.
  ~Catalog();
  Catalog(const Catalog&) = delete;
  Catalog& operator=(const Catalog&) = delete;
  Catalog(Catalog&&) = delete;
  Catalog& operator=(Catalog&&) = delete;

  /// The translation of \a string in \a context (or without one), \a string
  /// itself without one; the comment is for translators only.
  /// \param string The text to translate, as in the source (msgid).
  /// \param context The gettext context (msgctxt); nullptr for none.
  /// \param comment A note for translators; ignored here.
  /// \return The translation, living as long as the catalog; \a string
  /// itself if there is none.
  [[nodiscard]] const char* get_string(const char* string,
                                       const char* context = nullptr,
                                       const char* comment = nullptr) const;
  /// The form of the plural message \a singular / \a plural for \a count;
  /// without a translation \a singular for 1, else \a plural.
  /// \param singular The singular form, as in the source (msgid).
  /// \param plural The plural form, as in the source (msgid_plural).
  /// \param count The number that chooses the form, by the catalog's plural
  /// rule.
  /// \param context The gettext context (msgctxt); nullptr for none.
  /// \return The chosen form, living as long as the catalog, or \a singular
  /// or \a plural as above.
  [[nodiscard]] const char* get_plural_string(
      const char* singular, const char* plural, std::uint64_t count,
      const char* context = nullptr) const;

  /// The language of the catalog (its header's "Language"), e.g. "de"; may be
  /// empty.
  /// \return The language code; empty if the header names none.
  [[nodiscard]] const std::string& language() const;
  /// The number of translated texts.
  /// \return The number of translated texts.
  [[nodiscard]] std::size_t count_items() const;

 private:
  struct Data;

  Catalog();

  std::unique_ptr<Data> data_;
};

namespace details {

/// LIBNGUI_TRANSLATE(): \a string translated by the default catalog.
[[nodiscard]] LIBNGUI_EXPORT const char* translate(const char* string,
                                                   const char* context);

/// LIBNGUI_TRANSLATE_PLURAL(): the plural form for \a count.
[[nodiscard]] LIBNGUI_EXPORT const char* translate_plural(const char* singular,
                                                          const char* plural,
                                                          std::uint64_t count,
                                                          const char* context);

}  // namespace details

}  // namespace ngui::locale

// Macros: they read the translation_context of the calling file, and
// xgettext collects the texts by their names (--keyword=LIBNGUI_TRANSLATE).
// NOLINTBEGIN(cppcoreguidelines-macro-usage)

/// \a string translated in the context translation_context, a constant the
/// calling file declares where the call sees it
/// (`constexpr const char* translation_context = "Name";`; Haiku's
/// `#define B_TRANSLATION_CONTEXT "Name"`), by the catalog of
/// LocaleRoster::get_default().
#define LIBNGUI_TRANSLATE(string) \
  ::ngui::locale::details::translate((string), translation_context)

/// \a string translated in \a context.
#define LIBNGUI_TRANSLATE_CONTEXT(string, context) \
  ::ngui::locale::details::translate((string), (context))

/// \a string translated, with a \a comment for translators.
#define LIBNGUI_TRANSLATE_COMMENT(string, comment) \
  ::ngui::locale::details::translate((string), translation_context)

/// \a string translated in \a context, with a \a comment.
#define LIBNGUI_TRANSLATE_ALL(string, context, comment) \
  ::ngui::locale::details::translate((string), (context))

/// \a string itself, marked for the catalog: translated later with
/// LIBNGUI_TRANSLATE_NOCOLLECT().
#define LIBNGUI_TRANSLATE_MARK(string) (string)

/// LIBNGUI_TRANSLATE_MARK() in \a context.
#define LIBNGUI_TRANSLATE_MARK_CONTEXT(string, context) (string)

/// \a string translated without being collected (a marked text in a variable).
#define LIBNGUI_TRANSLATE_NOCOLLECT(string) \
  ::ngui::locale::details::translate((string), translation_context)

/// NewGUI: the plural message \a singular / \a plural for \a count (gettext's
/// ngettext), e.g. LIBNGUI_TRANSLATE_PLURAL("%d file", "%d files", n).
#define LIBNGUI_TRANSLATE_PLURAL(singular, plural, count)                      \
  ::ngui::locale::details::translate_plural((singular), (plural),              \
                                            static_cast<std::uint64_t>(count), \
                                            translation_context)

// NOLINTEND(cppcoreguidelines-macro-usage)
