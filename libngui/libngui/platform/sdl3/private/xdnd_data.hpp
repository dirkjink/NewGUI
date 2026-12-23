/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What NewGUI's XDND reads of another program's data: the values of its
// properties, the types it offers and the pieces its data comes in. Without
// Xlib and SDL, so that a fuzz target and the sanitizers reach it
// (xdnd_data.fuzz.cpp); x11_drop_target.cpp and x11_drag_source.cpp get the
// properties from the X server.

#include <libngui/private/foundation/byte_view.hpp>

#include <cstddef>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::platform::details {

// A property as XGetWindowProperty() gives it. The other program chose the
// type, the format and the bytes: nothing about them may be assumed.
struct PropertyValue {
  unsigned long type = 0;   // an atom, 0 (None) without the property
  int format = 0;           // bits of an item: 8, 16 or 32
  unsigned long count = 0;  // of items
  // the items: bytes, shorts or, for 32 bits, longs; may be null
  const unsigned char* data = nullptr;
  bool more = false;  // the property holds more than was read
};

// The items of a property of format 32, which Xlib gives as an array of long
// (atoms and windows are unsigned long); none for another format, whose array
// is shorter than count longs.
inline std::span<const unsigned long> longs_of(const PropertyValue& value) {
  if (value.data == nullptr || value.format != 32) {
    return {};
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return {reinterpret_cast<const unsigned long*>(value.data), value.count};
}

// The bytes of a property of format 8; none for another format.
inline std::span<const std::byte> bytes_of(const PropertyValue& value) {
  if (value.data == nullptr || value.format != 8) {
    return {};
  }
  return {ngui::details::byte_pointer<std::byte>(value.data), value.count};
}

// The MIME type of an offered type with the name \a name, empty for one
// without.
inline std::string mime_of(std::string_view name) {
  // with parameters or without; "text/plain-x" is another type
  if (name == "UTF8_STRING" || name == "text/plain" ||
      name.starts_with("text/plain;")) {
    return "text/plain";
  }
  if (name.find('/') != std::string_view::npos) {
    return std::string(name.substr(0, name.find(';')));
  }
  return {};
}

// The types to ask for, with their MIME types.
using WantedTypes = std::deque<std::pair<unsigned long, std::string>>;

// Adds the offered \a type with the name \a name to \a wanted: each MIME type
// once, in the source's order; text as UTF-8 where the source offers it. A
// type without a MIME type is left out.
inline void want_type(WantedTypes& wanted, unsigned long type,
                      std::string_view name) {
  std::string mime = mime_of(name);
  if (mime.empty()) {
    return;
  }
  for (auto& [other, other_mime] : wanted) {
    if (other_mime == mime) {
      if (name == "UTF8_STRING" ||
          name.find("utf-8") != std::string_view::npos) {
        other = type;
      }
      return;
    }
  }
  wanted.emplace_back(type, std::move(mime));
}

// The data of one type coming in pieces (INCR), \a limit bytes at most:
// beyond that the pieces so far are freed and the rest is taken without
// keeping it, so that the source still ends the transfer.
class IncomingPieces {
 public:
  explicit IncomingPieces(std::size_t limit) : limit_(limit) {}

  // Takes the next piece; whether it was the empty one that ends the data.
  bool take(const PropertyValue& piece) {
    const std::span<const std::byte> bytes = bytes_of(piece);
    if (!bytes.empty() && !refused_) {
      if (piece.more || bytes.size() > limit_ - data_.size()) {
        refused_ = true;
        std::vector<std::byte>().swap(data_);
      } else {
        data_.insert(data_.end(), bytes.begin(), bytes.end());
      }
    }
    return piece.count == 0 && !piece.more;
  }

  // The data, none if there was too much of it. Begins anew.
  std::optional<std::vector<std::byte>> release() {
    std::optional<std::vector<std::byte>> result;
    if (!refused_) {
      result = std::move(data_);
    }
    clear();
    return result;
  }

  // Begins anew, without what came.
  void clear() {
    refused_ = false;
    std::vector<std::byte>().swap(data_);
  }

 private:
  std::size_t limit_;
  bool refused_ = false;
  std::vector<std::byte> data_;
};

}  // namespace ngui::platform::details
