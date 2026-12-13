/*
 * Copyright 2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/Size.h (commit b1d497bb69). Internal
 * to the compatibility layer (specification 17): Haiku's inclusive BRect, never
 * part of the public API.
 *
 * NewGUI changes:
 * - The copy constructor and assignment are defaulted instead of copying
 *   each member by hand: the same effect, and BSize is trivially copyable,
 *   so passing it by value, as Haiku's signatures do, costs no call.
 */
#pragma once

#include <libngui/layout/layout_utils.hpp>

#include <cstdint>

#include <limits.h>

namespace ngui::compat {

class Size {
 public:
  float width;
  float height;

  inline Size();
  Size(const Size& other) = default;
  inline Size(float width, float height);

  inline void set(float width, float height);
  inline void set_width(float width);
  inline void set_height(float height);

  [[nodiscard]] inline std::int32_t integer_width() const;
  [[nodiscard]] inline std::int32_t integer_height() const;

  [[nodiscard]] inline bool is_width_set() const;
  [[nodiscard]] inline bool is_height_set() const;

  inline bool operator==(const Size& other) const;
  inline bool operator!=(const Size& other) const;

  Size& operator=(const Size& other) = default;
};

inline Size::Size() : width(layout::size_unset), height(layout::size_unset) {}

inline Size::Size(float width, float height) : width(width), height(height) {}

inline void Size::set(float new_width, float new_height) {
  // Parameters renamed: MSVC warns that they hide the members (C4458).
  width = new_width;
  height = new_height;
}

inline void Size::set_width(float new_width) { width = new_width; }

inline void Size::set_height(float new_height) { height = new_height; }

inline std::int32_t Size::integer_width() const { return (std::int32_t)width; }

inline std::int32_t Size::integer_height() const {
  return (std::int32_t)height;
}

inline bool Size::is_width_set() const { return width != layout::size_unset; }

inline bool Size::is_height_set() const { return height != layout::size_unset; }

inline bool Size::operator==(const Size& other) const {
  return (width == other.width && height == other.height);
}

inline bool Size::operator!=(const Size& other) const {
  return !(*this == other);
}

}  // namespace ngui::compat
