/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/card_view.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/view.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace {

using namespace ngui;

constexpr layout::Alignment left_top = {
    .horizontal = layout::HorizontalAlignment::left,
    .vertical = layout::VerticalAlignment::top};

// A layout that only places its items over its whole area and keeps
// Layout's own hooks; it refuses new items while \a refuse is set.
class BareLayout : public layout::AbstractLayout {
 public:
  bool refuse = false;

 protected:
  void do_layout() override {
    for (std::int32_t i = 0; i < count_items(); i++) {
      item_at(i)->align_in_frame(layout_area());
    }
  }

  bool item_added(layout::LayoutItem* item, std::int32_t at_index) override {
    return !refuse && Layout::item_added(item, at_index);
  }
};

// A layout built on Layout alone: fixed sizes, no frame of its own.
class MinimalLayout : public layout::Layout {
 public:
  gfx::Size min_size() override { return {1, 1}; }
  gfx::Size max_size() override { return {1, 1}; }
  gfx::Size preferred_size() override { return {1, 1}; }
  layout::Alignment alignment() override { return left_top; }
  void set_explicit_min_size(gfx::Size /*size*/) override {}
  void set_explicit_max_size(gfx::Size /*size*/) override {}
  void set_explicit_preferred_size(gfx::Size /*size*/) override {}
  void set_explicit_alignment(layout::Alignment /*alignment*/) override {}
  bool is_visible() override { return true; }
  void set_visible(bool /*visible*/) override {}
  gfx::Rect frame() override { return {0, 0, 1, 1}; }
  void set_frame(gfx::Rect /*frame*/) override {}

 protected:
  void do_layout() override { layouts++; }

 public:
  int layouts = 0;
};

// An item whose height depends on its width, at most 40 wide: it needs
// 2000 / width pixels; it may report a view of its own.
class WrapItem : public layout::AbstractLayoutItem {
 public:
  gfx::Size base_min_size() override { return {20, 0}; }
  gfx::Size base_max_size() override { return {40, layout::size_unlimited}; }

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

  bool is_visible() override { return true; }
  void set_visible(bool /*visible*/) override {}
  gfx::Rect frame() override { return area; }
  void set_frame(gfx::Rect new_frame) override { area = new_frame; }
  View* view() override { return target; }

  gfx::Rect area = {0, 0, 0, 0};
  View* target = nullptr;
};

TEST(AbstractLayoutTest, OwnedLayoutsActOnTheirViewNestedOnesOnThemselves) {
  // What is tested: AbstractLayout's explicit sizes, alignment, frame and
  // visibility of a layout owned by a view of 200 × 100 and of a group
  // nested in it; a layout built on AbstractLayout alone.
  // Success criteria: For the owned layout the explicit sizes and the
  // alignment are the view's, its frame is the view's frame,
  // set_frame() moves and resizes the view, set_visible() hides and
  // shows it. The nested layout keeps its own explicit sizes, composed
  // with its base sizes, and its own frame (set_frame() of a new frame
  // lays it out). A layout without base sizes of its own is 0 × 0 at
  // least and prefers 0 × 0. A layout that was never laid out has an empty
  // frame (API consistency analysis 2026-12-16T15-02-14, finding 67: it was a 1
  // × 1 rectangle).
  // Why it matters: Haiku's layouts store their explicit data in their
  // view when they have one, so that the view and the layout agree; a
  // nested layout has nowhere else to keep it.
  //
  // Given
  View owner({0, 0, 200, 100}, "owner");
  auto* outer = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 0.0F)));
  auto* nested = dynamic_cast<layout::GroupLayout*>(
      outer->add_item(std::make_unique<layout::GroupLayout>(
          layout::Orientation::vertical, 0.0F)));
  View bare_owner({0, 0, 10, 10}, "bare");
  auto* bare = dynamic_cast<BareLayout*>(
      bare_owner.set_layout(std::make_unique<BareLayout>()));
  layout::GroupLayout loose(layout::Orientation::vertical, 0.0F);

  // When
  const gfx::Rect never_laid_out = loose.frame();
  outer->set_explicit_min_size({120, 70});
  outer->set_explicit_preferred_size({150, 80});
  outer->set_explicit_alignment(left_top);
  outer->set_frame({10, 20, 110, 70});
  const gfx::Rect moved = owner.frame();
  outer->set_frame({10, 20, 110, 70});
  const bool visible_before = outer->is_visible();
  outer->set_visible(false);
  const bool hidden = owner.is_hidden();
  const bool visible_hidden = outer->is_visible();
  outer->set_visible(false);
  outer->set_visible(true);
  nested->set_explicit_min_size({50, 40});
  nested->set_explicit_max_size({90, 60});
  nested->set_explicit_preferred_size({70, 50});
  nested->set_explicit_alignment(left_top);
  nested->set_frame({5, 5, 55, 45});

  // Then
  EXPECT_EQ(owner.explicit_min_size(), (gfx::Size{120, 70}));
  EXPECT_EQ(owner.explicit_preferred_size(), (gfx::Size{150, 80}));
  EXPECT_EQ(owner.explicit_alignment().horizontal,
            layout::HorizontalAlignment::left);
  EXPECT_EQ(moved, (gfx::Rect{10, 20, 110, 70}));
  EXPECT_EQ(outer->frame(), (gfx::Rect{10, 20, 110, 70}));
  EXPECT_TRUE(visible_before);
  EXPECT_TRUE(hidden);
  EXPECT_FALSE(visible_hidden);
  EXPECT_FALSE(owner.is_hidden());
  EXPECT_TRUE(outer->is_visible());
  EXPECT_EQ(nested->min_size(), (gfx::Size{50, 40}));
  EXPECT_EQ(nested->max_size(), (gfx::Size{90, 60}));
  EXPECT_EQ(nested->preferred_size(), (gfx::Size{70, 50}));
  EXPECT_EQ(nested->alignment().vertical, layout::VerticalAlignment::top);
  EXPECT_EQ(nested->frame(), (gfx::Rect{5, 5, 55, 45}));
  EXPECT_EQ(owner.explicit_min_size(), (gfx::Size{120, 70}));
  EXPECT_EQ(bare->min_size(), (gfx::Size{0, 0}));
  EXPECT_EQ(bare->preferred_size(), (gfx::Size{0, 0}));
  EXPECT_TRUE(never_laid_out.is_empty());
}

