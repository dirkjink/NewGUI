/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/locale/private/number_grouping.hpp>
#include <libngui/locale/private/time_pattern.hpp>
#include <libngui/private/foundation/utf8_text.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if !LIBNGUI_IS(OS_WINDOWS)
#  include <langinfo.h>
#  include <locale.h>  // NOLINT(modernize-deprecated-headers): newlocale()
#  include <stdlib.h>  // NOLINT(modernize-deprecated-headers): setenv()
#endif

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
  // that does not depend on the machine.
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
  // garbage.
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

#if !LIBNGUI_IS(OS_WINDOWS)
TEST(FormatsTest, ALocaleInAnotherEncodingStillGivesUtf8) {
  // What is tested: The user's locale (LC_ALL of the environment) set to a
  // German or French locale in ISO 8859-1 or ISO 8859-15, whichever the
  // system has; then, in the user's locale, the long and the short date
  // of 2026-03-05, the time, the number 1234567.5 and the separators.
  // Success criteria: Every text is well-formed UTF-8, and the dates and
  // the number are not empty. Skipped where the system has no such locale
  // (most have UTF-8 locales only).
  // Why it matters: The C library writes month names and separators in
  // the locale's encoding: March is "M\xe4rz" in a German ISO 8859-1
  // locale, the French group separator the byte 0xa0. These texts go into
  // labels, to D-Bus and to assistive technology, which take UTF-8 only.
  //
  // Given
  std::string name;
  for (const char* candidate :
       {"de_DE.ISO-8859-1", "de_DE.iso88591", "de_DE@euro", "fr_FR.ISO-8859-1",
        "fr_FR.iso88591", "fr_FR@euro"}) {
    const locale_t found =
        newlocale(LC_ALL_MASK, candidate, static_cast<locale_t>(nullptr));
    if (found == static_cast<locale_t>(nullptr)) {
      continue;
    }
    const std::string codeset = nl_langinfo_l(CODESET, found);
    freelocale(found);
    if (codeset != "UTF-8") {
      name = candidate;
      break;
    }
  }
  if (name.empty()) {
    GTEST_SKIP() << "the system has no locale in ISO 8859-1 or ISO 8859-15";
  }
  const char* before = std::getenv("LC_ALL");
  const std::optional<std::string> saved =
      before != nullptr ? std::optional<std::string>(before) : std::nullopt;
  ASSERT_EQ(setenv("LC_ALL", name.c_str(), 1), 0);
  const std::time_t march =
      system_clock::to_time_t(sys_days{year{2026} / 3 / 5} + hours{21});

  // When
  const locale::NumberFormat numbers;
  const std::vector<std::string> texts = {
      locale::DateFormat().format(march, locale::DateFormatStyle::long_form,
                                  true),
      locale::DateFormat().format(march, locale::DateFormatStyle::short_form,
                                  true),
      locale::TimeFormat().format(march, locale::TimeFormatStyle::medium, true),
      numbers.format(1234567.5),
      numbers.decimal_separator(),
      numbers.grouping_separator()};
  if (saved.has_value()) {
    (void)setenv("LC_ALL", saved->c_str(), 1);
  } else {
    (void)unsetenv("LC_ALL");
  }

  // Then
  for (const std::string& text : texts) {
    EXPECT_TRUE(ngui::details::is_well_formed_utf8(text)) << name;
  }
  EXPECT_FALSE(texts[0].empty());
  EXPECT_FALSE(texts[1].empty());
  EXPECT_FALSE(texts[3].empty());
}
#endif

TEST(FormatsTest, DigitsAreGroupedAsCSays) {
  // What is tested: localize_number() with German separators and groups of
  // three, with Indian groups (3, then 2), with grouping ended by CHAR_MAX
  // after one group, without grouping, with a minus sign of its own, and
  // with text that is no number, with a 0 after the first size (C's
  // "repeat the last"), and without integer digits.
  // Success criteria: "1.234.567,5", "-12,34,567", "1234,567", "1234567",
  // "−42", "inf", "1,234,567", ".5"; short numbers get no separator.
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
      .grouping = std::string("\3") + static_cast<char>(CHAR_MAX),
      .minus = "-"};
  const locale::details::NumberConventions none{
      .decimal = ".", .group = ",", .grouping = "", .minus = "-"};
  const locale::details::NumberConventions repeated{
      .decimal = ".",
      .group = ",",
      .grouping = std::string("\3\0", 2),
      .minus = "-"};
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
  EXPECT_EQ(locale::details::localize_number("1234567", repeated), "1,234,567");
  EXPECT_EQ(locale::details::localize_number(".5", german), ".5");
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
  // look (ADR-049).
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
#if LIBNGUI_IS(OS_WINDOWS)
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
#if LIBNGUI_IS(OS_WINDOWS)
    EXPECT_EQ(times.format(time, locale::TimeFormatStyle::short_form, true),
              "9:05 PM");
