// SPDX-FileCopyrightText: 1987, 1988, 1998 The Open Group
// SPDX-FileCopyrightText: 1987, 1988 Digital Equipment Corporation, Maynard,
// Massachusetts. All Rights Reserved SPDX-FileCopyrightText: 2026 The NewGUI
// Authors
//
// SPDX-License-Identifier: MIT-open-group AND HPND

// Ported from Haiku: src/kits/interface/RegionSupport.cpp (commit b1d497bb69),
// which takes it from X11. The original notices follow and also cover
// NewGUI's changes. A comparison with Haiku's file shows three kinds:
// - names: types, functions, members and variables follow NewGUI's
//   conventions, and the includes are NewGUI's;
// - structure: the macros that add a rectangle are functions (append_rect(),
//   merge_rect()); the loops of the generic operator, of coalescing, of
//   subtraction and of the rectangle test are split into helper functions;
//   the function banners are reduced to their descriptions; XOffsetRegion
//   and the code Haiku had disabled are left out;
// - memory: the rectangles of a result are collected in a std::vector, the set
//   operations return the region, and the assertions are the standard assert,
//   active in debug builds.

/* $Xorg: Region.c,v 1.6 2001/02/09 02:03:35 xorgcvs Exp $ */
/************************************************************************

Copyright 1987, 1988, 1998  The Open Group

Permission to use, copy, modify, distribute, and sell this software and its
documentation for any purpose is hereby granted without fee, provided that
the above copyright notice appear in all copies and that both that
copyright notice and this permission notice appear in supporting
documentation.

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
OPEN GROUP BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN
AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

Except as contained in this notice, the name of The Open Group shall not be
used in advertising or otherwise to promote the sale, use or other dealings
in this Software without prior written authorization from The Open Group.


Copyright 1987, 1988 by Digital Equipment Corporation, Maynard, Massachusetts.

                        All Rights Reserved

Permission to use, copy, modify, and distribute this software and its
documentation for any purpose and without fee is hereby granted,
provided that the above copyright notice appear in all copies and that
both that copyright notice and this permission notice appear in
supporting documentation, and that the name of Digital not be
used in advertising or publicity pertaining to distribution of the
software without specific, written prior permission.

DIGITAL DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS SOFTWARE, INCLUDING
ALL IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS, IN NO EVENT SHALL
DIGITAL BE LIABLE FOR ANY SPECIAL, INDIRECT OR CONSEQUENTIAL DAMAGES OR
ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION,
ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS
SOFTWARE.

************************************************************************/
/* $XFree86: xc/lib/X11/Region.c,v 1.9 2002/06/04 22:19:57 dawes Exp $ */
/*
 * The functions in this file implement the Region* abstraction, similar to one
 * used in the X11 sample server. A Region* is simply an area, as the name
 * implies, and is implemented as a "y-x-banded" array of rectangles. To
 * explain: Each Region* is made up of a certain number of rectangles sorted
 * by y coordinate first, and then by x coordinate.
 *
 * Furthermore, the rectangles are banded such that every rectangle with a
 * given upper-left y coordinate (top) will have the same lower-right y
 * coordinate (bottom) and vice versa. If a rectangle has scanlines in a band,
 * it will span the entire vertical distance of the band. This means that some
 * areas that could be merged into a taller rectangle will be represented as
 * several shorter rectangles to account for shorter rectangles to its left
 * or right but within its "vertical scope".
 *
 * An added constraint on the rectangles is that they must cover as much
 * horizontal area as possible. E.g. no two rectangles in a band are allowed
 * to touch.
 *
 * Whenever possible, bands will be merged together to cover a greater vertical
 * distance (and thus reduce the number of rectangles). Two bands can be merged
 * only if the bottom of one touches the top of the other and they have
 * rectangles in the same places (of the same width, of course). This maintains
 * the y-x-banding that's so nice to have...
 */

#include <libngui/gfx/private/region_support.hpp>

#include <libngui/gfx/region.hpp>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace ngui::gfx {

// X11's region code, as Haiku took it over: it walks the rectangles with
// pointers.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)

namespace {

// Whether \a a and \a b overlap; right and bottom are not in a region.
bool extents_overlap(const details::ClippingRect& a,
                     const details::ClippingRect& b) {
  return a.right > b.left && a.left < b.right && a.bottom > b.top &&
         a.top < b.bottom;
}

// Whether (\a x, \a y) is in \a r.
bool box_contains(const details::ClippingRect& r, int x, int y) {
  return r.right > x && r.left <= x && r.bottom > y && r.top <= y;
}

}  // namespace

