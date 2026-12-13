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

// Haiku's names (CONVENTION.md, section N3).
// NOLINTBEGIN(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)

#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>

#include <algorithm>

#include <stdio.h>

namespace ngui::compat {

void BRect::SetLeftTop(const BPoint point) {
  left = point.x;
  top = point.y;
}

void BRect::SetRightBottom(const BPoint point) {
  right = point.x;
  bottom = point.y;
}

void BRect::SetLeftBottom(const BPoint point) {
  left = point.x;
  bottom = point.y;
}

void BRect::SetRightTop(const BPoint point) {
  right = point.x;
  top = point.y;
}

void BRect::InsetBy(BPoint point) {
  left += point.x;
  right -= point.x;
  top += point.y;
  bottom -= point.y;
}

void BRect::InsetBy(float dx, float dy) {
  left += dx;
  right -= dx;
  top += dy;
  bottom -= dy;
}

BRect& BRect::InsetBySelf(BPoint point) {
  InsetBy(point);
  return *this;
}

BRect& BRect::InsetBySelf(float dx, float dy) {
  InsetBy(dx, dy);
  return *this;
}

BRect BRect::InsetByCopy(BPoint point) const {
  BRect copy(*this);
  copy.InsetBy(point);
  return copy;
}

BRect BRect::InsetByCopy(float dx, float dy) const {
  BRect copy(*this);
  copy.InsetBy(dx, dy);
  return copy;
}

void BRect::OffsetBy(BPoint point) {
  left += point.x;
  right += point.x;
  top += point.y;
  bottom += point.y;
}

void BRect::OffsetBy(float dx, float dy) {
  left += dx;
  right += dx;
  top += dy;
  bottom += dy;
}

BRect& BRect::OffsetBySelf(BPoint point) {
  OffsetBy(point);
  return *this;
}

BRect& BRect::OffsetBySelf(float dx, float dy) {
  OffsetBy(dx, dy);
  return *this;
}

BRect BRect::OffsetByCopy(BPoint point) const {
  BRect copy(*this);
  copy.OffsetBy(point);
  return copy;
}

BRect BRect::OffsetByCopy(float dx, float dy) const {
  BRect copy(*this);
  copy.OffsetBy(dx, dy);
  return copy;
}

void BRect::OffsetTo(BPoint point) {
  right = (right - left) + point.x;
  left = point.x;
  bottom = (bottom - top) + point.y;
  top = point.y;
}

void BRect::OffsetTo(float x, float y) {
  right = (right - left) + x;
  left = x;
  bottom = (bottom - top) + y;
  top = y;
}

BRect& BRect::OffsetToSelf(BPoint point) {
  OffsetTo(point);
  return *this;
}

BRect& BRect::OffsetToSelf(float x, float y) {
  OffsetTo(x, y);
  return *this;
}

BRect BRect::OffsetToCopy(BPoint point) const {
  BRect copy(*this);
  copy.OffsetTo(point);
  return copy;
}

BRect BRect::OffsetToCopy(float x, float y) const {
  BRect copy(*this);
  copy.OffsetTo(x, y);
  return copy;
}

void BRect::PrintToStream() const {
  printf("BRect(l:%.1f, t:%.1f, r:%.1f, b:%.1f)\n", left, top, right, bottom);
}

bool BRect::operator==(BRect other) const {
  return left == other.left && right == other.right && top == other.top &&
         bottom == other.bottom;
}

bool BRect::operator!=(BRect other) const { return !(*this == other); }

BRect BRect::operator&(BRect other) const {
  return BRect(std::max(left, other.left), std::max(top, other.top),
               std::min(right, other.right), std::min(bottom, other.bottom));
}

BRect BRect::operator|(BRect other) const {
  return BRect(std::min(left, other.left), std::min(top, other.top),
               std::max(right, other.right), std::max(bottom, other.bottom));
}

bool BRect::Intersects(BRect rect) const {
  if (!IsValid() || !rect.IsValid()) {
    return false;
  }

  return !(rect.left > right || rect.right < left || rect.top > bottom ||
           rect.bottom < top);
}

bool BRect::Contains(BPoint point) const {
  return point.x >= left && point.x <= right && point.y >= top &&
         point.y <= bottom;
}

bool BRect::Contains(BRect rect) const {
  return rect.left >= left && rect.right <= right && rect.top >= top &&
         rect.bottom <= bottom;
}

}  // namespace ngui::compat

// NOLINTEND(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)
