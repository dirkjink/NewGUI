/*
 * Copyright 2026, The NewGUI Authors.
 * SPDX-License-Identifier: MIT-open-group AND HPND
 *
 * Ported from Haiku: src/kits/interface/RegionSupport.cpp (commit b1d497bb69),
 * which takes it from X11. The original notices follow and also cover
 * NewGUI's changes: class names, includes and what the compilers flag at
 * NewGUI's warning level.
 */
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

#include <stdlib.h>
#include <algorithm>
#include <new>

using std::nothrow;

namespace ngui::gfx {

#ifdef DEBUG
#include <stdio.h>
#define assert(expr)                                                    \
  {                                                                     \
    if (!(expr))                                                        \
      fprintf(stderr, "Assertion failed file %s, line %d: " #expr "\n", \
              __FILE__, __LINE__);                                      \
  }
#else
#define assert(expr)
#endif

/* 1 if two clipping_rects overlap.
 *  0 if two clipping_rects do not overlap.
 *  Remember, right and bottom are not in the region
 */
#define EXTENTCHECK(r1, r2)                                \
  ((r1)->right > (r2)->left && (r1)->left < (r2)->right && \
   (r1)->bottom > (r2)->top && (r1)->top < (r2)->bottom)

/*
 *  update region bounds_
 */
#define EXTENTS(r, idRect)                                                  \
  {                                                                         \
    if ((r)->left < (idRect)->bounds_.left)                                 \
      (idRect)->bounds_.left = (r)->left;                                   \
    if ((r)->top < (idRect)->bounds_.top) (idRect)->bounds_.top = (r)->top; \
    if ((r)->right > (idRect)->bounds_.right)                               \
      (idRect)->bounds_.right = (r)->right;                                 \
    if ((r)->bottom > (idRect)->bounds_.bottom)                             \
      (idRect)->bounds_.bottom = (r)->bottom;                               \
  }

/*
 *   Check to see if there is enough memory in the present region.
 *
 *   NewGUI: when realloc() fails, the old rectangles are freed and the
 *   region is left empty without rectangles (data_ NULL, as
 *   Region::set_size() leaves it), which tells mi_region_op() to stop; X11
 *   lost the old rectangles and kept the counts.
 */
#define MEMCHECK(reg, rect, firstrect)                                   \
  {                                                                      \
    if ((reg)->count_ >= ((reg)->data_size_ - 1)) {                      \
      ClippingRect* grown = (ClippingRect*)realloc(                      \
          (char*)(firstrect),                                            \
          (unsigned)(2 * (sizeof(ClippingRect)) * ((reg)->data_size_))); \
      if (grown == 0) {                                                  \
        free(firstrect);                                                 \
        (firstrect) = 0;                                                 \
        (reg)->data_size_ = 0;                                           \
        EMPTY_REGION(reg);                                               \
        return (0);                                                      \
      }                                                                  \
      (firstrect) = grown;                                               \
      (reg)->data_size_ *= 2;                                            \
      (rect) = &(firstrect)[(reg)->count_];                              \
    }                                                                    \
  }

// NOLINTBEGIN(bugprone-macro-parentheses): X11's macros, unchanged; the
// callers pass only names and member accesses
/* this routine checks to see if the previous rectangle is the same
 *  or subsumes the new rectangle to add.
 */

#define CHECK_PREVIOUS(Reg, R, Rx1, Ry1, Rx2, Ry2)             \
  (!(((Reg)->count_ > 0) && ((R - 1)->top == (Ry1)) &&         \
     ((R - 1)->bottom == (Ry2)) && ((R - 1)->left <= (Rx1)) && \
     ((R - 1)->right >= (Rx2))))

/* add a rectangle to the given Region */
#define ADDRECT(reg, r, rx1, ry1, rx2, ry2)                       \
  {                                                               \
    if (((rx1) < (rx2)) && ((ry1) < (ry2)) &&                     \
        CHECK_PREVIOUS((reg), (r), (rx1), (ry1), (rx2), (ry2))) { \
      (r)->left = (rx1);                                          \
      (r)->top = (ry1);                                           \
      (r)->right = (rx2);                                         \
      (r)->bottom = (ry2);                                        \
      EXTENTS((r), (reg));                                        \
      (reg)->count_++;                                            \
      (r)++;                                                      \
    }                                                             \
  }

/* add a rectangle to the given Region */
#define ADDRECTNOX(reg, r, rx1, ry1, rx2, ry2)                    \
  {                                                               \
    if ((rx1 < rx2) && (ry1 < ry2) &&                             \
        CHECK_PREVIOUS((reg), (r), (rx1), (ry1), (rx2), (ry2))) { \
      (r)->left = (rx1);                                          \
      (r)->top = (ry1);                                           \
      (r)->right = (rx2);                                         \
      (r)->bottom = (ry2);                                        \
      (reg)->count_++;                                            \
      (r)++;                                                      \
    }                                                             \
  }

#define EMPTY_REGION(p_reg) p_reg->make_empty()

#define REGION_NOT_EMPTY(p_reg) p_reg->count_

#define INBOX(r, x, y)                                             \
  ((((r).right > x)) && (((r).left <= x)) && (((r).bottom > y)) && \
   (((r).top <= y)))
// NOLINTEND(bugprone-macro-parentheses)

/* Create a new empty region */
Region* Region::Support::create_region(void) { return new (nothrow) Region(); }

void Region::Support::destroy_region(Region* r) { delete r; }

/* -
 *-----------------------------------------------------------------------
 * mi_set_extents --
 *  Reset the bounds_ of a region to what they should be. Called by
 *  miSubtract and miIntersect b/c they can't figure it out along the
 *  way or do so easily, as miUnion can.
 *
 * Results:
 *  None.
 *
 * Side Effects:
 *  The region's 'bounds_' structure is overwritten.
 *
 *-----------------------------------------------------------------------
 */
void Region::Support::mi_set_extents(Region* p_reg) {
  ClippingRect* p_box;
  ClippingRect* p_box_end;
  ClippingRect* p_extents;

  if (p_reg->count_ == 0) {
    p_reg->bounds_.left = 0;
    p_reg->bounds_.top = 0;
    p_reg->bounds_.right = 0;
    p_reg->bounds_.bottom = 0;
    return;
  }

  p_extents = &p_reg->bounds_;
  p_box = p_reg->data_;
  p_box_end = &p_box[p_reg->count_ - 1];

  /*
   * Since p_box is the first rectangle in the region, it must have the
   * smallest top and since p_box_end is the last rectangle in the region,
   * it must have the largest bottom, because of banding. Initialize left and
   * right from  p_box and p_box_end, resp., as good things to initialize them
   * to...
   */
  p_extents->left = p_box->left;
  p_extents->top = p_box->top;
  p_extents->right = p_box_end->right;
  p_extents->bottom = p_box_end->bottom;

  assert(p_extents->top < p_extents->bottom);
  while (p_box <= p_box_end) {
    if (p_box->left < p_extents->left) {
      p_extents->left = p_box->left;
    }
    if (p_box->right > p_extents->right) {
      p_extents->right = p_box->right;
    }
    p_box++;
  }
  assert(p_extents->left < p_extents->right);
}

/* TranslateRegion(p_region, x, y)
   translates in place
   added by raymond
*/
void Region::Support::x_offset_region(Region* p_region, int x, int y) {
  int nbox;
  ClippingRect* pbox;

  pbox = p_region->data_;
  nbox = p_region->count_;

  while (nbox--) {
    pbox->left += x;
    pbox->right += x;
    pbox->top += y;
    pbox->bottom += y;
    pbox++;
  }
  p_region->bounds_.left += x;
  p_region->bounds_.right += x;
  p_region->bounds_.top += y;
  p_region->bounds_.bottom += y;
}

/*
   Utility procedure Compress:
   Replace r by the region r', where
     p in r' iff (Quantifer m <= dx) (p + m in r), and
     Quantifier is Exists if grow is true, For all if grow is false, and
     (x,y) + m = (x+m,y) if xdir is true; (x,y+m) if xdir is false.

   Thus, if xdir is true and grow is false, r is replaced by the region
   of all points p such that p and the next dx points on the same
   horizontal scan line are all in r.  We do this using by noting
   that p is the head of a run of length 2^i + k iff p is the head
   of a run of length 2^i and p+2^i is the head of a run of length
   k. Thus, the loop invariant: s contains the region corresponding
   to the runs of length shift.  r contains the region corresponding
   to the runs of length 1 + dxo & (shift-1), where dxo is the original
   value of dx.  dx = dxo & ~(shift-1).  As parameters, s and t are
   scratch regions, so that we don't have to allocate them on every
   call.
*/

#if 0
#define ZOpRegion(a, b, c)                    \
  if (grow)                                   \
    Region::Support::x_union_region(a, b, c); \
  else                                        \
    Region::Support::x_intersect_region(a, b, c)
#define ZShiftRegion(a, b)                     \
  if (xdir)                                    \
    Region::Support::x_offset_region(a, b, 0); \
  else                                         \
    Region::Support::x_offset_region(a, 0, b)
#define ZCopyRegion(a, b) Region::Support::x_union_region(a, a, b)

static void
Compress(
    Region* r, Region* s, Region* t,
    register unsigned dx,
    register int xdir, register int grow)
{
    register unsigned shift = 1;

    ZCopyRegion(r, s);
    while (dx) {
        if (dx & shift) {
            ZShiftRegion(r, -(int)shift);
            ZOpRegion(r, s, r);
            dx -= shift;
            if (!dx) break;
        }
        ZCopyRegion(s, t);
        ZShiftRegion(s, -(int)shift);
        ZOpRegion(s, t, s);
        shift <<= 1;
    }
}

#undef ZOpRegion
#undef ZShiftRegion
#undef ZCopyRegion

int
XShrinkRegion(
    Region* r,
    int dx, int dy)
{
    Region* s;
    Region* t;
    int grow;

    if (!dx && !dy) return 0;
    if ((! (s = create_region()))  || (! (t = create_region()))) return 0;
    if ((grow = (dx < 0))) dx = -dx;
    if (dx) Compress(r, s, t, (unsigned) 2*dx, true, grow);
    if ((grow = (dy < 0))) dy = -dy;
    if (dy) Compress(r, s, t, (unsigned) 2*dy, false, grow);
    x_offset_region(r, dx, dy);
    destroy_region(s);
    destroy_region(t);
    return 0;
}

#ifdef notdef
/***********************************************************
 *     Bop down the array of data_ until we have passed
 *     scanline y.  count_ is the data_size_ of the array.
 ***********************************************************/

static ClippingRect*
IndexRects(
    register ClippingRect *rect,
    register int rectCount,
    register int y)
{
     while ((rectCount--) && (rect->bottom <= y))
        rect++;
     return(rect);
}
#endif
#endif  // 0

/* ======================================================================
 *      Region* Intersection
 *====================================================================*/
/* -
 *-----------------------------------------------------------------------
 * mi_intersect_o --
 *  Handle an overlapping band for miIntersect.
 *
 * Results:
 *  None.
 *
 * Side Effects:
 *  Rectangles may be added to the region.
 *
 *-----------------------------------------------------------------------
 */
int Region::Support::mi_intersect_o(Region* p_reg, ClippingRect* r1,
                                    ClippingRect* r1_end, ClippingRect* r2,
                                    ClippingRect* r2_end, int top, int bottom) {
  int left;
  int right;
  ClippingRect* p_next_rect;

  p_next_rect = &p_reg->data_[p_reg->count_];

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

      MEMCHECK(p_reg, p_next_rect, p_reg->data_);
      p_next_rect->left = left;
      p_next_rect->top = top;
      p_next_rect->right = right;
      p_next_rect->bottom = bottom;
      p_reg->count_ += 1;
      p_next_rect++;
      assert(p_reg->count_ <= p_reg->data_size_);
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
  return 0; /* lint */
}

int Region::Support::x_intersect_region(
    const Region* reg1, const Region* reg2, /* source regions */
    Region* new_reg)                        /* destination Region* */
{
  /* check for trivial reject */
  if ((!(reg1->count_)) || (!(reg2->count_)) ||
      (!EXTENTCHECK(&reg1->bounds_, &reg2->bounds_))) {
    new_reg->count_ = 0;
  } else {
    mi_region_op(new_reg, reg1, reg2, mi_intersect_o, NULL, NULL);
  }

  /*
   * Can't alter new_reg's bounds_ before we call mi_region_op because
   * it might be one of the source regions and mi_region_op depends
   * on the bounds_ of those regions being the same. Besides, this
   * way there's no checking against rectangles that will be nuked
   * due to coalescing, so we have to examine fewer rectangles.
   */
  mi_set_extents(new_reg);
  return 1;
}

void Region::Support::mi_region_copy(Region* dstrgn, const Region* rgn)

{
  *dstrgn = *rgn;
}

#if 0
#ifdef notdef

/*
 *  combinRegs(new_reg, reg1, reg2)
 *    if one region is above or below the other.
 */

static void
combineRegs(
    register Region* newReg,
    Region* reg1,
    Region* reg2)
{
    register Region* tempReg;
    register ClippingRect *rects_;
    register ClippingRect *rects1;
    register ClippingRect *rects2;
    register int total;

    rects1 = reg1->data_;
    rects2 = reg2->data_;

    total = reg1->count_ + reg2->count_;
    if (! (tempReg = create_region()))
	return;
    tempReg->data_size_ = total;
    /* region 1 is below region 2  */
    if (reg1->bounds_.top > reg2->bounds_.top)
    {
        mi_region_copy(tempReg, reg2);
        rects_ = &tempReg->data_[tempReg->count_];
        total -= tempReg->count_;
        while (total--)
            *rects_++ = *rects1++;
    }
    else
    {
        mi_region_copy(tempReg, reg1);
        rects_ = &tempReg->data_[tempReg->count_];
        total -= tempReg->count_;
        while (total--)
            *rects_++ = *rects2++;
    }
    tempReg->bounds_ = reg1->bounds_;
    tempReg->count_ = reg1->count_ + reg2->count_;
    EXTENTS(&reg2->bounds_, tempReg);
    mi_region_copy(newReg, tempReg);

    destroy_region(tempReg);
}

/*
 *  QuickCheck checks to see if it does not have to go through all the
 *  the ugly code for the region call.  It returns 1 if it did all
 *  the work for Union, otherwise 0 - still work to be done.
 */

static int
QuickCheck(Region* newReg, Region* reg1, Region* reg2)
{

    /* if unioning with itself or no data_ to union with  */
    if ( (reg1 == reg2) || (!(reg1->count_)) )
    {
        mi_region_copy(newReg, reg2);
        return true;
    }

    /* if nothing to union   */
    if (!(reg2->count_))
    {
        mi_region_copy(newReg, reg1);
        return true;
    }

    /* could put an extent check to see if add above or below */

    if ((reg1->bounds_.top >= reg2->bounds_.bottom) ||
        (reg2->bounds_.top >= reg1->bounds_.bottom) )
    {
        combineRegs(newReg, reg1, reg2);
        return true;
    }
    return false;
}

/* TopRects(data_, reg1, reg2)
 * N.B. We now assume that reg1 and reg2 intersect.  Therefore we are
 * NOT checking in the two while loops for stepping off the end of the
 * region.
 */

static int
TopRects(
    register Region* newReg,
    register ClippingRect *rects_,
    register Region* reg1,
    register Region* reg2,
    ClippingRect *FirstRect)
{
    register ClippingRect *tempRects;

    /* need to add some data_ from region 1 */
    if (reg1->bounds_.top < reg2->bounds_.top)
    {
        tempRects = reg1->data_;
        while(tempRects->top < reg2->bounds_.top)
	{
	    MEMCHECK(newReg, rects_, FirstRect);
            ADDRECTNOX(newReg,rects_, tempRects->left, tempRects->top,
		       tempRects->right, std::min(tempRects->bottom, reg2->bounds_.top));
            tempRects++;
	}
    }
    /* need to add some data_ from region 2 */
    if (reg2->bounds_.top < reg1->bounds_.top)
    {
        tempRects = reg2->data_;
        while (tempRects->top < reg1->bounds_.top)
        {
            MEMCHECK(newReg, rects_, FirstRect);
            ADDRECTNOX(newReg, rects_, tempRects->left,tempRects->top,
		       tempRects->right, std::min(tempRects->bottom, reg1->bounds_.top));
            tempRects++;
	}
    }
    return 1;
}
#endif  // notdef
#endif  // 0

/* ======================================================================
 *      Generic Region* Operator
 *====================================================================*/

/* -
 *-----------------------------------------------------------------------
 * mi_coalesce --
 *  Attempt to merge the boxes in the current band with those in the
 *  previous one. Used only by mi_region_op.
 *
 * Results:
 *  The new index for the previous band.
 *
 * Side Effects:
 *  If coalescing takes place:
 *      - rectangles in the previous band will have their bottom fields
 *        altered.
 *      - p_reg->count_ will be decreased.
 *
 *-----------------------------------------------------------------------
 */
int Region::Support::mi_coalesce(
    Region* p_reg,  /* Region* to coalesce */
    int prev_start, /* Index of start of previous band */
    int cur_start)  /* Index of start of current band */
{
  ClippingRect* p_prev_box; /* Current box in previous band */
  ClippingRect* p_cur_box;  /* Current box in current band */
  ClippingRect* p_reg_end;  /* End of region */
  int cur_num_rects;        /* Number of rectangles in current
                             * band */
  int prev_num_rects;       /* Number of rectangles in previous
                             * band */
  int band_y1;              /* Y1 coordinate for current band */

  p_reg_end = &p_reg->data_[p_reg->count_];

  p_prev_box = &p_reg->data_[prev_start];
  prev_num_rects = cur_start - prev_start;

  /*
   * Figure out how many rectangles are in the current band. Have to do
   * this because multiple bands could have been added in mi_region_op
   * at the end when one region has been exhausted.
   */
  p_cur_box = &p_reg->data_[cur_start];
  band_y1 = p_cur_box->top;
  for (cur_num_rects = 0;
       (p_cur_box != p_reg_end) && (p_cur_box->top == band_y1);
       cur_num_rects++) {
    p_cur_box++;
  }

  if (p_cur_box != p_reg_end) {
    /*
     * If more than one band was added, we have to find the start
     * of the last band added so the next coalescing job can start
     * at the right place... (given when multiple bands are added,
     * this may be pointless -- see above).
     */
    p_reg_end--;
    while (p_reg_end[-1].top == p_reg_end->top) {
      p_reg_end--;
    }
    cur_start = (int)(p_reg_end - p_reg->data_);
    p_reg_end = p_reg->data_ + p_reg->count_;
  }

  if ((cur_num_rects == prev_num_rects) && (cur_num_rects != 0)) {
    p_cur_box -= cur_num_rects;
    /*
     * The bands may only be coalesced if the bottom of the previous
     * matches the top scanline of the current.
     */
    if (p_prev_box->bottom == p_cur_box->top) {
      /*
       * Make sure the bands have boxes in the same places. This
       * assumes that boxes have been added in such a way that they
       * cover the most area possible. I.e. two boxes in a band must
       * have some horizontal space between them.
       */
      do {
        if ((p_prev_box->left != p_cur_box->left) ||
            (p_prev_box->right != p_cur_box->right)) {
          /*
           * The bands don't line up so they can't be coalesced.
           */
          return (cur_start);
        }
        p_prev_box++;
        p_cur_box++;
        prev_num_rects -= 1;
      } while (prev_num_rects != 0);

      p_reg->count_ -= cur_num_rects;
      p_cur_box -= cur_num_rects;
      p_prev_box -= cur_num_rects;

      /*
       * The bands may be merged, so set the bottom y of each box
       * in the previous band to that of the corresponding box in
       * the current band.
       */
      do {
        p_prev_box->bottom = p_cur_box->bottom;
        p_prev_box++;
        p_cur_box++;
        cur_num_rects -= 1;
      } while (cur_num_rects != 0);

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
      if (p_cur_box == p_reg_end) {
        cur_start = prev_start;
      } else {
        do {
          *p_prev_box++ = *p_cur_box++;
        } while (p_cur_box != p_reg_end);
      }
    }
  }
  return (cur_start);
}

/* -
 *-----------------------------------------------------------------------
 * mi_region_op --
 *  Apply an operation to two regions. Called by miUnion, miInverse,
 *  miSubtract, miIntersect...
 *
 * Results:
 *  None.
 *
 * Side Effects:
 *  The new region is overwritten.
 *
 * Notes:
 *  The idea behind this function is to view the two regions as sets.
 *  Together they cover a rectangle of area that this function divides
 *  into horizontal bands where points are covered only by one region
 *  or by both. For the first case, the nonOverlapFunc is called with
 *  each the band and the band's upper and lower bounds_. For the
 *  second, the overlap_func is called to process the entire band. It
 *  is responsible for clipping the rectangles in the band, though
 *  this function provides the boundaries.
 *  At the end of each band, the new region is coalesced, if possible,
 *  to reduce the number of rectangles in the region.
 *
 *-----------------------------------------------------------------------
 */
void Region::Support::mi_region_op(
    Region* new_reg,    /* Place to store result */
    const Region* reg1, /* First region in operation */
    const Region* reg2, /* 2d region in operation */
    int (*overlap_func)(Region* p_reg, ClippingRect* r1, ClippingRect* r1_end,
                        ClippingRect* r2, ClippingRect* r2_end, int top,
                        int bottom), /* Function to call for over-
                                      * lapping bands */
    int (*non_overlap1_func)(Region* p_reg, ClippingRect* r,
                             ClippingRect* r_end, int top,
                             int bottom), /* Function to call for non-
                                           * overlapping bands in region
                                           * 1 */
    int (*non_overlap2_func)(Region* p_reg, ClippingRect* r,
                             ClippingRect* r_end, int top,
                             int bottom)) /* Function to call for non-
                                           * overlapping bands in region
                                           * 2 */
{
  ClippingRect* r1;     /* Pointer into first region */
  ClippingRect* r2;     /* Pointer into 2d region */
  ClippingRect* r1_end; /* End of 1st region */
  ClippingRect* r2_end; /* End of 2d region */
  int ybot;             /* Bottom of intersection */
  int ytop;             /* Top of intersection */
  //   clipping_rect*  	  	oldRects;   	    	/* Old data_ for new_reg
  //   */
  int prev_band;             /* Index of start of
                              * previous band in new_reg */
  int cur_band;              /* Index of start of current
                              * band in new_reg */
  ClippingRect* r1_band_end; /* End of current band in r1 */
  ClippingRect* r2_band_end; /* End of current band in r2 */
  int top;                   /* Top of non-overlapping
                              * band */
  int bot;                   /* Bottom of non-overlapping
                              * band */

  /*
   * Initialization:
   *  set r1, r2, r1End and r2End appropriately, preserve the important
   * parts of the destination region until the end in case it's one of
   * the two source regions, then mark the "new" region empty, allocating
   * another array of rectangles for it to use.
   */
  r1 = reg1->data_;
  r2 = reg2->data_;
  r1_end = r1 + reg1->count_;
  r2_end = r2 + reg2->count_;

  //    oldRects = new_reg->data_;

  EMPTY_REGION(new_reg);

  /*
   * Allocate a reasonable number of rectangles for the new region. The idea
   * is to allocate enough so the individual functions don't need to
   * reallocate and copy the array, which is time consuming, yet we don't
   * have to worry about using too much memory. I hope to be able to
   * nuke the realloc() at the end of this function eventually.
   */
  if (!new_reg->set_size(std::max(reg1->count_, reg2->count_) * 2)) {
    return;
  }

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
  if (reg1->bounds_.top < reg2->bounds_.top) {
    ybot = reg1->bounds_.top;
  } else {
    ybot = reg2->bounds_.top;
  }

  /*
   * prev_band serves to mark the start of the previous band so rectangles
   * can be coalesced into larger rectangles. qv. mi_coalesce, above.
   * In the beginning, there is no previous band, so prev_band == cur_band
   * (cur_band is set later on, of course, but the first band will always
   * start at index 0). prev_band and cur_band must be indices because of
   * the possible expansion, and resultant moving, of the new region's
   * array of rectangles.
   */
  prev_band = 0;

  do {
    cur_band = new_reg->count_;

    /*
     * This algorithm proceeds one source-band (as opposed to a
     * destination band, which is determined by where the two regions
     * intersect) at a time. r1_band_end and r2_band_end serve to mark the
     * rectangle after the last one in the current band for their
     * respective regions.
     */
    r1_band_end = r1;
    while ((r1_band_end != r1_end) && (r1_band_end->top == r1->top)) {
      r1_band_end++;
    }

    r2_band_end = r2;
    while ((r2_band_end != r2_end) && (r2_band_end->top == r2->top)) {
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
      top = std::max(r1->top, ybot);
      bot = std::min(r1->bottom, r2->top);

      if ((top != bot) && (non_overlap1_func != NULL)) {
        (*non_overlap1_func)(new_reg, r1, r1_band_end, top, bot);
        // NewGUI: MEMCHECK could not grow the region and left it empty
        if (new_reg->data_ == NULL) {
          return;
        }
      }

      ytop = r2->top;
    } else if (r2->top < r1->top) {
      top = std::max(r2->top, ybot);
      bot = std::min(r2->bottom, r1->top);

      if ((top != bot) && (non_overlap2_func != NULL)) {
        (*non_overlap2_func)(new_reg, r2, r2_band_end, top, bot);
        // NewGUI: MEMCHECK could not grow the region and left it empty
        if (new_reg->data_ == NULL) {
          return;
        }
      }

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
    if (new_reg->count_ != cur_band) {
      prev_band = mi_coalesce(new_reg, prev_band, cur_band);
    }

    /*
     * Now see if we've hit an intersecting band. The two bands only
     * intersect if ybot > ytop
     */
    ybot = std::min(r1->bottom, r2->bottom);
    cur_band = new_reg->count_;
    if (ybot > ytop) {
      (*overlap_func)(new_reg, r1, r1_band_end, r2, r2_band_end, ytop, ybot);
      // NewGUI: MEMCHECK could not grow the region and left it empty
      if (new_reg->data_ == NULL) {
        return;
      }
    }

    if (new_reg->count_ != cur_band) {
      prev_band = mi_coalesce(new_reg, prev_band, cur_band);
    }

    /*
     * If we've finished with a band (bottom == ybot) we skip forward
     * in the region to the next band.
     */
    if (r1->bottom == ybot) {
      r1 = r1_band_end;
    }
    if (r2->bottom == ybot) {
      r2 = r2_band_end;
    }
  } while ((r1 != r1_end) && (r2 != r2_end));

  /*
   * Deal with whichever region still has rectangles left.
   */
  cur_band = new_reg->count_;
  if (r1 != r1_end) {
    if (non_overlap1_func != NULL) {
      do {
        r1_band_end = r1;
        while ((r1_band_end < r1_end) && (r1_band_end->top == r1->top)) {
          r1_band_end++;
        }
        (*non_overlap1_func)(new_reg, r1, r1_band_end, std::max(r1->top, ybot),
                             r1->bottom);
        // NewGUI: MEMCHECK could not grow the region and left it empty
        if (new_reg->data_ == NULL) {
          return;
        }
        r1 = r1_band_end;
      } while (r1 != r1_end);
    }
  } else if ((r2 != r2_end) && (non_overlap2_func != NULL)) {
    do {
      r2_band_end = r2;
      while ((r2_band_end < r2_end) && (r2_band_end->top == r2->top)) {
        r2_band_end++;
      }
      (*non_overlap2_func)(new_reg, r2, r2_band_end, std::max(r2->top, ybot),
                           r2->bottom);
      // NewGUI: MEMCHECK could not grow the region and left it empty
      if (new_reg->data_ == NULL) {
        return;
      }
      r2 = r2_band_end;
    } while (r2 != r2_end);
  }

  if (new_reg->count_ != cur_band) {
    (void)mi_coalesce(new_reg, prev_band, cur_band);
  }

  /*
   * A bit of cleanup. To keep regions from growing without bound,
   * we shrink the array of rectangles to match the new number of
   * rectangles in the region. This never goes to 0, however...
   *
   * Only do this stuff if the number of rectangles allocated is more than
   * twice the number of rectangles in the region (a simple optimization...).
   */
  //    if (new_reg->count_ < (new_reg->data_size_ >> 1))
  //    {
  //	if (REGION_NOT_EMPTY(new_reg))
  //	{
  //	    clipping_rect* prev_rects = new_reg->data_;
  //	    new_reg->data_size_ = new_reg->count_;
  //	    new_reg->data_ = (clipping_rect*) realloc ((char *) new_reg->data_,
  //				   (unsigned) (sizeof(clipping_rect) *
  // new_reg->data_size_)); 	    if (! new_reg->data_)
  // new_reg->data_ = prev_rects;
  //	}
  //	else
  //	{
  //	    /*
  //	     * No point in doing the extra work involved in an realloc if
  //	     * the region is empty
  //	     */
  //	    new_reg->data_size_ = 1;
  //	    free((char *) new_reg->data_);
  //	    new_reg->data_ = (clipping_rect*) malloc(sizeof(clipping_rect));
  //	}
  //    }
  //    free ((char *) oldRects);
  return;
}

/* ======================================================================
 *      Region* Union
 *====================================================================*/

/* -
 *-----------------------------------------------------------------------
 * mi_union_non_o --
 *  Handle a non-overlapping band for the union operation. Just
 *  Adds the rectangles into the region. Doesn't have to check for
 *  subsumption or anything.
 *
 * Results:
 *  None.
 *
 * Side Effects:
 *  p_reg->count_ is incremented and the final rectangles overwritten
 *  with the rectangles we're passed.
 *
 *-----------------------------------------------------------------------
 */
int Region::Support::mi_union_non_o(Region* p_reg, ClippingRect* r,
                                    ClippingRect* r_end, int top, int bottom) {
  ClippingRect* p_next_rect = &p_reg->data_[p_reg->count_];

  assert(top < bottom);

  while (r != r_end) {
    assert(r->left < r->right);
    MEMCHECK(p_reg, p_next_rect, p_reg->data_);
    p_next_rect->left = r->left;
    p_next_rect->top = top;
    p_next_rect->right = r->right;
    p_next_rect->bottom = bottom;
    p_reg->count_ += 1;
    p_next_rect++;

    assert(p_reg->count_ <= p_reg->data_size_);
    r++;
  }
  return 0;
}

/* -
 *-----------------------------------------------------------------------
 * mi_union_o --
 *  Handle an overlapping band for the union operation. Picks the
 *  left-most rectangle each time and merges it into the region.
 *
 * Results:
 *  None.
 *
 * Side Effects:
 *  Rectangles are overwritten in p_reg->data_ and p_reg->count_ will
 *  be changed.
 *
 *-----------------------------------------------------------------------
 */

int Region::Support::mi_union_o(Region* pReg, ClippingRect* r1,
                                ClippingRect* r1_end, ClippingRect* r2,
                                ClippingRect* r2_end, int top, int bottom) {
  ClippingRect* pNextRect;

  pNextRect = &pReg->data_[pReg->count_];

// NOLINTBEGIN(bugprone-macro-parentheses): X11's macro, unchanged; r is a
// plain name
#define MERGERECT(r)                                                          \
  if ((pReg->count_ != 0) && (pNextRect[-1].top == top) &&                    \
      (pNextRect[-1].bottom == bottom) && (pNextRect[-1].right >= r->left)) { \
    if (pNextRect[-1].right < r->right) {                                     \
      pNextRect[-1].right = r->right;                                         \
      assert(pNextRect[-1].left < pNextRect[-1].right);                       \
    }                                                                         \
  } else {                                                                    \
    MEMCHECK(pReg, pNextRect, pReg->data_);                                   \
    pNextRect->top = top;                                                     \
    pNextRect->bottom = bottom;                                               \
    pNextRect->left = r->left;                                                \
    pNextRect->right = r->right;                                              \
    pReg->count_ += 1;                                                        \
    pNextRect += 1;                                                           \
  }                                                                           \
  assert(p_reg->count_ <= p_reg->data_size_);                                 \
  r++;
  // NOLINTEND(bugprone-macro-parentheses)

  assert(top < bottom);
  while ((r1 != r1_end) && (r2 != r2_end)) {
    if (r1->left < r2->left) {
      MERGERECT(r1);
    } else {
      MERGERECT(r2);
    }
  }

  if (r1 != r1_end) {
    do {
      MERGERECT(r1);
    } while (r1 != r1_end);
  } else {
    while (r2 != r2_end) {
      MERGERECT(r2);
    }
  }
  return 0; /* lint */
}

int Region::Support::x_union_region(const Region* reg1,
                                    const Region* reg2, /* source regions     */
                                    Region* new_reg) /* destination Region* */
{
  /* checks all the simple cases */

  /*
   * Region* 1 and 2 are the same or region 1 is empty
   */
  if ((reg1 == reg2) || (!(reg1->count_))) {
    if (new_reg != reg2) {
      mi_region_copy(new_reg, reg2);
    }
    return 1;
  }

  /*
   * if nothing to union (region 2 empty)
   */
  if (!(reg2->count_)) {
    if (new_reg != reg1) {
      mi_region_copy(new_reg, reg1);
    }
    return 1;
  }

  /*
   * Region* 1 completely subsumes region 2
   */
  if ((reg1->count_ == 1) && (reg1->bounds_.left <= reg2->bounds_.left) &&
      (reg1->bounds_.top <= reg2->bounds_.top) &&
      (reg1->bounds_.right >= reg2->bounds_.right) &&
      (reg1->bounds_.bottom >= reg2->bounds_.bottom)) {
    if (new_reg != reg1) {
      mi_region_copy(new_reg, reg1);
    }
    return 1;
  }

  /*
   * Region* 2 completely subsumes region 1
   */
  if ((reg2->count_ == 1) && (reg2->bounds_.left <= reg1->bounds_.left) &&
      (reg2->bounds_.top <= reg1->bounds_.top) &&
      (reg2->bounds_.right >= reg1->bounds_.right) &&
      (reg2->bounds_.bottom >= reg1->bounds_.bottom)) {
    if (new_reg != reg2) {
      mi_region_copy(new_reg, reg2);
    }
    return 1;
  }

  mi_region_op(new_reg, reg1, reg2, mi_union_o, mi_union_non_o, mi_union_non_o);
  // NewGUI: out of memory, the region stays empty
  if (new_reg->data_ == NULL) {
    return 0;
  }

  new_reg->bounds_.left = std::min(reg1->bounds_.left, reg2->bounds_.left);
  new_reg->bounds_.top = std::min(reg1->bounds_.top, reg2->bounds_.top);
  new_reg->bounds_.right = std::max(reg1->bounds_.right, reg2->bounds_.right);
  new_reg->bounds_.bottom =
      std::max(reg1->bounds_.bottom, reg2->bounds_.bottom);

  return 1;
}

/* ======================================================================
 *            Region* Subtraction
 *====================================================================*/

/* -
 *-----------------------------------------------------------------------
 * miSubtractNonO --
 *  Deal with non-overlapping band for subtraction. Any parts from
 *  region 2 we discard. Anything from region 1 we add to the region.
 *
 * Results:
 *  None.
 *
 * Side Effects:
 *  p_reg may be affected.
 *
 *-----------------------------------------------------------------------
 */
int Region::Support::mi_subtract_non_o1(Region* p_reg, ClippingRect* r,
                                        ClippingRect* r_end, int top,
                                        int bottom) {
  ClippingRect* p_next_rect;

  p_next_rect = &p_reg->data_[p_reg->count_];

  assert(top < bottom);

  while (r != r_end) {
    assert(r->left < r->right);
    MEMCHECK(p_reg, p_next_rect, p_reg->data_);
    p_next_rect->left = r->left;
    p_next_rect->top = top;
    p_next_rect->right = r->right;
    p_next_rect->bottom = bottom;
    p_reg->count_ += 1;
    p_next_rect++;

    assert(p_reg->count_ <= p_reg->data_size_);

    r++;
  }
  return 0; /* lint */
}

/* -
 *-----------------------------------------------------------------------
 * mi_subtract_o --
 *  Overlapping band subtraction. left is the left-most point not yet
 *  checked.
 *
 * Results:
 *  None.
 *
 * Side Effects:
 *  p_reg may have rectangles added to it.
 *
 *-----------------------------------------------------------------------
 */
int Region::Support::mi_subtract_o(Region* p_reg, ClippingRect* r1,
                                   ClippingRect* r1_end, ClippingRect* r2,
                                   ClippingRect* r2_end, int top, int bottom) {
  ClippingRect* p_next_rect;
  int left;

  left = r1->left;

  assert(top < bottom);
  p_next_rect = &p_reg->data_[p_reg->count_];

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
      left = r2->right;
      if (left >= r1->right) {
        /*
         * Minuend completely covered: advance to next minuend and
         * reset left fence to edge of new minuend.
         */
        r1++;
        if (r1 != r1_end) {
          left = r1->left;
        }
      } else {
        /*
         * Subtrahend now used up since it doesn't extend beyond
         * minuend
         */
        r2++;
      }
    } else if (r2->left < r1->right) {
      /*
       * Left part of subtrahend covers part of minuend: add uncovered
       * part of minuend to region and skip to next subtrahend.
       */
      assert(left < r2->left);
      MEMCHECK(p_reg, p_next_rect, p_reg->data_);
      p_next_rect->left = left;
      p_next_rect->top = top;
      p_next_rect->right = r2->left;
      p_next_rect->bottom = bottom;
      p_reg->count_ += 1;
      p_next_rect++;

      assert(p_reg->count_ <= p_reg->data_size_);

      left = r2->right;
      if (left >= r1->right) {
        /*
         * Minuend used up: advance to new...
         */
        r1++;
        if (r1 != r1_end) {
          left = r1->left;
        }
      } else {
        /*
         * Subtrahend used up
         */
        r2++;
      }
    } else {
      /*
       * Minuend used up: add any remaining piece before advancing.
       */
      if (r1->right > left) {
        MEMCHECK(p_reg, p_next_rect, p_reg->data_);
        p_next_rect->left = left;
        p_next_rect->top = top;
        p_next_rect->right = r1->right;
        p_next_rect->bottom = bottom;
        p_reg->count_ += 1;
        p_next_rect++;
        assert(p_reg->count_ <= p_reg->data_size_);
      }
      r1++;
      if (r1 != r1_end) {
        left = r1->left;
      }
    }
  }

