/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/locale/date_format.hpp>
#include <libngui/locale/number_format.hpp>

#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <limits>
#include <string>

#include <gtest/gtest.h>

#include <libngui/locale/private/number_grouping.hpp>

namespace {

using namespace ngui;
using namespace std::chrono;

// 2026-11-25 21:05:09 UTC, a Wednesday.
const std::time_t time = system_clock::to_time_t(
    sys_days{year{2026} / 11 / 25} + hours{21} + minutes{5} + seconds{9});

TEST(FormatsTest, TheCLocaleIsTheSameEverywhere) {
  // What is tested: Numbers, dates and times in the locale "C", and in a
  // locale no system has ("xx_YY").
  // Success criteria: 1234567.5 is "1234567.5" (no grouping), -1234567
  // "-1234567", 3.14159 with 2 digits "3.14", 2.6 with none "3", NaN
  // "nan", infinity "inf"; the date short "11/25/26", long "Wed Nov 25
  // 2026", the time "21:05" and "21:05:09". The unknown locale writes as
  // "C" and says it is not the system's.
  // Why it matters: "C" is the fallback, and tests and files need text
  // that does not depend on the machine (module G7).
  //
  // Given
  const locale::NumberFormat numbers("C");
  const locale::DateFormat dates("C");
  const locale::TimeFormat times("C");
  const locale::NumberFormat unknown("xx_YY");

  // When / Then
  EXPECT_EQ(numbers.format(1234567.5), "1234567.5");
  EXPECT_EQ(numbers.format(std::int64_t{-1234567}), "-1234567");
  EXPECT_EQ(numbers.format(3.14159, 2), "3.14");
  EXPECT_EQ(numbers.format(2.6, 0), "3");
  EXPECT_EQ(numbers.format(std::nan("")), "nan");
  EXPECT_EQ(numbers.format(std::numeric_limits<double>::infinity()), "inf");
  EXPECT_EQ(numbers.decimal_separator(), ".");
  EXPECT_EQ(numbers.grouping_separator(), "");
  EXPECT_FALSE(numbers.is_system_locale());
  EXPECT_EQ(dates.format(time, locale::DateFormatStyle::short_form, true),
            "11/25/26");
  EXPECT_EQ(dates.format(time, locale::DateFormatStyle::long_form, true),
            "Wed Nov 25 2026");
  EXPECT_EQ(times.format(time, locale::TimeFormatStyle::short_form, true),
            "21:05");
  EXPECT_EQ(times.format(time, locale::TimeFormatStyle::medium, true),
            "21:05:09");
  EXPECT_FALSE(unknown.is_system_locale());
  EXPECT_EQ(unknown.format(1234567.5), "1234567.5");
  EXPECT_EQ(locale::DateFormat("xx_YY").format(
                time, locale::DateFormatStyle::short_form, true),
            "11/25/26");
}

TEST(FormatsTest, YearsBeyondIntAreWrittenWhole) {
  // What is tested: The date in "C" of the time 67768036157116799 s
  // (UTC), Tuesday, November 26 of the year 2147485546, whose tm_year
  // is 2147483646, just below INT_MAX.
  // Success criteria: Long "Tue Nov 26 2147485546", short "11/26/46".
  // Skipped where time_t has 32 bits or the C library cannot break the
  // time down (Windows ends at the year 3000): the date is then empty.
  // Why it matters: tm_year + 1900 overflows int there (undefined
  // behavior, a negative year); format() takes any time_t.
  //
  // Given
  if constexpr (sizeof(std::time_t) < 8) {
    GTEST_SKIP() << "time_t has 32 bits";
  }
  const locale::DateFormat dates("C");
  const auto far = static_cast<std::time_t>(67768036157116799LL);

  // When
  const std::string long_date =
      dates.format(far, locale::DateFormatStyle::long_form, true);
  const std::string short_date =
      dates.format(far, locale::DateFormatStyle::short_form, true);

  // Then
  if (long_date.empty()) {
    GTEST_SKIP() << "the C library cannot break this time down";
  }
  EXPECT_EQ(long_date, "Tue Nov 26 2147485546");
  EXPECT_EQ(short_date, "11/26/46");
}

TEST(FormatsTest, TheLongDateLeavesTheTimeOutCompletely) {
  // What is tested: The long date of 2026-11-25 (UTC) in the system's
  // locale "C.UTF-8", whose date and time pattern (D_T_FMT) is
  // "%a %b %e %H:%M:%S %Y" in the C library.
  // Success criteria: "Wed Nov 25 2026": the time and the colons between
  // its parts are gone, no spaces are left over. Skipped where the
  // system has no "C.UTF-8" (Windows).
  // Why it matters: The long date stands alone in date columns and
  // labels; leftovers of the time ("Wed Nov 25 :: 2026") read as
  // garbage (module G7).
  //
  // Given
  if (!locale::NumberFormat("C.UTF-8").is_system_locale()) {
    GTEST_SKIP() << "the system has no C.UTF-8";
  }
  const locale::DateFormat dates("C.UTF-8");

  // When / Then
  EXPECT_EQ(dates.format(time, locale::DateFormatStyle::long_form, true),
            "Wed Nov 25 2026");
}

TEST(FormatsTest, DigitsAreGroupedAsCSays) {
  // What is tested: localize_number() with German separators and groups of
  // three, with Indian groups (3, then 2), with grouping ended by CHAR_MAX
  // after one group, without grouping, with a minus sign of its own, and
  // with text that is no number.
  // Success criteria: "1.234.567,5", "-12,34,567", "1234,567", "1234567",
  // "−42", "inf"; short numbers get no separator.
  // Why it matters: The grouping of C's locales (and Windows', mapped to
  // it) decides where the separators go.
  //
  // Given
  const locale::details::NumberConventions german{
      .decimal = ",", .group = ".", .grouping = "\3", .minus = "-"};
  const locale::details::NumberConventions indian{
      .decimal = ".", .group = ",", .grouping = "\3\2", .minus = "-"};
  const locale::details::NumberConventions once{
      .decimal = ".",
      .group = ",",
      .grouping = std::string("\3") + char(CHAR_MAX),
      .minus = "-"};
  const locale::details::NumberConventions none{
      .decimal = ".", .group = ",", .grouping = "", .minus = "-"};
  const locale::details::NumberConventions minus{
      .decimal = ".", .group = ",", .grouping = "\3", .minus = "−"};

  // When / Then
  EXPECT_EQ(locale::details::localize_number("1234567.5", german),
            "1.234.567,5");
  EXPECT_EQ(locale::details::localize_number("123", german), "123");
  EXPECT_EQ(locale::details::localize_number("-1234567", indian), "-12,34,567");
  EXPECT_EQ(locale::details::localize_number("1234567", once), "1234,567");
  EXPECT_EQ(locale::details::localize_number("1234567", none), "1234567");
  EXPECT_EQ(locale::details::localize_number("-42", minus), "−42");
  EXPECT_EQ(locale::details::localize_number("inf", german), "inf");
}

TEST(FormatsTest, TheSystemsLocalesWriteTheirWay) {
  // What is tested: Numbers, dates and times in German and American
  // English as the system writes them; each part skipped where the
  // system lacks the locale (containers often have none). Windows and the
  // C library write some differently.
  // Success criteria: German: "1.234.567,5", "25.11.2026", "21:05",
  // "21:05:09"; the long date "Mi 25 Nov 2026" from the C library,
  // "Mittwoch, 25. November 2026" under Windows. English: "1,234,567.5",
  // "11/25/2026", the short time "09:05 PM" (glibc), "9:05 PM" (Windows)
  // or "21:05" (macOS, whose en_US writes 24 hours).
  // Why it matters: The user's settings decide how numbers and dates
  // look, as decided for module G7.
  //
  // Given
  const locale::NumberFormat german_numbers("de_DE");
  const locale::NumberFormat english_numbers("en-US");
  if (!german_numbers.is_system_locale() &&
      !english_numbers.is_system_locale()) {
    GTEST_SKIP() << "the system has neither de_DE nor en_US";
  }

  // When / Then
  if (german_numbers.is_system_locale()) {
    const locale::DateFormat dates("de_DE");
    const locale::TimeFormat times("de_DE");
    EXPECT_EQ(german_numbers.format(1234567.5), "1.234.567,5");
    EXPECT_EQ(german_numbers.decimal_separator(), ",");
    EXPECT_EQ(dates.format(time, locale::DateFormatStyle::short_form, true),
              "25.11.2026");
#ifdef _WIN32
    EXPECT_EQ(dates.format(time, locale::DateFormatStyle::long_form, true),
              "Mittwoch, 25. November 2026");
#else
    EXPECT_EQ(dates.format(time, locale::DateFormatStyle::long_form, true),
              "Mi 25 Nov 2026");
#endif
    EXPECT_EQ(times.format(time, locale::TimeFormatStyle::short_form, true),
              "21:05");
    EXPECT_EQ(times.format(time, locale::TimeFormatStyle::medium, true),
              "21:05:09");
  }
  if (english_numbers.is_system_locale()) {
    const locale::DateFormat dates("en-US");
    const locale::TimeFormat times("en-US");
    EXPECT_EQ(english_numbers.format(1234567.5), "1,234,567.5");
    EXPECT_EQ(english_numbers.format(std::int64_t{-1000}), "-1,000");
    EXPECT_EQ(dates.format(time, locale::DateFormatStyle::short_form, true),
              "11/25/2026");
#if defined(_WIN32)
    EXPECT_EQ(times.format(time, locale::TimeFormatStyle::short_form, true),
              "9:05 PM");
#elif defined(__APPLE__)
    // macOS's C library writes en_US times with 24 hours (T_FMT %H:%M:%S)
    EXPECT_EQ(times.format(time, locale::TimeFormatStyle::short_form, true),
              "21:05");
#else
    EXPECT_EQ(times.format(time, locale::TimeFormatStyle::short_form, true),
              "09:05 PM");
#endif
  }
}

}  // namespace
