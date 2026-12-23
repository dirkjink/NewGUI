/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/region.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ngui::test {

/// Checks the canonical form a Region promises (the y-x banding of X11,
/// described in gfx/private/region_support.cpp), so that two regions covering
/// the same area always have the same rectangles:
///
/// - every rectangle is non-empty,
/// - the rectangles are sorted by top, then by left,
/// - rectangles with the same top have the same bottom (a band), and bands
///   do not overlap,
/// - two rectangles in a band neither overlap nor touch,
/// - two bands that touch vertically differ in their rectangles (otherwise
///   they would have been merged into one),
/// - bounds() is the bounding box of all rectangles, `{0, 0, 0, 0}` if empty.
///
/// Only this canonical form makes Region::operator== (a comparison of the
/// rectangle lists, as in Haiku) a comparison of areas.
///
/// Returns false at the first violation.
namespace details {

/// A band of a region: rectangles with the same top and bottom, by left.
using Band = std::vector<gfx::IntRect>;

/// Whether \a a and \a b cover the same columns.
inline bool same_spans(const Band& a, const Band& b) {
  return std::ranges::equal(a, b,
                            [](const gfx::IntRect& x, const gfx::IntRect& y) {
                              return x.x0 == y.x0 && x.x1 == y.x1;
                            });
}

/// Whether \a band touches \a previous from below with the same columns,
/// so that the two should have been merged into one.
inline bool should_merge(const Band& previous, const Band& band) {
  return !previous.empty() && previous.back().y1 == band.back().y0 &&
         same_spans(previous, band);
}

/// The bands of \a region, top to bottom; nullopt at a rectangle that is
/// empty, that does not continue its band (same height, ordered, with a gap)
/// or that starts a band above the bottom of the one before.
inline std::optional<std::vector<Band>> bands_of(const gfx::Region& region) {
  std::vector<Band> bands;
  for (std::int32_t i = 0; i < region.count_rects(); i++) {
    const gfx::IntRect rect = region.rect_at(i);
    if (rect.is_empty()) {
      return std::nullopt;
    }
    if (bands.empty() || rect.y0 != bands.back().back().y0) {
      if (!bands.empty() && rect.y0 < bands.back().back().y1) {
        return std::nullopt;
      }
      bands.emplace_back();
    } else if (rect.y1 != bands.back().back().y1 ||
               rect.x0 <= bands.back().back().x1) {
      return std::nullopt;
    }
    bands.back().push_back(rect);
  }
  return bands;
}

}  // namespace details

inline bool is_canonical(const gfx::Region& region) {
  // the fuzz target checks moved-from regions too
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move)
  const std::int32_t count = region.count_rects();
  if (count == 0) {
    return region.bounds() == gfx::IntRect{.x0 = 0, .y0 = 0, .x1 = 0, .y1 = 0};
  }
  const std::optional<std::vector<details::Band>> bands =
      details::bands_of(region);
  if (!bands) {
    return false;
  }
  gfx::IntRect bounds = region.rect_at(0);
  for (std::size_t i = 0; i < bands->size(); i++) {
    const details::Band& band = (*bands)[i];
    if (i > 0 && details::should_merge((*bands)[i - 1], band)) {
      return false;
    }
    for (const gfx::IntRect& rect : band) {
      bounds.x0 = std::min(rect.x0, bounds.x0);
      bounds.y0 = std::min(rect.y0, bounds.y0);
      bounds.x1 = std::max(rect.x1, bounds.x1);
      bounds.y1 = std::max(rect.y1, bounds.y1);
    }
  }
  return region.bounds() == bounds;
}

}  // namespace ngui::test