  /*
   * Add remaining minuend rectangles to region.
   */
  while (r1 != r1_end) {
    assert(left < r1->right);
    MEMCHECK(p_reg, p_next_rect, p_reg->data_);
    p_next_rect->left = left;
    p_next_rect->top = top;
    p_next_rect->right = r1->right;
    p_next_rect->bottom = bottom;
    p_reg->count_ += 1;
    p_next_rect++;

    assert(p_reg->count_ <= p_reg->data_size_);

    r1++;
    if (r1 != r1_end) {
      left = r1->left;
    }
  }
  return 0; /* lint */
}

/* -
 *-----------------------------------------------------------------------
 * miSubtract --
 *  Subtract reg_s from reg_m and leave the result in reg_d.
 *  S stands for subtrahend, M for minuend and D for difference.
 *
 * Results:
 *  true.
 *
 * Side Effects:
 *  reg_d is overwritten.
 *
 *-----------------------------------------------------------------------
 */

int Region::Support::x_subtract_region(const Region* reg_m, const Region* reg_s,
                                       Region* reg_d) {
  /* check for trivial reject */
  if ((!(reg_m->count_)) || (!(reg_s->count_)) ||
      (!EXTENTCHECK(&reg_m->bounds_, &reg_s->bounds_))) {
    mi_region_copy(reg_d, reg_m);
    return 1;
  }

  mi_region_op(reg_d, reg_m, reg_s, mi_subtract_o, mi_subtract_non_o1, NULL);

  /*
   * Can't alter new_reg's bounds_ before we call mi_region_op because
   * it might be one of the source regions and mi_region_op depends
   * on the bounds_ of those regions being the unaltered. Besides, this
   * way there's no checking against rectangles that will be nuked
   * due to coalescing, so we have to examine fewer rectangles.
   */
  mi_set_extents(reg_d);
  return 1;
}

