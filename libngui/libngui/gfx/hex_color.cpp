/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/private/hex_color.hpp>

#include <libngui/gfx/color.hpp>

#include <array>
#include <charconv>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <system_error>

namespace ngui::gfx::details {

std::optional<Color> parse_hex_color(std::string_view text) {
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
  return Color::from_rgba8(rgb[0], rgb[1], rgb[2], 255);
}

}  // namespace ngui::gfx::details
