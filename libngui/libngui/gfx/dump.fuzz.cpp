/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>

namespace {

// A strict JSON parser that only answers "well-formed or not" (RFC 8259):
// objects, arrays, strings with valid escapes and UTF-8, numbers, true,
// false, null.
class JsonChecker {
 public:
  JsonChecker(std::string_view text);

  bool is_valid();

 private:
  bool value(int depth);
  bool object(int depth);
  bool array(int depth);
  bool string();
  bool skip_escape();
  bool number();
  bool literal(std::string_view word);
  bool utf8();
  [[nodiscard]] char peek() const;

  std::string_view text_;
  std::size_t at_ = 0;
};

JsonChecker::JsonChecker(std::string_view text) : text_(text) {}

bool JsonChecker::is_valid() { return value(0) && at_ == text_.size(); }

char JsonChecker::peek() const {
  return at_ < text_.size() ? text_[at_] : '\0';
}

bool JsonChecker::value(int depth) {
  if (depth > 200) {
    return false;
  }
  switch (peek()) {
    case '{':
      return object(depth);
    case '[':
      return array(depth);
    case '"':
      return string();
    case 't':
      return literal("true");
    case 'f':
      return literal("false");
    case 'n':
      return literal("null");
    default:
      return number();
  }
}

// Reads an object at its '{' whose members are at the given depth plus one.
bool JsonChecker::object(int depth) {
  at_++;
  if (peek() == '}') {
    at_++;
    return true;
  }
  while (true) {
    if (!string() || peek() != ':') {
      return false;
    }
    at_++;
    if (!value(depth + 1)) {
      return false;
    }
    if (peek() == '}') {
      at_++;
      return true;
    }
    if (peek() != ',') {
      return false;
    }
    at_++;
  }
}

// Reads an array at its '[' whose elements are at the given depth plus one.
bool JsonChecker::array(int depth) {
  at_++;
  if (peek() == ']') {
    at_++;
    return true;
  }
  while (true) {
    if (!value(depth + 1)) {
      return false;
    }
    if (peek() == ']') {
      at_++;
      return true;
    }
    if (peek() != ',') {
      return false;
    }
    at_++;
  }
}

bool JsonChecker::string() {
  if (peek() != '"') {
    return false;
  }
  at_++;
  while (at_ < text_.size()) {
    const auto c = static_cast<unsigned char>(text_[at_]);
    if (c == '"') {
      at_++;
      return true;
    }
    if (c < 0x20) {
      return false;
    }
    if (c == '\\') {
      if (!skip_escape()) {
        return false;
      }
    } else if (c >= 0x80) {
      if (!utf8()) {
        return false;
      }
    } else {
      at_++;
    }
  }
  return false;
}

// Reads an escape at its backslash: a u with four hex digits or one of the
// single characters.
bool JsonChecker::skip_escape() {
  at_++;
  const char escape = peek();
  if (escape == 'u') {
    for (int i = 0; i < 4; i++) {
      at_++;
      const char h = peek();
      if (!((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') ||
            (h >= 'A' && h <= 'F'))) {
        return false;
      }
    }
  } else if (std::string_view("\"\\/bfnrt").find(escape) ==
                 std::string_view::npos ||
             escape == '\0') {
    return false;
  }
  at_++;
  return true;
}

bool JsonChecker::utf8() {
  const auto byte = [&](std::size_t i) {
    return at_ + i < text_.size() ? static_cast<unsigned char>(text_[at_ + i])
                                  : 0U;
  };
  const unsigned first = byte(0);
  std::size_t length = 0;
  if ((first & 0xe0) == 0xc0) {
    length = 2;
  } else if ((first & 0xf0) == 0xe0) {
    length = 3;
  } else if ((first & 0xf8) == 0xf0) {
    length = 4;
  }
  if (length == 0) {
    return false;
  }
  for (std::size_t i = 1; i < length; i++) {
    if ((byte(i) & 0xc0) != 0x80) {
      return false;
    }
  }
  at_ += length;
  return true;
}

bool JsonChecker::number() {
  const std::size_t start = at_;
  if (peek() == '-') {
    at_++;
  }
  if (peek() == '0') {
    at_++;
  } else if (peek() >= '1' && peek() <= '9') {
    while (peek() >= '0' && peek() <= '9') {
      at_++;
    }
  } else {
    return false;
  }
  if (peek() == '.') {
    at_++;
    if (!(peek() >= '0' && peek() <= '9')) {
      return false;
    }
    while (peek() >= '0' && peek() <= '9') {
      at_++;
    }
  }
  return at_ > start;
}

bool JsonChecker::literal(std::string_view word) {
  if (text_.substr(at_, word.size()) != word) {
    return false;
  }
  at_ += word.size();
  return true;
}

}  // namespace

LIBNGUI_FUZZ_TARGET(Dump) {
  // What is tested: dump_text() and dump_json() of every list deserialize()
  // accepts from arbitrary bytes.
  // Success criteria: Neither crashes (checked by the sanitizers); the JSON
  // is well-formed according to a strict parser; the text is not empty and
  // ends with a newline.
  // Why it matters: Dumps of lists from outside are how one looks at a
  // suspicious remote-rendering stream; the JSON form is read by tools,
  // so it must stay valid whatever the list contains.
  //
  // Given
  const auto list = ngui::gfx::DisplayList::deserialize(std::as_bytes(data));
  if (!list.has_value()) {
    return;
  }

  // When
  const std::string text = ngui::gfx::dump_text(**list);
  const std::string json = ngui::gfx::dump_json(**list);

  // Then
  LIBNGUI_FUZZ_CHECK(!text.empty() && text.back() == '\n');
  LIBNGUI_FUZZ_CHECK(JsonChecker(json).is_valid());
}
