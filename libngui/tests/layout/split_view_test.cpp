/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;

// A pane of minimum \a min × \a min, preferred 10 more, unlimited maximum.
std::unique_ptr<View> pane(std::string_view name, float min) {
  auto pane = std::make_unique<View>(name);
  pane->set_explicit_min_size({min, min});
  pane->set_explicit_preferred_size({min + 10, min + 10});
  pane->set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  return pane;
}

// A split view of \a orientation (spacing 0, splitter 6) with two panes of
// minimum \a first and \a second, \a size long and 50 across, laid out.
struct Split {
  Split(layout::Orientation orientation, float first, float second, float size)
      : view(orientation, 0.0F) {
    a = view.add_view(pane("a", first), 1.0F)->view();
    b = view.add_view(pane("b", second), 1.0F)->view();
    if (orientation == layout::Orientation::horizontal) {
      view.resize_to(size, 50);
    } else {
      view.resize_to(50, size);
    }
    view.layout(true);
  }

  // The point \a at along the split view, in the middle across.
  [[nodiscard]] gfx::Point along(float at) const {
    return view.orientation() == layout::Orientation::horizontal
               ? gfx::Point{at, 25}
               : gfx::Point{25, at};
  }

  // Drags from \a from to \a to along the split view and lays out.
  void drag(float from, float to) {
    view.mouse_down(along(from));
    view.mouse_moved(along(to), MouseTransit::inside, nullptr);
    view.mouse_up(along(to));
    view.layout(true);
  }

  // The length of \a pane along the split view.
  [[nodiscard]] float length(const View* pane) const {
    return view.orientation() == layout::Orientation::horizontal
               ? pane->frame().width()
               : pane->frame().height();
  }

  layout::SplitView view;
  View* a = nullptr;
  View* b = nullptr;
};

// An item whose height depends on its width, as wrapped text: it needs
// 2000 / width pixels (rounded up), at least 20 wide.
class WrapItem : public layout::AbstractLayoutItem {
 public:
  gfx::Size base_min_size() override { return {20, 0}; }

  bool has_height_for_width() override { return true; }

  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override {
    const float height = std::ceil(2000 / width);
    if (min != nullptr) {
      *min = height;
    }
    if (max != nullptr) {
      *max = height;
    }
    if (preferred != nullptr) {
      *preferred = height;
    }
  }

  bool is_visible() override { return visible; }

  void set_visible(bool shown) override { visible = shown; }

  gfx::Rect frame() override { return area; }

  void set_frame(gfx::Rect new_frame) override { area = new_frame; }

  gfx::Rect area = {0, 0, 0, 0};
  bool visible = true;
};

TEST(SplitViewTest, InsetsSpacingAndSplitterSizeChangeTheMinimum) {
  // What is tested: SplitView::set_insets() in its three forms,
  // insets(), set_spacing(),
  // set_orientation() and set_splitter_size(), each set twice to the same
  // value, on a split view with two panes of minimum 20 × 20.
  // Success criteria: insets() gives back what was set; the minimum adds
  // insets, splitter and spacing: horizontally 20 + 20 + 6 + 2 · 3 + 1 + 3 = 56
  // wide, 20 + 2 + 4 high; vertical after set_orientation(), splitter 10,
  // spacing 0 and insets 7: 20 + 14 wide, 20 + 20 + 10 + 14 high. Setting the
  // same value again changes nothing. Why it matters: Insets and splitters take
  // room that the panes do not get; a split view must count them in its
  // minimum.
  //
  // Given
  layout::SplitView split(layout::Orientation::horizontal, 3.0F);
  split.add_view(pane("a", 20), 1.0F);
  split.add_view(pane("b", 20), 1.0F);
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;

  // When
  split.set_insets(1, 2, 3, 4);
  left = split.insets().left;
  top = split.insets().top;
  right = split.insets().right;
  bottom = split.insets().bottom;
  const gfx::Size horizontal = split.min_size();
  split.set_insets(5, 6);
  float right_only = 0;
  right_only = split.insets().right;
  split.set_insets(7);
  split.set_spacing(0.0F);
  split.set_spacing(0.0F);
  split.set_orientation(layout::Orientation::vertical);
  split.set_orientation(layout::Orientation::vertical);
  split.set_splitter_size(10);
  split.set_splitter_size(10);
  const gfx::Size vertical = split.min_size();

  // Then
  EXPECT_EQ(left, 1);
  EXPECT_EQ(top, 2);
  EXPECT_EQ(right, 3);
  EXPECT_EQ(bottom, 4);
  EXPECT_EQ(right_only, 5);
  EXPECT_EQ(horizontal, (gfx::Size{56, 26}));
  EXPECT_EQ(split.orientation(), layout::Orientation::vertical);
  EXPECT_EQ(split.splitter_size(), 10);
  EXPECT_EQ(split.spacing(), 0);
  EXPECT_EQ(vertical, (gfx::Size{34, 64}));
}

