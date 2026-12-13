/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's names (CONVENTION.md, section N3).
// NOLINTBEGIN(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)

// Haiku's BRegion as far as the ported looks use it, over gfx::Region:
// inclusive BRects in, inclusive BRects out, converted the way Haiku's
// BRegion converts them internally (floor of left and top, ceil of right and
// bottom plus one).

#include <algorithm>
#include <cmath>

#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/region.hpp>

#include <libngui/compat/private/rect.hpp>

namespace ngui::compat {

class BRegion {
 public:
  BRegion() = default;
  explicit BRegion(BRect rect);

  void Set(BRect rect);
  void Include(BRect rect);
  void Exclude(BRect rect);
  void MakeEmpty();

  int32 CountRects() const;
  BRect RectAt(int32 index) const;
  BRect Frame() const;

  const gfx::Region& Region() const;

  static gfx::IntRect ToIntRect(BRect rect);

 private:
  gfx::Region fRegion;
};

inline BRegion::BRegion(BRect rect) { Set(rect); }

inline gfx::IntRect BRegion::ToIntRect(BRect rect) {
  if (!rect.IsValid()) {
    return {0, 0, 0, 0};
  }
  // NewGUI: kept within 2^30 before the conversion, which would be
  // undefined for the huge update rectangle the looks get (kUpdateAll in
  // PortedLook.h); Haiku converts unchecked.
  static constexpr float kLimit = static_cast<float>(1 << 30);
  const auto edge = [](float value) {
    return static_cast<int32>(std::clamp(value, -kLimit, kLimit));
  };
  return {edge(floorf(rect.left)), edge(floorf(rect.top)),
          edge(ceilf(rect.right)) + 1, edge(ceilf(rect.bottom)) + 1};
}

inline void BRegion::Set(BRect rect) { fRegion.set(ToIntRect(rect)); }

inline void BRegion::Include(BRect rect) { fRegion.include(ToIntRect(rect)); }

inline void BRegion::Exclude(BRect rect) { fRegion.exclude(ToIntRect(rect)); }

inline void BRegion::MakeEmpty() { fRegion.make_empty(); }

inline int32 BRegion::CountRects() const { return fRegion.count_rects(); }

inline BRect BRegion::RectAt(int32 index) const {
  if (index < 0 || index >= fRegion.count_rects()) {
    return BRect();
  }
  const gfx::IntRect rect = fRegion.rect_at(index);
  return BRect(static_cast<float>(rect.x0), static_cast<float>(rect.y0),
               static_cast<float>(rect.x1 - 1),
               static_cast<float>(rect.y1 - 1));
}

inline BRect BRegion::Frame() const {
  if (fRegion.is_empty()) {
    return BRect();
  }
  const gfx::IntRect frame = fRegion.frame();
  return BRect(static_cast<float>(frame.x0), static_cast<float>(frame.y0),
               static_cast<float>(frame.x1 - 1),
               static_cast<float>(frame.y1 - 1));
}

inline const gfx::Region& BRegion::Region() const { return fRegion; }

}  // namespace ngui::compat

// NOLINTEND(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)
