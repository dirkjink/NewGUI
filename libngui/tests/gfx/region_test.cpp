/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "region_invariants.hpp"
#include <libngui/details/platform_config.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/region.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <utility>

#if LIBNGUI_IS(OS_LINUX)
#  include <sys/resource.h>
#  include <unistd.h>
#endif

namespace {

using ngui::gfx::IntRect;
using ngui::gfx::Point;
using ngui::gfx::Region;
using ngui::test::is_canonical;

#if LIBNGUI_IS(OS_LINUX)
// Ends a death-test child with \a code: with std::exit(), not
// std::_Exit(), so that the handlers at exit run, which in coverage builds
// write the counters of the code under test the child ran.
[[noreturn]] void exit_child(int code) { std::exit(code); }

// Lets the address space grow by 4 MB only from now on, so that a larger
// allocation fails; false if the limit could not be set.
bool limit_address_space() {
  std::ifstream statm("/proc/self/statm");
  unsigned long long pages = 0;
  statm >> pages;
  rlimit limit{};
  if (pages == 0 || getrlimit(RLIMIT_AS, &limit) != 0) {
    return false;
  }
  const auto page_size = static_cast<unsigned long long>(sysconf(_SC_PAGESIZE));
  limit.rlim_cur = static_cast<rlim_t>((pages * page_size) + (4U << 20));
  if (limit.rlim_max != RLIM_INFINITY && limit.rlim_cur > limit.rlim_max) {
    return false;
  }
  return setrlimit(RLIMIT_AS, &limit) == 0;
}
#endif

TEST(RegionTest, RectangleIsHalfOpen) {
  // What is tested: A region made from IntRect{0, 0, 10, 10}: its frame, its
  // rectangle and which pixels it contains.
  // Success criteria: One rectangle equal to the input; pixels 0 to 9 are
  // inside, pixel 10 in either direction is outside.
  // Why it matters: Haiku's BRegion takes inclusive BRects; this region is
  // the same area written half-open (specification 4.1), the main semantic
  // change of the port.
  //
  // Given
  const Region region(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10});

  // When / Then
  EXPECT_EQ(region.count_rects(), 1);
  EXPECT_EQ(region.bounds(), (IntRect{0, 0, 10, 10}));
  EXPECT_EQ(region.rect_at(0), (IntRect{0, 0, 10, 10}));
  EXPECT_TRUE(region.contains(0, 0));
  EXPECT_TRUE(region.contains(9, 9));
  EXPECT_FALSE(region.contains(10, 0));
  EXPECT_FALSE(region.contains(0, 10));
  EXPECT_TRUE(is_canonical(region));
}

TEST(RegionTest, EmptyInputGivesEmptyRegion) {
  // What is tested: Construction, set() and include() with empty and
  // inverted rectangles, and rect_at() out of range.
  // Success criteria: The region stays empty, its frame is {0, 0, 0, 0}, and
  // rect_at() returns an empty rectangle.
  // Why it matters: A clip with an empty rectangle must clip everything away
  // (specification 7), not leave a degenerate rectangle behind.
  //
  // Given
  Region region(IntRect{.x0 = 5, .y0 = 5, .x1 = 5, .y1 = 9});

  // When
  region.include(IntRect{.x0 = 3, .y0 = 3, .x1 = 1, .y1 = 1});

  // Then
  EXPECT_TRUE(region.is_empty());
  EXPECT_EQ(region.bounds(), (IntRect{0, 0, 0, 0}));
  EXPECT_TRUE(region.rect_at(0).is_empty());
  region.set(IntRect{.x0 = 0, .y0 = 0, .x1 = 4, .y1 = 4});
  region.set(IntRect{.x0 = 4, .y0 = 4, .x1 = 0, .y1 = 0});
  EXPECT_TRUE(region.is_empty());
}

