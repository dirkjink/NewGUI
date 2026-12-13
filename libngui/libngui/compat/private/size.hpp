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

// Haiku's names (CONVENTION.md, section N3).
// NOLINTBEGIN(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)

#include <limits.h>

#include <libngui/compat/private/support_defs.hpp>

namespace ngui::compat {

const float B_SIZE_UNSET = -2;
const float B_SIZE_UNLIMITED = static_cast<float>(1024 * 1024 * 1024);

class BSize {
 public:
  float width;
  float height;

  inline BSize();
  BSize(const BSize& other) = default;
  inline BSize(float width, float height);

  inline float Width() const;
  inline float Height() const;

  inline void Set(float width, float height);
  inline void SetWidth(float width);
  inline void SetHeight(float height);

  inline int32 IntegerWidth() const;
  inline int32 IntegerHeight() const;

  inline bool IsWidthSet() const;
  inline bool IsHeightSet() const;

  inline bool operator==(const BSize& other) const;
  inline bool operator!=(const BSize& other) const;

  BSize& operator=(const BSize& other) = default;
};

inline BSize::BSize() : width(B_SIZE_UNSET), height(B_SIZE_UNSET) {}

inline BSize::BSize(float width, float height) : width(width), height(height) {}

inline float BSize::Width() const { return width; }

inline float BSize::Height() const { return height; }

inline void BSize::Set(float newWidth, float newHeight) {
  // Parameters renamed: MSVC warns that they hide the members (C4458).
  width = newWidth;
  height = newHeight;
}

inline void BSize::SetWidth(float newWidth) { width = newWidth; }

inline void BSize::SetHeight(float newHeight) { height = newHeight; }

inline int32 BSize::IntegerWidth() const { return (int32)width; }

inline int32 BSize::IntegerHeight() const { return (int32)height; }

inline bool BSize::IsWidthSet() const { return width != B_SIZE_UNSET; }

inline bool BSize::IsHeightSet() const { return height != B_SIZE_UNSET; }

inline bool BSize::operator==(const BSize& other) const {
  return (width == other.width && height == other.height);
}

inline bool BSize::operator!=(const BSize& other) const {
  return !(*this == other);
}

}  // namespace ngui::compat

// NOLINTEND(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)