#elif LIBNGUI_IS(OS_MACOS)
    // macOS's C library writes en_US times with 24 hours (T_FMT %H:%M:%S)
    EXPECT_EQ(times.format(time, locale::TimeFormatStyle::short_form, true),
              "21:05");
#else
    EXPECT_EQ(times.format(time, locale::TimeFormatStyle::short_form, true),
              "09:05 PM");
#endif
  }
}

TEST(FormatsTest, ANumberIsReadAsTheNearestDouble) {
  // What is tested: NumberFormat("C").parse() of numbers that hand-made
  // scaling misses: 8.41e21 and 9007199254740993 (between two doubles),
  // 0.000001, the smallest and largest double written out, a number below
  // the smallest one; parse() of what format() writes of six doubles, two
  // of them negative.
  // Success criteria: Each is the double the compiler makes of the same
  // digits; the number below the smallest is 0; every double comes back.
  // Why it matters: A spinner that reads its own text back must not change
  // its value.
  //
  // Given
  const locale::NumberFormat numbers("C");
  const std::string smallest = "0." + std::string(323, '0') + "5";
  const std::string below = "0." + std::string(330, '0') + "1";
  const std::array<double, 6> values = {0.1,  1.0 / 3.0,           -2.0 / 3.0,
                                        1e-7, 123456789.123456789, -5e-324};

  // When
  const auto large = numbers.parse("8410000000000000000000");
  const auto between = numbers.parse("9007199254740993");
  const auto small = numbers.parse("0.000001");
  const auto denormal = numbers.parse(smallest);
  const auto nothing = numbers.parse(below);
  const auto most =
      numbers.parse(numbers.format(std::numeric_limits<double>::max()));

  // Then
  EXPECT_EQ(large, 8.41e21);
  EXPECT_EQ(between, 9007199254740992.0);
  EXPECT_EQ(small, 1e-6);
  EXPECT_EQ(denormal, 5e-324);
  EXPECT_EQ(nothing, 0.0);
  EXPECT_EQ(most, std::numeric_limits<double>::max());
  for (const double value : values) {
    EXPECT_EQ(numbers.parse(numbers.format(value)), value) << value;
  }
}

TEST(FormatsTest, NumbersAreReadWhateverTheirBlanksAndLength) {
  // What is tested: NumberFormat("C").parse() of "\t12\t", "0.000", a 1
  //   with 400 zeros, "0." with 23 fraction digits, "-" and "1x";
  //   format() of minus infinity; a NumberFormat of "POSIX".
  // Success criteria: Tabs around the number are blanks (12); zeros are 0;
  //   the long number is infinite; a long fraction is the
  //   nearest double; a sign
  //   alone and a letter are bad data. Minus infinity is "-inf". "POSIX" is
  //   C: not the system's locale, "1234.5" as it is.
  // Why it matters: Spinners and text fields parse whatever the user
  //   typed or pasted.
  //
  // Given
  const locale::NumberFormat numbers("C");
  const locale::NumberFormat posix("POSIX");

  // When
  const auto tabbed = numbers.parse("\t12\t");
  const auto zero = numbers.parse("0.000");
  const auto huge = numbers.parse("1" + std::string(400, '0'));
  const auto fraction = numbers.parse("0.12345678901234567890123");
  const auto sign = numbers.parse("-");
  const auto letter = numbers.parse("1x");

  // Then
  ASSERT_TRUE(tabbed.has_value());
  EXPECT_EQ(*tabbed, 12);
  ASSERT_TRUE(zero.has_value());
  EXPECT_EQ(*zero, 0);
  ASSERT_TRUE(huge.has_value());
  EXPECT_TRUE(std::isinf(*huge));
  ASSERT_TRUE(fraction.has_value());
  EXPECT_EQ(*fraction, 0.12345678901234567890123);
  ASSERT_FALSE(sign.has_value());
  EXPECT_EQ(sign.error().code, ErrorCode::bad_data);
  EXPECT_FALSE(letter.has_value());
  EXPECT_EQ(numbers.format(-std::numeric_limits<double>::infinity()), "-inf");
  EXPECT_FALSE(posix.is_system_locale());
  EXPECT_EQ(posix.format(1234.5), "1234.5");
}

