/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/layout/private/layouter.hpp>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/private/collapsing_layouter.hpp>
#include <libngui/layout/private/complex_layouter.hpp>
#include <libngui/layout/private/layout_optimizer.hpp>
#include <libngui/layout/private/one_element_layouter.hpp>
#include <libngui/layout/private/simple_layouter.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <ostream>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::layout;

// Location and size of each element after layout(), as pairs.
struct Placed {
  float location;
  float size;

  bool operator==(const Placed& other) const = default;
};

// NOLINTNEXTLINE(readability-identifier-naming): GoogleTest's name
void PrintTo(const Placed& placed, std::ostream* out) {
  *out << "{" << placed.location << ", " << placed.size << "}";
}

std::vector<Placed> lay_out(layout::details::Layouter& layouter, float size,
                            std::int32_t count) {
  const std::unique_ptr<layout::details::LayoutInfo> info =
      layouter.create_layout_info();
  layouter.layout(*info, size);
  std::vector<Placed> placed;
  placed.reserve(static_cast<std::size_t>(count));
  for (std::int32_t i = 0; i < count; i++) {
    placed.push_back({info->element_location(i), info->element_size(i)});
  }
  return placed;
}

TEST(LayoutUtilsTest, SizesArePixelCounts) {
  // What is tested: add_distances(), subtract_distances(), add_sizes_int32(),
  // subtract_sizes_int32() and fix_size_constraints().
  // Success criteria: 10 + 20 is 30 (Haiku: 10 + 20 + 1); sums reaching
  // size_unlimited stay there; a difference is never below 0 (Haiku: -1);
  // fix_size_constraints() raises max to min and clamps preferred.
  // Why it matters: The whole layout engine counts sizes in pixels, as
  // gfx::Rect does (ADR-030); the helpers are where Haiku's
  // convention would leak in.
  //
  // When / Then
  EXPECT_EQ(layout::LayoutUtils::add_distances(10, 20), 30);
  EXPECT_EQ(layout::LayoutUtils::add_distances(10, 20, 5), 35);
  EXPECT_EQ(layout::LayoutUtils::add_distances(layout::size_unlimited, 5),
            layout::size_unlimited);
  EXPECT_EQ(layout::LayoutUtils::subtract_distances(30, 10), 20);
  EXPECT_EQ(layout::LayoutUtils::subtract_distances(5, 10), 0);
  EXPECT_EQ(layout::LayoutUtils::add_sizes_int32(10, 20, 5), 35);
  EXPECT_EQ(layout::LayoutUtils::add_sizes_int32(
                static_cast<std::int32_t>(layout::size_unlimited) - 1, 5),
            static_cast<std::int32_t>(layout::size_unlimited));
  EXPECT_EQ(layout::LayoutUtils::subtract_sizes_int32(5, 10), 0);
  float min = 50;
  float max = 20;
  float preferred = 10;
  layout::LayoutUtils::fix_size_constraints(min, max, preferred);
  EXPECT_EQ(max, 50);
  EXPECT_EQ(preferred, 50);
}

TEST(LayouterTest, SimpleLayouterDistributesWithinMinAndMax) {
  // What is tested: A SimpleLayouter with three elements and a spacing of
  // 5: element 0 between 10 and 20 pixels, element 1 at least 30,
  // element 2 at most 10; laid out at 110 and below its minimum at 20.
  // Success criteria: Minimum 10 + 30 + 0 + 2 · 5 = 50, no maximum,
  // preferred 50. At 110 Haiku's rounds give 33/33/34 of the 100 free
  // pixels, element 0 is cut to 20 and element 2 to 10, and the 37 left
  // go to element 1: sizes 20, 70, 10 at 0, 25, 100. At 20 the layouter
  // uses its minimum: 10, 30, 0.
  // Why it matters: Group layouts lay out their items this way;
  // the numbers are Haiku's algorithm in pixel counts.
  //
  // Given
  layout::details::SimpleLayouter layouter(3, 5);
  layouter.add_constraints(0, 1, 10, 20, 10);
  layouter.add_constraints(1, 1, 30, layout::size_unlimited, 30);
  layouter.add_constraints(2, 1, 0, 10, 0);

  // When / Then
  EXPECT_EQ(layouter.min_size(), 50);
  EXPECT_EQ(layouter.max_size(), layout::size_unlimited);
  EXPECT_EQ(layouter.preferred_size(), 50);
  EXPECT_EQ(lay_out(layouter, 110, 3),
            (std::vector<Placed>{{0, 20}, {25, 70}, {100, 10}}));
  EXPECT_EQ(lay_out(layouter, 20, 3),
            (std::vector<Placed>{{0, 10}, {15, 30}, {50, 0}}));
}