// Adds \a r, the band from \a top to \a bottom, to \a rects, merged with the
// rectangle before it where they touch, and moves \a r on.
void Region::Support::merge_rect(Rects& rects, const details::ClippingRect*& r,
                                 int top, int bottom) {
  if (!rects.empty() && rects.back().top == top &&
      rects.back().bottom == bottom && rects.back().right >= r->left) {
    rects.back().right = std::max(rects.back().right, r->right);
    assert(rects.back().left < rects.back().right);
  } else {
    rects.push_back(
        {.left = r->left, .top = top, .right = r->right, .bottom = bottom});
  }
  r++;
}

namespace {

// Whether the boxes of two bands of num_rects boxes each have the same left
// and right edges
bool bands_line_up(const details::ClippingRect* prev_box,
                   const details::ClippingRect* cur_box, int num_rects) {
  while (num_rects != 0) {
    if ((prev_box->left != cur_box->left) ||
        (prev_box->right != cur_box->right)) {
      return false;
    }
    prev_box++;
    cur_box++;
    num_rects -= 1;
  }
  return true;
}

// Moves on to the next minuend and resets the left fence to its edge
void next_minuend(const details::ClippingRect*& r1,
                  const details::ClippingRect* r1_end, int& left) {
  r1++;
  if (r1 != r1_end) {
    left = r1->left;
  }
}

// Moves the left fence past subtrahend \a r2, then on to the next minuend
// if that covers the rest of \a r1, else to the next subtrahend
void pass_subtrahend(const details::ClippingRect*& r1,
                     const details::ClippingRect* r1_end,
                     const details::ClippingRect*& r2, int& left) {
  left = r2->right;
  if (left >= r1->right) {
    next_minuend(r1, r1_end, left);
  } else {
    r2++;
  }
}

// What x_rect_in_region has learned so far while walking the bands
struct RectInRegionScan {
  int rx;
  int ry;
  bool part_in;
  bool part_out;
};

// Checks one box of the region against the rectangle prect; returns false
// when the walk can stop
bool scan_box(const details::ClippingRect* pbox,
              const details::ClippingRect* prect, RectInRegionScan& scan) {
  if (pbox->bottom <= scan.ry) {
    return true; /* getting up to speed or skipping remainder of band */
  }

  if (pbox->top > scan.ry) {
    scan.part_out = true; /* missed part of rectangle above */
    if (scan.part_in || (pbox->top >= prect->bottom)) {
      return false;
    }
    scan.ry = pbox->top; /* x guaranteed to be == prect->left */
  }

  if (pbox->right <= scan.rx) {
    return true; /* not far enough over yet */
  }

  if (pbox->left > scan.rx) {
    scan.part_out = true; /* missed part of rectangle to left */
    if (scan.part_in) {
      return false;
    }
  }

  if (pbox->left < prect->right) {
    scan.part_in = true; /* definitely overlap */
    if (scan.part_out) {
      return false;
    }
  }

  if (pbox->right >= prect->right) {
    scan.ry = pbox->bottom; /* finished with this band */
    if (scan.ry >= prect->bottom) {
      return false;
    }
    scan.rx = prect->left; /* reset x out to left again */
    return true;
  }
  /*
   * Because boxes in a band are maximal width, if the first box
   * to overlap the rectangle doesn't completely cover it in that
   * band, the rectangle must be partially out, since some of it
   * will be uncovered in that band. part_in will have been set true
   * by now...
   */
  return false;
}

}  // namespace

// The bounds of \a rects; those of none are empty. Called by
// x_subtract_region() and x_intersect_region() b/c they can't figure it out
// along the way or do so easily, as x_union_region() can.
details::ClippingRect Region::Support::mi_extents(const Rects& rects) {
  if (rects.empty()) {
    return {};
  }
  /*
   * The first rectangle must have the smallest top and the last one the
   * largest bottom, because of banding.
   */
  details::ClippingRect extents{.left = rects.front().left,
                                .top = rects.front().top,
                                .right = rects.back().right,
                                .bottom = rects.back().bottom};
  assert(extents.top < extents.bottom);
  for (const details::ClippingRect& box : rects) {
    extents.left = std::min(box.left, extents.left);
    extents.right = std::max(box.right, extents.right);
  }
  assert(extents.left < extents.right);
  return extents;
}

