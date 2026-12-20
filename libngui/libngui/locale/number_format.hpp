/*
 * Copyright 2003-2017, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief NumberFormat: numbers written as the locale writes them.

#include <libngui/error.hpp>
#include <libngui/export.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>

namespace ngui::locale {

/// Numbers written as a locale writes them (Haiku's BNumberFormat):
/// its decimal and grouping separators, its grouping and minus sign, from the
/// system as far as it tells them. Under Windows all four come from
/// GetLocaleInfoEx(). Elsewhere the C library's locale data gives the
/// separators, glibc the grouping as well; the C library names no minus sign,
/// so it is "-" there, and without glibc (macOS) the grouping is in threes.
///
/// The default is the user's locale (POSIX: LC_ALL, LC_NUMERIC, LANG; Windows:
/// the user's format settings). A locale by name is in gettext's form or as a
/// BCP 47 tag ("de_DE", "de-DE"); one the system does not have writes numbers
/// as "C" does. "C" and "POSIX" are the same everywhere: a "." and no grouping.
///
/// Differences to Haiku: format() returns the text (Haiku: into a BString with
/// a status), parse() returns the number; no currency and percent formats.
/// Immutable and thread-safe.
class LIBNGUI_EXPORT NumberFormat {
 public:
  /// The user's locale.
  NumberFormat();
  /// The locale \a name.
  /// \param name The locale, in gettext's form or as a BCP 47 tag ("de_DE",
  /// "de-DE"); empty for the user's locale.
  explicit NumberFormat(std::string_view name);

  /// \a value with \a fraction_digits digits after the separator (rounded), or
  /// as few as it needs (-1); "inf", "-inf" and "nan" for values that are not
  /// finite.
  /// \param value The number to write.
  /// \param fraction_digits The number of digits after the decimal separator,
  /// at most 50; -1 (any negative value) for as many as \a value needs.
  /// \return The number with the locale's separators, grouping and minus sign;
  /// "nan", "inf" or "-inf" for a value that is not finite.
  [[nodiscard]] std::string format(double value,
                                   int fraction_digits = -1) const;
  /// \a value, grouped.
  /// \param value The number to write.
  /// \return The number with the locale's grouping separator and minus sign.
  [[nodiscard]] std::string format(std::int64_t value) const;
  /// The number \a text writes in this locale: an optional minus sign (the
  /// locale's or "-") or "+", digits with the grouping separator between them,
  /// an optional decimal separator and fraction; spaces around it. bad_data for
  /// anything else (Haiku's Parse(): B_BAD_DATA).
  /// \param text The text to read.
  /// \return The number, or ErrorCode::bad_data if \a text is not a number in
  /// this locale. The number is not always the double nearest to \a text: the
  /// first 19 significant digits are scaled by powers of ten, which rounds
  /// more than once and may miss by a few units in the last place, so
  /// parse(format(x)) does not always give x back.
  [[nodiscard]] std::expected<double, Error> parse(std::string_view text) const;

  /// E.g. "," in German.
  /// \return The decimal separator; "." if the system gives none.
  [[nodiscard]] const std::string& decimal_separator() const;
  /// E.g. "." in German; empty if the locale does not group.
  /// \return The grouping separator; empty if the locale does not group.
  [[nodiscard]] const std::string& grouping_separator() const;
  /// Whether the system had the locale (otherwise it writes as "C").
  /// \return true if the system had the locale, false if numbers are written as
  /// in "C".
  [[nodiscard]] bool is_system_locale() const;

 private:
  struct Data;

  std::shared_ptr<const Data> data_;
};

}  // namespace ngui::locale