TEST(LayouterTest, SimpleLayouterFollowsWeightsAndMaximum) {
  // What is tested: Two unlimited elements with weights 1 and 3 laid out
  // at 100; two elements limited to 20 and 30 laid out at 100.
  // Success criteria: The weights split 100 into 25 and 75. Beyond the
  // maximum of 50 Haiku gives the extra 50 equally (not by weight): 45 and
  // 55.
  // Why it matters: Weights are how applications give space to the views
  // that should grow (GroupLayout::set_item_weight()).
  //
  // Given
  layout::details::SimpleLayouter weighted(2, 0);
  weighted.set_weight(0, 1);
  weighted.set_weight(1, 3);
  layout::details::SimpleLayouter limited(2, 0);
  limited.add_constraints(0, 1, 0, 20, 0);
  limited.add_constraints(1, 1, 0, 30, 0);

  // When / Then
  EXPECT_EQ(lay_out(weighted, 100, 2),
            (std::vector<Placed>{{0, 25}, {25, 75}}));
  EXPECT_EQ(limited.max_size(), 50);
  EXPECT_EQ(lay_out(limited, 100, 2), (std::vector<Placed>{{0, 45}, {45, 55}}));
}

TEST(LayouterTest, SimpleLayouterKeepsHugeMinimumsAndSpacingsIn32Bits) {
  // What is tested: A SimpleLayouter whose two elements each ask for a
  // minimum of size_unlimited, laid out at 100, and a clone of it. One
  // with three elements of 10 and a spacing of size_unlimited, laid out
  // at 0. And one with two such elements and such a spacing, laid out at
  // 100.
  // Success criteria: The sums stay at size_unlimited: it is the minimum,
  // the preferred and the maximum size of all three layouters. The two
  // elements get their minimum each, the second one behind the first;
  // the clone gives the same. With the huge spacing every element is 10
  // wide and lies one spacing after the one before it (2^30 and 2^31, as
  // a float gives them). With both, the second element lies its size and
  // the spacing after the first, at 2^31.
  // Why it matters: Minimum sizes and spacings come from applications.
  // The layouter limited the sum of the maximums, but added minimums and
  // spacings in int as they came: two minimums of size_unlimited or two
  // spacings of it overflowed (undefined), which gave a negative minimum.
  //
  // Given
  layout::details::SimpleLayouter huge(2, 0);
  huge.add_constraints(0, 1, layout::size_unlimited, layout::size_unlimited, 0);
  huge.add_constraints(1, 1, layout::size_unlimited, layout::size_unlimited, 0);
  layout::details::SimpleLayouter spaced(3, layout::size_unlimited);
  for (std::int32_t i = 0; i < 3; i++) {
    spaced.add_constraints(i, 1, 10, 10, 10);
  }
  layout::details::SimpleLayouter both(2, layout::size_unlimited);
  both.add_constraints(0, 1, layout::size_unlimited, layout::size_unlimited, 0);
  both.add_constraints(1, 1, layout::size_unlimited, layout::size_unlimited, 0);

  // When
  const std::unique_ptr<layout::details::Layouter> clone =
      huge.clone_layouter();

  // Then
  EXPECT_EQ(huge.min_size(), layout::size_unlimited);
  EXPECT_EQ(huge.preferred_size(), layout::size_unlimited);
  EXPECT_EQ(huge.max_size(), layout::size_unlimited);
  EXPECT_EQ(
      lay_out(huge, 100, 2),
      (std::vector<Placed>{{0, layout::size_unlimited},
                           {layout::size_unlimited, layout::size_unlimited}}));
  ASSERT_NE(clone, nullptr);
  EXPECT_EQ(
      lay_out(*clone, 100, 2),
      (std::vector<Placed>{{0, layout::size_unlimited},
                           {layout::size_unlimited, layout::size_unlimited}}));
  EXPECT_EQ(spaced.min_size(), layout::size_unlimited);
  EXPECT_EQ(spaced.preferred_size(), layout::size_unlimited);
  EXPECT_EQ(spaced.max_size(), layout::size_unlimited);
  EXPECT_EQ(lay_out(spaced, 0, 3),
            (std::vector<Placed>{{0, 10},
                                 {layout::size_unlimited, 10},
                                 {2 * layout::size_unlimited, 10}}));
  EXPECT_EQ(both.min_size(), layout::size_unlimited);
  EXPECT_EQ(both.preferred_size(), layout::size_unlimited);
  EXPECT_EQ(both.max_size(), layout::size_unlimited);
  EXPECT_EQ(lay_out(both, 100, 2),
            (std::vector<Placed>{
                {0, layout::size_unlimited},
                {2 * layout::size_unlimited, layout::size_unlimited}}));
}