TEST(RegionTest, TouchingRectanglesMerge) {
  // What is tested: include() of two rectangles that share an edge,
  // horizontally and vertically.
  // Success criteria: Both cases give a single rectangle covering both.
  // Why it matters: With half-open rectangles, touching means the right edge
  // of one equals the left edge of the other; the banding code must see
  // them as adjacent, or every clip would fragment.
  //
  // Given
  Region horizontal(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10});
  Region vertical(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10});

  // When
  horizontal.include(IntRect{.x0 = 10, .y0 = 0, .x1 = 20, .y1 = 10});
  vertical.include(IntRect{.x0 = 0, .y0 = 10, .x1 = 10, .y1 = 20});

  // Then
  EXPECT_EQ(horizontal.count_rects(), 1);
  EXPECT_EQ(horizontal.bounds(), (IntRect{0, 0, 20, 10}));
  EXPECT_EQ(vertical.count_rects(), 1);
  EXPECT_EQ(vertical.bounds(), (IntRect{0, 0, 10, 20}));
}

TEST(RegionTest, ExcludeCutsAHoleInBands) {
  // What is tested: exclude() of a rectangle in the middle of another.
  // Success criteria: Four rectangles in three bands: the full top row, the
  // left and right parts of the middle row, the full bottom row; the hole
  // is not contained, its border pixels are.
  // Why it matters: clip_out_rect() is implemented with exclude()
  // (specification 7); the result must be the banded form backends rely on.
  //
  // Given
  Region region(IntRect{.x0 = 0, .y0 = 0, .x1 = 30, .y1 = 30});

  // When
  region.exclude(IntRect{.x0 = 10, .y0 = 10, .x1 = 20, .y1 = 20});

  // Then
  ASSERT_EQ(region.count_rects(), 4);
  EXPECT_EQ(region.rect_at(0), (IntRect{0, 0, 30, 10}));
  EXPECT_EQ(region.rect_at(1), (IntRect{0, 10, 10, 20}));
  EXPECT_EQ(region.rect_at(2), (IntRect{20, 10, 30, 20}));
  EXPECT_EQ(region.rect_at(3), (IntRect{0, 20, 30, 30}));
  EXPECT_FALSE(region.contains(10, 10));
  EXPECT_FALSE(region.contains(19, 19));
  EXPECT_TRUE(region.contains(9, 10));
  EXPECT_TRUE(region.contains(20, 19));
  EXPECT_TRUE(is_canonical(region));
}

TEST(RegionTest, IntersectionAndSymmetricDifference) {
  // What is tested: intersect_with() and exclusive_include() of two
  // overlapping squares, and intersects() with a rectangle.
  // Success criteria: The intersection is the common square; the symmetric
  // difference contains both non-shared parts and not the common square.
  // Why it matters: clip_rect() is an intersection (specification 7); the
  // other operations are needed for damage tracking.
  //
  // Given
  const Region other(IntRect{.x0 = 5, .y0 = 5, .x1 = 15, .y1 = 15});
  Region intersection(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10});
  Region difference(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10});

  // When
  intersection.intersect_with(other);
  difference.exclusive_include(other);

  // Then
  EXPECT_EQ(intersection, Region(IntRect{5, 5, 10, 10}));
  EXPECT_TRUE(difference.contains(0, 0));
  EXPECT_TRUE(difference.contains(14, 14));
  EXPECT_FALSE(difference.contains(7, 7));
  EXPECT_TRUE(is_canonical(difference));
  EXPECT_TRUE(intersection.intersects(IntRect{9, 9, 20, 20}));
  EXPECT_FALSE(intersection.intersects(IntRect{10, 0, 20, 20}));
  EXPECT_FALSE(intersection.intersects(IntRect{6, 6, 6, 6}));
}

