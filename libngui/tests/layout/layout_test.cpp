/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/stack_layout.hpp"
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_context.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

constexpr layout::Alignment centered_alignment = {
    .horizontal = layout::HorizontalAlignment::center,
    .vertical = layout::VerticalAlignment::middle};
constexpr layout::Alignment left_top_alignment = {
    .horizontal = layout::HorizontalAlignment::left,
    .vertical = layout::VerticalAlignment::top};

// The stack layout a view got with set_layout().
StackLayout* stack_of(View& view) {
  return dynamic_cast<StackLayout*>(
      view.set_layout(std::make_unique<StackLayout>()));
}

// A layout item with base sizes 10, 100 and 50 that records its frame.
class BoxItem : public layout::AbstractLayoutItem {
 public:
  gfx::Size base_min_size() override { return {10, 10}; }

  gfx::Size base_max_size() override { return {100, 100}; }

  gfx::Size base_preferred_size() override { return {50, 50}; }

  bool is_visible() override { return true; }

  void set_visible(bool /*visible*/) override {}

  gfx::Rect frame() override { return frame_; }

  void set_frame(gfx::Rect frame) override { frame_ = frame; }

 private:
  gfx::Rect frame_ = {0, 0, 0, 0};
};

TEST(LayoutUtilsTest, RectanglesFollowHaikusFormulas) {
  // What is tested: compose_size(), compose_alignment(), align_in_frame(),
  // align_on_rect() and move_into_frame() on a frame of 100 × 50.
  // Success criteria: Unset parts come from the second argument. A
  // maximum of 40 × 20 is centered at (30, 15), right and bottom at
  // (60, 30), and uses the full width with use_full_width; a larger maximum
  // leaves the frame. align_on_rect() centers a wider rectangle around the
  // frame (-10 to 110). move_into_frame() moves a rectangle back inside,
  // left and top edges first.
  // Why it matters: Every layout places its items with these; they are
  // Haiku's formulas on half-open rectangles, where the width is the pixel
  // count.
  //
  // Given
  const gfx::Rect frame = {0, 0, 100, 50};

  // When / Then
  EXPECT_EQ(
      layout::LayoutUtils::compose_size({layout::size_unset, 30}, {10, 20}),
      (gfx::Size{10, 30}));
  EXPECT_EQ(layout::LayoutUtils::compose_alignment(
                {layout::HorizontalAlignment::unset,
                 layout::VerticalAlignment::bottom},
                left_top_alignment),
            (layout::Alignment{layout::HorizontalAlignment::left,
                               layout::VerticalAlignment::bottom}));
  EXPECT_EQ(
      layout::LayoutUtils::align_in_frame(frame, {40, 20}, centered_alignment),
      (gfx::Rect{30, 15, 70, 35}));
  EXPECT_EQ(
      layout::LayoutUtils::align_in_frame(frame, {40, 20},
                                          {layout::HorizontalAlignment::right,
                                           layout::VerticalAlignment::bottom}),
      (gfx::Rect{60, 30, 100, 50}));
  EXPECT_EQ(layout::LayoutUtils::align_in_frame(
                frame, {40, 20},
                {layout::HorizontalAlignment::use_full_width,
                 layout::VerticalAlignment::top}),
            (gfx::Rect{0, 0, 100, 20}));
  EXPECT_EQ(layout::LayoutUtils::align_in_frame(frame, {400, 200},
                                                centered_alignment),
            frame);
  EXPECT_EQ(
      layout::LayoutUtils::align_on_rect(frame, {120, 20}, centered_alignment),
      (gfx::Rect{-10, 15, 110, 35}));
  EXPECT_EQ(layout::LayoutUtils::move_into_frame({90, 40, 130, 60}, {100, 50}),
            (gfx::Rect{60, 30, 100, 50}));
  EXPECT_EQ(layout::LayoutUtils::move_into_frame({10, 10, 150, 20}, {100, 50}),
            (gfx::Rect{0, 10, 140, 20}));
}