TEST(SplitViewTest, ItemsAtAnIndexWeightsAndCollapsing) {
  // What is tested: SplitView::add_child() of a view and of a layout item
  // at an index; item_weight() and set_item_weight() of indices and items
  // in and out of range; is_collapsible() and set_collapsible() of single
  // items and ranges past the end, up to the largest int32;
  // is_item_collapsed() and
  // set_item_collapsed() of a valid and an invalid index; all on a laid
  // out vertical split view of 100 × 300.
  // Success criteria: The items are in index order (c, a, item, b);
  // invalid indices and foreign items weigh 0 and change nothing; a weight
  // set with invalidation lays the panes out anew in that ratio; a
  // collapsed item is hidden and the others share the room; an invalid
  // index is neither collapsible nor collapsed.
  // Why it matters: Applications restore their split positions by weight
  // and collapse panes from menus; a wrong index must not crash or change
  // another pane.
  //
  // Given
  layout::SplitView split(layout::Orientation::vertical, 0.0F);
  split.resize_to(100, 300);
  View* a = split.add_view(pane("a", 10), 1.0F)->view();
  View* b = split.add_view(pane("b", 10), 1.0F)->view();
  View* c = split.add_view(0, pane("c", 10), 2.0F)->view();
  layout::LayoutItem* item =
      split.add_item(2, std::make_unique<WrapItem>(), 3.0F);
  layout::LayoutItem* last = split.add_item(std::make_unique<WrapItem>(), 1.0F);
  WrapItem foreign;
  split.layout(true);

  // When
  const float out_of_range = split.item_weight(-1) + split.item_weight(5) +
                             split.item_weight(&foreign);
  split.set_item_weight(-1, 7.0F, true);
  split.set_item_weight(5, 7.0F, true);
  split.set_item_weight(&foreign, 7.0F);
  split.set_item_weight(item, 4.0F);
  split.set_item_weight(0, 1.0F, false);
  split.set_item_weight(1, 3.0F, true);
  split.layout(true);
  const float a_height = a->frame().height();
  const float c_height = c->frame().height();
  split.set_collapsible(false);
  split.set_collapsible(3, 10, true);
  split.set_collapsible(-2, 0, true);
  // the end of the int32 range: the counter overflowed before (API
  // consistency analysis 2026-12-16T15-02-14, finding 66)
  split.set_collapsible(4, std::numeric_limits<std::int32_t>::max(), true);
  const bool collapsible_first = split.is_collapsible(0);
  const bool collapsible_second = split.is_collapsible(1);
  const bool collapsible_last = split.is_collapsible(4);
  const bool collapsible_invalid = split.is_collapsible(9);
  split.set_item_collapsed(9, true);
  split.set_item_collapsed(1, true);
  split.layout(true);
  const bool collapsed = split.is_item_collapsed(1);
  const bool hidden = a->is_hidden();
  split.set_item_weight(1, 5.0F, true);
  split.layout(true);
  split.set_item_collapsed(1, false);
  split.layout(true);

  // Then
  EXPECT_EQ(split.count_items(), 5);
  EXPECT_EQ(split.item_weight(0), 1.0F);
  EXPECT_EQ(split.item_weight(item), 4.0F);
  EXPECT_EQ(split.item_weight(last), 1.0F);
  EXPECT_EQ(out_of_range, 0.0F);
  EXPECT_EQ(split.item_weight(3), 1.0F);
  EXPECT_GT(a_height, c_height);
  EXPECT_TRUE(collapsible_first);
  EXPECT_FALSE(collapsible_second);
  EXPECT_TRUE(collapsible_last);
  EXPECT_FALSE(collapsible_invalid);
  EXPECT_TRUE(collapsed);
  EXPECT_TRUE(hidden);
  EXPECT_FALSE(split.is_item_collapsed(9));
  EXPECT_FALSE(split.is_item_collapsed(1));
  EXPECT_FALSE(a->is_hidden());
  EXPECT_GT(a->frame().height(), 0);
  EXPECT_LT(c->frame().y1, a->frame().y0);
  EXPECT_LT(a->frame().y1, b->frame().y0);
}