TEST(RegionTest, IntersectingWithARectangleKeepsWhatLiesInIt) {
  // What is tested: intersect_with(IntRect) of an L of two rectangles with
  // a square over its corner, and with an empty rectangle.
  // Success criteria: The same as intersect_with() of a region of the
  // square; the empty rectangle leaves nothing.
  // Why it matters: include() and exclude() took an IntRect, intersect_with()
  // only a region (API consistency analysis 2026-12-16T15-02-14, finding 81).
  //
  // Given
  Region shape(IntRect{.x0 = 0, .y0 = 0, .x1 = 20, .y1 = 10});
  shape.include(IntRect{.x0 = 0, .y0 = 10, .x1 = 10, .y1 = 20});
  const IntRect corner{.x0 = 5, .y0 = 5, .x1 = 15, .y1 = 15};
  Region by_rect = shape;
  Region by_region = shape;
  Region emptied = shape;

  // When
  by_rect.intersect_with(corner);
  by_region.intersect_with(Region(corner));
  emptied.intersect_with(IntRect{.x0 = 4, .y0 = 4, .x1 = 4, .y1 = 9});

  // Then
  EXPECT_EQ(by_rect, by_region);
  EXPECT_TRUE(by_rect.contains(12, 7));
  EXPECT_FALSE(by_rect.contains(12, 12));
  EXPECT_TRUE(is_canonical(by_rect));
  EXPECT_EQ(emptied.count_rects(), 0);
}

TEST(RegionTest, ContainsPointRoundsDown) {
  // What is tested: contains(Point) just inside and just outside the left
  // and right edges, and with NaN.
  // Success criteria: (-0.5, 0) is outside a region starting at 0, (9.99, 0)
  // is inside one ending at 10, NaN is outside.
  // Why it matters: Haiku casts to int, which rounds towards zero and puts
  // (-0.5, 0) into pixel 0; a hit test at the left edge of a view would
  // then report the wrong view.
  //
  // Given
  const Region region(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10});

  // When / Then
  EXPECT_FALSE(region.contains(Point{-0.5F, 0}));
  EXPECT_TRUE(region.contains(Point{0, 0}));
  EXPECT_TRUE(region.contains(Point{9.99F, 0}));
  EXPECT_FALSE(region.contains(Point{10, 0}));
  EXPECT_FALSE(
      region.contains(Point{std::numeric_limits<float>::quiet_NaN(), 0}));
}

TEST(RegionTest, PointsBeyondInt32AreOutside) {
  // What is tested: contains(Point) of a region at the left end of the
  // int32 range with the points (-2^31, 0), (3e9, 0), (-3e9, 0) and
  // (0, 3e9).
  // Success criteria: (-2^31, 0) is inside; the points beyond the int32
  // range are outside.
  // Why it matters: Casting a float beyond int32 to int32 is undefined; on
  // x86 it gives -2^31, which put (3e9, 0) into this region. A view
  // scrolled far enough asks for such points.
  //
  // Given
  constexpr std::int32_t min = std::numeric_limits<std::int32_t>::min();
  const Region region(IntRect{.x0 = min, .y0 = 0, .x1 = min + 10, .y1 = 10});

  // When / Then
  EXPECT_TRUE(region.contains(Point{-2147483648.0F, 0}));
  EXPECT_FALSE(region.contains(Point{3e9F, 0}));
  EXPECT_FALSE(region.contains(Point{-3e9F, 0}));
  EXPECT_FALSE(Region(IntRect{0, min, 10, min + 10}).contains(Point{0, 3e9F}));
}

