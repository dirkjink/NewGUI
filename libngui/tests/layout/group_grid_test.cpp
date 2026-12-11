/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/group_layout.hpp>

#include <cfloat>
#include <cmath>
#include <limits>
#include <memory>

#include <gtest/gtest.h>

#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include "support/stack_layout.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

// A child view of \a min, at most \a max, added to \a layout.
BView* AddBox(layout::Layout* layout, gfx::Size min,
              gfx::Size max = {layout::size_unlimited,
                               layout::size_unlimited}) {
  BView* view = layout->add_view(std::make_unique<BView>("box"))->view();
  view->SetExplicitMinSize(min);
  view->SetExplicitMaxSize(max);
  return view;
}

BView* AddCell(layout::GridLayout* grid, gfx::Size min, std::int32_t column,
               std::int32_t row, std::int32_t columns = 1) {
  BView* view =
      grid->add_view(std::make_unique<BView>("cell"), column, row, columns)
          ->view();
  view->SetExplicitMinSize(min);
  return view;
}

// A view with frame events that removes \a victim from \a layout when its
// size first changes, and keeps it in removed.
class RemovesOnResize : public BView {
 public:
  RemovesOnResize() : BView("remover", BViewFlag::FrameEvents) {}

  void FrameResized(float /* newWidth*/, float /* newHeight*/) override {
    if (layout != nullptr && victim != nullptr) {
      removed = layout->remove_view(victim);
      victim = nullptr;
    }
  }

  layout::Layout* layout = nullptr;
  BView* victim = nullptr;
  std::unique_ptr<BView> removed;
};

TEST(GroupLayoutTest, ARowSharesItsWidthByWeight) {
  // What is tested: A horizontal group with spacing 10 in a view of
  // 300 × 50: item a at least 40 × 20, item b 60 × 20 to 100 wide; laid
  // out; then a's weight set to 3 and b's maximum removed.
  // Success criteria: The minimum is 40 + 10 + 60 = 110 × 20. Of the 290
  // pixels each gets 145, b is cut to 100 and a gets the rest: a (0, 0,
  // 190, 50), b (200, 0, 300, 50). With weights 3 : 1 a gets 217 (of
  // 290 · 3/4 = 217.5) and b 73.
  // Why it matters: Rows of buttons and label/field pairs are groups;
  // these are Haiku's SimpleLayouter results through the group layout.
  //
  // Given
  BView owner({0, 0, 300, 50}, "owner");
  auto* group = static_cast<layout::GroupLayout*>(owner.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Horizontal, 10.0f)));
  BView* a = AddBox(group, {40, 20});
  BView* b = AddBox(group, {60, 20}, {100, layout::size_unlimited});

  // When
  const gfx::Size min = owner.MinSize();
  owner.Layout(false);
  const gfx::Rect aFrame = a->Frame();
  const gfx::Rect bFrame = b->Frame();
  group->set_item_weight(0, 3);
  b->SetExplicitMaxSize({layout::size_unlimited, layout::size_unlimited});
  owner.Layout(false);

  // Then
  EXPECT_EQ(min, (gfx::Size{110, 20}));
  EXPECT_EQ(aFrame, (gfx::Rect{0, 0, 190, 50}));
  EXPECT_EQ(bFrame, (gfx::Rect{200, 0, 300, 50}));
  EXPECT_EQ(group->item_weight(0), 3);
  EXPECT_EQ(a->Frame(), (gfx::Rect{0, 0, 217, 50}));
  EXPECT_EQ(b->Frame(), (gfx::Rect{227, 0, 300, 50}));
}

