/*
 * Copyright 2003-2017, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Haiku's BNumberFormat, BDateFormat and BTimeFormat (headers/os/locale,
// commit b1d497bb69) over the system's locale data instead of ICU: the C
// library's (newlocale(), nl_langinfo_l(), strftime_l()), under Windows
// GetLocaleInfoEx(), GetDateFormatEx() and GetTimeFormatEx(). The digits
// of numbers are written here (std::to_chars), grouped by the locale's
// conventions. The classes locale::NumberFormat, locale::DateFormat and
// locale::TimeFormat list the differences.
//
// Every string here is UTF-8. Windows gives UTF-16, which is converted. The
// C library gives the locale's own encoding: a locale that is named is
// asked for in its UTF-8 form first, but the user's locale (the
// environment) and a system without that form may have another one
// (ISO 8859-1, say). What is no UTF-8 in their texts becomes U+FFFD, so
// that a formatted number or date is well-formed whatever the locale: the
// text goes on to text layout, D-Bus and assistive technology.

#include <libngui/error.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/locale/private/number_grouping.hpp>
#include <libngui/private/utf8_text.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <vector>

#include <windows.h>
#else
#include <langinfo.h>
#include <locale.h>  // NOLINT(modernize-deprecated-headers): newlocale()
#include <nl_types.h>
#include <time.h>  // NOLINT(modernize-deprecated-headers): strftime_l()
#ifdef __APPLE__
#include <xlocale.h>  // nl_langinfo_l(), strftime_l()
#endif

#include <clocale>
#endif

namespace ngui::locale {

namespace {

bool is_c(std::string_view name) { return name == "C" || name == "POSIX"; }

// The broken-down \a time, local or UTC; std::nullopt if it has none.
std::optional<std::tm> broken_down(std::time_t time, bool utc) {
  std::tm out{};
#ifdef _WIN32
  const bool done =
      (utc ? gmtime_s(&out, &time) : localtime_s(&out, &time)) == 0;
#else
  const bool done =
      (utc ? gmtime_r(&time, &out) : localtime_r(&time, &out)) != nullptr;
#endif
  return done ? std::optional(out) : std::nullopt;
}

// C's formats, the same on every system: "%m/%d/%y", D_T_FMT's date
// ("%a %b %e %Y") and "%H:%M:%S".
std::string c_date(const std::tm& time, DateFormatStyle style) {
  static constexpr std::array<const char*, 7> days = {
      "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static constexpr std::array<const char*, 12> months = {
      "Jan", "Feb", "Mar", "Apr", "May", "Jun",
      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  // in 64 bits: a 64-bit time_t reaches tm_year up to INT_MAX
  const long long year = static_cast<long long>(time.tm_year) + 1900;
  if (style == DateFormatStyle::short_form) {
    return std::format("{:02}/{:02}/{:02}", time.tm_mon + 1, time.tm_mday,
                       year % 100);
  }
  return std::format("{} {} {:2} {}",
                     days.at(static_cast<std::size_t>(time.tm_wday % 7)),
                     months.at(static_cast<std::size_t>(time.tm_mon % 12)),
                     time.tm_mday, year);
}

std::string c_time(const std::tm& time, TimeFormatStyle style) {
  if (style == TimeFormatStyle::short_form) {
    return std::format("{:02}:{:02}", time.tm_hour, time.tm_min);
  }
  return std::format("{:02}:{:02}:{:02}", time.tm_hour, time.tm_min,
                     time.tm_sec);
}

#ifdef _WIN32

// A locale's name for the Windows API: BCP 47 ("de-DE"); empty for the
// user's.
std::wstring windows_name(std::string_view name) {
  std::wstring wide;
  for (const char c :
       name.substr(0, std::min(name.find_first_of(".@"), name.size()))) {
    wide.push_back(
        c == '_' ? L'-' : static_cast<wchar_t>(static_cast<unsigned char>(c)));
  }
  return wide;
}

std::string to_utf8(const wchar_t* text, int length) {
  if (length <= 0) {
    return {};
  }
  const int size = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0,
                                       nullptr, nullptr);
  std::string utf8(static_cast<std::size_t>(size), '\0');
  (void)WideCharToMultiByte(CP_UTF8, 0, text, length, utf8.data(), size,
                            nullptr, nullptr);
  return utf8;
}

// Whether Windows has the locale \a name: one of EnumSystemLocalesEx()
// (IsValidLocaleName() accepts any well-formed tag, and Windows makes up a
// locale for it).
bool is_known_locale(const std::wstring& name) {
  static const std::vector<std::wstring> known = [] {
    std::vector<std::wstring> names;
    (void)EnumSystemLocalesEx(
        [](LPWSTR locale, DWORD, LPARAM list) -> BOOL {
          // the context of EnumSystemLocalesEx() comes back as an LPARAM
          // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
          reinterpret_cast<std::vector<std::wstring>*>(list)->emplace_back(
              locale);
          return TRUE;
        },
        // EnumSystemLocalesEx() passes its context as an LPARAM
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        LOCALE_ALL, reinterpret_cast<LPARAM>(&names), nullptr);
    return names;
  }();
  return std::ranges::any_of(known, [&](const std::wstring& candidate) {
    return CompareStringOrdinal(candidate.c_str(), -1, name.c_str(), -1,
                                TRUE) == CSTR_EQUAL;
  });
}

// The system's locale: its name (nullptr for the user's); whether
// Windows knows it.
struct SystemLocale {
  std::wstring name;
  bool user = true;
  bool valid = false;

  explicit SystemLocale(std::string_view locale) {
    if (is_c(locale)) {
      return;
    }
    user = locale.empty();
    name = windows_name(locale);
    valid = user || is_known_locale(name);
  }

  const wchar_t* api_name() const {
    return user ? LOCALE_NAME_USER_DEFAULT : name.c_str();
  }

  std::string info(LCTYPE type) const {
    std::array<wchar_t, 64> buffer{};
    const int length = GetLocaleInfoEx(api_name(), type, buffer.data(),
                                       static_cast<int>(buffer.size()));
    return length > 1 ? to_utf8(buffer.data(), length - 1) : std::string();
  }
};

SYSTEMTIME
system_time(const std::tm& time) {
  SYSTEMTIME system{};
  system.wYear = static_cast<WORD>(static_cast<long long>(time.tm_year) + 1900);
  system.wMonth = static_cast<WORD>(time.tm_mon + 1);
  system.wDayOfWeek = static_cast<WORD>(time.tm_wday);
  system.wDay = static_cast<WORD>(time.tm_mday);
  system.wHour = static_cast<WORD>(time.tm_hour);
  system.wMinute = static_cast<WORD>(time.tm_min);
  system.wSecond = static_cast<WORD>(time.tm_sec);
  return system;
}

#else

// The system's locale data for numbers and dates, or none ("C").
struct SystemLocale {
  locale_t handle = static_cast<locale_t>(nullptr);

  explicit SystemLocale(std::string_view locale) {
    constexpr int mask = LC_NUMERIC_MASK | LC_TIME_MASK;
    if (is_c(locale)) {
      return;
    }
    if (locale.empty()) {
      // the categories of the environment
      handle = newlocale(mask, "", static_cast<locale_t>(nullptr));
      return;
    }
    std::string name(
        locale.substr(0, std::min(locale.find_first_of(".@"), locale.size())));
    for (char& c : name) {
      if (c == '-') {
        c = '_';
      }
    }
    for (const char* suffix : {".UTF-8", ".utf8", ""}) {
      handle = newlocale(mask, (name + suffix).c_str(),
                         static_cast<locale_t>(nullptr));
      if (handle != static_cast<locale_t>(nullptr)) {
        return;
      }
    }
  }

  ~SystemLocale() {
    if (handle != static_cast<locale_t>(nullptr)) {
      freelocale(handle);
    }
  }

  SystemLocale(const SystemLocale&) = delete;
  SystemLocale& operator=(const SystemLocale&) = delete;
  SystemLocale(SystemLocale&&) = delete;
  SystemLocale& operator=(SystemLocale&&) = delete;

  [[nodiscard]] bool valid() const {
    return handle != static_cast<locale_t>(nullptr);
  }

  // The locale's bytes for \a item, as the C library has them: sizes of
  // digit groups, which are numbers and no text.
  [[nodiscard]] std::string info(nl_item item) const {
    const char* value = nl_langinfo_l(item, handle);
    return value != nullptr ? value : "";
  }

  // The locale's text for \a item (a separator, a pattern), as UTF-8.
  [[nodiscard]] std::string text(nl_item item) const {
    return ngui::details::well_formed_utf8(info(item));
  }

  // \a time written by \a pattern, as UTF-8.
  [[nodiscard]] std::string format(std::string_view pattern,
                                   const std::tm& time) const {
    std::array<char, 256> buffer{};
    const std::size_t length =
        strftime_l(buffer.data(), buffer.size(), std::string(pattern).c_str(),
                   &time, handle);
    return ngui::details::well_formed_utf8({buffer.data(), length});
  }
};

// \a pattern without the conversions of a time of day and what they
// leave: the separators between them (C's "%H:%M:%S"), the spaces, a comma
// at the end. D_T_FMT's date.
std::string without_time(std::string_view pattern) {
  std::string result;
  bool after_time = false;
  for (std::size_t i = 0; i < pattern.size(); i++) {
    if (pattern[i] == '%' && i + 1 < pattern.size()) {
      std::size_t at = i + 1;
      while (at < pattern.size() &&
             (pattern[at] == 'E' || pattern[at] == 'O' || pattern[at] == '-' ||
              pattern[at] == '_' || pattern[at] == '0')) {
        at++;
      }
      constexpr std::string_view time_conversions = "HIklMSpPrRTXZzs";
      if (at < pattern.size() &&
          time_conversions.find(pattern[at]) != std::string_view::npos) {
        after_time = true;
        i = at;
        continue;
      }
      after_time = false;
      result.append(pattern.substr(i, at + 1 - i));
      i = at;
      continue;
    }
    if (after_time && (pattern[i] == ':' || pattern[i] == '.')) {
      continue;
    }
    after_time = false;
    result.push_back(pattern[i]);
  }
  // the spaces the time left, and a comma before it
  std::string tidy;
  for (const char c : result) {
    if (c == ' ' && (tidy.empty() || tidy.back() == ' ')) {
      continue;
    }
    tidy.push_back(c);
  }
  while (!tidy.empty() && (tidy.back() == ' ' || tidy.back() == ',')) {
    tidy.pop_back();
  }
  return tidy;
}

// T_FMT without its seconds: %T is %H:%M:%S, %r %I:%M:%S %p.
std::string without_seconds(std::string_view pattern) {
  std::string result;
  for (std::size_t i = 0; i < pattern.size(); i++) {
    if (pattern[i] == '%' && i + 1 < pattern.size()) {
      const char conversion = pattern[i + 1];
      if (conversion == 'T') {
        result += "%H:%M";
      } else if (conversion == 'r') {
        result += "%I:%M %p";
      } else if (conversion == 'S') {
        // and the separator before it
        if (!result.empty() && (result.back() == ':' || result.back() == '.')) {
          result.pop_back();
        }
      } else {
        result.append(pattern.substr(i, 2));
      }
      i++;
      continue;
    }
    result.push_back(pattern[i]);
  }
  return result;
}

#endif

}  // namespace

struct NumberFormat::Data {
  details::NumberConventions conventions;
  bool system = false;
};

NumberFormat::NumberFormat() : NumberFormat(std::string_view()) {}

NumberFormat::NumberFormat(std::string_view name) {
  auto data = std::make_shared<Data>();
  const SystemLocale locale(name);
#ifdef _WIN32
  if (locale.valid) {
    data->system = true;
    data->conventions.decimal = locale.info(LOCALE_SDECIMAL);
    data->conventions.group = locale.info(LOCALE_STHOUSAND);
    data->conventions.minus = locale.info(LOCALE_SNEGATIVESIGN);
    // "3;2;0": the sizes; a final 0 repeats the last (C repeats it at
    // the end), without one there are no more groups (C: CHAR_MAX)
    const std::string sizes = locale.info(LOCALE_SGROUPING);
    std::string grouping;
    for (const char c : sizes) {
      if (c >= '1' && c <= '9') {
        grouping.push_back(static_cast<char>(c - '0'));
      }
    }
    if (!sizes.ends_with(";0")) {
      grouping.push_back(static_cast<char>(CHAR_MAX));
    }
    data->conventions.grouping = grouping;
  }
#else
  if (locale.valid()) {
    data->system = true;
    data->conventions.decimal = locale.text(RADIXCHAR);
    data->conventions.group = locale.text(THOUSEP);
#ifdef __GLIBC__
    data->conventions.grouping = locale.info(__GROUPING);
#else
    data->conventions.grouping = "\3";
#endif
  }
#endif
  if (data->conventions.decimal.empty()) {
    data->conventions.decimal = ".";
  }
  if (data->conventions.minus.empty()) {
    data->conventions.minus = "-";
  }
  data_ = std::move(data);
}

std::string NumberFormat::format(double value, int fraction_digits) const {
  std::array<char, 400> buffer{};
  std::to_chars_result result{};
  if (!std::isfinite(value)) {
    if (std::isnan(value)) {
      return "nan";
    }
    return value > 0 ? "inf" : "-inf";
  }
  if (fraction_digits < 0) {
    result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                           std::chars_format::fixed);
  } else {
    result =
        std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                      std::chars_format::fixed, std::min(fraction_digits, 50));
  }
  if (result.ec != std::errc()) {
    return "nan";
  }
  return details::localize_number(
      std::string_view(buffer.data(),
                       static_cast<std::size_t>(result.ptr - buffer.data())),
      data_->conventions);
}

std::string NumberFormat::format(std::int64_t value) const {
  std::array<char, 32> buffer{};
  const auto result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  return details::localize_number(
      std::string_view(buffer.data(),
                       static_cast<std::size_t>(result.ptr - buffer.data())),
      data_->conventions);
}

namespace {

// The digits of a number as an integer and a power of ten: exact up to 19
// digits.
struct DecimalDigits {
  std::uint64_t mantissa = 0;
  int exponent = 0;
  int significant = 0;
  bool digits = false;
};

// \a text without the blanks (spaces and tabs) around it.
std::string_view without_blanks(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
    text.remove_suffix(1);
  }
  return text;
}

// Takes the sign off \a text: whether it is negative.
bool take_sign(std::string_view* text,
               const details::NumberConventions& conventions) {
  bool negative = false;
  if (!conventions.minus.empty() && text->starts_with(conventions.minus)) {
    negative = true;
    text->remove_prefix(conventions.minus.size());
  } else if (text->starts_with('-')) {
    negative = true;
    text->remove_prefix(1);
  } else if (text->starts_with('+')) {
    text->remove_prefix(1);
  }
  return negative;
}

// Adds the digit \a c to \a number, in its fraction or not.
void add_digit(DecimalDigits* number, char c, bool fraction) {
  if (number->significant < 19) {
    number->mantissa =
        number->mantissa * 10 + static_cast<std::uint64_t>(c - '0');
    if (number->mantissa != 0) {
      number->significant++;
    }
    if (fraction) {
      number->exponent--;
    }
  } else if (!fraction) {
    number->exponent++;
  }
  number->digits = true;
}

// The digits of \a text with its decimal and grouping separators; nullopt
// if anything else is in it.
std::optional<DecimalDigits> read_digits(
    std::string_view text, const details::NumberConventions& conventions) {
  DecimalDigits number;
  bool fraction = false;
  bool last_was_digit = false;
  while (!text.empty()) {
    const char c = text.front();
    if (c >= '0' && c <= '9') {
      add_digit(&number, c, fraction);
      last_was_digit = true;
      text.remove_prefix(1);
    } else if (!fraction && text.starts_with(conventions.decimal)) {
      fraction = true;
      last_was_digit = false;
      text.remove_prefix(conventions.decimal.size());
    } else if (!fraction && last_was_digit && !conventions.group.empty() &&
               text.starts_with(conventions.group)) {
      // only between digits
      text.remove_prefix(conventions.group.size());
      if (text.empty() || text.front() < '0' || text.front() > '9') {
        return std::nullopt;
      }
      last_was_digit = false;
    } else {
      return std::nullopt;
    }
  }
  return number;
}

// \a mantissa times ten to the power of \a exponent.
double scaled(std::uint64_t mantissa, int exponent) {
  // scaled in steps of at most 10^300: a single power of ten beyond
  // 10^308 would be infinite (and the number 0 or infinite with it)
  auto value = static_cast<double>(mantissa);
  while (exponent < 0 && value != 0) {
    const int step = std::min(-exponent, 300);
    value /= std::pow(10.0, step);
    exponent += step;
  }
  while (exponent > 0 && std::isfinite(value)) {
    const int step = std::min(exponent, 300);
    value *= std::pow(10.0, step);
    exponent -= step;
  }
  return value;
}

}  // namespace

std::expected<double, Error> NumberFormat::parse(std::string_view text) const {
  // Workaround (libc++ before LLVM 20, Xcode's): parsed by hand; it has no
  // from_chars() for floating point, and strtod() follows the C library's
  // locale, not this one. The cost: the result is not always correctly
  // rounded (scaled()). It can go with the lower bound of Xcode, once every
  // libc++ of the matrix has from_chars() for double (CONVENTION.md, N1).
  const details::NumberConventions& conventions = data_->conventions;
  const auto bad = [] {
    return failure(ErrorCode::bad_data, "not a number in this locale");
  };
  text = without_blanks(text);

  const bool negative = take_sign(&text, conventions);

  // the digits as an integer and a power of ten: exact up to 19 digits
  const std::optional<DecimalDigits> number = read_digits(text, conventions);
  if (!number.has_value() || !number->digits) {
    return bad();
  }

  const double value = scaled(number->mantissa, number->exponent);
  return negative ? -value : value;
}

const std::string& NumberFormat::decimal_separator() const {
  return data_->conventions.decimal;
}

const std::string& NumberFormat::grouping_separator() const {
  return data_->conventions.group;
}

bool NumberFormat::is_system_locale() const { return data_->system; }

struct DateFormat::Data {
  std::string name;
};

DateFormat::DateFormat() : DateFormat(std::string_view()) {}

DateFormat::DateFormat(std::string_view locale)
    : data_(std::make_shared<Data>(Data{std::string(locale)})) {}

std::string DateFormat::format(std::time_t time, DateFormatStyle style,
                               bool utc) const {
  const std::optional<std::tm> broken_at = broken_down(time, utc);
  if (!broken_at.has_value()) {
    return {};
  }
  const std::tm& broken = *broken_at;
  // the locale is opened for each call: the C library's locale objects
  // are not to be shared between threads by every implementation
  const SystemLocale locale(data_->name);
#ifdef _WIN32
  if (!locale.valid) {
    return c_date(broken, style);
  }
  const SYSTEMTIME system = system_time(broken);
  std::array<wchar_t, 128> buffer{};
  const int length = GetDateFormatEx(
      locale.api_name(),
      style == DateFormatStyle::short_form ? DATE_SHORTDATE : DATE_LONGDATE,
      &system, nullptr, buffer.data(), static_cast<int>(buffer.size()),
      nullptr);
  return length > 1 ? to_utf8(buffer.data(), length - 1)
                    : c_date(broken, style);
#else
  if (!locale.valid()) {
    return c_date(broken, style);
  }
  const std::string pattern = style == DateFormatStyle::short_form
                                  ? locale.text(D_FMT)
                                  : without_time(locale.text(D_T_FMT));
  return locale.format(pattern, broken);
#endif
}

struct TimeFormat::Data {
  std::string name;
};

TimeFormat::TimeFormat() : TimeFormat(std::string_view()) {}

TimeFormat::TimeFormat(std::string_view locale)
    : data_(std::make_shared<Data>(Data{std::string(locale)})) {}

std::string TimeFormat::format(std::time_t time, TimeFormatStyle style,
                               bool utc) const {
  const std::optional<std::tm> broken_at = broken_down(time, utc);
  if (!broken_at.has_value()) {
    return {};
  }
  const std::tm& broken = *broken_at;
  const SystemLocale locale(data_->name);
#ifdef _WIN32
  if (!locale.valid) {
    return c_time(broken, style);
  }
  const SYSTEMTIME system = system_time(broken);
  std::array<wchar_t, 64> buffer{};
  const int length = GetTimeFormatEx(
      locale.api_name(),
      style == TimeFormatStyle::short_form ? TIME_NOSECONDS : 0, &system,
      nullptr, buffer.data(), static_cast<int>(buffer.size()));
  return length > 1 ? to_utf8(buffer.data(), length - 1)
                    : c_time(broken, style);
#else
  if (!locale.valid()) {
    return c_time(broken, style);
  }
  const std::string pattern = locale.text(T_FMT);
  return locale.format(
      style == TimeFormatStyle::short_form ? without_seconds(pattern) : pattern,
      broken);
#endif
}

}  // namespace ngui::locale