TEST(RegionTest, AFailedAllocationLeavesTheRegionEmpty) {
  // What is tested: intersect_with(), include(), exclude() and
  // exclusive_include() of 1000 horizontal and 1000 vertical stripes (each
  // a result of a million rectangles, 16 MB), each in a child process
  // whose address space may grow by 4 MB only (Linux; skipped elsewhere
  // and under AddressSanitizer, which reserves its memory up front).
  // Success criteria: No child crashes, and in each the region is empty.
  // Why it matters: The region code grows its rectangles with realloc();
  // on failure it lost the old buffer and wrote through a null pointer.
  // Region documents that a failed allocation leaves the region empty.
  //
  // Given
#if !LIBNGUI_IS(OS_LINUX) || defined(__SANITIZE_ADDRESS__)
  GTEST_SKIP() << "needs RLIMIT_AS (Linux) without AddressSanitizer";
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
  GTEST_SKIP() << "needs RLIMIT_AS without AddressSanitizer";
#  endif
#endif
#if LIBNGUI_IS(OS_LINUX)
  Region rows;
  Region columns;
  for (std::int32_t i = 0; i < 1000; i++) {
    rows.include(IntRect{.x0 = 0, .y0 = 2 * i, .x1 = 2000, .y1 = (2 * i) + 1});
    columns.include(
        IntRect{.x0 = 2 * i, .y0 = 0, .x1 = (2 * i) + 1, .y1 = 2000});
  }
  ASSERT_EQ(rows.count_rects(), 1000);

  // When / Then
  EXPECT_EXIT(
      {
        if (!limit_address_space()) {
          exit_child(2);
        }
        rows.intersect_with(columns);
        exit_child(rows.is_empty() && rows.count_rects() == 0 ? 0 : 1);
      },
      ::testing::ExitedWithCode(0), "");
  EXPECT_EXIT(
      {
        if (!limit_address_space()) {
          exit_child(2);
        }
        rows.include(columns);
        exit_child(rows.is_empty() && rows.count_rects() == 0 ? 0 : 1);
      },
      ::testing::ExitedWithCode(0), "");
  EXPECT_EXIT(
      {
        if (!limit_address_space()) {
          exit_child(2);
        }
        rows.exclude(columns);
        exit_child(rows.is_empty() && rows.count_rects() == 0 ? 0 : 1);
      },
      ::testing::ExitedWithCode(0), "");
  EXPECT_EXIT(
      {
        if (!limit_address_space()) {
          exit_child(2);
        }
        rows.exclusive_include(columns);
        exit_child(rows.is_empty() && rows.count_rects() == 0 ? 0 : 1);
      },
      ::testing::ExitedWithCode(0), "");
#endif
}

TEST(RegionTest, AFailedAllocationEmptiesASingleRectangleRegion) {
  // What is tested: copying a region of a million rectangles (16 MB) into
  // a region made from one rectangle, in a child process whose address
  // space may grow by 4 MB only (Linux; skipped elsewhere and under
  // AddressSanitizer, which reserves its memory up front).
  // Success criteria: The child does not crash, and the target region is
  // empty.
  // Why it matters: A region of one rectangle keeps it inside the object;
  // the first larger buffer came from malloc(), and the rectangle was
  // copied into it without checking the result, so a failed allocation
  // wrote through a null pointer.
  //
  // Given
#if !LIBNGUI_IS(OS_LINUX) || defined(__SANITIZE_ADDRESS__)
  GTEST_SKIP() << "needs RLIMIT_AS (Linux) without AddressSanitizer";
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
  GTEST_SKIP() << "needs RLIMIT_AS without AddressSanitizer";
#  endif
#endif
#if LIBNGUI_IS(OS_LINUX)
  Region grid;
  Region columns;
  for (std::int32_t i = 0; i < 1000; i++) {
    grid.include(IntRect{.x0 = 0, .y0 = 2 * i, .x1 = 2000, .y1 = (2 * i) + 1});
    columns.include(
        IntRect{.x0 = 2 * i, .y0 = 0, .x1 = (2 * i) + 1, .y1 = 2000});
  }
  grid.intersect_with(columns);
  ASSERT_EQ(grid.count_rects(), 1000 * 1000);

  // When / Then
  EXPECT_EXIT(
      {
        Region single(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10});
        if (!limit_address_space()) {
          exit_child(2);
        }
        single = grid;
        exit_child(single.is_empty() && single.count_rects() == 0 ? 0 : 1);
      },
      ::testing::ExitedWithCode(0), "");
#endif
}

TEST(RegionTest, CopyMoveAndOffset) {
  // What is tested: Copy construction and assignment, move construction and
  // assignment, move_from() and offset_by() on a region of several rectangles.
  // Success criteria: Copies compare equal; a moved-from region is empty;
  // offset_by() moves every rectangle and the frame.
  // Why it matters: The Canvas saves and restores the clip on its state
  // stack (specification 6.1), which copies and moves regions all the time.
  //
  // Given
  Region region(IntRect{.x0 = 0, .y0 = 0, .x1 = 30, .y1 = 30});
  region.exclude(IntRect{.x0 = 10, .y0 = 10, .x1 = 20, .y1 = 20});

  // When
  Region copy(region);
  Region assigned;
  assigned = region;
  const Region moved(std::move(copy));
  Region target;
  target.move_from(assigned);

  // Then
  EXPECT_EQ(moved, region);
  EXPECT_EQ(target, region);
  // checks the moved-from state
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  EXPECT_TRUE(copy.is_empty());
  EXPECT_TRUE(assigned.is_empty());
  region.offset_by(5, -5);
  EXPECT_EQ(region.bounds(), (IntRect{5, -5, 35, 25}));
  EXPECT_EQ(region.rect_at(1), (IntRect{5, 5, 15, 15}));
  EXPECT_FALSE(region == moved);
}

