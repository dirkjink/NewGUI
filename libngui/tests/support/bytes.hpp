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
#include <type_traits>

// The tests build against the installed package too, which has no private
// headers: these are the test's own copies of what the library's
// private/foundation/byte_view.hpp and private/foundation/function_symbol.hpp
// give it.
namespace ngui::test {

// A one-byte type of text or raw bytes: char, unsigned char and std::byte,
// through which any object may be read ([basic.lval]), and the types that
// C libraries use for text, which are unsigned char on every supported
// compiler (std::uint8_t), and char8_t.
template <typename T>
concept byte_like = sizeof(T) == 1 && !std::same_as<T, bool> &&
                    (std::integral<T> || std::same_as<T, std::byte>);

// \a pointer as a pointer to another one-byte type, to the same memory.
template <byte_like To, byte_like From>
const To* byte_pointer(const From* pointer) {
  // The same bytes, seen as another one-byte type (byte_like).
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const To*>(pointer);
}

// \a text as elements of a one-byte type, without a copy.
template <byte_like To>
std::span<const To> bytes_of(std::string_view text) {
  return {byte_pointer<To>(std::span(text).data()), text.size()};
}

// \a symbol, the address of a function looked up by its name
// (eglGetProcAddress()), as a pointer to the function's type.
template <typename Function, typename Symbol>
Function function_from_symbol(Symbol symbol) {
  static_assert(std::is_function_v<std::remove_pointer_t<Function>>);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<Function>(symbol);
}

// \a values as the data of an X11 property, which Xlib takes as unsigned
// char*: an array of long for format 32.
template <typename T>
const unsigned char* property_data(const T* values) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const unsigned char*>(values);
}

// The data of a property of format 32, which Xlib gives as an array of
// long, as values of \a T, which has the size of long (Atom).
template <typename T>
const T* property_values(const unsigned char* data) {
  static_assert(sizeof(T) == sizeof(long));
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const T*>(data);
}

}  // namespace ngui::test