TEST(LayouterTest, ComplexLayouterSolvesSpanningConstraints) {
  // What is tested: A ComplexLayouter with three elements: elements 0 and
  // 1 together at least 100 pixels, element 2 at least 10; laid out at
  // 110, and with spacing 4 at 118.
  // Success criteria: Minimum 110. The even split (36, 37, 37) breaks the
  // spanning constraint, so the optimizer finds the closest solution:
  // 49.5 and 50.5 for the first two, floored on the sums to 49 and 51,
  // and 10. With spacing the same sizes start at 0, 53 and 108.
  // Why it matters: Grid cells spanning several columns are such
  // constraints; the active set method of LayoutOptimizer solves them.
  //
  // Given
  layout::details::ComplexLayouter layouter(3, 0);
  layouter.add_constraints(0, 2, 100, layout::size_unlimited, 100);
  layouter.add_constraints(2, 1, 10, layout::size_unlimited, 10);
  layout::details::ComplexLayouter spaced(3, 4);
  spaced.add_constraints(0, 2, 104, layout::size_unlimited, 104);
  spaced.add_constraints(2, 1, 10, layout::size_unlimited, 10);

  // When / Then
  EXPECT_EQ(layouter.min_size(), 110);
  EXPECT_EQ(layouter.max_size(), layout::size_unlimited);
  EXPECT_EQ(lay_out(layouter, 110, 3),
            (std::vector<Placed>{{0, 49}, {49, 51}, {100, 10}}));
  EXPECT_EQ(spaced.min_size(), 118);
  EXPECT_EQ(lay_out(spaced, 118, 3),
            (std::vector<Placed>{{0, 49}, {53, 51}, {108, 10}}));
}

TEST(LayouterTest, ComplexLayouterLetsMinimumWinOverMaximum) {
  // What is tested: Element 0 at least 50, elements 0 and 1 together at
  // most 30, element 1 at most 40; laid out at 200. And a clone of it.
  // Success criteria: The span's maximum of 30 conflicts with element 0's
  // minimum and is relaxed to 50, so minimum and maximum are both 50; at
  // 200 the elements get 50 and 0. The clone gives the same.
  // Why it matters: Haiku enforces minimums over maximums when they
  // conflict, so a view never gets less than its minimum size.
  //
  // Given
  layout::details::ComplexLayouter layouter(2, 0);
  layouter.add_constraints(0, 1, 50, layout::size_unlimited, 50);
  layouter.add_constraints(0, 2, 0, 30, 0);
  layouter.add_constraints(1, 1, 0, 40, 0);

  // When
  const std::unique_ptr<layout::details::Layouter> clone =
      layouter.clone_layouter();

  // Then
  EXPECT_EQ(layouter.min_size(), 50);
  EXPECT_EQ(layouter.max_size(), 50);
  EXPECT_EQ(lay_out(layouter, 200, 2), (std::vector<Placed>{{0, 50}, {50, 0}}));
  ASSERT_NE(clone, nullptr);
  EXPECT_EQ(lay_out(*clone, 200, 2), (std::vector<Placed>{{0, 50}, {50, 0}}));
}