TEST(SplitViewTest, ACollapsedItemReadsCollapsedBeforeTheNextLayout) {
  // What is tested: A vertical split view of 100 × 300 with two panes that
  // was never laid out: is_item_collapsed() of each; item 1 collapsed and
  // read back without a layout pass; shown again and read back; then
  // collapsed and laid out.
  // Success criteria: Neither item is collapsed at first; item 1 reads
  // collapsed right after set_item_collapsed(1, true) and not collapsed
  // right after set_item_collapsed(1, false); after the layout pass it is
  // collapsed and its pane is hidden.
  // Why it matters: A program that collapses a pane from a menu and reads
  // the state back in the same handler got the state of the last layout
  // pass, the old one, and an item that was never laid out read as shown
  // whatever was set.
  //
  // Given
  layout::SplitView split(layout::Orientation::vertical, 0.0F);
  split.resize_to(100, 300);
  View* a = split.add_view(pane("a", 10), 1.0F)->view();
  (void)split.add_view(pane("b", 10), 1.0F);

  // When
  const bool first_at_start = split.is_item_collapsed(0);
  const bool second_at_start = split.is_item_collapsed(1);
  split.set_item_collapsed(1, true);
  const bool collapsed_at_once = split.is_item_collapsed(1);
  split.set_item_collapsed(1, false);
  const bool shown_at_once = !split.is_item_collapsed(1);
  split.set_item_collapsed(1, true);
  split.layout(true);

  // Then
  EXPECT_FALSE(first_at_start);
  EXPECT_FALSE(second_at_start);
  EXPECT_TRUE(collapsed_at_once);
  EXPECT_TRUE(shown_at_once);
  EXPECT_TRUE(split.is_item_collapsed(1));
  EXPECT_FALSE(split.is_item_collapsed(0));
  EXPECT_TRUE(split.get_layout()->item_at(1)->view()->is_hidden());
  EXPECT_FALSE(a->is_hidden());
}

TEST(SplitViewTest, AWeightOfAnItemTakesEffectAtOnce) {
  // What is tested: A horizontal split view of two equal panes, 206 wide
  // and laid out; the weight of pane b set to 3 through its item; then
  // laid out without being resized.
  // Success criteria: The new weight makes the layout invalid, and the
  // next layout divides the 200 pixels 1 : 3 (50 and 150).
  // Why it matters: The item overload only stored the weight, which the
  // layouters read when they were made anew; unlike the index overload
  // and GroupLayout it changed nothing until some other change (ADR-140).
  //
  // Given
  Split split(layout::Orientation::horizontal, 10, 10, 206);
  const float a_before = split.length(split.a);

  // When
  split.view.set_item_weight(split.view.get_layout()->item_at(1), 3.0F);
  const bool invalid = !split.view.is_layout_valid();
  split.view.layout(false);

  // Then
  EXPECT_EQ(a_before, 100.0F);
  EXPECT_TRUE(invalid);
  EXPECT_EQ(split.length(split.a), 50.0F);
  EXPECT_EQ(split.length(split.b), 150.0F);
}

TEST(SplitViewTest, TheWeightsShareTheWholeRoomWithinTheMinimums) {
  // What is tested: A horizontal split view, 206 wide, of two panes of
  //   weight 1: a of minimum 10 and preferred 120, b of minimum 10 and
  //   preferred 20. Then a second one of weights 1 and 3 whose pane a has
  //   the minimum 80.
  // Success criteria: The first divides the 200 pixels 1 : 1 (100 and 100),
  //   whatever the preferred sizes (given first, a would get 150). The
  //   second gives a its minimum of 80 instead of the 50 of its weight, b
  //   the rest (120).
  // Why it matters: The class block of SplitView says which size limits
  //   an item against its weight and which setter changes it; it said the
  //   preferred size, which the split layout's layouter does not read.
  //
  // Given
  layout::SplitView even(layout::Orientation::horizontal, 0.0F);
  auto wide = pane("a", 10);
  wide->set_explicit_preferred_size({120, 20});
  View* const a = even.add_view(std::move(wide), 1.0F)->view();
  View* const b = even.add_view(pane("b", 10), 1.0F)->view();
  layout::SplitView weighted(layout::Orientation::horizontal, 0.0F);
  View* const held = weighted.add_view(pane("a", 80), 1.0F)->view();
  View* const rest = weighted.add_view(pane("b", 10), 3.0F)->view();

  // When
  even.resize_to(206, 50);
  even.layout(true);
  weighted.resize_to(206, 50);
  weighted.layout(true);

  // Then
  EXPECT_EQ(a->frame().width(), 100.0F);
  EXPECT_EQ(b->frame().width(), 100.0F);
  EXPECT_EQ(held->frame().width(), 80.0F);
  EXPECT_EQ(rest->frame().width(), 120.0F);
}