TEST(GroupLayoutTest, AColumnWithInsetsGlueAndHiddenItems) {
  // What is tested: A vertical group with spacing 5 and insets 10 in a
  // view of 100 × 200: a box of exactly 20 high, glue, a box of exactly
  // 30 high; then the first box hidden.
  // Success criteria: The minimum is 20 + 5 + 0 + 5 + 30 + 2 · 10 = 80
  // high, 20 wide (insets only). The boxes are at the top and the bottom
  // inside the insets, the glue takes the rest: (10, 10, 90, 30) and
  // (10, 160, 90, 190). Hidden, the first box takes no space and no
  // spacing: the second stays at the bottom, the minimum is 55.
  // Why it matters: Dialogs are columns with glue pushing the buttons
  // down; hidden views must not leave gaps.
  //
  // Given
  BView owner({0, 0, 100, 200}, "owner");
  auto* group = static_cast<layout::GroupLayout*>(owner.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Vertical, 5.0f)));
  group->set_insets(10);
  BView* top = AddBox(group, {0, 20}, {layout::size_unlimited, 20});
  (void)group->add_item(layout::SpaceLayoutItem::create_glue());
  BView* bottom = AddBox(group, {0, 30}, {layout::size_unlimited, 30});

  // When
  const gfx::Size min = owner.MinSize();
  owner.Layout(false);
  const gfx::Rect topFrame = top->Frame();
  const gfx::Rect bottomFrame = bottom->Frame();
  top->Hide();
  const gfx::Size minHidden = owner.MinSize();
  owner.Layout(false);

  // Then
  EXPECT_EQ(min, (gfx::Size{20, 80}));
  EXPECT_EQ(topFrame, (gfx::Rect{10, 10, 90, 30}));
  EXPECT_EQ(bottomFrame, (gfx::Rect{10, 160, 90, 190}));
  EXPECT_EQ(minHidden, (gfx::Size{20, 55}));
  EXPECT_EQ(bottom->Frame(), (gfx::Rect{10, 160, 90, 190}));
}

TEST(GroupLayoutTest, SpacingConstantsFollowTheLookAndFont) {
  // What is tested: LayoutUtils::compose_spacing() for each constant and
  // for a plain value, with the BeOS look and a 12 px font; a group with
  // the default spacing and window insets.
  // Success criteria: The item spacing is ceil(12 · 0.85) = 11; half 6,
  // small 8 (7.7), corner 14 (13.99), big 20 (19.8), border 1; 7 stays 7.
  // The group reports spacing 11 and insets 11 and adds them to its
  // minimum: two items of 10 wide are 10 + 11 + 10 + 2 · 11 = 53.
  // Why it matters: Haiku's layouts use these constants everywhere
  // (B_USE_DEFAULT_SPACING); they must give the look's metrics, also
  // after a change of font or look (resolved when used, rule L11).
  //
  // Given
  const auto look = look::create_be_look();
  const text::TextSystem& text = text::TextSystem::get_default();
  BView owner({0, 0, 200, 50}, "owner");
  auto* group = static_cast<layout::GroupLayout*>(owner.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Horizontal)));
  group->set_insets(layout::use_window_insets);
  (void)AddBox(group, {10, 10});
  (void)AddBox(group, {10, 10});
  float left = 0;
  float bottom = 0;

  // When
  group->get_insets(&left, nullptr, nullptr, &bottom);

  // Then
  ASSERT_EQ(text.font_size(text::FontRole::plain), 12);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_default_spacing,
                                                 *look, text),
            11);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_item_spacing,
                                                 *look, text),
            11);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_half_item_spacing,
                                                 *look, text),
            6);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_window_spacing,
                                                 *look, text),
            11);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_small_spacing,
                                                 *look, text),
            8);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_corner_spacing,
                                                 *look, text),
            14);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_big_spacing, *look,
                                                 text),
            20);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_border_spacing,
                                                 *look, text),
            1);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(7, *look, text), 7);
  EXPECT_EQ(layout::LayoutUtils::compose_spacing(layout::use_default_spacing),
            11);
  EXPECT_EQ(group->spacing(), 11);
  EXPECT_EQ(left, 11);
  EXPECT_EQ(bottom, 11);
  EXPECT_EQ(owner.MinSize(), (gfx::Size{53, 32}));
}

