/*
 * Copyright 2003-2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/Region.h (commit b1d497bb69)
 */
#pragma once

/// \file
/// \brief Region: an area made of rectangles, such as a clip.

#include <libngui/export.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace ngui::gfx {

namespace details {

/// The rectangle format a Region stores internally: whole pixels, right and
/// bottom exclusive, exactly like inside Haiku's BRegion. Not part of the API;
/// it keeps the ported banding code (region_support.cpp) unchanged.
struct ClippingRect {
  std::int32_t left;    ///< Left edge, inclusive.
  std::int32_t top;     ///< Top edge, inclusive.
  std::int32_t right;   ///< Right edge, exclusive.
  std::int32_t bottom;  ///< Bottom edge, exclusive.

  /// Whether all four edges are the same.
  bool operator==(const ClippingRect& other) const = default;
};

}  // namespace details

/// An area made of axis-parallel rectangles in whole pixels: the clip region of
/// the Canvas (specification 7). Ported from Haiku's BRegion, which in turn
/// takes its banding algorithm from X11: the rectangles are sorted by y and
/// then x, every band of rows has rectangles of the same height, and no two
/// rectangles of a band touch.
///
/// **Half-open** throughout (specification 4.1): `Region(IntRect{0, 0, 10,
/// 10})` covers 10 × 10 pixels; Haiku's `BRegion(BRect(0, 0, 9, 9))` is the
/// same area. Hence the new name (rule K5).
///
/// Differences from BRegion besides the rectangle model: the operations take
/// references instead of pointers, contains(Point) rounds down instead of
/// towards zero, and ScaleBy() and PrintToStream() are left out. The
/// rectangles are in a std::vector, so that running out of memory ends the
/// program (ADR-151) instead of leaving the region empty.
class LIBNGUI_EXPORT Region {
 public:
  /// The empty region.
  Region();
  /// A copy of \a other.
  /// \param other The region to copy.
  Region(const Region& other);
  /// The region covering \a rect; empty if \a rect is.
  /// \param rect The rectangle, in whole pixels, right and bottom exclusive.
  explicit Region(const IntRect& rect);
  /// Takes over the rectangles of \a other, which becomes empty. NewGUI:
  /// noexcept; a move throws nothing, it calls malloc() at most.
  /// \param other The region to take the rectangles from.
  Region(Region&& other) noexcept;
  ~Region();

  /// Copies \a other.
  /// \param other The region to copy.
  /// \return This region.
  Region& operator=(const Region& other);
  /// Takes over the rectangles of \a other, which becomes empty.
  /// \param other The region to take the rectangles from.
  /// \return This region.
  Region& operator=(Region&& other) noexcept;
  /// Both cover the same area.
  /// \param other The region to compare with.
  /// \return Whether both cover the same pixels.
  bool operator==(const Region& other) const;

  /// Replaces the region by \a rect.
  /// \param rect The rectangle, in whole pixels; an empty one empties the
  /// region.
  void set(const IntRect& rect);
  /// Takes over the rectangles of \a other, which becomes empty.
  /// \param other The region to take the rectangles from; taking from itself
  /// does nothing.
  void move_from(Region& other);

  /// The bounding rectangle; `{0, 0, 0, 0}` if empty (NewGUI: Haiku's Frame(),
  /// named as Path's and Shape's).
  /// \return The smallest rectangle containing all pixels of the region; `{0,
  /// 0, 0, 0}` if empty.
  [[nodiscard]] IntRect bounds() const;
  /// The rectangle at \a index in banded order; an empty rectangle if \a index
  /// is out of range.
  /// \param index The rectangle's index, from 0 to count_rects() - 1.
  /// \return The rectangle, right and bottom exclusive; `{0, 0, 0, 0}` if
  /// \a index is out of range.
  [[nodiscard]] IntRect rect_at(std::int32_t index) const;
  /// The number of rectangles.
  /// \return The number of rectangles in banded order; 0 if empty.
  [[nodiscard]] std::int32_t count_rects() const;
  /// The region covers no pixel.
  /// \return Whether the region covers no pixel.
  [[nodiscard]] bool is_empty() const;

  /// At least one pixel of \a rect is in the region.
  /// \param rect The rectangle to test, in whole pixels.
  /// \return Whether at least one pixel of \a rect is in the region; false for
  /// an empty \a rect.
  [[nodiscard]] bool intersects(const IntRect& rect) const;
  /// The pixel containing \a point, `(floor(x), floor(y))`, is in the region.
  /// \param point The point to test.
  /// \return Whether its pixel is in the region; false for a NaN or infinite
  /// coordinate.
  [[nodiscard]] bool contains(Point point) const;
  /// The pixel `(x, y)` is in the region.
  /// \param x The pixel's column.
  /// \param y The pixel's row.
  /// \return Whether the pixel is in the region.
  [[nodiscard]] bool contains(std::int32_t x, std::int32_t y) const;

  /// Moves the region; the coordinates must not overflow.
  /// \param x The horizontal distance in pixels, positive to the right.
  /// \param y The vertical distance in pixels, positive downwards.
  void offset_by(std::int32_t x, std::int32_t y);

  /// Removes all rectangles.
  void make_empty();

  /// Union with \a rect.
  /// \param rect The rectangle to add; an empty one changes nothing.
  void include(const IntRect& rect);
  /// Union with \a region.
  /// \param region The region to add.
  void include(const Region& region);

  /// Difference: removes \a rect.
  /// \param rect The rectangle to remove.
  void exclude(const IntRect& rect);
  /// Difference: removes \a region.
  /// \param region The region to remove.
  void exclude(const Region& region);

  /// Intersection with \a rect (NewGUI: as include() and exclude() take one;
  /// Haiku's IntersectWith() takes a region only).
  /// \param rect The rectangle to intersect with; what lies outside it is
  /// removed, all of it for an empty one.
  void intersect_with(const IntRect& rect);
  /// Intersection with \a region.
  /// \param region The region to intersect with; what lies outside it is
  /// removed.
  void intersect_with(const Region& region);

  /// Symmetric difference with \a region.
  /// \param region The region to combine with: pixels in both are removed,
  /// pixels in only one are kept.
  void exclusive_include(const Region& region);

 private:
  class Support;
  friend class Support;

  explicit Region(const details::ClippingRect& clipping);
  Region(const details::ClippingRect& bounds,
         std::vector<details::ClippingRect> rects);

  [[nodiscard]] std::span<const details::ClippingRect> rects() const;

  static details::ClippingRect convert_to_internal(const IntRect& rect);
  static IntRect convert_from_internal(const details::ClippingRect& rect);

  // empty (all 0) for an empty region
  details::ClippingRect bounds_{};
  // the rectangles if there are two or more; the only one of a region is
  // bounds_, so that such a region, the most common clip, allocates nothing
  std::vector<details::ClippingRect> rects_;
};

}  // namespace ngui::gfx