TEST(SplitViewTest, AVerticalSplitterDragsAndCollapses) {
  // What is tested: A vertical split view of 50 × 200 with panes of
  // minimum 40 and 20: the splitter dragged down by 20, then far up and
  // far down; a press that misses the splitter; a move and a release
  // without a press.
  // Success criteria: The drag moves 20 pixels from the second pane to
  // the first; far up the first pane collapses, far down the second; a
  // press beside the splitter and moves without a press drag nothing.
  // Why it matters: Vertical splits (a list above its details) follow the
  // same rules as horizontal ones.
  //
  // Given
  Split split(layout::Orientation::vertical, 40, 20, 200);
  const float a_before = split.length(split.a);
  const float splitter = split.a->frame().y1 + 3;

  // When
  split.view.mouse_moved(split.along(splitter), MouseTransit::inside, nullptr);
  split.view.mouse_up(split.along(splitter));
  split.drag(5, 100);
  const float a_unmoved = split.length(split.a);
  split.drag(splitter, splitter + 20);
  const float a_dragged = split.length(split.a);
  const float weight_a = split.view.item_weight(0);
  split.drag(split.a->frame().y1 + 3, 0);
  const bool first_collapsed = split.view.is_item_collapsed(0);
  split.drag(3, 100);
  split.drag(split.a->frame().y1 + 3, 200);
  const bool second_collapsed = split.view.is_item_collapsed(1);

  // Then
  EXPECT_EQ(a_unmoved, a_before);
  EXPECT_EQ(a_dragged, a_before + 20);
  EXPECT_EQ(weight_a, a_dragged);
  EXPECT_TRUE(first_collapsed);
  EXPECT_TRUE(second_collapsed);
  EXPECT_FALSE(split.view.is_item_collapsed(0));
  EXPECT_EQ(split.length(split.a), 194);
}

TEST(SplitViewTest, NoDragBeforeALayoutOrAtTheMaximum) {
  // What is tested: SplitView::mouse_down() on the splitter of a split
  // view whose layout was invalidated since, and of one that is as large
  // as the maxima of its panes (40 each); then moves.
  // Success criteria: Neither press starts a drag: the panes keep their
  // sizes.
  // Why it matters: Haiku refuses to drag on a stale layout (the
  // splitters may be elsewhere) and when there is no room to share.
  //
  // Given
  Split stale(layout::Orientation::horizontal, 20, 20, 200);
  const float stale_before = stale.length(stale.a);
  const float stale_splitter = stale.a->frame().x1 + 3;
  stale.view.set_item_weight(0, 3.0F, true);
  Split full(layout::Orientation::vertical, 20, 20, 86);
  full.a->set_explicit_max_size({40, 40});
  full.b->set_explicit_max_size({40, 40});
  full.view.layout(true);
  const float full_before = full.length(full.a);

  // When
  stale.view.mouse_down(stale.along(stale_splitter));
  stale.view.mouse_moved(stale.along(stale_splitter + 30), MouseTransit::inside,
                         nullptr);
  const float stale_after = stale.length(stale.a);
  stale.view.mouse_up(stale.along(stale_splitter + 30));
  full.drag(43, 60);

  // Then
  EXPECT_EQ(stale_after, stale_before);
  EXPECT_EQ(full.length(full.a), full_before);
  EXPECT_EQ(full_before, 40);
}

// What a drag in a squeezed split view ends with.
struct Squeezed {
  bool a_collapsed;
  bool b_collapsed;
  float a_length;
  float b_length;
};

// A horizontal split view of 150 × 50 with panes of minimum \a min_a and
// \a min_b and maximum \a max; the first pane collapsed, so that the second
// has all the room (144); then the splitter (at 0 .. 6) dragged by \a by.
Squeezed squeeze(float min_a, float min_b, float max, bool a_collapsible,
                 bool b_collapsible, float by) {
  Split split(layout::Orientation::horizontal, min_a, min_b, 150);
  split.a->set_explicit_max_size({max, max});
  split.b->set_explicit_max_size({max, max});
  split.view.set_item_collapsed(0, true);
  split.view.layout(true);
  split.view.set_collapsible(0, a_collapsible);
  split.view.set_collapsible(1, b_collapsible);
  split.drag(3, 3 + by);
  return {.a_collapsed = split.view.is_item_collapsed(0),
          .b_collapsed = split.view.is_item_collapsed(1),
          .a_length = split.length(split.a),
          .b_length = split.length(split.b)};
}