TEST(GridLayoutTest, CellsAndSpansAreLaidOut) {
  // What is tested: A grid with spacing 5 in a view of 200 × 100: A at
  // (0, 0) at least 40 × 20, B at (1, 0) at least 60 × 20, C spanning
  // both columns of row 1, at least 150 × 20; then an item added without
  // a cell, and C removed.
  // Success criteria: Minimum width max(40 + 60, 145) + 5 = 150, height
  // 20 + 5 + 20 = 45. Laid out, the columns get 97 and 98 of 195 and the
  // rows 47 and 48 of 95: A (0, 0, 97, 47), B (102, 0, 200, 47), C
  // (0, 52, 200, 100). Both cells of row 1 give C. The new item goes to a
  // third column; removing C shrinks the grid to one row.
  // Why it matters: Forms are grids with labels and fields; spanning
  // cells need the ComplexLayouter (G10a).
  //
  // Given
  BView owner({0, 0, 200, 100}, "owner");
  auto* grid = static_cast<layout::GridLayout*>(
      owner.SetLayout(std::make_unique<layout::GridLayout>(5.0f, 5.0f)));
  BView* a = AddCell(grid, {40, 20}, 0, 0);
  BView* b = AddCell(grid, {60, 20}, 1, 0);
  BView* c = AddCell(grid, {150, 20}, 0, 1, 2);
  layout::LayoutItem* cItem = grid->item_at(0, 1);

  // When
  const gfx::Size min = owner.MinSize();
  owner.Layout(false);
  layout::LayoutItem* secondCellOfC = grid->item_at(1, 1);
  layout::LayoutItem* added =
      grid->add_item(layout::SpaceLayoutItem::create_glue());
  const std::int32_t columnsAfterAdd = grid->count_columns();
  std::unique_ptr<layout::LayoutItem> removed = grid->remove_item(cItem);

  // Then
  EXPECT_EQ(min, (gfx::Size{150, 45}));
  EXPECT_EQ(a->Frame(), (gfx::Rect{0, 0, 97, 47}));
  EXPECT_EQ(b->Frame(), (gfx::Rect{102, 0, 200, 47}));
  EXPECT_EQ(c->Frame(), (gfx::Rect{0, 52, 200, 100}));
  EXPECT_EQ(secondCellOfC, cItem);
  EXPECT_EQ(cItem->view(), c);
  EXPECT_EQ(grid->item_at(2, 0), added);
  EXPECT_EQ(columnsAfterAdd, 3);
  EXPECT_EQ(removed.get(), cItem);
  EXPECT_EQ(grid->count_rows(), 1);
  EXPECT_EQ(grid->add_view(std::make_unique<BView>("taken"), 0, 0), nullptr);
  EXPECT_EQ(grid->add_view(std::make_unique<BView>("none"), 0, 3, 0), nullptr);
}

TEST(GridLayoutTest, ColumnLimitsAndEmptyColumns) {
  // What is tested: A grid with spacing 10 in a view of 300 wide: A in
  // column 0, B in column 2 (column 1 empty), both at least 40 wide;
  // column 0 at least 80 wide; then column 2 at most 100 wide.
  // Success criteria: The empty column takes no space and no spacing:
  // minimum 80 + 10 + 40 = 130. A minimum without a maximum does not
  // hold the column at 80 (Haiku's unset maximum did): both get 145 of
  // 290. With column 2 limited, B gets 100 and A the remaining 190.
  // Why it matters: Columns of labels get a minimum width so that forms
  // line up; they must still grow with the window.
  //
  // Given
  BView owner({0, 0, 300, 50}, "owner");
  auto* grid = static_cast<layout::GridLayout*>(
      owner.SetLayout(std::make_unique<layout::GridLayout>(10.0f, 10.0f)));
  BView* a = AddCell(grid, {40, 20}, 0, 0);
  BView* b = AddCell(grid, {40, 20}, 2, 0);
  grid->set_min_column_width(0, 80);

  // When
  const gfx::Size min = owner.MinSize();
  owner.Layout(false);
  const gfx::Rect aFrame = a->Frame();
  const gfx::Rect bFrame = b->Frame();
  grid->set_max_column_width(2, 100);
  owner.Layout(false);

  // Then
  EXPECT_EQ(min.w, 130);
  EXPECT_EQ(aFrame, (gfx::Rect{0, 0, 145, 50}));
  EXPECT_EQ(bFrame, (gfx::Rect{155, 0, 300, 50}));
  EXPECT_EQ(a->Frame(), (gfx::Rect{0, 0, 190, 50}));
  EXPECT_EQ(b->Frame(), (gfx::Rect{200, 0, 300, 50}));
  EXPECT_EQ(grid->min_column_width(0), 80);
  EXPECT_EQ(grid->max_column_width(1), layout::size_unset);
}

