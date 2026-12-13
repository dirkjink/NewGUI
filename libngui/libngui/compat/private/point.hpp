/*
 * Copyright 2001-2009, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/Point.h (commit b1d497bb69). Internal
 * to the compatibility layer (specification 17): Haiku's inclusive BRect, never
 * part of the public API.
 *
 * NewGUI changes:
 * - The copy constructor and assignment are defaulted instead of copying
 *   each member by hand: the same effect, and BPoint is trivially copyable,
 *   so passing it by value, as Haiku's signatures do, costs no call.
 */
#pragma once

namespace ngui::compat {

class Rect;

class Point {
 public:
  float x;
  float y;

  Point();
  Point(float x, float y);
  Point(const Point& other) = default;

  Point& operator=(const Point& other) = default;
  void set(float x, float y);

  void constrain_to(Rect rect);
  void print_to_stream() const;

  Point operator-() const;
  Point operator+(const Point& other) const;
  Point operator-(const Point& other) const;
  Point& operator+=(const Point& other);
  Point& operator-=(const Point& other);

  bool operator!=(const Point& other) const;
  bool operator==(const Point& other) const;
};

extern const Point origin;
// returns (0, 0)

inline Point::Point() : x(0.0F), y(0.0F) {}

inline Point::Point(float x, float y) : x(x), y(y) {}

inline void Point::set(float new_x, float new_y) {
  // Parameters renamed: MSVC warns that they hide the members (C4458).
  x = new_x;
  y = new_y;
}

}  // namespace ngui::compat