TEST(FormatsTest, PatternsWithFlagsAndSecondsLoseTheTime) {
  // What is tested: The long date of 2026-11-25 (UTC) in Czech, whose
  //   date and time pattern of the C library has "%-d" and ", %H:%M:%S";
  //   the long date and the short time in Finnish, whose time parts the C
  //   library separates with dots ("%H.%M.%S");
  //   the short time in "C.UTF-8", whose time pattern is "%H:%M:%S"; the
  //   parse() of "1,,2" and "1," in American English. Each part skipped
  //   where the system lacks the locale.
  // Success criteria: The Czech date has the year and the day without a
  //   leading zero ("25"; "25." with glibc, macOS writes "st 25 lis
  //   2026"), and no colon or comma at its end; the short
  //   time is "21:05", its seconds and their colon gone. The Finnish date
  //   has no time and ends without a dot, its short time is "21.05" (with
  //   glibc; other systems write their own). A grouping
  //   separator must stand between digits: both texts are bad data.
  // Why it matters: Every locale's patterns, flags included, must give a
  //   date without leftovers of the time.
  //
  // Given
  const bool czech = locale::NumberFormat("cs_CZ").is_system_locale();
  const bool c_utf8 = locale::NumberFormat("C.UTF-8").is_system_locale();
  const bool finnish = locale::NumberFormat("fi_FI").is_system_locale();
  const locale::NumberFormat english("en_US");
  if (!czech && !c_utf8 && !finnish && !english.is_system_locale()) {
    GTEST_SKIP() << "the system has none of cs_CZ, C.UTF-8, fi_FI and en_US";
  }

  // When / Then
  if (czech) {
    const std::string date = locale::DateFormat("cs_CZ").format(
        time, locale::DateFormatStyle::long_form, true);
    EXPECT_NE(date.find("2026"), std::string::npos) << date;
    EXPECT_NE(date.find("25"), std::string::npos) << date;
#if LIBNGUI_IS(LIBC_GLIBC)
    EXPECT_NE(date.find("25."), std::string::npos) << date;
#endif
    EXPECT_EQ(date.find(':'), std::string::npos) << date;
    EXPECT_FALSE(date.ends_with(',')) << date;
  }
  if (finnish) {
    const std::string date = locale::DateFormat("fi_FI").format(
        time, locale::DateFormatStyle::long_form, true);
    EXPECT_NE(date.find("2026"), std::string::npos) << date;
    EXPECT_EQ(date.find("21"), std::string::npos) << date;
    EXPECT_FALSE(date.ends_with('.')) << date;
#if LIBNGUI_IS(LIBC_GLIBC)
    EXPECT_EQ(locale::TimeFormat("fi_FI").format(
                  time, locale::TimeFormatStyle::short_form, true),
              "21.05");
#endif
  }
  if (c_utf8) {
    EXPECT_EQ(locale::TimeFormat("C.UTF-8").format(
                  time, locale::TimeFormatStyle::short_form, true),
              "21:05");
  }
  if (english.is_system_locale()) {
    EXPECT_FALSE(english.parse("1,,2").has_value());
    EXPECT_FALSE(english.parse("1,").has_value());
  }
}

TEST(FormatsTest, TheShortTimeLeavesOutSecondsWithAModifier) {
  // What is tested: Time patterns of the C library's locales without their
  // seconds: "%H:%M:%S", "%T", "%r", the locale's own digits as in fa_IR and
  // my_MM ("%OH:%OM:%OS"), a flag, seconds before an AM/PM mark, and patterns
  // that end in "%" or in a modifier.
  // Success criteria: No seconds and no separator before them are left; all
  // other conversions keep their modifier; an unfinished one stays.
  // Why it matters: Persian times showed the seconds in the short style, as
  // "%OS" was not taken for seconds (defect analysis 2026-12-23T20-33-14,
  // finding 17).
  //
  // Given
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"%H:%M:%S", "%H:%M"},    {"%T", "%H:%M"},
      {"%r", "%I:%M %p"},       {"%OH:%OM:%OS", "%OH:%OM"},
      {"%-H.%M.%-S", "%-H.%M"}, {"%I:%M:%S %p", "%I:%M %p"},
      {"%H:%M%", "%H:%M%"},     {"%H:%M%O", "%H:%M%O"}};

  for (const auto& [pattern, expected] : cases) {
    // When / Then
    EXPECT_EQ(locale::details::without_seconds(pattern), expected) << pattern;
  }
}

}  // namespace