TEST(GridLayoutTest, AlignedLayoutsShareTheirColumns) {
  // What is tested: Two grids in two views of 300 wide, each with two
  // columns: in the first, column 0 holds an item of 100 to 120 wide; in
  // the second an item of at least 30. Laid out without and with
  // align_layout_with(Horizontal).
  // Success criteria: Alone, the second grid splits 300 into 150 and 150.
  // Aligned, the columns of both are laid out together: column 0 is 120
  // (the first grid's maximum) in both, column 1 gets 180.
  // Why it matters: Label columns of separate boxes line up in Haiku's
  // preference windows this way.
  //
  // Given
  BView first({0, 0, 300, 50}, "first");
  BView second({0, 0, 300, 50}, "second");
  auto* firstGrid = static_cast<layout::GridLayout*>(
      first.SetLayout(std::make_unique<layout::GridLayout>(0.0f, 0.0f)));
  auto* secondGrid = static_cast<layout::GridLayout*>(
      second.SetLayout(std::make_unique<layout::GridLayout>(0.0f, 0.0f)));
  BView* wide = AddCell(firstGrid, {100, 10}, 0, 0);
  wide->SetExplicitMaxSize({120, layout::size_unlimited});
  (void)AddCell(firstGrid, {10, 10}, 1, 0);
  BView* narrow = AddCell(secondGrid, {30, 10}, 0, 0);
  (void)AddCell(secondGrid, {10, 10}, 1, 0);

  // When
  second.Layout(false);
  const gfx::Rect alone = narrow->Frame();
  secondGrid->align_layout_with(firstGrid, BOrientation::Horizontal);
  first.Layout(false);
  second.Layout(false);

  // Then
  EXPECT_EQ(alone, (gfx::Rect{0, 0, 150, 50}));
  EXPECT_EQ(wide->Frame(), (gfx::Rect{0, 0, 120, 50}));
  EXPECT_EQ(narrow->Frame(), (gfx::Rect{0, 0, 120, 50}));
}

// An item whose height depends on its width, as wrapped text: it needs
// 2000 / width pixels (rounded up), at least 20 wide.
class WrapItem : public layout::AbstractLayoutItem {
 public:
  gfx::Size base_min_size() override { return {20, 0}; }

  bool has_height_for_width() override { return true; }

  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override {
    const float height = std::ceil(2000 / width);
    if (min) {
      *min = height;
    }
    if (max) {
      *max = height;
    }
    if (preferred) {
      *preferred = height;
    }
  }

  bool is_visible() override { return true; }

  void set_visible(bool) override {}

  gfx::Rect frame() override { return area; }

  void set_frame(gfx::Rect new_frame) override { area = new_frame; }

  gfx::Rect area = {0, 0, 0, 0};
};

TEST(GroupLayoutTest, HeightForWidthIsLaidOutWithTheWidth) {
  // What is tested: A vertical group in a view of 100 × 300 holding an
  // item that needs 2000 / width pixels in height; the group's height for
  // widths 100 and 50; laid out.
  // Success criteria: The group has height for width; for 100 it needs
  // 20, for 50 it needs 40. Laid out at 100 wide, the item gets its 20
  // pixels, centered in the 300: (0, 140, 100, 160).
  // Why it matters: Wrapping labels and text views (W5) need a height
  // that depends on the width they get.
  //
  // Given
  BView owner({0, 0, 100, 300}, "owner");
  auto* group = static_cast<layout::GroupLayout*>(owner.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Vertical, 0.0f)));
  auto* item =
      static_cast<WrapItem*>(group->add_item(std::make_unique<WrapItem>()));
  float at100 = 0;
  float at50 = 0;

  // When
  const bool hasHeightForWidth = group->has_height_for_width();
  group->get_height_for_width(100, &at100, nullptr, nullptr);
  group->get_height_for_width(50, &at50, nullptr, nullptr);
  owner.Layout(false);

  // Then
  EXPECT_TRUE(hasHeightForWidth);
  EXPECT_EQ(at100, 20);
  EXPECT_EQ(at50, 40);
  EXPECT_EQ(item->area, (gfx::Rect{0, 140, 100, 160}));
}

