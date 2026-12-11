/*
 * Copyright 2003-2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/Region.h (commit b1d497bb69)
 */
#pragma once

#include <libngui/export.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/support_defs.hpp>

namespace ngui::gfx {

/*! The rectangle format a Region stores internally: whole pixels, right and
    bottom exclusive, exactly like inside Haiku's BRegion. Not part of the
    API; it keeps the ported banding code (region_support.cpp) unchanged.
*/
typedef struct {
  std::int32_t left;   /*!< Left edge, inclusive. */
  std::int32_t top;    /*!< Top edge, inclusive. */
  std::int32_t right;  /*!< Right edge, exclusive. */
  std::int32_t bottom; /*!< Bottom edge, exclusive. */
} ClippingRect;

/*! An area made of axis-parallel rectangles in whole pixels: the clip region
    of the Canvas (specification 7). Ported from Haiku's BRegion, which in
    turn takes its banding algorithm from X11: the rectangles are sorted by y
    and then x, every band of rows has rectangles of the same height, and no
    two rectangles of a band touch.

    **Half-open** throughout (specification 4.1): `Region(IntRect{0, 0, 10,
    10})` covers 10 × 10 pixels; Haiku's `BRegion(BRect(0, 0, 9, 9))` is the
    same area. Hence the new name (rule K5).

    Differences from BRegion besides the rectangle model: the operations take
    references instead of pointers, contains(Point) rounds down instead of
    towards zero, and ScaleBy() and PrintToStream() are left out. As in Haiku
    a failed allocation leaves the region empty instead of throwing.
*/
class NGUI_EXPORT Region {
 public:
  Region();
  /*!< The empty region. */
  Region(const Region& other);
  /*!< A copy of \a other. */
  explicit Region(const IntRect& rect);
  /*!< The region covering \a rect; empty if \a rect is. */
  Region(Region&& other) noexcept;
  /*!< Takes over the rectangles of \a other, which becomes
       empty. */
  // NewGUI: noexcept; a move throws nothing, it calls
  // malloc() at most.
  ~Region();

  Region& operator=(const Region& other);
  /*!< Copies \a other. */
  Region& operator=(Region&& other) noexcept;
  /*!< Takes over the rectangles of \a other, which becomes
       empty. */
  bool operator==(const Region& other) const;
  /*!< Both cover the same area. */

  void set(const IntRect& rect);
  /*!< Replaces the region by \a rect. */
  void move_from(Region& other);
  /*!< Takes over the rectangles of \a other, which becomes
       empty. */

  IntRect frame() const;
  /*!< The bounding rectangle; `{0, 0, 0, 0}` if empty. */
  IntRect rect_at(std::int32_t index) const;
  /*!< The rectangle at \a index in banded order; an empty
       rectangle if \a index is out of range. */
  std::int32_t count_rects() const;
  /*!< The number of rectangles. */
  bool is_empty() const;
  /*!< The region covers no pixel. */

  bool intersects(const IntRect& rect) const;
  /*!< At least one pixel of \a rect is in the region. */
  bool contains(Point point) const;
  /*!< The pixel containing \a point, `(floor(x), floor(y))`,
       is in the region. */
  bool contains(std::int32_t x, std::int32_t y) const;
  /*!< The pixel `(x, y)` is in the region. */

  void offset_by(std::int32_t x, std::int32_t y);
  /*!< Moves the region; the coordinates must not overflow. */

  void make_empty();
  /*!< Removes all rectangles. */

  void include(const IntRect& rect);
  /*!< Union with \a rect. */
  void include(const Region& region);
  /*!< Union with \a region. */

  void exclude(const IntRect& rect);
  /*!< Difference: removes \a rect. */
  void exclude(const Region& region);
  /*!< Difference: removes \a region. */

  void intersect_with(const Region& region);
  /*!< Intersection with \a region. */

  void exclusive_include(const Region& region);
  /*!< Symmetric difference with \a region. */

 private:
  class Support;
  friend class Support;

 private:
  Region(const ClippingRect& clipping);

  void adopt_region_data(Region& region);
  bool set_size(std::int32_t new_size);

  static ClippingRect convert_to_internal(const IntRect& rect);
  static IntRect convert_from_internal(const ClippingRect& rect);

 private:
  std::int32_t count_;
  std::int32_t data_size_;
  ClippingRect bounds_;
  ClippingRect* data_;
};

}  // namespace ngui::gfx