TEST(LayoutItemTest, ExplicitSizesComposeWithBaseSizes) {
  // What is tested: A AbstractLayoutItem with base sizes 10 (min), 100
  // (max) and 50 (preferred), given an explicit minimum width, an
  // explicit preferred height, an explicit horizontal alignment, aligned
  // in a frame of 200 × 200, then given one explicit size for all.
  // Success criteria: The minimum is 20 × 10, the preferred size 50 × 60
  // (Haiku composed the explicit maximum there instead), the alignment
  // right and middle; the item is placed at (100, 50) with its maximum
  // 100 × 100; set_explicit_size() sets minimum, maximum and preferred.
  // Why it matters: Applications fix sizes of single views this way
  // (LayoutItem::SetExplicit…), and layouts read them on every pass.
  //
  // Given
  BoxItem item;

  // When
  item.set_explicit_min_size({20, layout::size_unset});
  item.set_explicit_preferred_size({layout::size_unset, 60});
  item.set_explicit_alignment({.horizontal = layout::HorizontalAlignment::right,
                               .vertical = layout::VerticalAlignment::unset});
  item.align_in_frame({0, 0, 200, 200});
  const gfx::Rect aligned = item.frame();
  const gfx::Size min = item.min_size();
  const gfx::Size preferred = item.preferred_size();
  item.set_explicit_size({30, 30});

  // Then
  EXPECT_EQ(min, (gfx::Size{20, 10}));
  EXPECT_EQ(preferred, (gfx::Size{50, 60}));
  EXPECT_EQ(item.alignment(),
            (layout::Alignment{layout::HorizontalAlignment::right,
                               layout::VerticalAlignment::middle}));
  EXPECT_EQ(aligned, (gfx::Rect{100, 50, 200, 150}));
  EXPECT_EQ(item.min_size(), (gfx::Size{30, 30}));
  EXPECT_EQ(item.max_size(), (gfx::Size{30, 30}));
  EXPECT_EQ(item.preferred_size(), (gfx::Size{30, 30}));
}

TEST(LayoutItemTest, SpaceItemsAreGlueAndStruts) {
  // What is tested: SpaceLayoutItem::create_glue(), create_horizontal_strut(10)
  // and an explicit maximum height for the strut.
  // Success criteria: Glue goes from 0 to unlimited; the strut is exactly
  // 10 wide (Haiku: 11 pixels, from its width 10 plus 1) and from 0 to
  // unlimited high; an explicit maximum changes only the set part.
  // Why it matters: Glue and struts push items apart in groups;
  // their sizes must be pixel counts like everything else.
  //
  // Given
  const auto glue = layout::SpaceLayoutItem::create_glue();
  const auto strut = layout::SpaceLayoutItem::create_horizontal_strut(10);

  // When
  strut->set_explicit_max_size({layout::size_unset, 20});

  // Then
  EXPECT_EQ(glue->min_size(), (gfx::Size{0, 0}));
  EXPECT_EQ(glue->max_size(),
            (gfx::Size{layout::size_unlimited, layout::size_unlimited}));
  EXPECT_EQ(strut->min_size(), (gfx::Size{10, 0}));
  EXPECT_EQ(strut->preferred_size(), (gfx::Size{10, 0}));
  EXPECT_EQ(strut->max_size(), (gfx::Size{10, 20}));
  EXPECT_EQ(strut->alignment(), centered_alignment);
}

TEST(LayoutTest, AddViewMakesTheViewAChildOfTheTarget) {
  // What is tested: A view with a layout: add_view() of a new view, of a
  // view that is no child, add_child() on the view, add_view() of that
  // child again, add_item() of glue at the end and of another at index 0,
  // of glue at -1 and past the end, add_view() of a new view at -1;
  // then set_layout() on a view that has two children already.
  // Success criteria: The new view becomes a child of the layout's owner
  // with an item at index 0; a view that is not a child is refused;
  // add_child() adds the child to the layout, and adding it again is
  // refused (API consistency finding 16); the hooks see the indexes 0,
  // 1, 2 and 0; an index out of range is refused, the view destroyed,
  // as by ListView (API consistency finding 47; Haiku appended); a new
  // layout gets an item for every existing child.
  // Why it matters: Views in a layout are children of its target view, as
  // in Haiku; ownership stays explicit: the layout owns the items, the
  // view its children.
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  StackLayout* stack = stack_of(owner);
  View outsider("outsider");
  View parent({0, 0, 100, 50}, "parent");
  (void)parent.add_child(std::make_unique<View>("c"));
  (void)parent.add_child(std::make_unique<View>("d"));

  // When
  View* a = stack->add_view(std::make_unique<View>("a"))->view();
  layout::LayoutItem* refused = stack->add_view(&outsider);
  View* b = owner.add_child(std::make_unique<View>("b"));
  layout::LayoutItem* twice = stack->add_view(b);
  (void)stack->add_item(layout::SpaceLayoutItem::create_glue());
  (void)stack->add_item(0, layout::SpaceLayoutItem::create_glue());
  layout::LayoutItem* before_first =
      stack->add_item(-1, layout::SpaceLayoutItem::create_glue());
  layout::LayoutItem* past_end = stack->add_item(
      stack->count_items() + 1, layout::SpaceLayoutItem::create_glue());
  layout::LayoutItem* view_before =
      stack->add_view(-1, std::make_unique<View>("e"));
  layout::Layout* replaced = parent.set_layout(std::make_unique<StackLayout>());

  // Then
  EXPECT_EQ(a->parent(), &owner);
  EXPECT_EQ(refused, nullptr);
  EXPECT_EQ(twice, nullptr);
  EXPECT_EQ(outsider.parent(), nullptr);
  EXPECT_EQ(stack->index_of_view(a), 1);
  EXPECT_EQ(stack->index_of_view(b), 2);
  EXPECT_EQ(before_first, nullptr);
  EXPECT_EQ(past_end, nullptr);
  EXPECT_EQ(view_before, nullptr);
  EXPECT_EQ(owner.find_view("e"), nullptr);
  EXPECT_EQ(stack->count_items(), 4);
  EXPECT_EQ(stack->events, (std::vector<std::string>{"added 0", "added 1",
                                                     "added 2", "added 0"}));
  EXPECT_EQ(stack->owner(), &owner);
  EXPECT_EQ(stack->target_view(), &owner);
  EXPECT_EQ(owner.get_layout(), stack);
  EXPECT_TRUE(owner.flags().has(ViewFlag::supports_layout));
  EXPECT_EQ(replaced->count_items(), 2);
}