// Handles an overlapping band for x_intersect_region(): rectangles may be
// added to the region.
void Region::Support::mi_intersect_o(Rects& rects,
                                     const details::ClippingRect* r1,
                                     const details::ClippingRect* r1_end,
                                     const details::ClippingRect* r2,
                                     const details::ClippingRect* r2_end,
                                     int top, int bottom) {
  int left = 0;
  int right = 0;

  while ((r1 != r1_end) && (r2 != r2_end)) {
    left = std::max(r1->left, r2->left);
    right = std::min(r1->right, r2->right);

    /*
     * If there's any overlap between the two rectangles, add that
     * overlap to the new region.
     * There's no need to check for subsumption because the only way
     * such a need could arise is if some region has two rectangles
     * right next to each other. Since that should never happen...
     */
    if (left < right) {
      assert(top < bottom);

      rects.push_back(
          {.left = left, .top = top, .right = right, .bottom = bottom});
    }

    /*
     * Need to advance the pointers. Shift the one that extends
     * to the right the least, since the other still has a chance to
     * overlap with that region's next rectangle, if you see what I mean.
     */
    if (r1->right < r2->right) {
      r1++;
    } else if (r2->right < r1->right) {
      r2++;
    } else {
      r1++;
      r2++;
    }
  }
}

Region Region::Support::x_intersect_region(const Region& reg1,
                                           const Region& reg2) {
  /* check for trivial reject */
  if (reg1.is_empty() || reg2.is_empty() ||
      !extents_overlap(reg1.bounds_, reg2.bounds_)) {
    return {};
  }
  Rects rects = mi_region_op(reg1, reg2, mi_intersect_o, nullptr, nullptr);
  /*
   * The bounds are found after mi_region_op: this way there's no checking
   * against rectangles that will be nuked due to coalescing, so we have
   * to examine fewer rectangles.
   */
  const details::ClippingRect extents = mi_extents(rects);
  return {extents, std::move(rects)};
}

// Attempts to merge the boxes in the current band with those in the
// previous one. Used only by mi_region_op. Returns the new index for the
// previous band. If coalescing takes place, rectangles in the previous band
// will have their bottom fields altered and the merged ones leave \a rects.
int Region::Support::mi_coalesce(
    Rects& rects,   /* Rectangles to coalesce */
    int prev_start, /* Index of start of previous band */
    int cur_start)  /* Index of start of current band */
{
  details::ClippingRect* prev_box = nullptr; /* Current box in previous band */
  details::ClippingRect* cur_box = nullptr;  /* Current box in current band */
  details::ClippingRect* reg_end = nullptr;  /* End of region */
  int cur_num_rects = 0;                     /* Number of rectangles in current
                                              * band */
  int prev_num_rects = 0;                    /* Number of rectangles in previous
                                              * band */
  int band_y1 = 0; /* Y1 coordinate for current band */

  reg_end = rects.data() + rects.size();

  prev_box = rects.data() + prev_start;
  prev_num_rects = cur_start - prev_start;

  /*
   * Figure out how many rectangles are in the current band. Have to do
   * this because multiple bands could have been added in mi_region_op
   * at the end when one region has been exhausted.
   */
  cur_box = rects.data() + cur_start;
  band_y1 = cur_box->top;
  for (cur_num_rects = 0; (cur_box != reg_end) && (cur_box->top == band_y1);
       cur_num_rects++) {
    cur_box++;
  }

  if (cur_box != reg_end) {
    /*
     * If more than one band was added, we have to find the start
     * of the last band added so the next coalescing job can start
     * at the right place... (given when multiple bands are added,
     * this may be pointless -- see above).
     */
    reg_end--;
    while (reg_end[-1].top == reg_end->top) {
      reg_end--;
    }
    cur_start = static_cast<int>(reg_end - rects.data());
    reg_end = rects.data() + rects.size();
  }

  if ((cur_num_rects != prev_num_rects) || (cur_num_rects == 0)) {
    return (cur_start);
  }
  cur_box -= cur_num_rects;
  /*
   * The bands may only be coalesced if the bottom of the previous
   * matches the top scanline of the current.
   */
  if (prev_box->bottom != cur_box->top) {
    return (cur_start);
  }
  /*
   * Make sure the bands have boxes in the same places. This
   * assumes that boxes have been added in such a way that they
   * cover the most area possible. I.e. two boxes in a band must
   * have some horizontal space between them.
   */
  if (!bands_line_up(prev_box, cur_box, prev_num_rects)) {
    /*
     * The bands don't line up so they can't be coalesced.
     */
    return (cur_start);
  }

  const std::ptrdiff_t merged = cur_num_rects;

  /*
   * The bands may be merged, so set the bottom y of each box
   * in the previous band to that of the corresponding box in
   * the current band.
   */
  while (cur_num_rects != 0) {
    prev_box->bottom = cur_box->bottom;
    prev_box++;
    cur_box++;
    cur_num_rects -= 1;
  }

  /*
   * If only one band was added to the region, we have to backup
   * cur_start to the start of the previous band.
   *
   * If more than one band was added to the region, copy the
   * other bands down. The assumption here is that the other bands
   * came from the same region as the current one and no further
   * coalescing can be done on them since it's all been done
   * already... cur_start is already in the right place.
   */
  if (cur_box == reg_end) {
    cur_start = prev_start;
  } else {
    while (cur_box != reg_end) {
      *prev_box++ = *cur_box++;
    }
  }
  rects.erase(rects.end() - merged, rects.end());
  return (cur_start);
}

