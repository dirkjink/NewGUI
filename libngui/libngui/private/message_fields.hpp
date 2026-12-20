/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the translation units of Message share (message.cpp, message_*.cpp):
// the names of the scripting fields and the text of a type code. Included
// by these files only.

#include <libngui/message.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace ngui::details {

// The fields of scripting (Haiku: B_SPECIFIER_ENTRY, B_PROPERTY_ENTRY,
// B_PROPERTY_NAME_ENTRY).
inline constexpr std::string_view specifier_field = "specifiers";
inline constexpr std::string_view property_field = "property";
inline constexpr std::string_view name_field = "name";

inline std::string code_text(TypeCode type) {
  const auto code = static_cast<std::uint32_t>(type);
  std::string text = "'";
  for (int shift = 24; shift >= 0; shift -= 8) {
    const auto c = static_cast<char>((code >> shift) & 0xff);
    text += c >= 0x20 && c < 0x7f ? c : '?';
  }
  return text + "'";
}

}  // namespace ngui::details