TEST(SplitViewTest, TooLittleRoomCollapsesOnePane) {
  // What is tested: Split views of 150 × 50 whose first pane is collapsed
  // and whose second has all the room (144) though both panes need 100
  // (or 200, 210) at least; the splitter dragged right by 60 to 100, with
  // both, one or neither pane collapsible.
  // Success criteria: With room for one pane only, a drag that leaves the
  // first pane the smaller part keeps it collapsed; one that leaves it the
  // larger part shows it with all the room and collapses the second; a
  // pane that may not collapse is not collapsed, the other one is; when
  // neither may collapse both get their minimum. When both would be
  // smaller than half their minimum, the smaller collapses (the second
  // at an even split) unless the other cannot take all the room.
  // Why it matters: Haiku's rules for a split view smaller than its panes
  // decide which pane the user still sees.
  //
  // Given
  const float unlimited = layout::size_unlimited;

  // When
  const Squeezed smaller_first = squeeze(100, 100, unlimited, true, true, 60);
  const Squeezed larger_first = squeeze(100, 100, unlimited, true, true, 80);
  const Squeezed rigid_second = squeeze(100, 100, unlimited, true, false, 80);
  const Squeezed rigid_first = squeeze(100, 100, unlimited, false, true, 60);
  const Squeezed rigid_both = squeeze(100, 100, unlimited, false, false, 80);
  const Squeezed both_small = squeeze(200, 200, unlimited, true, true, 99);
  const Squeezed both_even = squeeze(200, 200, unlimited, true, true, 100);
  const Squeezed too_large = squeeze(210, 200, unlimited, true, true, 100);

  // Then
  EXPECT_TRUE(smaller_first.a_collapsed);
  EXPECT_FALSE(smaller_first.b_collapsed);
  EXPECT_FALSE(larger_first.a_collapsed);
  EXPECT_TRUE(larger_first.b_collapsed);
  EXPECT_EQ(larger_first.a_length, 144);
  EXPECT_TRUE(rigid_second.a_collapsed);
  EXPECT_FALSE(rigid_second.b_collapsed);
  EXPECT_FALSE(rigid_first.a_collapsed);
  EXPECT_TRUE(rigid_first.b_collapsed);
  EXPECT_FALSE(rigid_both.a_collapsed);
  EXPECT_FALSE(rigid_both.b_collapsed);
  EXPECT_EQ(rigid_both.a_length, 100);
  EXPECT_EQ(rigid_both.b_length, 100);
  EXPECT_TRUE(both_small.a_collapsed);
  EXPECT_FALSE(both_small.b_collapsed);
  EXPECT_FALSE(both_even.a_collapsed);
  EXPECT_TRUE(both_even.b_collapsed);
  EXPECT_EQ(both_even.a_length, 200);
  EXPECT_TRUE(too_large.a_collapsed);
  EXPECT_FALSE(too_large.b_collapsed);
}

TEST(SplitViewTest, HeightForWidthItemsSetTheHeight) {
  // What is tested: A horizontal split view of 200 × 100 (spacing 0)
  // holding a pane of minimum 20 and an item that needs 2000 / width
  // pixels in height; its height for widths 200 and 100, its layout, and
  // a drag of its splitter; the same item in a vertical split view.
  // Success criteria: The split view has height for width; the item's
  // need sets the height: at 200 wide pane and item share the 194 left
  // by the splitter, 97 each, and the item needs 2000 / 97 → 21; it needs
  // more when narrower. Laid out, the item is at 103 .. 200; dragged by
  // 50, at 153. The vertical split view adds the splitter to the item's
  // height.
  // Why it matters: Wrapping text in a split pane must get the height it
  // needs for the width the user gives it.
  //
  // Given
  layout::SplitView split(layout::Orientation::horizontal, 0.0F);
  split.resize_to(200, 100);
  split.add_view(pane("a", 20), 1.0F);
  auto* item = dynamic_cast<WrapItem*>(
      split.add_item(std::make_unique<WrapItem>(), 1.0F));
  layout::SplitView vertical(layout::Orientation::vertical, 0.0F);
  vertical.add_view(pane("a", 20), 1.0F);
  vertical.add_item(std::make_unique<WrapItem>(), 1.0F);
  float min200 = 0;
  float max200 = 0;
  float preferred200 = 0;
  float min100 = 0;
  float vertical_min = 0;
  layout::SplitView plain(layout::Orientation::horizontal, 0.0F);
  plain.add_view(pane("a", 20), 1.0F);
  float plain_min = -1;

  // When
  const bool has_height_for_width = split.has_height_for_width();
  split.get_height_for_width(200, &min200, &max200, &preferred200);
  split.get_height_for_width(200, nullptr, nullptr, nullptr);
  split.get_height_for_width(100, &min100, nullptr, nullptr);
  split.layout(true);
  const gfx::Rect laid_out = item->area;
  split.mouse_down({item->area.x0 - 3, 50});
  split.mouse_moved({item->area.x0 + 47, 50}, MouseTransit::inside, nullptr);
  split.mouse_up({item->area.x0 + 47, 50});
  split.layout(true);
  vertical.get_height_for_width(100, &vertical_min, nullptr, nullptr);
  plain.get_height_for_width(100, &plain_min, nullptr, nullptr);

  // Then
  EXPECT_TRUE(has_height_for_width);
  EXPECT_FALSE(plain.has_height_for_width());
  EXPECT_EQ(plain_min, -1);
  EXPECT_EQ(min200, std::ceil(2000.0F / 97));
  EXPECT_EQ(max200, min200);
  EXPECT_EQ(preferred200, min200);
  EXPECT_GT(min100, min200);
  EXPECT_EQ(laid_out.x0, 103);
  EXPECT_EQ(laid_out.x1, 200);
  EXPECT_EQ(item->area.x0, 153);
  EXPECT_EQ(vertical_min, 20 + 6 + 20);
}

