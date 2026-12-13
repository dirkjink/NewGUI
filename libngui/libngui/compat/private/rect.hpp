/*
 * Copyright 2001-2012, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/Rect.h (commit b1d497bb69). Internal
 * to the compatibility layer (specification 17): Haiku's inclusive BRect, never
 * part of the public API.
 *
 * NewGUI changes:
 * - The copy constructor and assignment are defaulted instead of copying
 *   each member by hand: the same effect, and BRect is trivially copyable,
 *   so passing it by value, as Haiku's signatures do, costs no call.
 */
#pragma once

#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/size.hpp>

#include <math.h>

namespace ngui::compat {

class Rect {
 public:
  float left;
  float top;
  float right;
  float bottom;

  Rect();
  Rect(const Rect& other) = default;
  Rect(float left, float top, float right, float bottom);
  Rect(Point left_top, Point right_bottom);
  Rect(Point left_top, Size size);
  Rect(float side);
  Rect(float width, float height);

  Rect& operator=(const Rect& other) = default;
  void set(float left, float top, float right, float bottom);

  void print_to_stream() const;

  [[nodiscard]] Point left_top() const;
  [[nodiscard]] Point right_bottom() const;
  [[nodiscard]] Point left_bottom() const;
  [[nodiscard]] Point right_top() const;

  void set_left_top(Point point);
  void set_right_bottom(Point point);
  void set_left_bottom(Point point);
  void set_right_top(Point point);

  // Transformation
  void inset_by(Point point);
  void inset_by(float dx, float dy);
  void offset_by(Point point);
  void offset_by(float dx, float dy);
  void offset_to(Point point);
  void offset_to(float x, float y);

  // Expression transformations
  Rect& inset_by_self(Point point);
  Rect& inset_by_self(float dx, float dy);
  [[nodiscard]] Rect inset_by_copy(Point point) const;
  [[nodiscard]] Rect inset_by_copy(float dx, float dy) const;
  Rect& offset_by_self(Point point);
  Rect& offset_by_self(float dx, float dy);
  [[nodiscard]] Rect offset_by_copy(Point point) const;
  [[nodiscard]] Rect offset_by_copy(float dx, float dy) const;
  Rect& offset_to_self(Point point);
  Rect& offset_to_self(float x, float y);
  [[nodiscard]] Rect offset_to_copy(Point point) const;
  [[nodiscard]] Rect offset_to_copy(float x, float y) const;

  // Comparison
  bool operator==(Rect other) const;
  bool operator!=(Rect other) const;

  // Intersection and union
  Rect operator&(Rect other) const;
  Rect operator|(Rect other) const;

  [[nodiscard]] bool is_valid() const;
  [[nodiscard]] float width() const;
  [[nodiscard]] std::int32_t integer_width() const;
  [[nodiscard]] float height() const;
  [[nodiscard]] std::int32_t integer_height() const;
  [[nodiscard]] compat::Size size() const;

  [[nodiscard]] bool intersects(Rect rect) const;
  [[nodiscard]] bool contains(Point point) const;
  [[nodiscard]] bool contains(Rect rect) const;
};

// #pragma mark - inline definitions

inline Point Rect::left_top() const { return *(const Point*)&left; }

inline Point Rect::right_bottom() const { return *(const Point*)&right; }

inline Point Rect::left_bottom() const { return {left, bottom}; }

inline Point Rect::right_top() const { return {right, top}; }

inline Rect::Rect() : left(0), top(0), right(-1), bottom(-1) {}

inline Rect::Rect(float left, float top, float right, float bottom)
    : left(left), top(top), right(right), bottom(bottom) {}

inline Rect::Rect(Point left_top, Point right_bottom)
    : left(left_top.x),
      top(left_top.y),
      right(right_bottom.x),
      bottom(right_bottom.y) {}

inline Rect::Rect(Point left_top, Size size)
    : left(left_top.x),
      top(left_top.y),
      right(left_top.x + size.width),
      bottom(left_top.y + size.height) {}

inline Rect::Rect(float side)
    : left(0), top(0), right(side - 1), bottom(side - 1) {}

inline Rect::Rect(float width, float height)
    : left(0), top(0), right(width), bottom(height) {}

inline void Rect::set(float new_left, float new_top, float new_right,
                      float new_bottom) {
  // Parameters renamed: MSVC warns that they hide the members (C4458).
  left = new_left;
  top = new_top;
  right = new_right;
  bottom = new_bottom;
}

inline bool Rect::is_valid() const { return left <= right && top <= bottom; }

inline std::int32_t Rect::integer_width() const {
  return (std::int32_t)ceil(right - left);
}

inline float Rect::width() const { return right - left; }

inline std::int32_t Rect::integer_height() const {
  return (std::int32_t)ceil(bottom - top);
}

inline float Rect::height() const { return bottom - top; }

inline Size Rect::size() const { return {right - left, bottom - top}; }

}  // namespace ngui::compat
