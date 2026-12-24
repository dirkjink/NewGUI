/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Text that must be well-formed UTF-8 where it leaves NewGUI: libdbus ends
// the process over a string that is not, AccessKit's bindings convert such a
// string and change its length. Strings come from applications, file names
// and the C library's locale data, so they may hold any bytes.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace ngui::details {

// Whether \a byte continues a UTF-8 sequence, so that no character begins
// there.
constexpr bool is_utf8_continuation(char byte) {
  return (static_cast<unsigned char>(byte) & 0xc0) == 0x80;
}

// A character decoded from UTF-8: its code point and the number of bytes of
// its sequence, 1 to 4; a length of 0 if the bytes are no well-formed
// sequence.
struct Utf8Character {
  std::uint32_t code_point;
  std::size_t length;
};

// The well-formed UTF-8 sequence at \a at of \a text (inside it); a length
// of 0 if the byte there begins none: a stray continuation byte, a sequence
// that is cut off, an overlong form, a surrogate or a value above U+10FFFF.
inline Utf8Character utf8_character_at(std::string_view text, std::size_t at) {
  constexpr Utf8Character none{.code_point = 0, .length = 0};
  const auto byte = [&text](std::size_t i) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(text[i]));
  };
  const std::uint32_t first = byte(at);
  if (first < 0x80) {
    return {.code_point = first, .length = 1};
  }
  std::size_t length = 0;
  std::uint32_t value = 0;
  std::uint32_t minimum = 0;
  if ((first & 0xe0) == 0xc0) {
    length = 2;
    value = first & 0x1f;
    minimum = 0x80;
  } else if ((first & 0xf0) == 0xe0) {
    length = 3;
    value = first & 0x0f;
    minimum = 0x800;
  } else if ((first & 0xf8) == 0xf0) {
    length = 4;
    value = first & 0x07;
    minimum = 0x10000;
  } else {
    return none;
  }
  if (text.size() - at < length) {
    return none;
  }
  for (std::size_t i = 1; i < length; i++) {
    if (!is_utf8_continuation(text[at + i])) {
      return none;
    }
    value = (value << 6) | (byte(at + i) & 0x3f);
  }
  if (value < minimum || value > 0x10ffff ||
      (value >= 0xd800 && value <= 0xdfff)) {
    return none;
  }
  return {.code_point = value, .length = length};
}

// The number of bytes of the well-formed UTF-8 sequence at \a at of \a text
// (inside it), 1 to 4; 0 if the byte there begins none (utf8_character_at()).
inline std::size_t utf8_sequence_length(std::string_view text, std::size_t at) {
  return utf8_character_at(text, at).length;
}

// Whether \a text is well-formed UTF-8 all through.
inline bool is_well_formed_utf8(std::string_view text) {
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t length = utf8_sequence_length(text, at);
    if (length == 0) {
      return false;
    }
    at += length;
  }
  return true;
}

// \a text as well-formed UTF-8: every byte that belongs to no well-formed
// sequence becomes U+FFFD (the replacement character), everything else
// stays as it is.
inline std::string well_formed_utf8(std::string_view text) {
  std::string result;
  result.reserve(text.size());
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t length = utf8_sequence_length(text, at);
    if (length == 0) {
      result += "\xef\xbf\xbd";
      at++;
      continue;
    }
    result.append(text.substr(at, length));
    at += length;
  }
  return result;
}

// Appends the code point \a c, up to U+10FFFF, to \a out as UTF-8.
inline void append_utf8(std::string& out, std::uint32_t c) {
  if (c < 0x80) {
    out += static_cast<char>(c);
  } else if (c < 0x800) {
    out += static_cast<char>(0xc0 | (c >> 6));
    out += static_cast<char>(0x80 | (c & 0x3f));
  } else if (c < 0x10000) {
    out += static_cast<char>(0xe0 | (c >> 12));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
    out += static_cast<char>(0x80 | (c & 0x3f));
  } else {
    out += static_cast<char>(0xf0 | (c >> 18));
    out += static_cast<char>(0x80 | ((c >> 12) & 0x3f));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
    out += static_cast<char>(0x80 | (c & 0x3f));
  }
}

}  // namespace ngui::details