TEST(GridLayoutTest, AnAlignedGridForgetsARemovedHeightForWidthItem) {
  // What is tested: Two grids in views of 300 × 100, the second aligned
  // with the first vertically only (align_layout_with(Vertical)); each
  // holds an item whose height depends on its width (2000 / width). Both
  // laid out, then the item removed from the second grid and destroyed,
  // then the first grid asked for its height for width 300, and both laid
  // out again.
  // Success criteria: Before the removal both grids have height for
  // width; afterwards only the first, whose height for 300 is that of its
  // own item (7), and both lay out.
  // Why it matters: Open question Q17 of the defect analysis: the first
  // grid's height for width reads the rows of all aligned grids; if the
  // second grid was not revalidated first, it used its stale list of
  // height-for-width items, with the destroyed item and no horizontal
  // layout info (a null dereference or use-after-free).
  //
  // Given
  BView first({0, 0, 300, 100}, "first");
  BView second({0, 0, 300, 100}, "second");
  auto* firstGrid = static_cast<layout::GridLayout*>(
      first.SetLayout(std::make_unique<layout::GridLayout>(0.0f, 0.0f)));
  auto* secondGrid = static_cast<layout::GridLayout*>(
      second.SetLayout(std::make_unique<layout::GridLayout>(0.0f, 0.0f)));
  (void)firstGrid->add_item(std::make_unique<WrapItem>(), 0, 0);
  layout::LayoutItem* wrap =
      secondGrid->add_item(std::make_unique<WrapItem>(), 0, 0);
  secondGrid->align_layout_with(firstGrid, BOrientation::Vertical);
  first.Layout(false);
  second.Layout(false);
  const bool before =
      firstGrid->has_height_for_width() && secondGrid->has_height_for_width();

  // When
  std::unique_ptr<layout::LayoutItem> removed = secondGrid->remove_item(wrap);
  removed.reset();
  float min = -1;
  float max = -1;
  float preferred = -1;
  firstGrid->get_height_for_width(300, &min, &max, &preferred);
  const bool after =
      firstGrid->has_height_for_width() && !secondGrid->has_height_for_width();
  first.Layout(false);
  second.Layout(false);

  // Then
  EXPECT_TRUE(before);
  EXPECT_TRUE(after);
  EXPECT_EQ(min, 7);
}

TEST(GridLayoutTest,
     AHorizontallyAlignedGridForgetsARemovedHeightForWidthItem) {
  // What is tested: Two grids in views of 300 × 100, the second aligned
  // with the first horizontally (align_layout_with(Horizontal)); the second
  // holds an item whose height depends on its width (2000 / width) in
  // column 0 and a box of at least 10 × 10 in column 1. Both laid out,
  // then the item removed from the second grid and destroyed, the first
  // grid laid out before the second.
  // Success criteria: Before the removal the second grid has height for
  // width; afterwards it has none, and the box stays laid out in column 1
  // as the shared columns give it: (150, 0, 300, 100).
  // Why it matters: Finding 4 of the defect analysis of 2026-12-06: the
  // second grid's list of height-for-width items was cleared only when the
  // second grid validated the shared columns itself; validated by the
  // first grid, it kept the destroyed item (and gained copies of the
  // others), and its layout asked the destroyed item for its height (a
  // use-after-free).
  //
  // Given
  BView first({0, 0, 300, 100}, "first");
  BView second({0, 0, 300, 100}, "second");
  auto* firstGrid = static_cast<layout::GridLayout*>(
      first.SetLayout(std::make_unique<layout::GridLayout>(0.0f, 0.0f)));
  auto* secondGrid = static_cast<layout::GridLayout*>(
      second.SetLayout(std::make_unique<layout::GridLayout>(0.0f, 0.0f)));
  (void)AddCell(firstGrid, {10, 10}, 0, 0);
  (void)AddCell(firstGrid, {10, 10}, 1, 0);
  layout::LayoutItem* wrap =
      secondGrid->add_item(std::make_unique<WrapItem>(), 0, 0);
  BView* box = AddCell(secondGrid, {10, 10}, 1, 0);
  secondGrid->align_layout_with(firstGrid, BOrientation::Horizontal);
  first.Layout(false);
  second.Layout(false);
  const bool before = secondGrid->has_height_for_width();

  // When
  std::unique_ptr<layout::LayoutItem> removed = secondGrid->remove_item(wrap);
  removed.reset();
  first.Layout(false);
  second.Layout(false);
  const bool after = secondGrid->has_height_for_width();

  // Then
  EXPECT_TRUE(before);
  EXPECT_FALSE(after);
  EXPECT_EQ(box->Frame(), (gfx::Rect{150, 0, 300, 100}));
}