TEST(LayoutTest, RemovingTheLastItemTakesTheViewAlong) {
  // What is tested: Removing the only item of a view from the layout,
  // adding that item back, remove_view(), and remove_child() of a view that
  // is in the layout.
  // Success criteria: The removed item holds the view, which is no
  // longer a child; added back, the view is a child again. remove_view()
  // gives the view back and leaves no item. remove_child() also removes
  // the child's item.
  // Why it matters: Haiku removes the view from its parent and leaves it
  // to whoever holds a pointer; NewGUI's ownership must keep it alive and
  // reachable without leaks.
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  StackLayout* stack = stack_of(owner);
  View* a = stack->add_view(std::make_unique<View>("a"))->view();

  // When
  std::unique_ptr<layout::LayoutItem> item =
      stack->remove_item(stack->item_at(0));
  const bool removed_from_owner = a->parent() == nullptr;
  View* in_item = item->view();
  (void)stack->add_item(std::move(item));
  const bool back_in_owner = a->parent() == &owner;
  std::unique_ptr<View> view = stack->remove_view(a);
  const std::int32_t items_after_remove_view = stack->count_items();
  View* b = owner.add_child(std::make_unique<View>("b"));
  const std::unique_ptr<View> removed_b = owner.remove_child(b);

  // Then
  EXPECT_TRUE(removed_from_owner);
  EXPECT_EQ(in_item, a);
  EXPECT_TRUE(back_in_owner);
  EXPECT_EQ(view.get(), a);
  EXPECT_EQ(view->parent(), nullptr);
  EXPECT_EQ(items_after_remove_view, 0);
  EXPECT_EQ(removed_b.get(), b);
  EXPECT_EQ(stack->count_items(), 0);
  EXPECT_EQ(owner.count_children(), 0);
  EXPECT_EQ(stack->events,
            (std::vector<std::string>{"added 0", "removed 0", "added 0",
                                      "removed 0", "added 0", "removed 0"}));
}

// A view that, when it is attached to a window, takes \a placeholder out of
// its parent and destroys it.
class ReplacesPlaceholderWhenAttached : public View {
 public:
  ReplacesPlaceholderWhenAttached() : View("late") {}

  void attached_to_window() override {
    if (placeholder != nullptr) {
      (void)std::exchange(placeholder, nullptr)->remove_self();
    }
  }

  View* placeholder = nullptr;
};