TEST(RegionTest, MoveIntoRegionWithData) {
  // What is tested: Moving a region of several rectangles into a region that
  // already holds rectangles, and moving a region into itself.
  // Success criteria: The target holds the moved rectangles, the source is
  // empty; a self-move keeps the region unchanged. Under AddressSanitizer
  // (preset fuzz) the test also proves that no buffer leaks.
  // Why it matters: Haiku's MoveFrom() overwrites the buffer of the target
  // without freeing it (found by the fuzz target Region); every restore() of
  // the Canvas state would leak.
  //
  // Given
  Region source(IntRect{.x0 = 0, .y0 = 0, .x1 = 30, .y1 = 30});
  source.exclude(IntRect{.x0 = 10, .y0 = 10, .x1 = 20, .y1 = 20});
  Region target(IntRect{.x0 = 0, .y0 = 0, .x1 = 5, .y1 = 5});
  target.include(IntRect{.x0 = 10, .y0 = 0, .x1 = 15, .y1 = 5});
  const Region expected = source;

  // When
  target = std::move(source);
  Region& alias = target;
  target.move_from(alias);

  // Then
  EXPECT_EQ(target, expected);
  // checks the moved-from state
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  EXPECT_TRUE(source.is_empty());
}

TEST(RegionTest, SelfOperationsAndEdgeCases) {
  // What is tested: Assigning a region to itself, comparing it with
  // itself, including and intersecting it with itself, rect_at() before
  // the first and after the last rectangle, offset_by() by zero, of an
  // empty region and of a region of one rectangle, move_from() of a
  // region of one rectangle and of an empty one, a moved-from region that
  // is used again, and a region of one rectangle assigned one of several.
  // Success criteria: Self-assignment, self-include and self-intersection
  // keep the region; rect_at() out of range gives an empty rectangle;
  // offset_by(0, 0) and offset_by() of an empty region change nothing; a
  // single rectangle moves with its frame; move_from() of one rectangle
  // copies it and empties the source; the moved-from region takes new
  // rectangles; the region of one rectangle takes all of the others.
  // Why it matters: The clip of the Canvas is copied, moved and combined
  // with itself on every save() and restore() (specification 6.1).
  //
  // Given
  Region region(IntRect{.x0 = 0, .y0 = 0, .x1 = 30, .y1 = 30});
  region.exclude(IntRect{.x0 = 10, .y0 = 10, .x1 = 20, .y1 = 20});
  const Region expected = region;
  const Region& alias = region;
  Region single(IntRect{.x0 = 1, .y0 = 2, .x1 = 3, .y1 = 4});
  Region empty;
  Region target(IntRect{.x0 = 0, .y0 = 0, .x1 = 5, .y1 = 5});
  Region empty_target(IntRect{.x0 = 0, .y0 = 0, .x1 = 5, .y1 = 5});
  Region source = expected;
  const Region reused = std::move(source);
  Region grown(IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1});

  // When
  region = alias;
  const bool equal_to_itself = region == alias;
  region.include(alias);
  region.intersect_with(alias);
  region.offset_by(0, 0);
  empty.offset_by(3, 3);
  single.offset_by(10, 0);
  target.move_from(single);
  empty_target.move_from(empty);
  // reuses the moved-from region, as the test means to
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  source.set(IntRect{.x0 = 7, .y0 = 7, .x1 = 9, .y1 = 9});
  grown = expected;

  // Then
  EXPECT_TRUE(equal_to_itself);
  EXPECT_EQ(region, expected);
  EXPECT_TRUE(is_canonical(region));
  EXPECT_EQ(region.rect_at(-1), (IntRect{0, 0, 0, 0}));
  EXPECT_EQ(region.rect_at(region.count_rects()), (IntRect{0, 0, 0, 0}));
  EXPECT_TRUE(empty.is_empty());
  EXPECT_EQ(empty.bounds(), (IntRect{0, 0, 0, 0}));
  EXPECT_EQ(target.count_rects(), 1);
  EXPECT_EQ(target.bounds(), (IntRect{11, 2, 13, 4}));
  EXPECT_TRUE(single.is_empty());
  EXPECT_TRUE(empty_target.is_empty());
  EXPECT_EQ(source.bounds(), (IntRect{7, 7, 9, 9}));
  EXPECT_EQ(reused, expected);
  EXPECT_EQ(grown, expected);
}

