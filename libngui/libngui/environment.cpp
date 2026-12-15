/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/private/environment.hpp>

#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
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