TEST(LayouterTest, ComplexLayouterCorrectsHaikusBounds) {
  // What is tested: Three constraint sets that Haiku's ComplexLayouter
  // gets wrong (found by fuzzing, see complex_layouter.cpp):
  // (a) four elements, spacing 6: 0..1 between 220 and 268, 1..3 exactly
  //     105, element 1 at least 20, element 3 at least 53; element 2 is
  //     covered by the span only;
  // (b) three elements: 0..1 at most 10, element 1 at least 50, then
  //     element 2 at least 30 behind the relaxed span;
  // (c) five elements, spacing 2: element 0 between 20 and 91, 1..3 at
  //     most 30, 1..4 at least 197, 3..4 at most 0; laid out at 250.
  // Success criteria: (a) minimum 285 = 174 + 93 + 3 · 6 (Haiku: 111) and
  // at 112 the sizes 174, 40, 0, 53. (b) The span is relaxed to 50 and
  // element 2 keeps its own minimum: minimum 80 (Haiku kept bounds raised
  // by the relaxed span). (c) Without spacing the spans are 1..3 <= 26,
  // 1..4 >= 191 and 3..4 <= -2, raised to 0; the later span 3..4 is
  // relaxed to 191 - 26 = 165. Minimum 20 + 191 + 8 = 219, maximum
  // 91 + 191 + 8 = 290. At 250 (242 without spacing, desired about 48
  // each) 1..4 can only be 191, which forces element 3 to 0 and element 4
  // to 165; element 0 gets the remaining 51, elements 1 and 2 split 26 as
  // close to 48 and 49 as possible, 12.5 and 13.5, floored on the sums to
  // 12 and 14 (Haiku: -71 for element 3).
  // Why it matters: Grid cells spanning columns are such constraints; a
  // wrong minimum lets windows shrink below their content, a negative
  // size puts views on top of each other.
  //
  // Given
  layout::details::ComplexLayouter spans(4, 6);
  spans.add_constraints(0, 2, 220, 268, 220);
  spans.add_constraints(1, 3, 105, 105, 105);
  spans.add_constraints(1, 1, 20, 235, 20);
  spans.add_constraints(3, 1, 53, 273, 53);
  layout::details::ComplexLayouter relaxed(3, 0);
  relaxed.add_constraints(0, 2, 0, 10, 0);
  relaxed.add_constraints(1, 1, 50, layout::size_unlimited, 50);
  relaxed.add_constraints(2, 1, 30, layout::size_unlimited, 30);
  layout::details::ComplexLayouter conflicting(5, 2);
  conflicting.add_constraints(0, 1, 20, 91, 20);
  conflicting.add_constraints(1, 3, 0, 30, 0);
  conflicting.add_constraints(1, 4, 197, 271, 197);
  conflicting.add_constraints(3, 2, 0, 0, 0);

  // When
  const std::vector<Placed> spans_placed = lay_out(spans, 112, 4);
  const std::vector<Placed> conflicting_placed = lay_out(conflicting, 250, 5);

  // Then
  EXPECT_EQ(spans.min_size(), 285);
  EXPECT_EQ(spans_placed,
            (std::vector<Placed>{{0, 174}, {180, 40}, {226, 0}, {232, 53}}));
  EXPECT_EQ(relaxed.min_size(), 80);
  EXPECT_EQ(relaxed.max_size(), layout::size_unlimited);
  EXPECT_EQ(conflicting.min_size(), 219);
  EXPECT_EQ(conflicting.max_size(), 290);
  EXPECT_EQ(
      conflicting_placed,
      (std::vector<Placed>{{0, 51}, {53, 12}, {67, 14}, {83, 0}, {85, 165}}));
}