TEST(AbstractLayoutTest, HidingANestedLayoutHidesWhatItHolds) {
  // What is tested: A nested column in a row of a view; the column holds
  // a view, glue and a further nested row with a view. The column hidden
  // with set_visible(false), a view added to the inner row while hidden,
  // then shown again; set_visible() with the current value.
  // Success criteria: Hidden, the column is not visible, its views (also
  // the one in the inner row and the one added later) are hidden; shown,
  // all of them are shown again. Setting the same visibility twice
  // changes nothing.
  // Why it matters: Hiding a group of a dialog (an "advanced" section)
  // hides everything in it, also what is added while it is hidden.
  //
  // Given
  View owner({0, 0, 200, 100}, "owner");
  auto* row = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 0.0F)));
  auto* column = dynamic_cast<layout::GroupLayout*>(
      row->add_item(std::make_unique<layout::GroupLayout>(
          layout::Orientation::vertical, 0.0F)));
  View* first = column->add_view(std::make_unique<View>("first"))->view();
  (void)column->add_item(layout::SpaceLayoutItem::create_glue());
  auto* inner = dynamic_cast<layout::GroupLayout*>(
      column->add_item(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 0.0F)));
  View* deep = inner->add_view(std::make_unique<View>("deep"))->view();

  // When
  column->set_visible(false);
  column->set_visible(false);
  const bool column_visible = column->is_visible();
  const bool first_hidden = first->is_hidden();
  const bool deep_hidden = deep->is_hidden();
  View* late = inner->add_view(std::make_unique<View>("late"))->view();
  const bool late_hidden = late->is_hidden();
  column->set_visible(true);

  // Then
  EXPECT_FALSE(column_visible);
  EXPECT_TRUE(first_hidden);
  EXPECT_TRUE(deep_hidden);
  EXPECT_TRUE(late_hidden);
  EXPECT_TRUE(column->is_visible());
  EXPECT_FALSE(first->is_hidden());
  EXPECT_FALSE(deep->is_hidden());
  EXPECT_FALSE(late->is_hidden());
}

