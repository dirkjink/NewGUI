/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <concepts>
#include <cstddef>
#include <span>
#include <string_view>

namespace ngui::details {

// A one-byte type of text or raw bytes: char, unsigned char and std::byte,
// through which any object may be read ([basic.lval]), and the types that
// C libraries use for text, which are unsigned char on every supported
// compiler (std::uint8_t, FcChar8, utf8_t), and char8_t.
template <typename T>
concept byte_like = sizeof(T) == 1 && !std::same_as<T, bool> &&
                    (std::integral<T> || std::same_as<T, std::byte>);

// \a pointer as a pointer to another one-byte type, to the same memory:
// text and byte buffers handed between NewGUI (std::byte, char) and C
// libraries (unsigned char, std::uint8_t).
template <byte_like To, byte_like From>
const To* byte_pointer(const From* pointer) {
  // The same bytes, seen as another one-byte type (byte_like).
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const To*>(pointer);
}

// \a bytes as elements of another one-byte type.
template <byte_like To, byte_like From>
std::span<const To> bytes_as(std::span<const From> bytes) {
  return {byte_pointer<To>(bytes.data()), bytes.size()};
}

// \a bytes as text, without a copy.
template <byte_like From>
std::string_view as_chars(std::span<const From> bytes) {
  return {byte_pointer<char>(bytes.data()), bytes.size()};
}

// \a text as elements of a one-byte type, without a copy.
template <byte_like To>
std::span<const To> bytes_of(std::string_view text) {
  return bytes_as<To>(std::span(text));
}

// \a text as bytes, without a copy.
inline std::span<const std::byte> as_byte_span(std::string_view text) {
  return std::as_bytes(std::span(text));
}

}  // namespace ngui::details
