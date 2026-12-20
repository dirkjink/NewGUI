/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Message that handles the text form of a message: the text of its
// values, print_to_stream() and to_string(). The other parts are in message.cpp
// and the other message_*.cpp files.

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/message_fields.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <expected>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace ngui {

namespace {

// Appends the text of the geometry value \a value (Point, Rect, Size or
// Color) to \a text.
template <typename T>
void append_geometry_text(std::string& text, const T& value) {
  if constexpr (std::is_same_v<T, gfx::Point>) {
    text += std::format(" ({:g} {:g})", static_cast<double>(value.x),
                        static_cast<double>(value.y));
  } else if constexpr (std::is_same_v<T, gfx::Rect>) {
    text += std::format(" [{:g} {:g} {:g} {:g}]", static_cast<double>(value.x0),
                        static_cast<double>(value.y0),
                        static_cast<double>(value.x1),
                        static_cast<double>(value.y1));
  } else if constexpr (std::is_same_v<T, gfx::Size>) {
    text += std::format(" {:g}x{:g}", static_cast<double>(value.w),
                        static_cast<double>(value.h));
  } else {
    text +=
        std::format(" ({:g} {:g} {:g} {:g})", static_cast<double>(value.r),
                    static_cast<double>(value.g), static_cast<double>(value.b),
                    static_cast<double>(value.a));
  }
}

// Appends the text of the nested message \a message to \a text, indented.
void append_nested_text(std::string& text, const Message& message) {
  const std::string nested = message.to_string();
  std::string indented;
  for (const char c : nested) {
    indented += c;
    if (c == '\n') {
      indented += "  ";
    }
  }
  text += " " + indented.substr(0, indented.size() - 2);
  text.pop_back();
}

// Appends the text of the item value \a value to \a text (to_string()).
// \a value in double quotes, as C writes a string: a quote, a backslash and
// the control characters escaped, so that a value with a quote or a line
// break cannot be taken for the next item or field. UTF-8 stays as it is.
void append_quoted_text(std::string& text, std::string_view value) {
  text += " \"";
  for (const char c : value) {
    switch (c) {
      case '"':
        text += "\\\"";
        break;
      case '\\':
        text += "\\\\";
        break;
      case '\n':
        text += "\\n";
        break;
      case '\r':
        text += "\\r";
        break;
      case '\t':
        text += "\\t";
        break;
      default:
        if (const auto byte = static_cast<unsigned char>(c);
            byte < 0x20 || byte == 0x7f) {
          text += std::format("\\x{:02x}", byte);
        } else {
          text += c;
        }
        break;
    }
  }
  text += '"';
}

template <typename T>
void append_value_text(std::string& text, const T& value) {
  if constexpr (std::is_same_v<T, bool>) {
    text += value ? " true" : " false";
  } else if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
    text += std::format(" {}", static_cast<std::int64_t>(value));
  } else if constexpr (std::is_unsigned_v<T>) {
    text += std::format(" {}", static_cast<std::uint64_t>(value));
  } else if constexpr (std::is_floating_point_v<T>) {
    text += std::format(" {:g}", static_cast<double>(value));
  } else if constexpr (std::is_same_v<T, std::string>) {
    append_quoted_text(text, value);
  } else if constexpr (std::is_same_v<T, gfx::Point> ||
                       std::is_same_v<T, gfx::Rect> ||
                       std::is_same_v<T, gfx::Size> ||
                       std::is_same_v<T, gfx::Color>) {
    append_geometry_text(text, value);
  } else if constexpr (std::is_same_v<T, const void*>) {
    text += std::format(" {}", value);
  } else if constexpr (std::is_same_v<T, layout::Alignment>) {
    text += std::format(" ({} {})", static_cast<int>(value.horizontal),
                        static_cast<int>(value.vertical));
  } else if constexpr (std::is_same_v<T, Messenger>) {
    text += value.is_valid() ? " messenger" : " invalid messenger";
  } else if constexpr (std::is_same_v<T, std::shared_ptr<const Message>>) {
    append_nested_text(text, *value);
  } else {
    text += " " + std::to_string(value.size()) + " bytes";
  }
}

}  // namespace

void Message::print_to_stream() const {
  std::fputs(to_string().c_str(), stdout);
  std::fflush(stdout);
}

std::string Message::to_string() const {
  std::string text =
      "BMessage(" + details::code_text(static_cast<TypeCode>(what)) + ") {\n";
  for (const Field& field : fields_) {
    text += "  " + field.name + " " + details::code_text(field.type) + ":";
    for (const Item& item : field.items) {
      std::visit([&](const auto& value) { append_value_text(text, value); },
                 item);
    }
    text += "\n";
  }
  return text + "}\n";
}

}  // namespace ngui