// Handles one source band of mi_region_op: first the part where only one
// region has rectangles, then the part where both have
void Region::Support::mi_region_op_band(Rects& rects, RegionOpCursor& cursor,
                                        OverlapProc overlap_func,
                                        NonOverlapProc non_overlap1_func,
                                        NonOverlapProc non_overlap2_func) {
  const details::ClippingRect* const r1 = cursor.r1;
  const details::ClippingRect* const r2 = cursor.r2;
  int ytop = 0; /* Top of intersection */
  auto cur_band = static_cast<int>(rects.size());

  /*
   * This algorithm proceeds one source-band (as opposed to a
   * destination band, which is determined by where the two regions
   * intersect) at a time. r1_band_end and r2_band_end serve to mark the
   * rectangle after the last one in the current band for their
   * respective regions.
   */
  const details::ClippingRect* r1_band_end = r1; /* End of current band in r1 */
  while ((r1_band_end != cursor.r1_end) && (r1_band_end->top == r1->top)) {
    r1_band_end++;
  }

  const details::ClippingRect* r2_band_end = r2; /* End of current band in r2 */
  while ((r2_band_end != cursor.r2_end) && (r2_band_end->top == r2->top)) {
    r2_band_end++;
  }

  /*
   * First handle the band that doesn't intersect, if any.
   *
   * Note that attention is restricted to one band in the
   * non-intersecting region at once, so if a region has n
   * bands between the current position and the next place it overlaps
   * the other, this entire loop will be passed through n times.
   */
  if (r1->top < r2->top) {
    mi_non_overlap_band(rects, r1, r1_band_end, r2->top, cursor.ybot,
                        non_overlap1_func);

    ytop = r2->top;
  } else if (r2->top < r1->top) {
    mi_non_overlap_band(rects, r2, r2_band_end, r1->top, cursor.ybot,
                        non_overlap2_func);

    ytop = r1->top;
  } else {
    ytop = r1->top;
  }

  /*
   * If any rectangles got added to the region, try and coalesce them
   * with rectangles from the previous band. Note we could just do
   * this test in mi_coalesce, but some machines incur a not
   * inconsiderable cost for function calls, so...
   */
  if (std::ssize(rects) != cur_band) {
    cursor.prev_band = mi_coalesce(rects, cursor.prev_band, cur_band);
  }

  /*
   * Now see if we've hit an intersecting band. The two bands only
   * intersect if ybot > ytop
   */
  cursor.ybot = std::min(r1->bottom, r2->bottom);
  cur_band = static_cast<int>(rects.size());
  if (cursor.ybot > ytop) {
    (*overlap_func)(rects, r1, r1_band_end, r2, r2_band_end, ytop, cursor.ybot);
  }

  if (std::ssize(rects) != cur_band) {
    cursor.prev_band = mi_coalesce(rects, cursor.prev_band, cur_band);
  }

  /*
   * If we've finished with a band (bottom == ybot) we skip forward
   * in the region to the next band.
   */
  if (r1->bottom == cursor.ybot) {
    cursor.r1 = r1_band_end;
  }
  if (r2->bottom == cursor.ybot) {
    cursor.r2 = r2_band_end;
  }
}