TEST(LayouterTest, ComplexLayouterKeepsHugeMinimumsAndSpacingsIn32Bits) {
  // What is tested: A ComplexLayouter whose two elements each ask for a
  // minimum of size_unlimited, laid out at 100, and a clone of it. And one
  // with three elements of 10 and a spacing of size_unlimited, laid out
  // at 0.
  // Success criteria: A minimum counts up to size_unlimited divided by the
  // number of elements, as a maximum does: the two elements get 2^29
  // each, the minimum is size_unlimited and not above the maximum; the
  // clone gives the same. With the huge spacing the minimum is positive,
  // every element is 10 wide and lies one spacing after the one before
  // it (2^30 and 2^31, as a float gives them).
  // Why it matters: Minimum sizes and spacings come from applications.
  // The layouter counts in 32 bits, and two minimums of size_unlimited
  // or two spacings of it left them: the minimum (2^31) lay above the
  // maximum, and the layout was computed from wrapped totals.
  //
  // Given
  const float half = layout::size_unlimited / 2;
  layout::details::ComplexLayouter huge(2, 0);
  huge.add_constraints(0, 1, layout::size_unlimited, layout::size_unlimited, 0);
  huge.add_constraints(1, 1, layout::size_unlimited, layout::size_unlimited, 0);
  layout::details::ComplexLayouter spaced(3, layout::size_unlimited);
  for (std::int32_t i = 0; i < 3; i++) {
    spaced.add_constraints(i, 1, 10, 10, 10);
  }

  // When
  const std::unique_ptr<layout::details::Layouter> clone =
      huge.clone_layouter();

  // Then
  EXPECT_EQ(huge.min_size(), layout::size_unlimited);
  EXPECT_EQ(huge.max_size(), layout::size_unlimited);
  EXPECT_EQ(lay_out(huge, 100, 2),
            (std::vector<Placed>{{0, half}, {half, half}}));
  ASSERT_NE(clone, nullptr);
  EXPECT_EQ(lay_out(*clone, 100, 2),
            (std::vector<Placed>{{0, half}, {half, half}}));
  EXPECT_GT(spaced.min_size(), 0);
  EXPECT_EQ(lay_out(spaced, 0, 3),
            (std::vector<Placed>{{0, 10},
                                 {layout::size_unlimited, 10},
                                 {2 * layout::size_unlimited, 10}}));
}

TEST(LayouterTest, ComplexLayouterLaysOutHundredsOfElementsWithSpans) {
  // What is tested: A ComplexLayouter with 512 elements, half of what a
  //   grid may have, where each two neighbors together are at least 40 to 52,
  //   laid out at twice its minimum less one and at its minimum.
  // Success criteria: Both layouts fill their size, every element is at
  //   least 0 and each two neighbors keep their minimum; the test ends
  //   within its time limit.
  // Why it matters: The solver computed with full matrices, whose cost grows
  //   with the cube of the elements in each of its many steps: 512 elements
  //   did not finish within a minute, and the window stood still meanwhile.
  //
  // Given
  constexpr std::int32_t count = 512;
  layout::details::ComplexLayouter layouter(count, 0);
  const auto minimum = [](std::int32_t i) {
    return static_cast<float>(40 + (i * 7 % 13));
  };
  for (std::int32_t i = 0; i + 1 < count; i++) {
    layouter.add_constraints(i, 2, minimum(i), layout::size_unlimited, 0);
  }
  const float smallest = layouter.min_size();

  for (const float size : {(2 * smallest) - 1, smallest}) {
    // When
    const std::vector<Placed> placed = lay_out(layouter, size, count);

    // Then
    float total = 0;
    int broken = 0;
    for (std::size_t i = 0; i < placed.size(); i++) {
      total += placed[i].size;
      if (placed[i].size < 0 || (i + 1 < placed.size() &&
                                 placed[i].size + placed[i + 1].size <
                                     minimum(static_cast<std::int32_t>(i)))) {
        broken++;
      }
    }
    EXPECT_EQ(total, size);
    EXPECT_EQ(broken, 0) << "at " << size;
  }
}