TEST(LayoutTest, BadArgumentsAreRefusedAndHooksDefaultToNothing) {
  // What is tested: Layout::add_view() of nullptr (as unique_ptr and as
  // pointer, with and without index), add_item() of nullptr,
  // remove_view() of nullptr, remove_item() of a foreign item and of an
  // invalid index, index_of_view() of nullptr and of a view of another
  // layout; a layout whose item_added() refuses; a layout built on Layout
  // alone set on a view and replaced; a layout destroyed with items.
  // Success criteria: All bad arguments give nullptr, -1 or nothing and
  // change nothing. A refused view is destroyed with its item, not made a
  // child; a refused existing child stays a child. Layout's own hooks
  // accept items and do nothing else. A layout destroyed with its items
  // leaves their views to the target.
  // Why it matters: Mistakes in application code must not corrupt the
  // view tree.
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  auto* bare = dynamic_cast<BareLayout*>(
      owner.set_layout(std::make_unique<BareLayout>()));
  View* child = bare->add_view(std::make_unique<View>("child"))->view();
  View other_owner({0, 0, 100, 50}, "other");
  auto* other = dynamic_cast<BareLayout*>(
      other_owner.set_layout(std::make_unique<BareLayout>()));
  View* foreign = other->add_view(std::make_unique<View>("foreign"))->view();
  layout::SpaceLayoutItem loose(gfx::Size{0, 0}, gfx::Size{0, 0},
                                gfx::Size{0, 0}, left_top);
  View minimal_owner({0, 0, 10, 10}, "minimal");
  auto* minimal = dynamic_cast<MinimalLayout*>(
      minimal_owner.set_layout(std::make_unique<MinimalLayout>()));
  View* minimal_child =
      minimal->add_view(std::make_unique<View>("minimal child"))->view();

  // When
  layout::LayoutItem* null_view = bare->add_view(std::unique_ptr<View>());
  layout::LayoutItem* null_index_view =
      bare->add_view(0, std::unique_ptr<View>());
  layout::LayoutItem* null_pointer =
      bare->add_view(static_cast<View*>(nullptr));
  layout::LayoutItem* null_item =
      bare->add_item(std::unique_ptr<layout::LayoutItem>());
  const std::unique_ptr<View> no_view = bare->remove_view(nullptr);
  const std::unique_ptr<layout::LayoutItem> no_item = bare->remove_item(&loose);
  const std::unique_ptr<layout::LayoutItem> no_index = bare->remove_item(7);
  const std::int32_t null_index = bare->index_of_view(nullptr);
  const std::int32_t foreign_index = bare->index_of_view(foreign);
  bare->refuse = true;
  layout::LayoutItem* refused = bare->add_view(std::make_unique<View>("new"));
  std::unique_ptr<View> taken = bare->remove_view(child);
  View* returned = owner.add_child(std::move(taken));
  bare->refuse = false;
  minimal->layout_items(true);
  (void)minimal_owner.set_layout(std::make_unique<MinimalLayout>());

  // Then
  EXPECT_EQ(null_view, nullptr);
  EXPECT_EQ(null_index_view, nullptr);
  EXPECT_EQ(null_pointer, nullptr);
  EXPECT_EQ(null_item, nullptr);
  EXPECT_EQ(no_view, nullptr);
  EXPECT_EQ(no_item, nullptr);
  EXPECT_EQ(no_index, nullptr);
  EXPECT_EQ(null_index, -1);
  EXPECT_EQ(foreign_index, -1);
  EXPECT_EQ(refused, nullptr);
  EXPECT_EQ(owner.find_view("new"), nullptr);
  EXPECT_EQ(returned->parent(), &owner);
  EXPECT_EQ(bare->count_items(), 0);
  EXPECT_EQ(minimal_child->parent(), &minimal_owner);
}

// A view that lays out \a nested from its frame hook, while the layout of
// its own parent is under way.
class LaysOutOnResize : public View {
 public:
  LaysOutOnResize() : View("hook", ViewFlag::frame_events) {}

  void frame_resized(float /*width*/, float /*height*/) override {
    if (nested != nullptr) {
      nested->layout_items(true);
      nested = nullptr;
    }
  }

  layout::Layout* nested = nullptr;
};

TEST(LayoutTest, InvalidationAndLayoutCanBeHeldBack) {
  // What is tested: Layout::disable_layout_invalidation() (twice, then
  // enabled three times), View::disable_layout_invalidation() on the
  // target, is_valid(), invalidate_layout(true) through the items,
  // layout_items() of a nested layout from a frame hook during the
  // layout of its parent, of an owned layout (its view lays out) and of
  // a nested layout on its own, and relayout().
  // Success criteria: Asked from a frame hook during the outer layout, the
  // nested layout waits for the outer one, which places it (100 .. 200 of
  // 200). While disabled, an invalidation leaves the layout valid;
  // enabling more often than disabling does no harm. An owned layout laid
  // out directly places its items through its view (the column at 150 ..
  // 300 of 300); a nested layout places its own items again. After the
  // relayouts the layout is valid.
  // Why it matters: Batch changes to a layout hold invalidation back;
  // layouts are laid out from many places, and must not run twice in
  // one pass.
  //
  // Given
  View owner({0, 0, 200, 100}, "owner");
  auto* row = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 0.0F)));
  auto* hook = dynamic_cast<LaysOutOnResize*>(
      row->add_view(std::make_unique<LaysOutOnResize>())->view());
  auto* column = dynamic_cast<layout::GroupLayout*>(
      row->add_item(std::make_unique<layout::GroupLayout>(
          layout::Orientation::vertical, 0.0F)));
  View* in_column =
      column->add_view(std::make_unique<View>("in column"))->view();
  hook->nested = column;

  // When
  owner.layout(true);
  const gfx::Rect first_frame = in_column->frame();
  row->disable_layout_invalidation();
  row->disable_layout_invalidation();
  row->invalidate_layout();
  const bool valid_while_disabled = row->is_valid();
  row->enable_layout_invalidation();
  row->enable_layout_invalidation();
  row->enable_layout_invalidation();
  owner.disable_layout_invalidation();
  row->invalidate_layout();
  const bool valid_while_view_disabled = row->is_valid();
  owner.enable_layout_invalidation();
  row->invalidate_layout(true);
  const bool valid_after = row->is_valid();
  owner.resize_to(300, 100);
  row->layout_items(true);
  const gfx::Rect column_frame = in_column->frame();
  in_column->move_to({0, 0});
  column->layout_items(true);
  const gfx::Rect again = in_column->frame();
  column->layout_items(false);
  column->relayout(true);
  row->relayout(false);

  // Then
  EXPECT_TRUE(valid_while_disabled);
  EXPECT_TRUE(valid_while_view_disabled);
  EXPECT_FALSE(valid_after);
  EXPECT_EQ(column_frame, (gfx::Rect{150, 0, 300, 100}));
  EXPECT_EQ(again, column_frame);
  EXPECT_EQ(hook->nested, nullptr);
  EXPECT_EQ(first_frame, (gfx::Rect{100, 0, 200, 100}));
  EXPECT_TRUE(row->is_valid());
}