int Region::Support::x_xor_region(const Region* sra, const Region* srb,
                                  Region* dr) {
  Region* tra = NULL;
  Region* trb = NULL;

  // NOLINTNEXTLINE(bugprone-assignment-in-if-condition): as in X11
  if ((!(tra = create_region())) || (!(trb = create_region()))) {
    destroy_region(tra);
    destroy_region(trb);
    return 0;
  }
  (void)x_subtract_region(sra, srb, tra);
  (void)x_subtract_region(srb, sra, trb);
  // NewGUI: out of memory in a part, the region is left empty rather than
  // with only the other part
  if (tra->data_ == NULL || trb->data_ == NULL) {
    EMPTY_REGION(dr);
  } else {
    (void)x_union_region(tra, trb, dr);
  }
  destroy_region(tra);
  destroy_region(trb);
  return 0;
}

bool Region::Support::x_point_in_region(const Region* p_region, int x, int y) {
  // TODO: binary search by "y"!
  int i;

  if (p_region->count_ == 0) {
    return false;
  }
  if (!INBOX(p_region->bounds_, x, y)) {
    return false;
  }
  for (i = 0; i < p_region->count_; i++) {
    if (INBOX(p_region->data_[i], x, y)) {
      return true;
    }
  }
  return false;
}

int Region::Support::x_rect_in_region(const Region* region,
                                      const ClippingRect& rect) {
  ClippingRect* pbox;
  ClippingRect* pbox_end;
  const ClippingRect* prect = &rect;
  bool part_in, part_out;

  int rx = prect->left;
  int ry = prect->top;

  /* this is (just) a useful optimization */
  if ((region->count_ == 0) || !EXTENTCHECK(&region->bounds_, prect)) {
    return (rectangle_out);
  }

  part_out = false;
  part_in = false;

  /* can stop when both part_out and part_in are true, or we reach prect->bottom
   */
  for (pbox = region->data_, pbox_end = pbox + region->count_; pbox < pbox_end;
       pbox++) {
    if (pbox->bottom <= ry) {
      continue; /* getting up to speed or skipping remainder of band */
    }

    if (pbox->top > ry) {
      part_out = true; /* missed part of rectangle above */
      if (part_in || (pbox->top >= prect->bottom)) {
        break;
      }
      ry = pbox->top; /* x guaranteed to be == prect->left */
    }

    if (pbox->right <= rx) {
      continue; /* not far enough over yet */
    }

    if (pbox->left > rx) {
      part_out = true; /* missed part of rectangle to left */
      if (part_in) {
        break;
      }
    }

    if (pbox->left < prect->right) {
      part_in = true; /* definitely overlap */
      if (part_out) {
        break;
      }
    }

    if (pbox->right >= prect->right) {
      ry = pbox->bottom; /* finished with this band */
      if (ry >= prect->bottom) {
        break;
      }
      rx = prect->left; /* reset x out to left again */
    } else {
      /*
       * Because boxes in a band are maximal width, if the first box
       * to overlap the rectangle doesn't completely cover it in that
       * band, the rectangle must be partially out, since some of it
       * will be uncovered in that band. part_in will have been set true
       * by now...
       */
      break;
    }
  }

  return (part_in ? ((ry < prect->bottom) ? rectangle_part : rectangle_in)
                  : rectangle_out);
}

}  // namespace ngui::gfx