// A view that adds a pane to its split view when its size first changes.
class AddsOnResize : public View {
 public:
  AddsOnResize() : View("adder", ViewFlag::frame_events) {}

  void frame_resized(float /*width*/, float /*height*/) override {
    if (split != nullptr) {
      added = split->add_view(pane("added", 10), 1.0F);
      split = nullptr;
    }
  }

  layout::SplitView* split = nullptr;
  layout::LayoutItem* added = nullptr;
};

TEST(SplitViewTest, AFrameHookThatAddsAPaneLaysOutAnew) {
  // What is tested: A horizontal split view of 300 × 50 whose first pane
  // adds a third pane when it is first resized; laid out. Then a drag
  // that is interrupted by adding a pane.
  // Success criteria: The layout places all three panes side by side, in
  // order, without overlap. The drag ends with the add: a later move
  // changes nothing.
  // Why it matters: Frame hooks may change a layout while it is laid out
  // (a pane that shows details on demand); the panes must not be placed
  // from stale sizes.
  //
  // Given
  layout::SplitView split(layout::Orientation::horizontal, 0.0F);
  split.resize_to(300, 50);
  auto* adder = dynamic_cast<AddsOnResize*>(
      split.add_view(std::make_unique<AddsOnResize>(), 1.0F)->view());
  View* b = split.add_view(pane("b", 10), 1.0F)->view();
  adder->split = &split;

  // When
  split.layout(true);
  const std::int32_t count = split.count_items();
  View* added = split.child_at(2);
  split.mouse_down({b->frame().x0 - 3, 25});
  split.add_view(pane("late", 10), 1.0F);
  split.mouse_moved({b->frame().x0 + 40, 25}, MouseTransit::inside, nullptr);
  const gfx::Rect b_after_move = b->frame();
  split.mouse_up({b->frame().x0 + 40, 25});

  // Then
  EXPECT_EQ(count, 3);
  ASSERT_NE(added, nullptr);
  EXPECT_LT(adder->frame().x1, b->frame().x0);
  EXPECT_LT(b->frame().x1, added->frame().x0);
  EXPECT_GT(added->frame().width(), 0);
  EXPECT_EQ(b_after_move, b->frame());
}

// A pane that takes \a victim out of its split view and destroys it when its
// own size next changes.
class ClosesOnResize : public View {
 public:
  ClosesOnResize() : View("closer", ViewFlag::frame_events) {
    set_explicit_min_size({10, 10});
    set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  }

  void frame_resized(float /*width*/, float /*height*/) override {
    if (victim != nullptr) {
      (void)std::exchange(victim, nullptr)->remove_self();
    }
  }

  View* victim = nullptr;
};

TEST(SplitViewTest, APaneRemovedByAFrameHookEndsTheDrag) {
  // What is tested: A horizontal split view of 300 × 50 with two panes; its
  // splitter is dragged by 40 pixels, and the first pane removes and
  // destroys the second one when the drag resizes it. Then a further
  // move, the release and a layout.
  // Success criteria: The split view has one pane left; the further move
  // changes nothing; laid out, that pane fills the split view.
  // Why it matters: Frame hooks may remove a pane while a splitter moves
  // (a pane that closes below a width). The drag went on with the
  // splitter and the pane it had looked up before, which were gone (a
  // null item, a destroyed pane).
  //
  // Given
  layout::SplitView split(layout::Orientation::horizontal, 0.0F);
  split.resize_to(300, 50);
  auto* closer = dynamic_cast<ClosesOnResize*>(
      split.add_view(std::make_unique<ClosesOnResize>(), 1.0F)->view());
  View* b = split.add_view(pane("b", 10), 1.0F)->view();
  split.layout(true);
  const float splitter = b->frame().x0 - 3;
  closer->victim = b;

  // When
  split.mouse_down({splitter, 25});
  split.mouse_moved({splitter + 40, 25}, MouseTransit::inside, nullptr);
  const std::int32_t count = split.count_items();
  const gfx::Rect after_removal = closer->frame();
  split.mouse_moved({splitter + 80, 25}, MouseTransit::inside, nullptr);
  const gfx::Rect after_move = closer->frame();
  split.mouse_up({splitter + 80, 25});
  split.layout(true);

  // Then
  EXPECT_EQ(count, 1);
  EXPECT_EQ(after_move, after_removal);
  EXPECT_EQ(closer->frame(), (gfx::Rect{0, 0, 300, 50}));
}