TEST(LayoutTest, AnAttachHookThatRemovesAnItemLeavesAPlaceForTheNewOne) {
  // What is tested: A layout of a view in a window that holds one view, a
  // placeholder; a view is added with add_view() that removes the
  // placeholder from the layout in attached_to_window().
  // Success criteria: The new view's item is returned and is the only
  // item of the layout; the new view is the only child of the owner.
  // Why it matters: add_view() makes the view a child of the target, which
  // runs its attach hooks, between checking the index and inserting the
  // item. With an item gone, the checked index lay past the end of the
  // list, and inserting there is undefined (a write outside the list).
  //
  // Given
  Window window({0, 0, 200, 100}, "attach");
  View* owner = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 200, 100}, "owner"));
  StackLayout* stack = stack_of(*owner);
  auto late = std::make_unique<ReplacesPlaceholderWhenAttached>();
  View* late_view = late.get();
  late->placeholder =
      stack->add_view(std::make_unique<View>("placeholder"))->view();

  // When
  layout::LayoutItem* item = stack->add_view(std::move(late));

  // Then
  ASSERT_NE(item, nullptr);
  EXPECT_EQ(item->view(), late_view);
  EXPECT_EQ(stack->count_items(), 1);
  EXPECT_EQ(stack->item_at(0), item);
  EXPECT_EQ(owner->count_children(), 1);
  EXPECT_EQ(late_view->parent(), owner);
}

TEST(LayoutTest, LayoutPlacesTheItemsOnlyWhenNeeded) {
  // What is tested: A view of 100 × 50 with a child of at most 40 × 20 and
  // glue, laid out twice, then after a new explicit alignment of the
  // child, then forced.
  // Success criteria: The first layout() runs do_layout() once: the child
  // is centered at (30, 15), the glue fills the view. A second layout()
  // does nothing; the new alignment invalidates the layout and the next
  // layout() moves the child to (0, 0). layout(true) lays out the views
  // again, but leaves a valid layout as it is: Haiku's BView::DoLayout()
  // passes force = false to the layout.
  // Why it matters: Layout runs before frames; it must happen when sizes
  // changed and not otherwise (Haiku's validity states).
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  StackLayout* stack = stack_of(owner);
  View* child = stack->add_view(std::make_unique<View>("child"))->view();
  layout::LayoutItem* glue =
      stack->add_item(layout::SpaceLayoutItem::create_glue());
  child->set_explicit_max_size({40, 20});

  // When
  owner.layout(false);
  const gfx::Rect centered = child->frame();
  const int after_first = stack->layouts;
  owner.layout(false);
  const int after_second = stack->layouts;
  child->set_explicit_alignment(left_top_alignment);
  const bool invalidated = !owner.is_layout_valid();
  owner.layout(false);
  const gfx::Rect left_top = child->frame();
  owner.layout(true);

  // Then
  EXPECT_EQ(centered, (gfx::Rect{30, 15, 70, 35}));
  EXPECT_EQ(glue->frame(), (gfx::Rect{0, 0, 100, 50}));
  EXPECT_EQ(after_first, 1);
  EXPECT_EQ(after_second, 1);
  EXPECT_TRUE(invalidated);
  EXPECT_EQ(left_top, (gfx::Rect{0, 0, 40, 20}));
  EXPECT_EQ(stack->layouts, 2);
  EXPECT_TRUE(owner.is_layout_valid());
}

TEST(LayoutTest, ViewSizesComeFromLayoutAndExplicitSizes) {
  // What is tested: The sizes of a view whose layout holds a child of
  // minimum 30 × 10, preferred 60 × 20 and one of minimum 20 × 40,
  // preferred 20 × 50; with an explicit minimum height of 100; with the
  // second child hidden; an explicit maximum set on the layout; and a
  // plain view of 70 × 30 without layout.
  // Success criteria: The minimum is 30 × 40 and the preferred size 60 ×
  // 50; the explicit height makes the minimum 30 × 100; hidden, the
  // second child does not count (preferred 60 × 20). The layout's
  // explicit maximum is the view's. The plain view's minimum and
  // preferred size are its size, its maximum unlimited, its alignment
  // centered.
  // Why it matters: Windows and parent layouts ask views for these sizes;
  // they combine the layout with the application's explicit values as in
  // Haiku.
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  StackLayout* stack = stack_of(owner);
  View* a = stack->add_view(std::make_unique<View>("a"))->view();
  View* b = stack->add_view(std::make_unique<View>("b"))->view();
  a->set_explicit_min_size({30, 10});
  a->set_explicit_preferred_size({60, 20});
  b->set_explicit_min_size({20, 40});
  b->set_explicit_preferred_size({20, 50});
  View plain({0, 0, 70, 30}, "plain");

  // When
  const gfx::Size min = owner.min_size();
  const gfx::Size preferred = owner.preferred_size();
  owner.set_explicit_min_size({layout::size_unset, 100});
  const gfx::Size explicit_min = owner.min_size();
  b->hide();
  stack->set_explicit_max_size({200, layout::size_unset});

  // Then
  EXPECT_EQ(min, (gfx::Size{30, 40}));
  EXPECT_EQ(preferred, (gfx::Size{60, 50}));
  EXPECT_EQ(explicit_min, (gfx::Size{30, 100}));
  EXPECT_EQ(owner.preferred_size(), (gfx::Size{60, 20}));
  EXPECT_EQ(owner.max_size(), (gfx::Size{200, layout::size_unlimited}));
  EXPECT_EQ(owner.explicit_max_size(), (gfx::Size{200, layout::size_unset}));
  EXPECT_EQ(owner.layout_alignment(),
            (layout::Alignment{layout::HorizontalAlignment::use_full_width,
                               layout::VerticalAlignment::use_full_height}));
  EXPECT_EQ(plain.min_size(), (gfx::Size{70, 30}));
  EXPECT_EQ(plain.preferred_size(), (gfx::Size{70, 30}));
  EXPECT_EQ(plain.max_size(),
            (gfx::Size{layout::size_unlimited, layout::size_unlimited}));
  EXPECT_EQ(plain.layout_alignment(), centered_alignment);
}