TEST(LayoutOptimizerTest, SizesStayAsCloseToTheDesiredOnesAsSpansAllow) {
  // What is tested: An optimizer of four variables with the sum 100 that are
  //   desired at 25 each, where the first two together are at least 70, the
  //   second is at most 20 and the third exactly 10; started from 60, 10,
  //   10 and 20.
  // Success criteria: The solve finds 50, 20, 10 and 20: the second takes
  //   all it may, the first the rest of their 70, the last what is left.
  // Why it matters: This is the one solution nearest to the desired sizes. A
  //   solver that keeps a constraint it should drop, or drops one it needs,
  //   ends at other sizes that fill the total just as well.
  //
  // Given
  layout::details::LayoutOptimizer optimizer(4);
  optimizer.add_constraint(-1, 1, 70, false);
  optimizer.add_constraint(1, 0, -20, false);
  optimizer.add_constraint(1, 2, 10, true);
  const std::array<double, 4> desired = {25, 25, 25, 25};
  std::array<double, 4> sizes = {60, 10, 10, 20};

  // When
  const bool solved = optimizer.solve(desired.data(), 100, sizes.data());

  // Then
  EXPECT_TRUE(solved);
  EXPECT_NEAR(sizes[0], 50, 1e-6);
  EXPECT_NEAR(sizes[1], 20, 1e-6);
  EXPECT_NEAR(sizes[2], 10, 1e-6);
  EXPECT_NEAR(sizes[3], 20, 1e-6);
}

TEST(LayoutOptimizerTest, ASolveThatDoesNotConvergeGivesUp) {
  // What is tested: An optimizer of two variables that are at least 10
  // each, asked to share 100 as close as possible to a distribution that
  // is not a number; then asked for 30 and 70.
  // Success criteria: The first solve returns false; the second one finds
  // 30 and 70.
  // Why it matters: The solver's loop ended only at the optimum or at a
  // system it could not solve. Values that never compare equal met
  // neither, so it ran forever, and the window thread that was laying out
  // with it.
  //
  // Given
  layout::details::LayoutOptimizer optimizer(2);
  optimizer.add_constraint(-1, 0, 10, false);
  optimizer.add_constraint(0, 1, 10, false);
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const std::array<double, 2> undefined = {nan, nan};
  const std::array<double, 2> desired = {30, 70};
  std::array<double, 2> stuck = {50, 50};
  std::array<double, 2> solved = {50, 50};

  // When
  const bool gave_up = !optimizer.solve(undefined.data(), 100, stuck.data());
  const bool found = optimizer.solve(desired.data(), 100, solved.data());

  // Then
  EXPECT_TRUE(gave_up);
  EXPECT_TRUE(found);
  EXPECT_NEAR(solved[0], 30, 1e-6);
  EXPECT_NEAR(solved[1], 70, 1e-6);
}

TEST(LayouterTest, CollapsingLayouterDropsEmptyElements) {
  // What is tested: A CollapsingLayouter with four elements and spacing
  // 10, constraints only on element 0 (exactly 20) and element 2 (at least
  // 30) and an unset one on element 3; laid out at 100. A second one with
  // a single constrained element (30 to 50, preferred 40) laid out at 20.
  // Success criteria: Elements 1 and 3 collapse: no spacing for them,
  // size 0 at 0. Minimum 20 + 10 + 30 = 60; at 100 element 0 gets 20 at
  // 0, element 2 the remaining 70 at 30. The single element reports 30,
  // 50 and 40 and is laid out at its minimum 30.
  // Why it matters: Grid rows and columns without items take no space
  // (Haiku's BGridLayout uses this layouter).
  //
  // Given
  layout::details::CollapsingLayouter layouter(4, 10);
  layouter.add_constraints(0, 1, 20, 20, 20);
  layouter.add_constraints(2, 1, 30, layout::size_unlimited, 30);
  layouter.add_constraints(3, 1, layout::size_unset, layout::size_unset,
                           layout::size_unset);
  for (std::int32_t i = 0; i < 4; i++) {
    layouter.set_weight(i, 1);
  }
  layout::details::CollapsingLayouter single(3, 10);
  single.add_constraints(1, 1, 30, 50, 40);

  // When / Then
  EXPECT_EQ(layouter.min_size(), 60);
  EXPECT_EQ(lay_out(layouter, 100, 4),
            (std::vector<Placed>{{0, 20}, {0, 0}, {30, 70}, {0, 0}}));
  EXPECT_EQ(single.min_size(), 30);
  EXPECT_EQ(single.max_size(), 50);
  EXPECT_EQ(single.preferred_size(), 40);
  EXPECT_EQ(lay_out(single, 20, 3),
            (std::vector<Placed>{{0, 0}, {0, 30}, {0, 0}}));
}