// A pane that, when its size first changes, takes the item \a victim out of
// its split view, destroys it and adds a pane in its place.
class ReplacesOnResize : public View {
 public:
  ReplacesOnResize() : View("replacer", ViewFlag::frame_events) {
    set_explicit_min_size({10, 10});
    set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  }

  void frame_resized(float /*width*/, float /*height*/) override {
    if (split != nullptr && victim != nullptr) {
      (void)split->get_layout()->remove_item(std::exchange(victim, nullptr));
      added = split->add_view(pane("added", 10), 1.0F)->view();
    }
  }

  layout::SplitView* split = nullptr;
  layout::LayoutItem* victim = nullptr;
  View* added = nullptr;
};

TEST(SplitViewTest, AFrameHookThatReplacesAPaneLaysOutAnew) {
  // What is tested: A horizontal split view of 300 × 50 with a pane and an
  // item whose height depends on its width. The pane, when it is first
  // resized, removes and destroys that item and adds a pane in its place,
  // so that the split view keeps two items; laid out, then widened to
  // 320 and laid out again.
  // Success criteria: The first layout places the new pane right of the
  // first one, up to the right edge; the second layout shares the 320
  // pixels between the two panes that are there.
  // Why it matters: The layout noticed that a frame hook had changed its
  // items only by their count. With the count kept, it left the new pane
  // unplaced and kept the removed item in its lists, and the next layout
  // asked the destroyed item for its height (a use after free).
  //
  // Given
  layout::SplitView split(layout::Orientation::horizontal, 0.0F);
  split.resize_to(300, 50);
  auto* replacer = dynamic_cast<ReplacesOnResize*>(
      split.add_view(std::make_unique<ReplacesOnResize>(), 1.0F)->view());
  replacer->victim = split.add_item(std::make_unique<WrapItem>(), 1.0F);
  replacer->split = &split;

  // When
  split.layout(true);
  const std::int32_t count = split.count_items();
  View* added = replacer->added;
  ASSERT_NE(added, nullptr);
  const gfx::Rect first = replacer->frame();
  const gfx::Rect second = added->frame();
  split.resize_to(320, 50);
  split.relayout();

  // Then
  EXPECT_EQ(count, 2);
  EXPECT_EQ(first, (gfx::Rect{0, 0, 147, 50}));
  EXPECT_EQ(second, (gfx::Rect{153, 0, 300, 50}));
  EXPECT_EQ(replacer->frame(), (gfx::Rect{0, 0, 157, 50}));
  EXPECT_EQ(added->frame(), (gfx::Rect{163, 0, 320, 50}));
}

TEST(SplitViewTest, SpacingAndSplitterSizeOutsideTheirRangeAreLimited) {
  // What is tested: A horizontal split view of 206 × 50 with spacing 0 and
  // a splitter of 6: NaN as spacing and as splitter size; a negative and
  // a huge splitter size; a huge spacing in both directions. Then, with
  // spacing 0 and splitter 6 again and laid out, a drag of the splitter
  // by 20 pixels during which the spacing becomes infinite, and a layout
  // with the spacing back at 0.
  // Success criteria: NaN leaves spacing and splitter size as they are; a
  // negative splitter size is 0; huge values stop at size_unlimited (the
  // spacing at minus that as well). The drag with the infinite spacing
  // runs without undefined behavior and leaves the first pane its minimum
  // of 20 at the left edge; the layout afterwards shares the 200 pixels
  // beside the splitter between the panes, 20 and 180. (Where the second
  // pane is then is not looked at: the drag moved it 2^31 pixels away,
  // and a view comes back from there only as exactly as float counts.)
  // Why it matters: A value outside its domain is normalized and NaN
  // keeps the old value (ADR-138). The split layout kept both values as
  // given and converted them to integers while a splitter was dragged,
  // which is undefined for NaN and from 2^31 on, and the sums of the
  // drag left 32 bits.
  //
  // Given
  Split split(layout::Orientation::horizontal, 20, 20, 206);
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float huge = std::numeric_limits<float>::max();

  // When
  split.view.set_spacing(nan);
  const float spacing_after_nan = split.view.spacing();
  split.view.set_splitter_size(nan);
  const float splitter_after_nan = split.view.splitter_size();
  split.view.set_splitter_size(-5);
  const float negative_splitter = split.view.splitter_size();
  split.view.set_splitter_size(huge);
  const float huge_splitter = split.view.splitter_size();
  split.view.set_spacing(huge);
  const float huge_spacing = split.view.spacing();
  split.view.set_spacing(-huge);
  const float huge_negative_spacing = split.view.spacing();
  split.view.set_spacing(0);
  split.view.set_splitter_size(6);
  split.view.layout(true);
  const float splitter = split.a->frame().x1 + 3;
  split.view.mouse_down(split.along(splitter));
  split.view.set_spacing(std::numeric_limits<float>::infinity());
  split.view.mouse_moved(split.along(splitter + 20), MouseTransit::inside,
                         nullptr);
  const gfx::Rect first_dragged = split.a->frame();
  split.view.mouse_up(split.along(splitter + 20));
  split.view.set_spacing(0);
  split.view.layout(true);

  // Then
  EXPECT_EQ(spacing_after_nan, 0);
  EXPECT_EQ(splitter_after_nan, 6);
  EXPECT_EQ(negative_splitter, 0);
  EXPECT_EQ(huge_splitter, layout::size_unlimited);
  EXPECT_EQ(huge_spacing, layout::size_unlimited);
  EXPECT_EQ(huge_negative_spacing, -layout::size_unlimited);
  EXPECT_EQ(first_dragged, (gfx::Rect{0, 0, 20, 50}));
  EXPECT_EQ(split.a->frame(), (gfx::Rect{0, 0, 20, 50}));
  EXPECT_EQ(split.length(split.b), 180);
}