TEST(LayoutTest, ExplicitSizesSetBeforeTheOwnerGoToIt) {
  // What is tested: A layout without owner given an explicit maximum of
  //   200 × unset, a minimum of 10 × 20, a preferred size of 80 × 40 and a
  //   left alignment, then set as the layout of a view whose own explicit
  //   minimum is 50 × unset; then the layout taken back by a second
  //   set_layout().
  // Success criteria: The view's explicit maximum is 200 × unset, its
  //   preferred size 80 × 40, its alignment left; its own minimum width
  //   wins over the layout's (50 × 20). The layout reports the same. The
  //   view keeps them when its layout goes.
  // Why it matters: The usual order of building is to configure a layout,
  //   then give it to its view; set_layout() dropped every value set
  //   before (API consistency analysis of 2026-12-16, finding 5).
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  owner.set_explicit_min_size({50, layout::size_unset});
  auto stack = std::make_unique<StackLayout>();
  stack->set_explicit_max_size({200, layout::size_unset});
  stack->set_explicit_min_size({10, 20});
  stack->set_explicit_preferred_size({80, 40});
  stack->set_explicit_alignment(
      {.horizontal = layout::HorizontalAlignment::left,
       .vertical = layout::VerticalAlignment::unset});

  // When
  layout::Layout* set = owner.set_layout(std::move(stack));
  const gfx::Size layout_max = set->max_size();
  (void)owner.set_layout(std::make_unique<StackLayout>());

  // Then
  EXPECT_EQ(owner.explicit_max_size(), (gfx::Size{200, layout::size_unset}));
  EXPECT_EQ(owner.explicit_min_size(), (gfx::Size{50, 20}));
  EXPECT_EQ(owner.explicit_preferred_size(), (gfx::Size{80, 40}));
  EXPECT_EQ(owner.explicit_alignment().horizontal,
            layout::HorizontalAlignment::left);
  EXPECT_EQ(layout_max, (gfx::Size{200, layout::size_unlimited}));
}

TEST(LayoutTest, InvalidationReachesTheEnclosingLayouts) {
  // What is tested: A view "outer" whose layout holds "inner", whose own
  // layout holds "leaf"; all laid out; then a new explicit size of leaf;
  // with invalidation disabled on outer; and leaf hidden.
  // Success criteria: After layout() all are valid. The new size makes
  // inner's and outer's layouts invalid and calls their hooks; the next
  // layout() lays out inner again. With invalidation disabled outer stays
  // valid while inner does not. Hiding leaf invalidates inner's layout.
  // Why it matters: A changed label or font deep in a window must reach
  // the window, which then lays out before its next frame.
  //
  // Given
  View outer({0, 0, 200, 100}, "outer");
  StackLayout* outer_stack = stack_of(outer);
  View* inner = outer_stack->add_view(std::make_unique<View>("inner"))->view();
  StackLayout* inner_stack = stack_of(*inner);
  View* leaf = inner_stack->add_view(std::make_unique<View>("leaf"))->view();
  outer.layout(false);
  const bool all_valid = outer.is_layout_valid() && inner->is_layout_valid() &&
                         leaf->is_layout_valid();
  const int inner_invalidations = inner_stack->invalidations;
  const int outer_invalidations = outer_stack->invalidations;
  const int inner_layouts = inner_stack->layouts;

  // When
  leaf->set_explicit_min_size({10, 10});
  const bool inner_invalid = !inner->is_layout_valid();
  const bool outer_invalid = !outer.is_layout_valid();
  outer.layout(false);
  const int inner_layouts_after = inner_stack->layouts;
  outer.disable_layout_invalidation();
  leaf->set_explicit_min_size({20, 20});
  const bool outer_still_valid = outer.is_layout_valid();
  const bool inner_invalid_again = !inner->is_layout_valid();
  outer.enable_layout_invalidation();
  outer.layout(true);
  leaf->hide();

  // Then
  EXPECT_TRUE(all_valid);
  EXPECT_EQ(inner->frame(), (gfx::Rect{0, 0, 200, 100}));
  EXPECT_EQ(leaf->frame(), (gfx::Rect{0, 0, 200, 100}));
  EXPECT_TRUE(inner_invalid);
  EXPECT_TRUE(outer_invalid);
  EXPECT_GT(inner_stack->invalidations, inner_invalidations);
  EXPECT_GT(outer_stack->invalidations, outer_invalidations);
  EXPECT_EQ(inner_layouts_after, inner_layouts + 1);
  EXPECT_TRUE(outer_still_valid);
  EXPECT_TRUE(inner_invalid_again);
  EXPECT_FALSE(inner->is_layout_valid());
  EXPECT_FALSE(outer.is_layout_valid());
}