TEST(GroupLayoutTest, GroupAndGridViewsKeepTheirKindOfLayout) {
  // What is tested: A GroupView and a GridView, each given a layout of
  // the other kind and of their own kind.
  // Success criteria: Each starts with its kind of layout and refuses the
  // other kind (nullptr, layout unchanged); a layout of its kind replaces
  // the old one. Both have the panel background.
  // Why it matters: Haiku's BGroupView and GridView guarantee their
  // layout's type to group_layout() and grid_layout().
  //
  // Given
  layout::GroupView groupView("group", BOrientation::Vertical, 3);
  layout::GridView gridView("grid", 4, 5);
  layout::GroupLayout* firstGroup = groupView.group_layout();
  ASSERT_NE(firstGroup, nullptr);
  const BOrientation firstOrientation = firstGroup->orientation();
  const float firstSpacing = firstGroup->spacing();

  // When
  layout::Layout* refusedGroup =
      groupView.SetLayout(std::make_unique<layout::GridLayout>());
  layout::Layout* refusedGrid = gridView.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Horizontal));
  layout::Layout* replaced = groupView.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Horizontal));

  // Then
  EXPECT_EQ(firstOrientation, BOrientation::Vertical);
  EXPECT_EQ(firstSpacing, 3);
  EXPECT_EQ(refusedGroup, nullptr);
  EXPECT_EQ(refusedGrid, nullptr);
  EXPECT_EQ(replaced, groupView.group_layout());
  EXPECT_EQ(groupView.group_layout()->orientation(), BOrientation::Horizontal);
  ASSERT_NE(gridView.grid_layout(), nullptr);
  EXPECT_EQ(gridView.grid_layout()->horizontal_spacing(), 4);
  EXPECT_EQ(gridView.grid_layout()->vertical_spacing(), 5);
  EXPECT_EQ(groupView.ViewColor(), look::Palette::get_default().get(
                                       look::ColorRole::panel_background));
}

TEST(GroupLayoutTest, AFrameHookThatRemovesAnItemLaysOutAnew) {
  // What is tested: A horizontal group with spacing 10 in a view of
  // 300 × 50 with three items of at least 40 × 20: the first one removes
  // the third from the group when its size first changes; laid out.
  // Success criteria: The group has two items, the third view is out of
  // the owner, and the layout is done anew for the two: they share the
  // width, (0, 0, 145, 50) and (155, 0, 300, 50).
  // Why it matters: FrameResized() is called during the layout; the loop
  // kept the old item count and used the dropped layout (a null
  // dereference).
  //
  // Given
  BView owner({0, 0, 300, 50}, "owner");
  auto* group = static_cast<layout::GroupLayout*>(owner.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Horizontal, 10.0f)));
  auto* remover = static_cast<RemovesOnResize*>(
      group->add_view(std::make_unique<RemovesOnResize>())->view());
  remover->SetExplicitMinSize({40, 20});
  BView* second = AddBox(group, {40, 20});
  BView* third = AddBox(group, {40, 20});
  remover->layout = group;
  remover->victim = third;

  // When
  owner.Layout(false);

  // Then
  EXPECT_EQ(group->count_items(), 2);
  EXPECT_EQ(remover->removed.get(), third);
  EXPECT_EQ(third->Parent(), nullptr);
  EXPECT_EQ(remover->Frame(), (gfx::Rect{0, 0, 145, 50}));
  EXPECT_EQ(second->Frame(), (gfx::Rect{155, 0, 300, 50}));
}