TEST(RegionTest, PointsAndRectanglesAtTheEdges) {
  // What is tested: contains() of points beyond int32 in each direction
  // and of a NaN point; intersects() of rectangles inside, across the
  // edge, between two bands, beside a band and of an empty rectangle;
  // include() of a region contained in the other and of an empty region,
  // and exclusive_include() of disjoint and equal regions.
  // Success criteria: Points beyond int32 and NaN are outside; intersects()
  // is true exactly for the rectangles that share a pixel; including a
  // contained or empty region changes nothing; the symmetric difference of
  // equal regions is empty and of disjoint ones their union.
  // Why it matters: Hit testing and the update regions of windows use
  // these on every mouse move and every paint (specification 4.1).
  //
  // Given
  Region region(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10});
  region.include(IntRect{.x0 = 0, .y0 = 20, .x1 = 10, .y1 = 30});
  const Region expected = region;
  constexpr float huge = 3e9F;
  const Region inner(IntRect{.x0 = 2, .y0 = 2, .x1 = 4, .y1 = 4});
  const Region outer(IntRect{.x0 = -5, .y0 = -5, .x1 = 50, .y1 = 50});
  const Region other(IntRect{.x0 = 40, .y0 = 0, .x1 = 50, .y1 = 10});

  // When
  Region with_inner = region;
  with_inner.include(inner);
  Region with_empty = region;
  with_empty.include(Region());
  Region empty_with = Region();
  empty_with.include(region);
  Region in_outer = inner;
  in_outer.include(outer);
  Region same = region;
  same.exclusive_include(region);
  Region disjoint = region;
  disjoint.exclusive_include(other);
  Region union_of = region;
  union_of.include(other);

  // Then
  EXPECT_FALSE(region.contains(Point{huge, 5}));
  EXPECT_FALSE(region.contains(Point{-huge, 5}));
  EXPECT_FALSE(region.contains(Point{5, huge}));
  EXPECT_FALSE(region.contains(Point{5, -huge}));
  EXPECT_FALSE(
      region.contains(Point{5, std::numeric_limits<float>::quiet_NaN()}));
  EXPECT_TRUE(region.intersects(IntRect{.x0 = 2, .y0 = 2, .x1 = 4, .y1 = 4}));
  EXPECT_TRUE(region.intersects(IntRect{.x0 = 8, .y0 = 8, .x1 = 12, .y1 = 22}));
  EXPECT_FALSE(
      region.intersects(IntRect{.x0 = 0, .y0 = 12, .x1 = 10, .y1 = 18}));
  EXPECT_FALSE(
      region.intersects(IntRect{.x0 = 12, .y0 = 0, .x1 = 20, .y1 = 30}));
  EXPECT_FALSE(region.intersects(IntRect{.x0 = 2, .y0 = 2, .x1 = 2, .y1 = 4}));
  EXPECT_EQ(with_inner, expected);
  EXPECT_EQ(with_empty, expected);
  EXPECT_EQ(empty_with, expected);
  EXPECT_EQ(in_outer, outer);
  EXPECT_TRUE(same.is_empty());
  EXPECT_EQ(disjoint, union_of);
  EXPECT_TRUE(is_canonical(disjoint));
}

}  // namespace