TEST(LayoutTest, NestedLayoutsShareTheTarget) {
  // What is tested: A layout without owner nested in a view's layout,
  // given a view, an explicit maximum of 50 × 20 and a left-top
  // alignment; laid out; then removed again.
  // Success criteria: The nested layout's target is the owner of the
  // outer one, so its view becomes the owner's child. Laid out, the
  // nested layout gets the frame (0, 0, 50, 20) and places its view in
  // it, once. Removed, it has no target and no items; its view stays a
  // child of the owner, as in Haiku.
  // Why it matters: Builders nest groups in groups; the views of
  // all of them are children of one view.
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  StackLayout* stack = stack_of(owner);
  auto* nested = dynamic_cast<StackLayout*>(
      stack->add_item(std::make_unique<StackLayout>()));

  // When
  View* view = nested->add_view(std::make_unique<View>("view"))->view();
  nested->set_explicit_max_size({50, 20});
  nested->set_explicit_alignment(left_top_alignment);
  owner.layout(false);
  const gfx::Rect nested_frame = nested->frame();
  const int nested_layouts = nested->layouts;
  const std::unique_ptr<layout::LayoutItem> removed =
      stack->remove_item(nested);

  // Then
  EXPECT_EQ(view->parent(), &owner);
  EXPECT_EQ(nested->owner(), nullptr);
  EXPECT_EQ(nested_frame, (gfx::Rect{0, 0, 50, 20}));
  EXPECT_EQ(view->frame(), (gfx::Rect{0, 0, 50, 20}));
  EXPECT_EQ(nested_layouts, 1);
  EXPECT_EQ(removed.get(), nested);
  EXPECT_EQ(nested->target_view(), nullptr);
  EXPECT_EQ(nested->count_items(), 0);
  EXPECT_EQ(view->parent(), &owner);
}

// A view with frame events that takes the item \a victim out of \a layout
// and destroys it when its size first changes.
class RemovesItemOnResize : public View {
 public:
  RemovesItemOnResize() : View("remover", ViewFlag::frame_events) {}

  void frame_resized(float /*width*/, float /*height*/) override {
    if (layout != nullptr && victim != nullptr) {
      (void)layout->remove_item(std::exchange(victim, nullptr));
    }
  }

  layout::Layout* layout = nullptr;
  layout::LayoutItem* victim = nullptr;
};