TEST(LayouterTest, CollapsingLayouterUsesTheComplexOneForSpans) {
  // What is tested: A CollapsingLayouter whose constraints span two
  // elements, laid out at 110, then a constraint added after the first
  // layout, and a clone.
  // Success criteria: Same result as the ComplexLayouter for the same
  // constraints (49, 51, 10); a new constraint (element 2 at least 30)
  // makes the minimum 130; the clone lays out like the original.
  // Why it matters: The wrapper must choose the layouter that can handle
  // the constraints and keep them across changes and copies.
  //
  // Given
  layout::details::CollapsingLayouter layouter(3, 0);
  layouter.add_constraints(0, 2, 100, layout::size_unlimited, 100);
  layouter.add_constraints(2, 1, 10, layout::size_unlimited, 10);
  for (std::int32_t i = 0; i < 3; i++) {
    layouter.set_weight(i, 1);
  }

  // When
  const std::vector<Placed> first = lay_out(layouter, 110, 3);
  layouter.add_constraints(2, 1, 30, layout::size_unlimited, 30);
  const std::unique_ptr<layout::details::Layouter> clone =
      layouter.clone_layouter();

  // Then
  EXPECT_EQ(first, (std::vector<Placed>{{0, 49}, {49, 51}, {100, 10}}));
  EXPECT_EQ(layouter.min_size(), 130);
  EXPECT_EQ(lay_out(*clone, 130, 3), lay_out(layouter, 130, 3));
}

TEST(LayouterTest, OneElementLayouterAndEmptyLayouters) {
  // What is tested: A OneElementLayouter with two constraint sets, and
  // Simple, Complex and Collapsing layouters without elements.
  // Success criteria: The one element keeps the stricter values (min 20,
  // max 40, preferred 30) and is never laid out below its minimum. Empty
  // layouters have minimum and preferred 0 and no maximum.
  // Why it matters: Layouts with one item or none are common (a window
  // with one view, an empty group) and must not divide by zero.
  //
  // Given
  layout::details::OneElementLayouter one;
  one.add_constraints(0, 1, 10, 40, 30);
  one.add_constraints(0, 1, 20, 50, 25);
  layout::details::SimpleLayouter simple(0, 5);
  layout::details::ComplexLayouter complex(0, 5);
  layout::details::CollapsingLayouter collapsing(0, 5);

  // When / Then
  EXPECT_EQ(one.min_size(), 20);
  EXPECT_EQ(one.max_size(), 40);
  EXPECT_EQ(one.preferred_size(), 30);
  EXPECT_EQ(lay_out(one, 5, 1), (std::vector<Placed>{{0, 20}}));
  EXPECT_EQ(lay_out(*one.clone_layouter(), 35, 1),
            (std::vector<Placed>{{0, 35}}));
  for (layout::details::Layouter* layouter :
       std::vector<layout::details::Layouter*>{&simple, &complex,
                                               &collapsing}) {
    EXPECT_EQ(layouter->min_size(), 0);
    EXPECT_EQ(layouter->preferred_size(), 0);
    EXPECT_EQ(layouter->max_size(), layout::size_unlimited);
    EXPECT_TRUE(lay_out(*layouter, 100, 0).empty());
  }
}