TEST(GroupLayoutTest, SizesBeyondInt32CountAsUnlimited) {
  // What is tested: Explicit maxima of FLT_MAX ("no limit") and NaN: a
  // horizontal group with spacing 10 in a view of 300 × 50, item a at
  // least 40 × 20 and at most FLT_MAX, item b 60 × 20 to 100 wide; then a
  // grid without spacing in a view of 300 × 50: column 0 at most FLT_MAX
  // wide with a cell of at least 40, column 1 a cell of 60 to 100 wide,
  // and in row 1 a cell over both columns at most NaN wide.
  // Success criteria: As with unlimited maxima: in the group b gets 100
  // and a the rest, (0, 0, 190, 50); in the grid column 0 is 200 wide and
  // the spanning cell covers both, (0, 25, 300, 50).
  // Why it matters: The layouters counted the sizes in int32 and cast
  // larger floats (undefined), which on x86 pinned the item to its
  // minimum.
  //
  // Given
  BView groupOwner({0, 0, 300, 50}, "group");
  auto* group = static_cast<layout::GroupLayout*>(groupOwner.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Horizontal, 10.0f)));
  BView* a = AddBox(group, {40, 20}, {FLT_MAX, FLT_MAX});
  BView* b = AddBox(group, {60, 20}, {100, layout::size_unlimited});
  BView gridOwner({0, 0, 300, 50}, "grid");
  auto* grid = static_cast<layout::GridLayout*>(
      gridOwner.SetLayout(std::make_unique<layout::GridLayout>(0.0f, 0.0f)));
  grid->set_max_column_width(0, FLT_MAX);
  BView* first = AddCell(grid, {40, 20}, 0, 0);
  BView* second = AddCell(grid, {60, 20}, 1, 0);
  second->SetExplicitMaxSize({100, layout::size_unlimited});
  BView* spanning = AddCell(grid, {0, 20}, 0, 1, 2);
  spanning->SetExplicitMaxSize(
      {std::numeric_limits<float>::quiet_NaN(), layout::size_unlimited});

  // When
  groupOwner.Layout(false);
  gridOwner.Layout(false);

  // Then
  EXPECT_EQ(a->Frame(), (gfx::Rect{0, 0, 190, 50}));
  EXPECT_EQ(b->Frame(), (gfx::Rect{200, 0, 300, 50}));
  EXPECT_EQ(first->Frame(), (gfx::Rect{0, 0, 200, 25}));
  EXPECT_EQ(second->Frame(), (gfx::Rect{200, 0, 300, 25}));
  EXPECT_EQ(spanning->Frame(), (gfx::Rect{0, 25, 300, 50}));
}

TEST(GroupLayoutTest, WeightsAndSpacingsOutsideTheirRangeAreLimited) {
  // What is tested: A horizontal group with spacing NaN in a view of
  // 300 × 50, holding three items of at least 40 × 20 with the weights
  // NaN, infinity and -2; a grid without vertical spacing and with the
  // horizontal spacing NaN in a view of 300 × 50, with three cells of at
  // least 40 × 20 in row 0, a cell over all three columns in row 1, and
  // the column weights NaN, infinity and -2.
  // Success criteria: Both lay out as with spacing 0 and the weights 0,
  // the largest float and 0: the middle item or column gets all the width
  // beyond the minima, 220, the others 40. The weights read back as set.
  // Why it matters: Finding 32 of the defect analysis of 2026-12-06: the
  // layouters converted NaN and infinite weights and NaN spacings to
  // integers (undefined), which gave garbage sizes; a computed weight
  // such as 0 / 0 is easily NaN.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();
  BView groupOwner({0, 0, 300, 50}, "group");
  auto* group = static_cast<layout::GroupLayout*>(groupOwner.SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Horizontal, nan)));
  BView* a = AddBox(group, {40, 20});
  BView* b = AddBox(group, {40, 20});
  BView* c = AddBox(group, {40, 20});
  group->set_item_weight(0, nan);
  group->set_item_weight(1, infinity);
  group->set_item_weight(2, -2);
  BView gridOwner({0, 0, 300, 50}, "grid");
  auto* grid = static_cast<layout::GridLayout*>(
      gridOwner.SetLayout(std::make_unique<layout::GridLayout>(nan, 0.0f)));
  BView* first = AddCell(grid, {40, 20}, 0, 0);
  BView* second = AddCell(grid, {40, 20}, 1, 0);
  BView* third = AddCell(grid, {40, 20}, 2, 0);
  (void)AddCell(grid, {0, 20}, 0, 1, 3);
  grid->set_column_weight(0, nan);
  grid->set_column_weight(1, infinity);
  grid->set_column_weight(2, -2);

  // When
  groupOwner.Layout(false);
  gridOwner.Layout(false);

  // Then
  EXPECT_EQ(a->Frame(), (gfx::Rect{0, 0, 40, 50}));
  EXPECT_EQ(b->Frame(), (gfx::Rect{40, 0, 260, 50}));
  EXPECT_EQ(c->Frame(), (gfx::Rect{260, 0, 300, 50}));
  EXPECT_EQ(first->Frame(), (gfx::Rect{0, 0, 40, 25}));
  EXPECT_EQ(second->Frame(), (gfx::Rect{40, 0, 260, 25}));
  EXPECT_EQ(third->Frame(), (gfx::Rect{260, 0, 300, 25}));
  EXPECT_TRUE(std::isnan(group->item_weight(0)));
  EXPECT_EQ(grid->column_weight(1), infinity);
}

}  // namespace