// Hands the part of band r..r_band_end above other_top, clipped to ybot at
// the top, to func
void Region::Support::mi_non_overlap_band(
    Rects& rects, const details::ClippingRect* r,
    const details::ClippingRect* r_band_end, int other_top, int ybot,
    NonOverlapProc func) {
  const int top = std::max(r->top, ybot); /* Top of non-overlapping band */
  const int bot =
      std::min(r->bottom, other_top); /* Bottom of non-overlapping band */

  if (top != bot && func != nullptr) {
    (*func)(rects, r, r_band_end, top, bot);
  }
}

// Hands every remaining band of r..r_end to func, clipped to ybot at the
// top
void Region::Support::mi_remaining_bands(Rects& rects,
                                         const details::ClippingRect* r,
                                         const details::ClippingRect* r_end,
                                         int ybot, NonOverlapProc func) {
  while (r != r_end) {
    const details::ClippingRect* r_band_end = r;
    while ((r_band_end < r_end) && (r_band_end->top == r->top)) {
      r_band_end++;
    }
    (*func)(rects, r, r_band_end, std::max(r->top, ybot), r->bottom);
    r = r_band_end;
  }
}

// Applies an operation to two regions, which may be one and the same, and
// returns the rectangles of the result. Called by x_union_region(),
// x_subtract_region() and x_intersect_region().
//
// The idea behind this function is to view the two regions as sets.
// Together they cover a rectangle of area that this function divides
// into horizontal bands where points are covered only by one region
// or by both. For the first case, non_overlap1_func or non_overlap2_func
// is called with each the band and the band's upper and lower bounds_. For
// the second, the overlap_func is called to process the entire band. It
// is responsible for clipping the rectangles in the band, though
// this function provides the boundaries.
// At the end of each band, the result is coalesced, if possible, to reduce
// the number of its rectangles.
Region::Support::Rects Region::Support::mi_region_op(
    const Region& reg1,               /* First region in operation */
    const Region& reg2,               /* 2d region in operation */
    OverlapProc overlap_func,         /* Function to call for over-
                                       * lapping bands */
    NonOverlapProc non_overlap1_func, /* Function to call for non-
                                       * overlapping bands in region
                                       * 1 */
    NonOverlapProc non_overlap2_func) /* Function to call for non-
                                       * overlapping bands in region
                                       * 2 */
{
  RegionOpCursor cursor{};
  int cur_band = 0; /* Index of start of current
                     * band in rects */

  /*
   * Initialization:
   *  set r1, r2, r1_end and r2_end appropriately.
   */
  const std::span<const details::ClippingRect> rects1 = reg1.rects();
  const std::span<const details::ClippingRect> rects2 = reg2.rects();
  cursor.r1 = rects1.data();
  cursor.r2 = rects2.data();
  cursor.r1_end = cursor.r1 + rects1.size();
  cursor.r2_end = cursor.r2 + rects2.size();

  /*
   * Allocate a reasonable number of rectangles for the result. The idea
   * is to allocate enough so the individual functions don't need to
   * reallocate and copy the array, which is time consuming, yet we don't
   * have to worry about using too much memory.
   */
  Rects rects;
  rects.reserve(std::max(rects1.size(), rects2.size()) * 2);

  /*
   * Initialize ybot and ytop.
   * In the upcoming loop, ybot and ytop serve different functions depending
   * on whether the band being handled is an overlapping or non-overlapping
   * band.
   *  In the case of a non-overlapping band (only one of the regions
   * has points in the band), ybot is the bottom of the most recent
   * intersection and thus clips the top of the rectangles in that band.
   * ytop is the top of the next intersection between the two regions and
   * serves to clip the bottom of the rectangles in the current band.
   *  For an overlapping band (where the two regions intersect), ytop clips
   * the top of the rectangles of both regions and ybot clips the bottoms.
   */
  if (reg1.bounds_.top < reg2.bounds_.top) {
    cursor.ybot = reg1.bounds_.top;
  } else {
    cursor.ybot = reg2.bounds_.top;
  }

  /*
   * prev_band serves to mark the start of the previous band so rectangles
   * can be coalesced into larger rectangles. qv. mi_coalesce, above.
   * In the beginning, there is no previous band, so prev_band == cur_band
   * (cur_band is set later on, of course, but the first band will always
   * start at index 0). prev_band and cur_band must be indices because of
   * the possible expansion, and resultant moving, of the array of
   * rectangles.
   */
  cursor.prev_band = 0;

  while ((cursor.r1 != cursor.r1_end) && (cursor.r2 != cursor.r2_end)) {
    mi_region_op_band(rects, cursor, overlap_func, non_overlap1_func,
                      non_overlap2_func);
  }

  /*
   * Deal with whichever region still has rectangles left.
   */
  cur_band = static_cast<int>(rects.size());
  if (cursor.r1 != cursor.r1_end) {
    if (non_overlap1_func != nullptr) {
      mi_remaining_bands(rects, cursor.r1, cursor.r1_end, cursor.ybot,
                         non_overlap1_func);
    }
  } else if ((cursor.r2 != cursor.r2_end) && (non_overlap2_func != nullptr)) {
    mi_remaining_bands(rects, cursor.r2, cursor.r2_end, cursor.ybot,
                       non_overlap2_func);
  }

  if (std::ssize(rects) != cur_band) {
    (void)mi_coalesce(rects, cursor.prev_band, cur_band);
  }
  return rects;
}