TEST(LayoutItemTest, ItemsHandOverViewsAndAlignWrappedText) {
  // What is tested: LayoutItem::take_view() of nullptr, of another view
  // than the item's, of the item's own view, and of another view by an
  // item that holds its view already; remove_self() of an item in no
  // layout; layout_data(); the default get_height_for_width() and
  // relayout() of
  // an item without view; relayout() of an item with a view;
  // align_in_frame() of an item whose height depends on its width and
  // that is at most 40 wide, left and centered, in a frame of 100 × 10.
  // Success criteria: take_view() gives every refused view back; a taken
  // view is kept. remove_self() gives nullptr. The layout data is kept.
  // The default height for width leaves the values alone. Aligned left
  // the item
  // is (0, 0, 40, 50): 40 wide and as high as 2000 / 40; centered it
  // starts at 30.
  // Why it matters: Items that take a view along keep it alive until a
  // layout adopts it; wrapped text must get its height for the width it
  // is given.
  //
  // Given
  WrapItem wrap;
  auto own = std::make_unique<View>("own");
  View* own_raw = own.get();
  wrap.target = own_raw;
  layout::SpaceLayoutItem glue(gfx::Size{0, 0}, gfx::Size{0, 0},
                               gfx::Size{0, 0}, left_top);
  int data = 7;
  float min = -1;
  float max = -1;
  float preferred = -1;

  // When
  const std::unique_ptr<View> null_back = wrap.take_view(nullptr);
  std::unique_ptr<View> other_back =
      wrap.take_view(std::make_unique<View>("other"));
  const std::unique_ptr<View> taken = wrap.take_view(std::move(own));
  const std::unique_ptr<View> twice =
      wrap.take_view(std::make_unique<View>("y"));
  const std::unique_ptr<layout::LayoutItem> self = glue.remove_self();
  glue.set_layout_data(&data);
  glue.get_height_for_width(10, &min, &max, &preferred);
  glue.relayout(true);
  wrap.relayout(false);
  wrap.relayout(true);
  wrap.set_explicit_alignment(left_top);
  wrap.align_in_frame({0, 0, 100, 10});
  const gfx::Rect left = wrap.area;
  wrap.set_explicit_alignment(
      {.horizontal = layout::HorizontalAlignment::center,
       .vertical = layout::VerticalAlignment::top});
  wrap.align_in_frame({0, 0, 100, 10});

  // Then
  EXPECT_EQ(null_back, nullptr);
  ASSERT_NE(other_back, nullptr);
  EXPECT_EQ(other_back->name(), "other");
  EXPECT_EQ(taken, nullptr);
  ASSERT_NE(twice, nullptr);
  EXPECT_EQ(self, nullptr);
  EXPECT_EQ(glue.layout_data(), &data);
  EXPECT_EQ(min, -1);
  EXPECT_EQ(max, -1);
  EXPECT_EQ(preferred, -1);
  EXPECT_EQ(left, (gfx::Rect{0, 0, 40, 50}));
  EXPECT_EQ(wrap.area, (gfx::Rect{30, 0, 70, 50}));
}