TEST(LayoutTest, ANestedLayoutRemovedByAFrameHookIsNotLaidOut) {
  // What is tested: A view of 100 × 50 whose layout holds two nested
  // layouts without owner, each with a view. The view of the first one,
  // when the layout pass first resizes it, removes the second nested
  // layout from the outer layout and destroys it.
  // Success criteria: The outer layout has one item left and is laid out
  // anew for it, twice in all; the first nested layout is laid out once
  // and its view fills the owner; the view of the destroyed layout stays
  // a child of the owner.
  // Why it matters: The pass goes through the nested layouts in a copy of
  // their list, which guards against the list changing, not against a
  // layout in it being destroyed; the pass then read the state of the
  // destroyed layout (a use after free).
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  StackLayout* stack = stack_of(owner);
  auto* first = dynamic_cast<StackLayout*>(
      stack->add_item(std::make_unique<StackLayout>()));
  auto* second = dynamic_cast<StackLayout*>(
      stack->add_item(std::make_unique<StackLayout>()));
  auto* remover = dynamic_cast<RemovesItemOnResize*>(
      first->add_view(std::make_unique<RemovesItemOnResize>())->view());
  View* orphan = second->add_view(std::make_unique<View>("orphan"))->view();
  remover->layout = stack;
  remover->victim = second;

  // When
  owner.layout(false);

  // Then
  EXPECT_EQ(stack->count_items(), 1);
  EXPECT_EQ(stack->item_at(0), first);
  EXPECT_EQ(stack->layouts, 2);
  EXPECT_EQ(first->layouts, 1);
  EXPECT_EQ(remover->frame(), (gfx::Rect{0, 0, 100, 50}));
  EXPECT_EQ(orphan->parent(), &owner);
}

TEST(LayoutTest, EveryKindOfItemInvalidatesWhenItChanges) {
  // What is tested: A view's stack layout holding a plain AbstractLayoutItem,
  // a glue item and a nested layout without owner; after a layout pass
  // each gets a new explicit size, then the same one again; the glue is
  // hidden, then hidden again; the nested layout gets a new alignment.
  // Success criteria: Each new value and hiding the glue make the owner's
  // layout invalid and count as one invalidation of the stack; the same
  // value again does neither.
  // Why it matters: Whether a set_explicit_*() call took effect depended on
  // the class of the item, and a hidden space only showed after another
  // change (API consistency findings 13 and 14).
  //
  // Given
  View owner({0, 0, 200, 100}, "owner");
  StackLayout* stack = stack_of(owner);
  layout::LayoutItem* box = stack->add_item(std::make_unique<BoxItem>());
  layout::LayoutItem* glue =
      stack->add_item(layout::SpaceLayoutItem::create_glue());
  layout::LayoutItem* nested = stack->add_item(std::make_unique<StackLayout>());
  const auto changes = [&](layout::LayoutItem* item, auto change) {
    owner.layout(false);
    const int before = stack->invalidations;
    change(item);
    const bool invalid = !owner.is_layout_valid();
    owner.layout(false);
    change(item);
    return std::pair{stack->invalidations - before,
                     invalid && owner.is_layout_valid()};
  };
  const auto min_40 = [](layout::LayoutItem* item) {
    item->set_explicit_min_size({40, 40});
  };

  // When
  const auto box_changes = changes(box, min_40);
  const auto glue_changes = changes(glue, min_40);
  const auto nested_changes = changes(nested, min_40);
  const auto hidden_changes =
      changes(glue, [](layout::LayoutItem* item) { item->set_visible(false); });
  const auto aligned_changes = changes(nested, [](layout::LayoutItem* item) {
    item->set_explicit_alignment(left_top_alignment);
  });

  // Then
  EXPECT_EQ(box_changes, (std::pair{1, true}));
  EXPECT_EQ(glue_changes, (std::pair{1, true}));
  EXPECT_EQ(nested_changes, (std::pair{1, true}));
  EXPECT_EQ(hidden_changes, (std::pair{1, true}));
  EXPECT_EQ(aligned_changes, (std::pair{1, true}));
}