// Handles a non-overlapping band for the union operation. Just adds the
// rectangles into the region. Doesn't have to check for subsumption or
// anything.
void Region::Support::mi_union_non_o(Rects& rects,
                                     const details::ClippingRect* r,
                                     const details::ClippingRect* r_end,
                                     int top, int bottom) {
  assert(top < bottom);

  while (r != r_end) {
    assert(r->left < r->right);
    rects.push_back(
        {.left = r->left, .top = top, .right = r->right, .bottom = bottom});
    r++;
  }
}

// Handles an overlapping band for the union operation. Picks the left-most
// rectangle each time and merges it into the region.
void Region::Support::mi_union_o(Rects& rects, const details::ClippingRect* r1,
                                 const details::ClippingRect* r1_end,
                                 const details::ClippingRect* r2,
                                 const details::ClippingRect* r2_end, int top,
                                 int bottom) {
  assert(top < bottom);
  while ((r1 != r1_end) && (r2 != r2_end)) {
    if (r1->left < r2->left) {
      merge_rect(rects, r1, top, bottom);
    } else {
      merge_rect(rects, r2, top, bottom);
    }
  }

  if (r1 != r1_end) {
    while (r1 != r1_end) {
      merge_rect(rects, r1, top, bottom);
    }
  } else {
    while (r2 != r2_end) {
      merge_rect(rects, r2, top, bottom);
    }
  }
}

// Whether \a outer is one rectangle that covers all of \a inner.
bool Region::Support::is_rect_around(const Region& outer, const Region& inner) {
  return outer.count_rects() == 1 && outer.bounds_.left <= inner.bounds_.left &&
         outer.bounds_.top <= inner.bounds_.top &&
         outer.bounds_.right >= inner.bounds_.right &&
         outer.bounds_.bottom >= inner.bounds_.bottom;
}

Region Region::Support::x_union_region(const Region& reg1, const Region& reg2) {
  /* checks all the simple cases */

  /*
   * region 1 and 2 are the same or region 1 is empty
   */
  if (&reg1 == &reg2 || reg1.is_empty()) {
    return reg2;
  }

  /*
   * if nothing to union (region 2 empty)
   */
  if (reg2.is_empty()) {
    return reg1;
  }

  /*
   * One region is a rectangle that completely subsumes the other
   */
  if (is_rect_around(reg1, reg2)) {
    return reg1;
  }
  if (is_rect_around(reg2, reg1)) {
    return reg2;
  }

  Rects rects =
      mi_region_op(reg1, reg2, mi_union_o, mi_union_non_o, mi_union_non_o);
  return {details::ClippingRect{
              .left = std::min(reg1.bounds_.left, reg2.bounds_.left),
              .top = std::min(reg1.bounds_.top, reg2.bounds_.top),
              .right = std::max(reg1.bounds_.right, reg2.bounds_.right),
              .bottom = std::max(reg1.bounds_.bottom, reg2.bounds_.bottom)},
          std::move(rects)};
}