TEST(LayoutItemTest, ViewItemsAndSpaceItemsTakeExplicitSizes) {
  // What is tested: The item of a view in a layout: its explicit sizes
  // and alignment, frame() and relayout(); SpaceLayoutItem's vertical
  // strut, its explicit sizes with one side unset, its alignment with one
  // side unset, set_visible().
  // Success criteria: The view item's explicit values are the view's; its
  // frame is the view's frame. The strut is 0 × 15 at least and 15 high
  // at most; an unset side of an explicit size or alignment takes the
  // strut's own value again, so an explicit value can be cleared (API
  // consistency analysis 2026-12-16T15-02-14, finding 18); a hidden space item
  // is not visible.
  // Why it matters: Items are what layouts see of views and spaces; they
  // must report and accept the same values the views and spaces hold.
  //
  // Given
  View owner({0, 0, 100, 50}, "owner");
  auto* bare = dynamic_cast<BareLayout*>(
      owner.set_layout(std::make_unique<BareLayout>()));
  layout::LayoutItem* item = bare->add_view(std::make_unique<View>("v"));
  std::unique_ptr<layout::SpaceLayoutItem> strut =
      layout::SpaceLayoutItem::create_vertical_strut(15);
  const float unset = layout::size_unset;

  // When
  item->set_explicit_min_size({10, 11});
  item->set_explicit_max_size({80, 40});
  item->set_explicit_preferred_size({20, 21});
  item->set_explicit_alignment(left_top);
  owner.layout(true);
  item->relayout(false);
  item->relayout(true);
  const gfx::Size strut_min = strut->min_size();
  const gfx::Size strut_max = strut->max_size();
  strut->set_explicit_min_size({5, 9});
  strut->set_explicit_max_size({60, 30});
  const gfx::Size overridden_min = strut->min_size();
  const gfx::Size overridden_max = strut->max_size();
  strut->set_explicit_min_size({unset, 9});
  strut->set_explicit_max_size({60, unset});
  strut->set_explicit_preferred_size({7, unset});
  strut->set_explicit_alignment(
      {.horizontal = layout::HorizontalAlignment::unset,
       .vertical = layout::VerticalAlignment::bottom});
  const gfx::Size half_min = strut->min_size();
  const gfx::Size half_max = strut->max_size();
  strut->set_explicit_min_size(layout::unset_size);
  strut->set_visible(false);

  // Then
  EXPECT_EQ(item->view()->explicit_min_size(), (gfx::Size{10, 11}));
  EXPECT_EQ(item->view()->explicit_max_size(), (gfx::Size{80, 40}));
  EXPECT_EQ(item->view()->explicit_preferred_size(), (gfx::Size{20, 21}));
  EXPECT_EQ(item->view()->explicit_alignment().vertical,
            layout::VerticalAlignment::top);
  EXPECT_EQ(item->frame(), item->view()->frame());
  EXPECT_EQ(item->frame(), (gfx::Rect{0, 0, 80, 40}));
  EXPECT_EQ(strut_min, (gfx::Size{0, 15}));
  EXPECT_EQ(strut_max, (gfx::Size{layout::size_unlimited, 15}));
  EXPECT_EQ(overridden_min, (gfx::Size{5, 9}));
  EXPECT_EQ(overridden_max, (gfx::Size{60, 30}));
  EXPECT_EQ(half_min, (gfx::Size{0, 9}));
  EXPECT_EQ(half_max, (gfx::Size{60, 15}));
  EXPECT_EQ(strut->min_size(), (gfx::Size{0, 15}));
  EXPECT_EQ(strut->preferred_size(), (gfx::Size{7, 15}));
  EXPECT_EQ(strut->alignment().horizontal, layout::HorizontalAlignment::center);
  EXPECT_EQ(strut->alignment().vertical, layout::VerticalAlignment::bottom);
  EXPECT_FALSE(strut->is_visible());
}

TEST(GroupLayoutTest, SpacingOrientationAndWeightsOfInvalidItems) {
  // What is tested: GroupLayout::set_spacing() and set_orientation() to a
  // new and to the same value, item_weight() and set_item_weight() of
  // invalid indices; group, grid and card views refusing other layouts.
  // Success criteria: A new spacing or orientation changes the minimum
  // (two views of 10 × 10: 25 × 10 with spacing 5 in a row, 10 × 25 in a
  // column); invalid indices weigh 0 and change nothing; set_layout() of
  // another kind of layout gives nullptr and keeps the layout.
  // Why it matters: Group layouts are switched between rows and columns
  // at run time (a toolbar that turns); invalid indices must not crash.
  //
  // Given
  View owner({0, 0, 100, 100}, "owner");
  auto* group = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 0.0F)));
  group->add_view(std::make_unique<View>("a"))
      ->view()
      ->set_explicit_size({10, 10});
  group->add_view(std::make_unique<View>("b"))
      ->view()
      ->set_explicit_size({10, 10});
  layout::GroupView group_view;
  layout::GridView grid_view;
  layout::CardView card_view;

  // When
  group->set_spacing(5);
  group->set_spacing(5);
  const gfx::Size row = group->min_size();
  group->set_orientation(layout::Orientation::vertical);
  group->set_orientation(layout::Orientation::vertical);
  const gfx::Size column = group->min_size();
  group->set_item_weight(-1, 3);
  group->set_item_weight(2, 3);

  // Then
  EXPECT_EQ(group->spacing(), 5);
  EXPECT_EQ(row, (gfx::Size{25, 10}));
  EXPECT_EQ(column, (gfx::Size{10, 25}));
  EXPECT_EQ(group->item_weight(-1), 0);
  EXPECT_EQ(group->item_weight(2), 0);
  EXPECT_EQ(group->item_weight(1), 1);
  EXPECT_EQ(group_view.set_layout(std::make_unique<layout::CardLayout>()),
            nullptr);
  EXPECT_EQ(grid_view.set_layout(std::make_unique<layout::CardLayout>()),
            nullptr);
  EXPECT_EQ(card_view.set_layout(std::make_unique<layout::GridLayout>()),
            nullptr);
  EXPECT_NE(card_view.set_layout(std::make_unique<layout::CardLayout>()),
            nullptr);
  EXPECT_NE(card_view.card_layout(), nullptr);
}

