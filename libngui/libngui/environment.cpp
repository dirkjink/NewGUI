/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/environment.hpp>

#include <libngui/gfx/color.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace ngui::details {

std::optional<std::string> environment_variable(const char* name) {
#ifdef _MSC_VER
  char* value = nullptr;
  std::size_t length = 0;
  if (_dupenv_s(&value, &length, name) != 0 || value == nullptr) {
    return std::nullopt;
  }
  std::string copy(value);
  std::free(value);
  return copy;
#else
  const char* value = std::getenv(name);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string(value);
#endif
}

bool equals_ignoring_case(std::string_view a, std::string_view b) {
  const auto lower = [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  };
  return std::ranges::equal(
      a, b, [&lower](char x, char y) { return lower(x) == lower(y); });
}

void warn_unknown_value(const char* name, std::string_view value,
                        std::string_view expected) {
  static std::mutex lock;
  static std::set<std::string, std::less<>> warned;
  {
    const std::scoped_lock guard(lock);
    if (!warned.emplace(name).second) {
      return;
    }
  }
  std::fputs(std::format("ngui: {} = \"{}\": unknown, not {}; ignored\n", name,
                         value, expected)
                 .c_str(),
             stderr);
}

namespace {

// "a, b or c" for the warning.
std::string listed(std::span<const std::string_view> choices) {
  std::string text;
  for (std::size_t i = 0; i < choices.size(); i++) {
    if (i > 0) {
      text += i + 1 == choices.size() ? " or " : ", ";
    }
    text += choices[i];
  }
  return text;
}

}  // namespace

std::optional<std::size_t> choice_value(
    const char* name, const std::optional<std::string>& value,
    std::span<const std::string_view> choices) {
  if (!value.has_value() || value->empty()) {
    return std::nullopt;
  }
  for (std::size_t i = 0; i < choices.size(); i++) {
    if (equals_ignoring_case(*value, choices[i])) {
      return i;
    }
  }
  warn_unknown_value(name, *value, listed(choices));
  return std::nullopt;
}

std::optional<std::size_t> environment_choice(
    const char* name, std::span<const std::string_view> choices) {
  return choice_value(name, environment_variable(name), choices);
}

bool switch_value(const char* name, const std::optional<std::string>& value) {
  static constexpr std::array<std::string_view, 8> words = {
      "1", "true", "yes", "on", "0", "false", "no", "off"};
  const std::optional<std::size_t> index = choice_value(name, value, words);
  return index.has_value() && *index < 4;
}

bool environment_switch(const char* name) {
  return switch_value(name, environment_variable(name));
}

std::optional<gfx::Color> parse_hex_color(std::string_view text) {
  if (text.size() != 7 || text[0] != '#') {
    return std::nullopt;
  }
  std::array<std::uint8_t, 3> rgb{};
  std::string_view digits = text.substr(1);
  for (std::uint8_t& component : rgb) {
    const std::string_view pair = digits.substr(0, 2);
    const auto [end, error] =
        std::from_chars(std::to_address(pair.begin()),
                        std::to_address(pair.end()), component, 16);
    if (error != std::errc() || end != std::to_address(pair.end())) {
      return std::nullopt;
    }
    digits.remove_prefix(2);
  }
  return gfx::Color::from_rgba8(rgb[0], rgb[1], rgb[2], 255);
}

}  // namespace ngui::details
