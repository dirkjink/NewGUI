/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/region.hpp>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <utility>

#if defined(__linux__)
#include <sys/resource.h>
#include <unistd.h>
#endif

#include <gtest/gtest.h>

#include "region_invariants.hpp"

namespace {

using ngui::gfx::IntRect;
using ngui::gfx::Point;
using ngui::gfx::Region;
using ngui::test::IsCanonical;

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
  const Region region(IntRect{0, 0, 10, 10});

  // When / Then
  EXPECT_EQ(region.count_rects(), 1);
  EXPECT_EQ(region.frame(), (IntRect{0, 0, 10, 10}));
  EXPECT_EQ(region.rect_at(0), (IntRect{0, 0, 10, 10}));
  EXPECT_TRUE(region.contains(0, 0));
  EXPECT_TRUE(region.contains(9, 9));
  EXPECT_FALSE(region.contains(10, 0));
  EXPECT_FALSE(region.contains(0, 10));
  EXPECT_TRUE(IsCanonical(region));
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
  Region region(IntRect{5, 5, 5, 9});

  // When
  region.include(IntRect{3, 3, 1, 1});

  // Then
  EXPECT_TRUE(region.is_empty());
  EXPECT_EQ(region.frame(), (IntRect{0, 0, 0, 0}));
  EXPECT_TRUE(region.rect_at(0).is_empty());
  region.set(IntRect{0, 0, 4, 4});
  region.set(IntRect{4, 4, 0, 0});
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
  Region horizontal(IntRect{0, 0, 10, 10});
  Region vertical(IntRect{0, 0, 10, 10});

  // When
  horizontal.include(IntRect{10, 0, 20, 10});
  vertical.include(IntRect{0, 10, 10, 20});

  // Then
  EXPECT_EQ(horizontal.count_rects(), 1);
  EXPECT_EQ(horizontal.frame(), (IntRect{0, 0, 20, 10}));
  EXPECT_EQ(vertical.count_rects(), 1);
  EXPECT_EQ(vertical.frame(), (IntRect{0, 0, 10, 20}));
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
  Region region(IntRect{0, 0, 30, 30});

  // When
  region.exclude(IntRect{10, 10, 20, 20});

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
  EXPECT_TRUE(IsCanonical(region));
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
  const Region other(IntRect{5, 5, 15, 15});
  Region intersection(IntRect{0, 0, 10, 10});
  Region difference(IntRect{0, 0, 10, 10});

  // When
  intersection.intersect_with(other);
  difference.exclusive_include(other);

  // Then
  EXPECT_EQ(intersection, Region(IntRect{5, 5, 10, 10}));
  EXPECT_TRUE(difference.contains(0, 0));
  EXPECT_TRUE(difference.contains(14, 14));
  EXPECT_FALSE(difference.contains(7, 7));
  EXPECT_TRUE(IsCanonical(difference));
  EXPECT_TRUE(intersection.intersects(IntRect{9, 9, 20, 20}));
  EXPECT_FALSE(intersection.intersects(IntRect{10, 0, 20, 20}));
  EXPECT_FALSE(intersection.intersects(IntRect{6, 6, 6, 6}));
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
  const Region region(IntRect{0, 0, 10, 10});

  // When / Then
  EXPECT_FALSE(region.contains(Point{-0.5f, 0}));
  EXPECT_TRUE(region.contains(Point{0, 0}));
  EXPECT_TRUE(region.contains(Point{9.99f, 0}));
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
  constexpr std::int32_t kMin = std::numeric_limits<std::int32_t>::min();
  const Region region(IntRect{kMin, 0, kMin + 10, 10});

  // When / Then
  EXPECT_TRUE(region.contains(Point{-2147483648.0f, 0}));
  EXPECT_FALSE(region.contains(Point{3e9f, 0}));
  EXPECT_FALSE(region.contains(Point{-3e9f, 0}));
  EXPECT_FALSE(
      Region(IntRect{0, kMin, 10, kMin + 10}).contains(Point{0, 3e9f}));
}

TEST(RegionTest, AFailedAllocationLeavesTheRegionEmpty) {
  // What is tested: intersect_with() of 1000 horizontal and 1000 vertical
  // stripes (a result of a million rectangles, 16 MB) in a child process
  // whose address space may grow by 4 MB only (Linux; skipped elsewhere
  // and under AddressSanitizer, which reserves its memory up front).
  // Success criteria: The child does not crash, and the region is empty.
  // Why it matters: The region code grows its rectangles with realloc();
  // on failure it lost the old buffer and wrote through a null pointer.
  // Region documents that a failed allocation leaves the region empty.
  //
  // Given
#if !defined(__linux__) || defined(__SANITIZE_ADDRESS__)
  GTEST_SKIP() << "needs RLIMIT_AS (Linux) without AddressSanitizer";
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
  GTEST_SKIP() << "needs RLIMIT_AS without AddressSanitizer";
#endif
#endif
#if defined(__linux__)
  Region rows;
  Region columns;
  for (std::int32_t i = 0; i < 1000; i++) {
    rows.include(IntRect{0, 2 * i, 2000, 2 * i + 1});
    columns.include(IntRect{2 * i, 0, 2 * i + 1, 2000});
  }
  ASSERT_EQ(rows.count_rects(), 1000);
  const auto limitAddressSpace = [] {
    std::ifstream statm("/proc/self/statm");
    unsigned long long pages = 0;
    statm >> pages;
    rlimit limit{};
    if (pages == 0 || getrlimit(RLIMIT_AS, &limit) != 0) {
      return false;
    }
    const auto pageSize =
        static_cast<unsigned long long>(sysconf(_SC_PAGESIZE));
    limit.rlim_cur = static_cast<rlim_t>(pages * pageSize + (4u << 20));
    if (limit.rlim_max != RLIM_INFINITY && limit.rlim_cur > limit.rlim_max) {
      return false;
    }
    return setrlimit(RLIMIT_AS, &limit) == 0;
  };

  // When / Then
  EXPECT_EXIT(
      {
        if (!limitAddressSpace()) {
          std::_Exit(2);
        }
        rows.intersect_with(columns);
        std::_Exit(rows.is_empty() && rows.count_rects() == 0 ? 0 : 1);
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
  Region region(IntRect{0, 0, 30, 30});
  region.exclude(IntRect{10, 10, 20, 20});

  // When
  Region copy(region);
  Region assigned;
  assigned = region;
  Region moved(std::move(copy));
  Region target;
  target.move_from(assigned);

  // Then
  EXPECT_EQ(moved, region);
  EXPECT_EQ(target, region);
  // NOLINTNEXTLINE(bugprone-use-after-move): checks the moved-from state
  EXPECT_TRUE(copy.is_empty());
  EXPECT_TRUE(assigned.is_empty());
  region.offset_by(5, -5);
  EXPECT_EQ(region.frame(), (IntRect{5, -5, 35, 25}));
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
  Region source(IntRect{0, 0, 30, 30});
  source.exclude(IntRect{10, 10, 20, 20});
  Region target(IntRect{0, 0, 5, 5});
  target.include(IntRect{10, 0, 15, 5});
  const Region expected = source;

  // When
  target = std::move(source);
  Region& alias = target;
  target.move_from(alias);

  // Then
  EXPECT_EQ(target, expected);
  // NOLINTNEXTLINE(bugprone-use-after-move): checks the moved-from state
  EXPECT_TRUE(source.is_empty());
}

}  // namespace