// A split view that records the splitters it draws.
class RecordingSplitView : public layout::SplitView {
 public:
  using SplitView::SplitView;

  struct Drawn {
    gfx::Rect frame;
    layout::Orientation orientation;
    bool pressed;
  };

  void draw_splitter(look::DrawContext& context, gfx::Rect frame,
                     layout::Orientation orientation, bool pressed) override {
    drawn.push_back(
        {.frame = frame, .orientation = orientation, .pressed = pressed});
    SplitView::draw_splitter(context, frame, orientation, pressed);
  }

  std::vector<Drawn> drawn;
};

TEST(SplitViewTest, SplittersAreDrawnPressedWhileDragged) {
  // What is tested: SplitView::draw() through record_tree() of a split
  // view of 200 × 50 with three panes, once at rest and once while the
  // second splitter is dragged; attached_to_window() of split views in a
  // parent with and without a view color.
  // Success criteria: Both splitters are drawn in their frames (6 wide,
  // the height of the view), none pressed at rest; while dragged, the
  // second one is pressed. A split view takes the view color of its
  // parent and keeps its own without one.
  // Why it matters: The splitter shows the user where to grab and that
  // the drag is on.
  //
  // Given
  const gfx::extension::Caps caps;
  const test::FixedTextSystem text;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::light(),
                                    .text = text,
                                    .scale = 1};
  RecordingSplitView split(layout::Orientation::horizontal, 0.0F);
  split.resize_to(200, 50);
  split.add_view(pane("a", 10), 1.0F);
  View* b = split.add_view(pane("b", 10), 1.0F)->view();
  split.add_view(pane("c", 10), 1.0F);
  split.layout(true);
  Window window({0, 0, 200, 100}, "colors");
  View* colored = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "colored"));
  colored->set_view_color(gfx::Color{0.25F, 0.5F, 0.75F, 1});
  View* clear = window.add_child(
      std::make_unique<View>(gfx::Rect{100, 0, 200, 100}, "clear"));
  clear->set_view_color(std::nullopt);

  // When
  View* adopting = colored->add_child(std::make_unique<layout::SplitView>());
  View* keeping = clear->add_child(std::make_unique<layout::SplitView>());
  (void)split.record_tree(environment);
  const std::vector<RecordingSplitView::Drawn> at_rest = split.drawn;
  split.drawn.clear();
  split.mouse_down({b->frame().x1 + 3, 25});
  split.mouse_moved({b->frame().x1 + 13, 25}, MouseTransit::inside, nullptr);
  split.invalidate();
  (void)split.record_tree(environment);
  const std::vector<RecordingSplitView::Drawn> dragged = split.drawn;
  split.mouse_up({b->frame().x1 + 13, 25});

  // Then
  ASSERT_EQ(at_rest.size(), 2U);
  EXPECT_EQ(at_rest[0].frame.width(), 6);
  EXPECT_EQ(at_rest[0].frame.height(), 50);
  EXPECT_EQ(at_rest[0].orientation, layout::Orientation::horizontal);
  EXPECT_FALSE(at_rest[0].pressed);
  EXPECT_FALSE(at_rest[1].pressed);
  ASSERT_EQ(dragged.size(), 2U);
  EXPECT_FALSE(dragged[0].pressed);
  EXPECT_TRUE(dragged[1].pressed);
  EXPECT_EQ(adopting->view_color(), colored->view_color());
  EXPECT_EQ(keeping->view_color(),
            look::Palette::light().get(look::ColorRole::panel_background));
}

}  // namespace
