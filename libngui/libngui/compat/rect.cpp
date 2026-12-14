/*
 * Copyright 2001-2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Rect.cpp (commit b1d497bb69). Internal
 * to the compatibility layer (specification 17): Haiku's inclusive BRect, never
 * part of the public API.
 *
 * Authors (Haiku):
 *      Frans van Nispen
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/compat/private/rect.hpp>

#include <libngui/compat/private/point.hpp>

#include <algorithm>
#include <cstdio>
#include <format>

namespace ngui::compat {

void Rect::set_left_top(const Point point) {
  left = point.x;
  top = point.y;
}

void Rect::set_right_bottom(const Point point) {
  right = point.x;
  bottom = point.y;
}

void Rect::set_left_bottom(const Point point) {
  left = point.x;
  bottom = point.y;
}

void Rect::set_right_top(const Point point) {
  right = point.x;
  top = point.y;
}

void Rect::inset_by(Point point) {
  left += point.x;
  right -= point.x;
  top += point.y;
  bottom -= point.y;
}

void Rect::inset_by(float dx, float dy) {
  left += dx;
  right -= dx;
  top += dy;
  bottom -= dy;
}

Rect& Rect::inset_by_self(Point point) {
  inset_by(point);
  return *this;
}

Rect& Rect::inset_by_self(float dx, float dy) {
  inset_by(dx, dy);
  return *this;
}

Rect Rect::inset_by_copy(Point point) const {
  Rect copy(*this);
  copy.inset_by(point);
  return copy;
}

Rect Rect::inset_by_copy(float dx, float dy) const {
  Rect copy(*this);
  copy.inset_by(dx, dy);
  return copy;
}

void Rect::offset_by(Point point) {
  left += point.x;
  right += point.x;
  top += point.y;
  bottom += point.y;
}

void Rect::offset_by(float dx, float dy) {
  left += dx;
  right += dx;
  top += dy;
  bottom += dy;
}

Rect& Rect::offset_by_self(Point point) {
  offset_by(point);
  return *this;
}

Rect& Rect::offset_by_self(float dx, float dy) {
  offset_by(dx, dy);
  return *this;
}

Rect Rect::offset_by_copy(Point point) const {
  Rect copy(*this);
  copy.offset_by(point);
  return copy;
}

Rect Rect::offset_by_copy(float dx, float dy) const {
  Rect copy(*this);
  copy.offset_by(dx, dy);
  return copy;
}

void Rect::offset_to(Point point) {
  right = (right - left) + point.x;
  left = point.x;
  bottom = (bottom - top) + point.y;
  top = point.y;
}

void Rect::offset_to(float x, float y) {
  right = (right - left) + x;
  left = x;
  bottom = (bottom - top) + y;
  top = y;
}

Rect& Rect::offset_to_self(Point point) {
  offset_to(point);
  return *this;
}

Rect& Rect::offset_to_self(float x, float y) {
  offset_to(x, y);
  return *this;
}

Rect Rect::offset_to_copy(Point point) const {
  Rect copy(*this);
  copy.offset_to(point);
  return copy;
}

Rect Rect::offset_to_copy(float x, float y) const {
  Rect copy(*this);
  copy.offset_to(x, y);
  return copy;
}

void Rect::print_to_stream() const {
  std::fputs(std::format("BRect(l:{:.1f}, t:{:.1f}, r:{:.1f}, b:{:.1f})\n",
                         left, top, right, bottom)
                 .c_str(),
             stdout);
}

bool Rect::operator==(Rect other) const {
  return left == other.left && right == other.right && top == other.top &&
         bottom == other.bottom;
}

bool Rect::operator!=(Rect other) const { return !(*this == other); }

Rect Rect::operator&(Rect other) const {
  return {std::max(left, other.left), std::max(top, other.top),
          std::min(right, other.right), std::min(bottom, other.bottom)};
}

Rect Rect::operator|(Rect other) const {
  return {std::min(left, other.left), std::min(top, other.top),
          std::max(right, other.right), std::max(bottom, other.bottom)};
}

bool Rect::intersects(Rect rect) const {
  if (!is_valid() || !rect.is_valid()) {
    return false;
  }

  return !(rect.left > right || rect.right < left || rect.top > bottom ||
           rect.bottom < top);
}

bool Rect::contains(Point point) const {
  return point.x >= left && point.x <= right && point.y >= top &&
         point.y <= bottom;
}

bool Rect::contains(Rect rect) const {
  return rect.left >= left && rect.right <= right && rect.top >= top &&
         rect.bottom <= bottom;
}

}  // namespace ngui::compat