TEST(GridLayoutTest, RowsSpacingsAndPlacesOfItems) {
  // What is tested: GridLayout's spacing setters (to new and same
  // values), row weight, minimum and maximum height (also of invalid and
  // unknown rows), add_view() of a view that is no child and of nullptr
  // into a cell, add_item() with spans below 1 or beyond the grid's limit,
  // add_item() without a cell (the first free one, else a new column), and
  // the removal of a two-row item at the end of the grid.
  // Success criteria: The spacings are kept and change the minimum; row
  // values are kept, invalid rows give weight 0 (as GroupLayout's items
  // out of range, API consistency analysis 2026-12-16T15-02-14, finding 65),
  // unknown rows the default 1, limits unset, and are not set; the row limits
  // shape the layout (row 0 at least 30 high, row 1 at most 20); bad cells give
  // nullptr; items without a cell start column 1 when no cell is free, then
  // fill its free cell (1, 1), then start column 2; removing the item that
  // spans rows 0 and 1 of the last column shrinks the grid.
  // Why it matters: Forms are built as grids; their rows need limits and
  // weights as their columns do.
  //
  // Given
  View owner({0, 0, 200, 200}, "owner");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      owner.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  View* a = grid->add_view(std::make_unique<View>("a"), 0, 0)->view();
  a->set_explicit_min_size({10, 10});
  View* b = grid->add_view(std::make_unique<View>("b"), 0, 1)->view();
  b->set_explicit_min_size({10, 10});
  View outsider("outsider");
  const float unset = layout::size_unset;

  // When
  grid->set_horizontal_spacing(4);
  grid->set_horizontal_spacing(4);
  grid->set_vertical_spacing(6);
  grid->set_vertical_spacing(6);
  const gfx::Size spaced = grid->min_size();
  grid->set_spacing(4, 6);
  grid->set_spacing(0, 0);
  grid->set_row_weight(1, 2);
  grid->set_row_weight(-1, 2);
  grid->set_min_row_height(0, 30);
  grid->set_max_row_height(1, 20);
  grid->set_min_row_height(-1, 30);
  grid->set_max_row_height(-1, 20);
  owner.layout(true);
  layout::LayoutItem* null_view =
      grid->add_view(static_cast<View*>(nullptr), 3, 3);
  layout::LayoutItem* not_a_child = grid->add_view(&outsider, 3, 3);
  layout::LayoutItem* no_columns =
      grid->add_item(layout::SpaceLayoutItem::create_glue(), 2, 2, 0, 1);
  layout::LayoutItem* too_far =
      grid->add_item(layout::SpaceLayoutItem::create_glue(), 0, 0x7fffffff);
  layout::LayoutItem* first_new_column =
      grid->add_item(layout::SpaceLayoutItem::create_glue());
  layout::LayoutItem* free_cell =
      grid->add_item(layout::SpaceLayoutItem::create_glue());
  layout::LayoutItem* new_column =
      grid->add_item(layout::SpaceLayoutItem::create_glue());
  const std::int32_t columns_before = grid->count_columns();
  std::unique_ptr<layout::LayoutItem> removed = grid->remove_item(new_column);
  layout::LayoutItem* tall =
      grid->add_item(layout::SpaceLayoutItem::create_glue(), 3, 0, 1, 2);
  const std::int32_t columns_tall = grid->count_columns();
  removed = grid->remove_item(tall);

  // Then
  EXPECT_EQ(grid->horizontal_spacing(), 0);
  EXPECT_EQ(grid->vertical_spacing(), 0);
  EXPECT_EQ(spaced, (gfx::Size{10, 26}));
  EXPECT_EQ(grid->row_weight(1), 2);
  EXPECT_EQ(grid->row_weight(-1), 0);
  EXPECT_EQ(grid->row_weight(9), 1);
  EXPECT_EQ(grid->row_weight(1024), 0);
  EXPECT_EQ(grid->min_row_height(0), 30);
  EXPECT_EQ(grid->max_row_height(1), 20);
  EXPECT_EQ(grid->min_row_height(9), unset);
  EXPECT_EQ(grid->max_row_height(9), unset);
  EXPECT_GE(a->frame().height(), 30);
  EXPECT_LE(b->frame().height(), 20);
  EXPECT_EQ(null_view, nullptr);
  EXPECT_EQ(not_a_child, nullptr);
  EXPECT_EQ(grid->item_at(1, 0), first_new_column);
  EXPECT_EQ(no_columns, nullptr);
  EXPECT_EQ(too_far, nullptr);
  EXPECT_EQ(grid->item_at(1, 1), free_cell);
  EXPECT_EQ(columns_before, 3);
  EXPECT_EQ(columns_tall, 4);
  EXPECT_EQ(grid->count_columns(), 2);
  EXPECT_EQ(grid->count_rows(), 2);
}

