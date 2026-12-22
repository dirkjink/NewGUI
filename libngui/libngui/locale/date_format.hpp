/*
 * Copyright 2010-2017, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/locale/DateFormat.h and TimeFormat.h (commit
 * b1d497bb69)
 */
#pragma once

/// \file
/// \brief DateFormat and TimeFormat: dates and times written as the locale
/// writes them.

#include <libngui/export.hpp>

#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
#include <string_view>

namespace ngui::locale {

/// How long a date is written (Haiku's BDateFormatStyle).
enum class DateFormatStyle : std::uint8_t {
  short_form,  ///< B_SHORT_DATE_FORMAT: "25.11.2026", "11/25/2026".
  /// B_LONG_DATE_FORMAT: with the names of the weekday and month, as the system
  /// writes them ("Mi 25 Nov 2026" from the C library, "Mittwoch, 25. November
  /// 2026" under Windows).
  long_form
};

/// How long a time is written (Haiku's BTimeFormatStyle).
enum class TimeFormatStyle : std::uint8_t {
  /// B_SHORT_TIME_FORMAT: hours and minutes, "21:05", "09:05 PM".
  short_form,
  medium  ///< B_MEDIUM_TIME_FORMAT: with seconds, "21:05:09".
};

/// Dates written as a locale writes them (Haiku's BDateFormat), by
/// the system: the C library's strftime_l() with the locale's patterns (D_FMT;
/// for long_form its date and time pattern D_T_FMT without the time), under
/// Windows GetDateFormatEx(). The default is the user's locale (POSIX: LC_ALL,
/// LC_TIME, LANG); a locale by name is in gettext's form or a BCP 47 tag; one
/// the system lacks, and "C", write as C does ("11/25/26", "Wed Nov 25 2026").
/// The time is the local one, or UTC.
///
/// Differences to Haiku: format() returns the text; only the short and long
/// styles (Windows has no others); no parsing, no time zones but the local one
/// and UTC. Immutable and thread-safe.
class LIBNGUI_EXPORT DateFormat {
 public:
  /// The user's locale.
  DateFormat();
  /// The locale \a locale.
  /// \param locale The locale's name, in gettext's form ("de_DE") or as a BCP
  /// 47 tag ("de-DE"); one the system lacks writes as "C".
  explicit DateFormat(std::string_view locale);

  /// The date of \a time, in the local time zone or in UTC.
  /// \param time The point in time, in seconds since the epoch.
  /// \param style The short or the long form.
  /// \param utc true for UTC, false for the local time zone.
  /// \return The date as the locale writes it.
  [[nodiscard]] std::string format(std::time_t time, DateFormatStyle style,
                                   bool utc = false) const;

 private:
  struct Data;

  std::shared_ptr<const Data> data_;
};

/// Times written as a locale writes them (Haiku's BTimeFormat): the C library's
/// T_FMT (short_form without its seconds), under Windows GetTimeFormatEx(). As
/// DateFormat otherwise ("C": "21:05:09").
class LIBNGUI_EXPORT TimeFormat {
 public:
  /// The user's locale.
  TimeFormat();
  /// The locale \a locale.
  /// \param locale The locale's name, in gettext's form ("de_DE") or as a BCP
  /// 47 tag ("de-DE"); one the system lacks writes as "C".
  explicit TimeFormat(std::string_view locale);

  /// The time of day of \a time.
  /// \param time The point in time, in seconds since the epoch.
  /// \param style With or without the seconds.
  /// \param utc true for UTC, false for the local time zone.
  /// \return The time as the locale writes it.
  [[nodiscard]] std::string format(std::time_t time, TimeFormatStyle style,
                                   bool utc = false) const;

 private:
  struct Data;

  std::shared_ptr<const Data> data_;
};

}  // namespace ngui::locale