TEST(LayoutTest, OnlyANewValueInvalidatesTheLayout) {
  // What is tested: Laid out, a view with a group layout and one with a grid
  //   layout: the insets, a column's weight, minimum and maximum width and
  //   a row's weight set to what they are, then to new values; a child's
  //   explicit sizes and alignment the same.
  // Success criteria: The same value keeps the layout valid; a new one
  //   makes it invalid.
  // Why it matters: Spacing and orientation laid out anew only for a
  //   change, the insets, the grid's columns and rows and a view's explicit
  //   values for every call, so an application setting them in each pass
  //   laid out for ever (ADR-140, API consistency finding 54).
  //
  // Given
  View grouped({0, 0, 200, 100}, "grouped");
  auto* group = dynamic_cast<layout::GroupLayout*>(grouped.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::vertical)));
  View* child = grouped.add_child(std::make_unique<View>("child"));
  View gridded({0, 0, 200, 100}, "gridded");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      gridded.set_layout(std::make_unique<layout::GridLayout>()));
  group->set_insets(5);
  grid->set_insets(4);
  grid->set_column_weight(0, 2);
  grid->set_min_column_width(0, 10);
  grid->set_max_column_width(0, 90);
  grid->set_row_weight(0, 3);
  child->set_explicit_size({40, 20});
  child->set_explicit_alignment(left_top_alignment);
  // whether the layout is still valid after \a change
  const auto valid_after = [](View& view, const auto& change) {
    view.layout(false);
    change();
    return view.is_layout_valid();
  };

  // When
  const bool same_insets =
      valid_after(grouped, [&] { group->set_insets(5, 5, 5, 5); });
  const bool same_child = valid_after(grouped, [&] {
    child->set_explicit_min_size({40, 20});
    child->set_explicit_max_size({40, 20});
    child->set_explicit_preferred_size({40, 20});
    child->set_explicit_size({40, 20});
    child->set_explicit_alignment(left_top_alignment);
  });
  const bool same_grid = valid_after(gridded, [&] {
    grid->set_insets(4);
    grid->set_column_weight(0, 2);
    grid->set_min_column_width(0, 10);
    grid->set_max_column_width(0, 90);
    grid->set_row_weight(0, 3);
  });
  const bool new_insets = valid_after(grouped, [&] { group->set_insets(6); });
  const bool new_child =
      valid_after(grouped, [&] { child->set_explicit_min_size({41, 20}); });
  const bool new_weight =
      valid_after(gridded, [&] { grid->set_row_weight(0, 4); });

  // Then
  EXPECT_TRUE(same_insets);
  EXPECT_TRUE(same_child);
  EXPECT_TRUE(same_grid);
  EXPECT_FALSE(new_insets);
  EXPECT_FALSE(new_child);
  EXPECT_FALSE(new_weight);
}

TEST(LayoutTest, AViewWithALayoutResizesToTheLayoutsPreferredSize) {
  // What is tested: A view of 200 × 100 with a group layout (no insets)
  //   around a child of the explicit minimum 10 × 5 and preferred size 40 ×
  //   20: resize_to_preferred();
  //   then the view's explicit maximum 30 × 10 and resize_to_preferred()
  //   again.
  // Success criteria: The view takes the layout's preferred size, 40 × 20,
  //   then the maximum, 30 × 10.
  // Why it matters: resize_to_preferred() took get_preferred_size(), the
  //   current size by default, so a view with a layout kept its size;
  //   Window::resize_to_preferred() used the layout (API consistency
  //   finding 65).
  //
  // Given
  View owner({0, 0, 200, 100}, "owner");
  auto* group = dynamic_cast<layout::GroupLayout*>(owner.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::vertical)));
  group->set_insets(0);
  View* child = owner.add_child(std::make_unique<View>("child"));
  child->set_explicit_min_size({10, 5});
  child->set_explicit_preferred_size({40, 20});

  // When
  owner.resize_to_preferred();
  const gfx::Size preferred = owner.frame().size();
  owner.set_explicit_max_size({30, 10});
  owner.resize_to_preferred();
  const gfx::Size limited = owner.frame().size();

  // Then
  EXPECT_EQ(preferred, (gfx::Size{40, 20}));
  EXPECT_EQ(limited, (gfx::Size{30, 10}));
}

// Records the addresses of the contexts it is told about (addresses only:
// the contexts are gone when they are compared).
class ContextListener : public layout::LayoutContextListener {
 public:
  void layout_context_left(layout::LayoutContext* context) override {
    left.push_back(std::bit_cast<std::uintptr_t>(context));
  }

  std::vector<std::uintptr_t> left;
};

TEST(LayoutTest, ContextsTellTheirListeners) {
  // What is tested: Two listeners added to a layout context, one removed
  // again, and the context destroyed; layout_context() of a view during and
  // outside its layout.
  // Success criteria: Only the remaining listener learns that the
  // context is left, once; a view has no context outside a layout pass.
  // Why it matters: Grid layouts keep computed data for one pass and drop
  // it when the context ends (TwoDimensionalLayout).
  //
  // Given
  ContextListener kept;
  ContextListener removed;
  std::uintptr_t address = 0;
  const View view({0, 0, 10, 10}, "view");

  // When
  {
    layout::LayoutContext context;
    address = std::bit_cast<std::uintptr_t>(&context);
    context.add_listener(&kept);
    context.add_listener(&removed);
    context.add_listener(nullptr);
    context.remove_listener(&removed);
  }

  // Then
  EXPECT_EQ(kept.left, (std::vector<std::uintptr_t>{address}));
  EXPECT_TRUE(removed.left.empty());
  EXPECT_EQ(view.layout_context(), nullptr);
}

}  // namespace