// A view of at most 40 pixels in width whose text wraps: 400 square pixels
// at any width.
class WrapView : public View {
 public:
  WrapView() : View(gfx::Rect{0, 0, 10, 10}, "wrap") {
    set_explicit_max_size({40, layout::size_unlimited});
    set_explicit_alignment({.horizontal = layout::HorizontalAlignment::right,
                            .vertical = layout::VerticalAlignment::top});
  }

  bool has_height_for_width() override { return true; }

  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override {
    *min = std::ceil(400 / width);
    *max = *min;
    *preferred = *min;
  }
};

TEST(LayoutUtilsTest, ArithmeticAlignmentAndDumps) {
  // What is tested: subtract_sizes_int32() and fix_size_constraints() on
  // both sides of their limits; move_into_frame() of a rectangle beyond
  // the frame; align_in_frame() of a view with height for width that is
  // narrower than the frame; the tree dump of a view without layout that
  // has a child, and of no item.
  // Success criteria: 5 - 3 is 2, 3 - 5 is 0. A preferred size above the
  // maximum becomes the maximum, a maximum below the minimum the minimum.
  // The rectangle moves left and up into the frame. The view goes right
  // (its alignment) at its maximum width, as high as 400 pixels need at
  // that width (10), at the top. The dump has the child one level deeper
  // after "---"; no item is "<null item>".
  // Why it matters: Every layout computes with these helpers, and the
  // dump is the tool for finding why a layout came out wrong.
  //
  // Given
  float min = 10;
  float max = 50;
  float preferred = 80;
  float low_max_min = 30;
  float low_max = 20;
  float low_max_preferred = 25;
  WrapView wrap;
  View parent(gfx::Rect{0, 0, 50, 50}, "parent");
  parent.add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "child"));

  // When
  layout::LayoutUtils::fix_size_constraints(min, max, preferred);
  layout::LayoutUtils::fix_size_constraints(low_max_min, low_max,
                                            low_max_preferred);
  const gfx::Rect moved = layout::LayoutUtils::move_into_frame(
      gfx::Rect{80, 70, 120, 90}, gfx::Size{100, 80});
  layout::LayoutUtils::align_in_frame(&wrap, gfx::Rect{0, 0, 100, 50});
  const std::string dump = layout::LayoutUtils::get_layout_tree_dump(&parent);
  const std::string none = layout::LayoutUtils::get_layout_tree_dump(
      static_cast<layout::LayoutItem*>(nullptr));

  // Then
  EXPECT_EQ(layout::LayoutUtils::subtract_sizes_int32(5, 3), 2);
  EXPECT_EQ(layout::LayoutUtils::subtract_sizes_int32(3, 5), 0);
  EXPECT_EQ(preferred, 50);
  EXPECT_EQ(low_max, 30);
  EXPECT_EQ(low_max_preferred, 30);
  EXPECT_EQ(moved, (gfx::Rect{60, 60, 100, 80}));
  EXPECT_EQ(wrap.frame(), (gfx::Rect{60, 0, 100, 10}));
  EXPECT_NE(dump.find("    ---\n    view "), std::string::npos) << dump;
  EXPECT_NE(dump.find(" child):\n"), std::string::npos) << dump;
  EXPECT_EQ(none, "<null item>\n");
}