// Deals with a non-overlapping band for subtraction. Any parts from region
// 2 we discard. Anything from region 1 we add to the region.
void Region::Support::mi_subtract_non_o1(Rects& rects,
                                         const details::ClippingRect* r,
                                         const details::ClippingRect* r_end,
                                         int top, int bottom) {
  assert(top < bottom);

  while (r != r_end) {
    assert(r->left < r->right);
    rects.push_back(
        {.left = r->left, .top = top, .right = r->right, .bottom = bottom});

    r++;
  }
}

// Overlapping band subtraction. left is the left-most point not yet
// checked.
void Region::Support::mi_subtract_o(Rects& rects,
                                    const details::ClippingRect* r1,
                                    const details::ClippingRect* r1_end,
                                    const details::ClippingRect* r2,
                                    const details::ClippingRect* r2_end,
                                    int top, int bottom) {
  int left = 0;

  left = r1->left;

  assert(top < bottom);

  while ((r1 != r1_end) && (r2 != r2_end)) {
    if (r2->right <= left) {
      /*
       * Subtrahend missed the boat: go to next subtrahend.
       */
      r2++;
    } else if (r2->left <= left) {
      /*
       * Subtrahend precedes minuend: nuke left edge of minuend.
       */
      pass_subtrahend(r1, r1_end, r2, left);
    } else if (r2->left < r1->right) {
      /*
       * Left part of subtrahend covers part of minuend: add uncovered
       * part of minuend to region and skip to next subtrahend.
       */
      assert(left < r2->left);
      rects.push_back(
          {.left = left, .top = top, .right = r2->left, .bottom = bottom});
      pass_subtrahend(r1, r1_end, r2, left);
    } else {
      /*
       * Minuend used up: add any remaining piece before advancing.
       */
      if (r1->right > left) {
        rects.push_back(
            {.left = left, .top = top, .right = r1->right, .bottom = bottom});
      }
      next_minuend(r1, r1_end, left);
    }
  }

  /*
   * Add remaining minuend rectangles to region.
   */
  while (r1 != r1_end) {
    assert(left < r1->right);
    rects.push_back(
        {.left = left, .top = top, .right = r1->right, .bottom = bottom});

    next_minuend(r1, r1_end, left);
  }
}

// reg_m without reg_s. S stands for subtrahend, M for minuend.
Region Region::Support::x_subtract_region(const Region& reg_m,
                                          const Region& reg_s) {
  /* check for trivial reject */
  if (reg_m.is_empty() || reg_s.is_empty() ||
      !extents_overlap(reg_m.bounds_, reg_s.bounds_)) {
    return reg_m;
  }

  Rects rects =
      mi_region_op(reg_m, reg_s, mi_subtract_o, mi_subtract_non_o1, nullptr);

  /*
   * The bounds are found after mi_region_op: this way there's no checking
   * against rectangles that will be nuked due to coalescing, so we have
   * to examine fewer rectangles.
   */
  const details::ClippingRect extents = mi_extents(rects);
  return {extents, std::move(rects)};
}

Region Region::Support::x_xor_region(const Region& sra, const Region& srb) {
  return x_union_region(x_subtract_region(sra, srb),
                        x_subtract_region(srb, sra));
}

bool Region::Support::x_point_in_region(const Region& region, int x, int y) {
  // a linear search, as in Haiku (the rectangles are in bands sorted by y)
  return box_contains(region.bounds_, x, y) &&
         std::ranges::any_of(region.rects(),
                             [x, y](const details::ClippingRect& box) {
                               return box_contains(box, x, y);
                             });
}

Region::Support::RectInRegion Region::Support::x_rect_in_region(
    const Region& region, const details::ClippingRect& rect) {
  const details::ClippingRect* prect = &rect;
  RectInRegionScan scan{};

  scan.rx = prect->left;
  scan.ry = prect->top;

  /* this is (just) a useful optimization */
  if (region.is_empty() || !extents_overlap(region.bounds_, *prect)) {
    return RectInRegion::out;
  }

  scan.part_out = false;
  scan.part_in = false;

  /* can stop when both part_out and part_in are true, or we reach prect->bottom
   */
  for (const details::ClippingRect& box : region.rects()) {
    if (!scan_box(&box, prect, scan)) {
      break;
    }
  }

  if (!scan.part_in) {
    return RectInRegion::out;
  }
  return scan.ry < prect->bottom ? RectInRegion::part : RectInRegion::in;
}

// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)

}  // namespace ngui::gfx
