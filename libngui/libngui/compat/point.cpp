/*
 * Copyright 2001-2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Point.cpp (commit b1d497bb69). Internal
 * to the compatibility layer (specification 17): Haiku's inclusive BRect, never
 * part of the public API.
 *
 * Authors (Haiku):
 *      Frans van Nispen
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/compat/private/point.hpp>

#include <libngui/compat/private/rect.hpp>

#include <algorithm>
#include <cstdio>
#include <format>

namespace ngui::compat {

const Point origin(0, 0);

void Point::constrain_to(Rect rect) {
  x = std::max(std::min(x, rect.right), rect.left);
  y = std::max(std::min(y, rect.bottom), rect.top);
}

void Point::print_to_stream() const {
  std::fputs(std::format("BPoint(x:{:f}, y:{:f})\n", x, y).c_str(), stdout);
}

Point Point::operator-() const { return {-x, -y}; }

Point Point::operator+(const Point& other) const {
  return {x + other.x, y + other.y};
}

Point Point::operator-(const Point& other) const {
  return {x - other.x, y - other.y};
}

Point& Point::operator+=(const Point& other) {
  x += other.x;
  y += other.y;

  return *this;
}

Point& Point::operator-=(const Point& other) {
  x -= other.x;
  y -= other.y;

  return *this;
}

bool Point::operator!=(const Point& other) const {
  return x != other.x || y != other.y;
}

bool Point::operator==(const Point& other) const {
  return x == other.x && y == other.y;
}

}  // namespace ngui::compat
