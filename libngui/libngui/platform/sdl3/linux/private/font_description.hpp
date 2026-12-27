// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// GNOME's settings write a font as Pango does: "Ubuntu Sans 11",
// "Noto Sans,Cantarell Medium 10.5", "Inter 11 @wght=450".

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

namespace ngui::platform::details {

/// The family of the font \a description names, the first of several, with its
/// style after it if it has one, without size, variations and features; empty
/// for none.
[[nodiscard]] inline std::string name_of_font_description(
    std::string_view description) {
  const auto trim = [](std::string_view text) {
    const std::size_t first = text.find_first_not_of(' ');
    return first == std::string_view::npos
               ? std::string_view{}
               : text.substr(first, text.find_last_not_of(' ') - first + 1);
  };
  std::string_view name = description;
  name = trim(name.substr(0, name.find_first_of("@#")));
  // the size: a number, or one in pixels, after the name
  const std::size_t space = name.rfind(' ');
  std::string_view size =
      name.substr(space == std::string_view::npos ? 0 : space + 1);
  if (size.ends_with("px")) {
    size.remove_suffix(2);
  }
  if (!size.empty() && std::ranges::all_of(size, [](char character) {
        return (character >= '0' && character <= '9') || character == '.';
      })) {
    name = trim(name.substr(0, space == std::string_view::npos ? 0 : space));
  }
  // of a list, "First,Second Medium", the first family alone
  return std::string(trim(name.substr(0, name.find(','))));
}

}  // namespace ngui::platform::details