TEST(LayouterTest, ElementsOutsideAndBadConstraintsAreIgnored) {
  // What is tested: Simple, Complex and Collapsing layouters given
  // constraints and weights for elements before the first and after the
  // last, constraints of no or too many elements, a preferred size below
  // the minimum and one above the maximum, weights of 0 for all elements;
  // their layout infos asked for elements outside; the collapsing one
  // cloned before its first layout and given weights after it, for an
  // element that collapsed and for one that did not.
  // Success criteria: What is outside is ignored: the sizes come from the
  // valid constraints only (simple: minimum 20 and maximum 40; preferred
  // 20, the minimum, as Haiku's SimpleLayouter ignores preferred sizes),
  // and the infos give 0 outside and for the collapsed element. Weights
  // of 0 still lay out the whole size; the one element left of the
  // collapsing layouter takes all 30. The clone lays out like the
  // original.
  // Why it matters: Layouts pass indices computed from their items; a
  // wrong one must not read or write outside the layouter's elements.
  //
  // Given
  layout::details::SimpleLayouter simple(2, 0);
  layout::details::ComplexLayouter complex(2, 0);
  layout::details::CollapsingLayouter collapsing(3, 0);
  for (layout::details::Layouter* layouter :
       std::vector<layout::details::Layouter*>{&simple, &complex,
                                               &collapsing}) {
    layouter->add_constraints(-1, 1, 5, 5, 5);
    layouter->add_constraints(1, 5, 5, 5, 5);
    layouter->add_constraints(0, 0, 5, 5, 5);
    layouter->set_weight(-1, 1);
    layouter->set_weight(5, 1);
  }
  simple.add_constraints(0, 2, 5, 5, 5);
  simple.add_constraints(0, 1, 10, 20, 5);
  simple.add_constraints(1, 1, 10, 20, 30);
  simple.set_weight(0, 0);
  simple.set_weight(1, 0);
  complex.add_constraints(0, 1, 10, 20, 15);
  collapsing.add_constraints(0, 1, 10, 20, 15);
  const std::unique_ptr<layout::details::Layouter> early =
      collapsing.clone_layouter();

  // When
  const std::unique_ptr<layout::details::LayoutInfo> simple_info =
      simple.create_layout_info();
  simple.layout(*simple_info, 35);
  const std::unique_ptr<layout::details::LayoutInfo> complex_info =
      complex.create_layout_info();
  complex.layout(*complex_info, 30);
  const std::unique_ptr<layout::details::LayoutInfo> collapsing_info =
      collapsing.create_layout_info();
  collapsing.layout(*collapsing_info, 30);
  collapsing.set_weight(1, 2);
  collapsing.set_weight(0, 2);

  // Then
  EXPECT_EQ(simple.min_size(), 20);
  EXPECT_EQ(simple.preferred_size(), 20);
  EXPECT_EQ(simple.max_size(), 40);
  EXPECT_EQ(simple_info->element_size(0) + simple_info->element_size(1), 35);
  for (layout::details::LayoutInfo* info :
       std::vector<layout::details::LayoutInfo*>{
           simple_info.get(), complex_info.get(), collapsing_info.get()}) {
    EXPECT_EQ(info->element_location(-1), 0);
    EXPECT_EQ(info->element_size(-1), 0);
    EXPECT_EQ(info->element_location(3), 0);
    EXPECT_EQ(info->element_size(3), 0);
  }
  EXPECT_EQ(complex_info->element_range_size(-1, 1), 0);
  EXPECT_EQ(complex_info->element_range_size(0, 3), 0);
  EXPECT_EQ(collapsing_info->element_location(1), 0);
  EXPECT_EQ(collapsing_info->element_size(1), 0);
  EXPECT_EQ(collapsing_info->element_range_size(1, 1), 0);
  EXPECT_EQ(collapsing_info->element_range_size(-1, 1), 0);
  EXPECT_EQ(collapsing_info->element_size(0), 30);
  EXPECT_EQ(lay_out(*early, 30, 3), lay_out(collapsing, 30, 3));
}

}  // namespace
