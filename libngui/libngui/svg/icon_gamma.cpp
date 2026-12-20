/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/svg/private/icon_gamma.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::svg::details {

namespace {

// \a value rounded to a byte, clamped to 0..255 (AGG's uround() with the
// clamp of its gamma table).
std::uint8_t rounded_byte(double value) {
  // AGG's rounding, kept bit-identical.
  // NOLINTBEGIN(bugprone-incorrect-roundings)
  return static_cast<std::uint8_t>(
      std::clamp(static_cast<int>(value + 0.5), 0, 255));
  // NOLINTEND(bugprone-incorrect-roundings)
}

char lower(char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool is_space(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

int hex_digit(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  c = lower(c);
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  return -1;
}

constexpr std::string_view hex = "0123456789abcdef";

// The properties whose values are colors.
constexpr auto color_properties = std::to_array<std::string_view>(
    {"stop-color", "flood-color", "lighting-color", "fill", "stroke", "color"});

// "#rgb", "#rgba", "#rrggbb", "#rrggbbaa" in linear light, as long; else
// std::nullopt.
std::optional<std::string> linear_hex(std::string_view value) {
  if (value.empty() || value[0] != '#') {
    return std::nullopt;
  }
  const std::size_t digits = value.size() - 1;
  if (digits != 3 && digits != 4 && digits != 6 && digits != 8) {
    return std::nullopt;
  }
  for (std::size_t i = 1; i < value.size(); i++) {
    if (hex_digit(value[i]) < 0) {
      return std::nullopt;
    }
  }
  const IconGamma& gamma = IconGamma::haiku();
  const bool short_form = digits == 3 || digits == 4;
  std::string result = "#";
  for (std::size_t component = 0;
       component < (digits == 3 || digits == 6 ? 3U : 4U); component++) {
    int byte = 0;
    if (short_form) {
      const int digit = hex_digit(value[1 + component]);
      byte = digit * 16 + digit;
    } else {
      byte = hex_digit(value[1 + (component * 2)]) * 16 +
             hex_digit(value[2 + (component * 2)]);
    }
    // the alpha stays
    const int out =
        component < 3 ? gamma.dir.at(static_cast<std::size_t>(byte)) : byte;
    result += hex[static_cast<std::size_t>(out / 16)];
    result += hex[static_cast<std::size_t>(out % 16)];
  }
  return result;
}

// \a text without its leading white space.
void skip_spaces(std::string_view& text) {
  while (!text.empty() && is_space(text.front())) {
    text.remove_prefix(1);
  }
}

// The number, or percentage of 255, at the start of \a inner after white
// space, which it removes from \a inner; std::nullopt if there is none.
// Workaround (libc++ before LLVM 20, Xcode's): parsed by hand; it has no
// from_chars() for floats.
std::optional<double> read_component(std::string_view& inner) {
  skip_spaces(inner);
  std::size_t end = 0;
  while (end < inner.size() &&
         ((inner[end] >= '0' && inner[end] <= '9') || inner[end] == '.')) {
    end++;
  }
  if (end == 0) {
    return std::nullopt;
  }
  double number = 0;
  double fraction = 0;
  bool point = false;
  for (const char c : inner.substr(0, end)) {
    if (c == '.') {
      if (point) {
        return std::nullopt;
      }
      point = true;
      fraction = 1;
    } else if (point) {
      fraction /= 10;
      number += (c - '0') * fraction;
    } else {
      number = number * 10 + (c - '0');
    }
  }
  inner.remove_prefix(end);
  if (!inner.empty() && inner.front() == '%') {
    number = number * 255 / 100;
    inner.remove_prefix(1);
  }
  return number;
}

// "rgb(r, g, b)" or "rgba(r, g, b, a)" with numbers or percentages in
// linear light, the components as whole numbers; else std::nullopt.
std::optional<std::string> linear_rgb(std::string_view value) {
  const std::size_t open = value.find('(');
  if (open == std::string_view::npos || value.back() != ')') {
    return std::nullopt;
  }
  std::string name;
  for (const char c : value.substr(0, open)) {
    name += lower(c);
  }
  if (name != "rgb" && name != "rgba") {
    return std::nullopt;
  }
  std::string_view inner = value.substr(open + 1, value.size() - open - 2);
  const IconGamma& gamma = IconGamma::haiku();
  std::string result = name + "(";
  for (int component = 0; component < 3; component++) {
    const std::optional<double> number = read_component(inner);
    if (!number) {
      return std::nullopt;
    }
    result +=
        std::to_string(gamma.dir.at(rounded_byte(std::min(*number, 255.0))));
    skip_spaces(inner);
    if (component < 2) {
      if (inner.empty() || inner.front() != ',') {
        return std::nullopt;
      }
      inner.remove_prefix(1);
      result += ",";
    }
  }
  // the alpha, if any, stays as written
  result += std::string(inner) + ")";
  return result;
}

std::optional<std::string> linear_color(std::string_view value) {
  while (!value.empty() && is_space(value.front())) {
    value.remove_prefix(1);
  }
  while (!value.empty() && is_space(value.back())) {
    value.remove_suffix(1);
  }
  if (value.empty()) {
    return std::nullopt;
  }
  if (value[0] == '#') {
    return linear_hex(value);
  }
  return linear_rgb(value);
}

// Whether \a text at \a at starts the property \a name, not inside a
// longer name ("fill" in "fill-opacity" or "data-fill").
bool name_at(std::string_view text, std::size_t at, std::string_view name) {
  if (at > text.size() || !text.substr(at).starts_with(name)) {
    return false;
  }
  if (at > 0) {
    const char before = text[at - 1];
    if (before == '-' || before == '_' || (before >= 'a' && before <= 'z') ||
        (before >= 'A' && before <= 'Z') || (before >= '0' && before <= '9')) {
      return false;
    }
  }
  return true;
}

// The color property that starts at \a at in \a svg; empty if none does.
std::string_view property_at(std::string_view svg, std::size_t at) {
  for (const std::string_view name : color_properties) {
    if (name_at(svg, at, name)) {
      return name;
    }
  }
  return {};
}

// Where a property's value starts and ends in the text.
struct ValueSpan {
  std::size_t start = std::string_view::npos;
  std::size_t end = std::string_view::npos;
};

// The value of the property whose name ends at \a at in \a svg: = and a
// quoted value (an attribute) or : and a value up to ; " ' } or < (a
// declaration); a start of npos if there is none.
ValueSpan value_after(std::string_view svg, std::size_t at) {
  ValueSpan span;
  while (at < svg.size() && is_space(svg[at])) {
    at++;
  }
  if (at < svg.size() && svg[at] == '=') {
    at++;
    while (at < svg.size() && is_space(svg[at])) {
      at++;
    }
    if (at < svg.size() && (svg[at] == '"' || svg[at] == '\'')) {
      const std::size_t close = svg.find(svg[at], at + 1);
      if (close != std::string_view::npos) {
        span.start = at + 1;
        span.end = close;
      }
    }
  } else if (at < svg.size() && svg[at] == ':') {
    span.start = at + 1;
    span.end = svg.find_first_of(";\"'}<", span.start);
    if (span.end == std::string_view::npos) {
      span.end = svg.size();
    }
  }
  return span;
}

// Appends the property value \a value to \a result, its color in linear
// light if it is one.
void append_linear_value(std::string& result, std::string_view value) {
  // "!important" and the like stay after the color
  const std::size_t bang = value.find('!');
  const std::string_view color = value.substr(0, bang);
  if (const auto linear = linear_color(color)) {
    result += *linear;
    if (bang != std::string_view::npos) {
      result += " " + std::string(value.substr(bang));
    }
  } else {
    result += value;
  }
}

}  // namespace

const IconGamma& IconGamma::haiku() {
  static const IconGamma table = [] {
    // agg::gamma_lut<int8u, int8u>(2.2)
    IconGamma made{};
    for (std::size_t i = 0; i < 256; i++) {
      const double value = static_cast<double>(i) / 255.0;
      made.dir.at(i) = rounded_byte(std::pow(value, 2.2) * 255.0);
      made.inv.at(i) = rounded_byte(std::pow(value, 1.0 / 2.2) * 255.0);
    }
    return made;
  }();
  return table;
}

std::string linearize_colors(std::string_view svg) {
  std::string result;
  result.reserve(svg.size());
  std::size_t i = 0;
  while (i < svg.size()) {
    const std::string_view property = property_at(svg, i);
    if (property.empty()) {
      result += svg[i++];
      continue;
    }
    // the property, then = and a quoted value (an attribute) or : and a
    // value up to ; " ' } or < (a declaration)
    const auto [start, end] = value_after(svg, i + property.size());
    if (start == std::string_view::npos) {
      result += svg.substr(i, property.size());
      i += property.size();
      continue;
    }
    const std::string_view value = svg.substr(start, end - start);
    result += svg.substr(i, start - i);
    append_linear_value(result, value);
    i = end;
  }
  return result;
}

}  // namespace ngui::svg::details
