// SPDX-FileCopyrightText: 1987, 1998 The Open Group
// SPDX-FileCopyrightText: 1987 Digital Equipment Corporation, Maynard,
// Massachusetts. All Rights Reserved SPDX-FileCopyrightText: 2026 The NewGUI
// Authors
//
// SPDX-License-Identifier: MIT-open-group AND HPND

// Ported from Haiku: headers/private/interface/RegionSupport.h (commit
// b1d497bb69), which takes it from X11. The original notices follow and also
// cover NewGUI's changes. A comparison with Haiku's file shows three kinds:
// - names: types, functions and members follow NewGUI's conventions, and
//   the includes are NewGUI's;
// - structure: the helper functions region_support.cpp was split into are
//   declared here (merge_rect(), is_rect_around(), mi_region_op_band(),
//   mi_non_overlap_band(), mi_remaining_bands(), RegionOpCursor);
//   XOffsetRegion is left out;
// - types: the band functions add to a std::vector and return nothing,
//   x_rect_in_region() returns the scoped enum RectInRegion, and the four set
//   operations return the region (X11's int carried no meaning: no caller
//   read it).

/* $Xorg: region.h,v 1.4 2001/02/09 02:03:40 xorgcvs Exp $ */
/************************************************************************

Copyright 1987, 1998  The Open Group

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


Copyright 1987 by Digital Equipment Corporation, Maynard, Massachusetts.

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

#pragma once

#include <libngui/gfx/region.hpp>

#include <cstdint>
#include <vector>

namespace ngui::gfx {

class Region::Support {
 public:
  // Union, intersection, difference and symmetric difference; both sources
  // may be one and the same region.
  static Region x_union_region(const Region& reg1, const Region& reg2);
  static Region x_intersect_region(const Region& reg1, const Region& reg2);
  static Region x_subtract_region(const Region& reg_m, const Region& reg_s);
  static Region x_xor_region(const Region& sra, const Region& srb);

  static bool x_point_in_region(const Region& region, int x, int y);

  // How a rectangle lies to a region: outside of it, partly in it or wholly
  // in it (X11's RectangleOut, RectanglePart and RectangleIn).
  enum class RectInRegion : std::uint8_t { out, part, in };

  static RectInRegion x_rect_in_region(const Region& region,
                                       const details::ClippingRect& rect);

 private:
  using Rects = std::vector<details::ClippingRect>;
  using Rect = details::ClippingRect;

  static void merge_rect(Rects& rects, const Rect*& r, int top, int bottom);
  static bool is_rect_around(const Region& outer, const Region& inner);

  static Rect mi_extents(const Rects& rects);
  static int mi_coalesce(Rects& rects, int prev_start, int cur_start);
  static void mi_intersect_o(Rects& rects, const Rect* r1, const Rect* r1_end,
                             const Rect* r2, const Rect* r2_end, int top,
                             int bottom);
  static void mi_union_non_o(Rects& rects, const Rect* r, const Rect* r_end,
                             int top, int bottom);
  static void mi_union_o(Rects& rects, const Rect* r1, const Rect* r1_end,
                         const Rect* r2, const Rect* r2_end, int top,
                         int bottom);
  static void mi_subtract_o(Rects& rects, const Rect* r1, const Rect* r1_end,
                            const Rect* r2, const Rect* r2_end, int top,
                            int bottom);
  static void mi_subtract_non_o1(Rects& rects, const Rect* r, const Rect* r_end,
                                 int top, int bottom);

  // The band functions of mi_region_op(), which add to \a rects: what to do
  // with a band both regions cover (OverlapProc) and with one only one of
  // them covers (NonOverlapProc).
  using OverlapProc = void (*)(Rects& rects, const Rect* r1, const Rect* r1_end,
                               const Rect* r2, const Rect* r2_end, int top,
                               int bottom);
  using NonOverlapProc = void (*)(Rects& rects, const Rect* r,
                                  const Rect* r_end, int top, int bottom);

  static Rects mi_region_op(const Region& reg1, const Region& reg2,
                            OverlapProc overlap_func,
                            NonOverlapProc non_overlap1_func,
                            NonOverlapProc non_overlap2_func);

  // Where mi_region_op stands in both source regions, carried from band to
  // band
  struct RegionOpCursor {
    const Rect* r1;      // Pointer into first region
    const Rect* r1_end;  // End of 1st region
    const Rect* r2;      // Pointer into 2d region
    const Rect* r2_end;  // End of 2d region
    int ybot;            // Bottom of intersection
    int prev_band;       // Index of start of previous band in the result
  };

  static void mi_region_op_band(Rects& rects, RegionOpCursor& cursor,
                                OverlapProc overlap_func,
                                NonOverlapProc non_overlap1_func,
                                NonOverlapProc non_overlap2_func);
  static void mi_non_overlap_band(Rects& rects, const Rect* r,
                                  const Rect* r_band_end, int other_top,
                                  int ybot, NonOverlapProc func);
  static void mi_remaining_bands(Rects& rects, const Rect* r, const Rect* r_end,
                                 int ybot, NonOverlapProc func);
};

}  // namespace ngui::gfx