TEST(TwoDimensionalLayoutTest, AligningAgainAndInsetsByParts) {
  // What is tested: A grid aligned with nothing, with itself, then with
  // another grid twice in the same orientation, and the other grid
  // aligned back; insets() taken in parts;
  // get_height_for_width() of a grid without such items.
  // Success criteria: Nothing and itself change nothing; aligning again
  // or back keeps the columns shared: both grids' first columns are
  // equally wide. The insets are those set.
  // Without items of height for width the values stay as they were.
  // Why it matters: Windows align their boxes from several places; doing
  // it twice must not tear the shared columns apart.
  //
  // Given
  View first({0, 0, 300, 50}, "first");
  View second({0, 0, 300, 50}, "second");
  auto* first_grid = dynamic_cast<layout::GridLayout*>(
      first.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  auto* second_grid = dynamic_cast<layout::GridLayout*>(
      second.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  auto wide_view = std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "wide");
  wide_view->set_explicit_min_size({100, 10});
  wide_view->set_explicit_max_size({120, layout::size_unlimited});
  View* wide = wide_view.get();
  (void)first_grid->add_view(std::move(wide_view), 0, 0);
  (void)first_grid->add_view(
      std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "rest"), 1, 0);
  auto narrow_view = std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "narrow");
  View* narrow = narrow_view.get();
  (void)second_grid->add_view(std::move(narrow_view), 0, 0);
  (void)second_grid->add_view(
      std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "other"), 1, 0);
  first_grid->set_insets(1, 2, 3, 4);
  float left = -1;
  float bottom = -1;
  float min = -1;
  float max = -1;
  float preferred = -1;

  // When
  second_grid->align_layout_with(nullptr, layout::Orientation::horizontal);
  second_grid->align_layout_with(second_grid, layout::Orientation::horizontal);
  second_grid->align_layout_with(first_grid, layout::Orientation::horizontal);
  second_grid->align_layout_with(first_grid, layout::Orientation::horizontal);
  first_grid->align_layout_with(second_grid, layout::Orientation::horizontal);
  first.layout(false);
  second.layout(false);
  left = first_grid->insets().left;
  bottom = first_grid->insets().bottom;
  second_grid->get_height_for_width(100, &min, &max, &preferred);

  // Then
  EXPECT_EQ(wide->frame().width(), narrow->frame().width());
  EXPECT_EQ(wide->frame().width(), 120);
  EXPECT_EQ(left, 1);
  EXPECT_EQ(bottom, 4);
  EXPECT_EQ(min, -1);
  EXPECT_EQ(max, -1);
  EXPECT_EQ(preferred, -1);
}

TEST(GridLayoutTest, CellsAndColumnsOutsideTheGridAreRefused) {
  // What is tested: A grid of one item at (0, 0): item_at() left of,
  // above, right of and below the grid; the settings of column and row
  // -1; the same spacing again; a view added at column -1, a null view
  // added; the column and row settings read for columns that were never
  // set.
  // Success criteria: Outside the grid there is no item; the settings of
  // -1 change nothing (column -1 still reads as unset, weight 0, as an
  // item out of range of GroupLayout; API consistency analysis
  // 2026-12-16T15-02-14, finding 65); the view at -1 and the null view are not
  // added. Unset columns read as unset with weight 1.
  // Why it matters: Grids are filled by index from application code; a
  // wrong index must be refused, not write outside the grid.
  //
  // Given
  View owner({0, 0, 100, 100}, "owner");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      owner.set_layout(std::make_unique<layout::GridLayout>(2.0F, 3.0F)));
  (void)grid->add_view(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "a"), 0,
                       0);

  // When
  grid->set_spacing(2, 3);
  grid->set_column_weight(-1, 5);
  grid->set_min_column_width(-1, 5);
  grid->set_max_column_width(-1, 5);
  grid->set_row_weight(-1, 5);
  grid->set_min_row_height(-1, 5);
  grid->set_max_row_height(-1, 5);
  const layout::LayoutItem* at_minus = grid->add_view(
      std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "minus"), -1, 0);
  const layout::LayoutItem* none =
      grid->add_view(static_cast<View*>(nullptr), 1, 0);

  // Then
  EXPECT_EQ(grid->item_at(-1, 0), nullptr);
  EXPECT_EQ(grid->item_at(0, -1), nullptr);
  EXPECT_EQ(grid->item_at(1, 0), nullptr);
  EXPECT_EQ(grid->item_at(0, 1), nullptr);
  EXPECT_NE(grid->item_at(0, 0), nullptr);
  EXPECT_EQ(grid->horizontal_spacing(), 2);
  EXPECT_EQ(grid->vertical_spacing(), 3);
  EXPECT_EQ(grid->column_weight(-1), 0);
  EXPECT_EQ(grid->min_column_width(-1), layout::size_unset);
  EXPECT_EQ(grid->max_column_width(7), layout::size_unset);
  EXPECT_EQ(grid->row_weight(-1), 0);
  EXPECT_EQ(at_minus, nullptr);
  EXPECT_EQ(none, nullptr);
  EXPECT_EQ(grid->count_items(), 1);
}

}  // namespace
