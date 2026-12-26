// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/wrap_item.hpp"
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <gtest/gtest.h>

#include <cfloat>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>

namespace {

using namespace ngui;
using ngui::test::WrapItem;

// A child view of \a min, at most \a max, added to \a layout.
View* add_box(layout::Layout* layout, gfx::Size min,
              gfx::Size max = {layout::size_unlimited,
                               layout::size_unlimited}) {
  View* view = layout->add_view(std::make_unique<View>("box"))->view();
  view->set_explicit_min_size(min);
  view->set_explicit_max_size(max);
  return view;
}

View* add_cell(layout::GridLayout* grid, gfx::Size min, std::int32_t column,
               std::int32_t row, std::int32_t columns = 1) {
  View* view =
      grid->add_view(std::make_unique<View>("cell"), column, row, columns)
          ->view();
  view->set_explicit_min_size(min);
  return view;
}

// A view with frame events that removes \a victim from \a layout when its
// size first changes, and keeps it in removed.
class RemovesOnResize : public View {
 public:
  RemovesOnResize() : View("remover", ViewFlag::frame_events) {}

  void frame_resized(float /* newWidth*/, float /* newHeight*/) override {
    if (layout != nullptr && victim != nullptr) {
      removed = layout->remove_view(victim);
      victim = nullptr;
    }
  }

  layout::Layout* layout = nullptr;
  View* victim = nullptr;
  std::unique_ptr<View> removed;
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
  View owner({0, 0, 300, 50}, "owner");
  auto* group = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 10.0F)));
  const View* a = add_box(group, {40, 20});
  View* b = add_box(group, {60, 20}, {100, layout::size_unlimited});

  // When
  const gfx::Size min = owner.min_size();
  owner.layout(false);
  const gfx::Rect a_frame = a->frame();
  const gfx::Rect b_frame = b->frame();
  group->set_item_weight(0, 3);
  b->set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  owner.layout(false);

  // Then
  EXPECT_EQ(min, (gfx::Size{110, 20}));
  EXPECT_EQ(a_frame, (gfx::Rect{0, 0, 190, 50}));
  EXPECT_EQ(b_frame, (gfx::Rect{200, 0, 300, 50}));
  EXPECT_EQ(group->item_weight(0), 3);
  EXPECT_EQ(a->frame(), (gfx::Rect{0, 0, 217, 50}));
  EXPECT_EQ(b->frame(), (gfx::Rect{227, 0, 300, 50}));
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
  View owner({0, 0, 100, 200}, "owner");
  auto* group = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::vertical, 5.0F)));
  group->set_insets(10);
  View* top = add_box(group, {0, 20}, {layout::size_unlimited, 20});
  (void)group->add_item(layout::SpaceLayoutItem::create_glue());
  const View* bottom = add_box(group, {0, 30}, {layout::size_unlimited, 30});

  // When
  const gfx::Size min = owner.min_size();
  owner.layout(false);
  const gfx::Rect top_frame = top->frame();
  const gfx::Rect bottom_frame = bottom->frame();
  top->hide();
  const gfx::Size min_hidden = owner.min_size();
  owner.layout(false);

  // Then
  EXPECT_EQ(min, (gfx::Size{20, 80}));
  EXPECT_EQ(top_frame, (gfx::Rect{10, 10, 90, 30}));
  EXPECT_EQ(bottom_frame, (gfx::Rect{10, 160, 90, 190}));
  EXPECT_EQ(min_hidden, (gfx::Size{20, 55}));
  EXPECT_EQ(bottom->frame(), (gfx::Rect{10, 160, 90, 190}));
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
  View owner({0, 0, 200, 50}, "owner");
  auto* group = dynamic_cast<layout::GroupLayout*>(owner.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::horizontal)));
  group->set_insets(layout::use_window_insets);
  (void)add_box(group, {10, 10});
  (void)add_box(group, {10, 10});
  float left = 0;
  float bottom = 0;

  // When
  left = group->insets().left;
  bottom = group->insets().bottom;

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
  EXPECT_EQ(owner.min_size(), (gfx::Size{53, 32}));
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
  // cells need the ComplexLayouter.
  //
  // Given
  View owner({0, 0, 200, 100}, "owner");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      owner.set_layout(std::make_unique<layout::GridLayout>(5.0F, 5.0F)));
  const View* a = add_cell(grid, {40, 20}, 0, 0);
  const View* b = add_cell(grid, {60, 20}, 1, 0);
  View* c = add_cell(grid, {150, 20}, 0, 1, 2);
  layout::LayoutItem* c_item = grid->item_at(0, 1);

  // When
  const gfx::Size min = owner.min_size();
  owner.layout(false);
  layout::LayoutItem* second_cell_of_c = grid->item_at(1, 1);
  layout::LayoutItem* added =
      grid->add_item(layout::SpaceLayoutItem::create_glue());
  const std::int32_t columns_after_add = grid->count_columns();
  const std::unique_ptr<layout::LayoutItem> removed = grid->remove_item(c_item);

  // Then
  EXPECT_EQ(min, (gfx::Size{150, 45}));
  EXPECT_EQ(a->frame(), (gfx::Rect{0, 0, 97, 47}));
  EXPECT_EQ(b->frame(), (gfx::Rect{102, 0, 200, 47}));
  EXPECT_EQ(c->frame(), (gfx::Rect{0, 52, 200, 100}));
  EXPECT_EQ(second_cell_of_c, c_item);
  EXPECT_EQ(c_item->view(), c);
  EXPECT_EQ(grid->item_at(2, 0), added);
  EXPECT_EQ(columns_after_add, 3);
  EXPECT_EQ(removed.get(), c_item);
  EXPECT_EQ(grid->count_rows(), 1);
  EXPECT_EQ(grid->add_view(std::make_unique<View>("taken"), 0, 0), nullptr);
  EXPECT_EQ(grid->add_view(std::make_unique<View>("none"), 0, 3, 0), nullptr);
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
  View owner({0, 0, 300, 50}, "owner");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      owner.set_layout(std::make_unique<layout::GridLayout>(10.0F, 10.0F)));
  const View* a = add_cell(grid, {40, 20}, 0, 0);
  const View* b = add_cell(grid, {40, 20}, 2, 0);
  grid->set_min_column_width(0, 80);

  // When
  const gfx::Size min = owner.min_size();
  owner.layout(false);
  const gfx::Rect a_frame = a->frame();
  const gfx::Rect b_frame = b->frame();
  grid->set_max_column_width(2, 100);
  owner.layout(false);

  // Then
  EXPECT_EQ(min.w, 130);
  EXPECT_EQ(a_frame, (gfx::Rect{0, 0, 145, 50}));
  EXPECT_EQ(b_frame, (gfx::Rect{155, 0, 300, 50}));
  EXPECT_EQ(a->frame(), (gfx::Rect{0, 0, 190, 50}));
  EXPECT_EQ(b->frame(), (gfx::Rect{200, 0, 300, 50}));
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
  View first({0, 0, 300, 50}, "first");
  View second({0, 0, 300, 50}, "second");
  auto* first_grid = dynamic_cast<layout::GridLayout*>(
      first.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  auto* second_grid = dynamic_cast<layout::GridLayout*>(
      second.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  View* wide = add_cell(first_grid, {100, 10}, 0, 0);
  wide->set_explicit_max_size({120, layout::size_unlimited});
  (void)add_cell(first_grid, {10, 10}, 1, 0);
  const View* narrow = add_cell(second_grid, {30, 10}, 0, 0);
  (void)add_cell(second_grid, {10, 10}, 1, 0);

  // When
  second.layout(false);
  const gfx::Rect alone = narrow->frame();
  second_grid->align_layout_with(first_grid, layout::Orientation::horizontal);
  first.layout(false);
  second.layout(false);

  // Then
  EXPECT_EQ(alone, (gfx::Rect{0, 0, 150, 50}));
  EXPECT_EQ(wide->frame(), (gfx::Rect{0, 0, 120, 50}));
  EXPECT_EQ(narrow->frame(), (gfx::Rect{0, 0, 120, 50}));
}

TEST(GroupLayoutTest, HeightForWidthIsLaidOutWithTheWidth) {
  // What is tested: A vertical group in a view of 100 × 300 holding an
  // item that needs 2000 / width pixels in height; the group's height for
  // widths 100 and 50; laid out.
  // Success criteria: The group has height for width; for 100 it needs
  // 20, for 50 it needs 40. Laid out at 100 wide, the item gets its 20
  // pixels, centered in the 300: (0, 140, 100, 160).
  // Why it matters: Wrapping labels and text views need a height
  // that depends on the width they get.
  //
  // Given
  View owner({0, 0, 100, 300}, "owner");
  auto* group = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::vertical, 0.0F)));
  auto* item =
      dynamic_cast<WrapItem*>(group->add_item(std::make_unique<WrapItem>()));
  float at100 = 0;
  float at50 = 0;

  // When
  const bool has_height_for_width = group->has_height_for_width();
  group->get_height_for_width(100, &at100, nullptr, nullptr);
  group->get_height_for_width(50, &at50, nullptr, nullptr);
  owner.layout(false);

  // Then
  EXPECT_TRUE(has_height_for_width);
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
  // Why it matters: Open question Q17 of the defect analysis of 2026-11-30: the
  // first grid's height for width reads the rows of all aligned grids; if the
  // second grid was not revalidated first, it used its stale list of
  // height-for-width items, with the destroyed item and no horizontal
  // layout info (a null dereference or use-after-free).
  //
  // Given
  View first({0, 0, 300, 100}, "first");
  View second({0, 0, 300, 100}, "second");
  auto* first_grid = dynamic_cast<layout::GridLayout*>(
      first.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  auto* second_grid = dynamic_cast<layout::GridLayout*>(
      second.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  (void)first_grid->add_item(std::make_unique<WrapItem>(), 0, 0);
  layout::LayoutItem* wrap =
      second_grid->add_item(std::make_unique<WrapItem>(), 0, 0);
  second_grid->align_layout_with(first_grid, layout::Orientation::vertical);
  first.layout(false);
  second.layout(false);
  const bool before =
      first_grid->has_height_for_width() && second_grid->has_height_for_width();

  // When
  std::unique_ptr<layout::LayoutItem> removed = second_grid->remove_item(wrap);
  removed.reset();
  float min = -1;
  float max = -1;
  float preferred = -1;
  first_grid->get_height_for_width(300, &min, &max, &preferred);
  const bool after = first_grid->has_height_for_width() &&
                     !second_grid->has_height_for_width();
  first.layout(false);
  second.layout(false);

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
  View first({0, 0, 300, 100}, "first");
  View second({0, 0, 300, 100}, "second");
  auto* first_grid = dynamic_cast<layout::GridLayout*>(
      first.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  auto* second_grid = dynamic_cast<layout::GridLayout*>(
      second.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  (void)add_cell(first_grid, {10, 10}, 0, 0);
  (void)add_cell(first_grid, {10, 10}, 1, 0);
  layout::LayoutItem* wrap =
      second_grid->add_item(std::make_unique<WrapItem>(), 0, 0);
  const View* box = add_cell(second_grid, {10, 10}, 1, 0);
  second_grid->align_layout_with(first_grid, layout::Orientation::horizontal);
  first.layout(false);
  second.layout(false);
  const bool before = second_grid->has_height_for_width();

  // When
  std::unique_ptr<layout::LayoutItem> removed = second_grid->remove_item(wrap);
  removed.reset();
  first.layout(false);
  second.layout(false);
  const bool after = second_grid->has_height_for_width();

  // Then
  EXPECT_TRUE(before);
  EXPECT_FALSE(after);
  EXPECT_EQ(box->frame(), (gfx::Rect{150, 0, 300, 100}));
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
  layout::GroupView group_view("group", layout::Orientation::vertical, 3);
  layout::GridView grid_view("grid", 4, 5);
  layout::GroupLayout* first_group = group_view.group_layout();
  ASSERT_NE(first_group, nullptr);
  const layout::Orientation first_orientation = first_group->orientation();
  const float first_spacing = first_group->spacing();

  // When
  layout::Layout* refused_group =
      group_view.set_layout(std::make_unique<layout::GridLayout>());
  layout::Layout* refused_grid = grid_view.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::horizontal));
  layout::Layout* replaced = group_view.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::horizontal));

  // Then
  EXPECT_EQ(first_orientation, layout::Orientation::vertical);
  EXPECT_EQ(first_spacing, 3);
  EXPECT_EQ(refused_group, nullptr);
  EXPECT_EQ(refused_grid, nullptr);
  EXPECT_EQ(replaced, group_view.group_layout());
  EXPECT_EQ(group_view.group_layout()->orientation(),
            layout::Orientation::horizontal);
  ASSERT_NE(grid_view.grid_layout(), nullptr);
  EXPECT_EQ(grid_view.grid_layout()->horizontal_spacing(), 4);
  EXPECT_EQ(grid_view.grid_layout()->vertical_spacing(), 5);
  EXPECT_EQ(group_view.view_color(),
            look::Palette::light().get(look::ColorRole::panel_background));
}

TEST(GroupLayoutTest, AFrameHookThatRemovesAnItemLaysOutAnew) {
  // What is tested: A horizontal group with spacing 10 in a view of
  // 300 × 50 with three items of at least 40 × 20: the first one removes
  // the third from the group when its size first changes; laid out.
  // Success criteria: The group has two items, the third view is out of
  // the owner, and the layout is done anew for the two: they share the
  // width, (0, 0, 145, 50) and (155, 0, 300, 50).
  // Why it matters: frame_resized() is called during the layout; the loop
  // kept the old item count and used the dropped layout (a null
  // dereference).
  //
  // Given
  View owner({0, 0, 300, 50}, "owner");
  auto* group = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 10.0F)));
  auto* remover = dynamic_cast<RemovesOnResize*>(
      group->add_view(std::make_unique<RemovesOnResize>())->view());
  remover->set_explicit_min_size({40, 20});
  const View* second = add_box(group, {40, 20});
  View* third = add_box(group, {40, 20});
  remover->layout = group;
  remover->victim = third;

  // When
  owner.layout(false);

  // Then
  EXPECT_EQ(group->count_items(), 2);
  EXPECT_EQ(remover->removed.get(), third);
  EXPECT_EQ(third->parent(), nullptr);
  EXPECT_EQ(remover->frame(), (gfx::Rect{0, 0, 145, 50}));
  EXPECT_EQ(second->frame(), (gfx::Rect{155, 0, 300, 50}));
}

// A view with frame events that, when its size first changes, takes the item
// \a victim out of \a layout, destroys it and adds a view of at least
// 40 × 20 in its place.
class ReplacesOnResize : public View {
 public:
  ReplacesOnResize() : View("replacer", ViewFlag::frame_events) {}

  void frame_resized(float /* newWidth*/, float /* newHeight*/) override {
    if (layout != nullptr && victim != nullptr) {
      (void)layout->remove_item(std::exchange(victim, nullptr));
      added = add_box(layout, {40, 20});
    }
  }

  layout::Layout* layout = nullptr;
  layout::LayoutItem* victim = nullptr;
  View* added = nullptr;
};

TEST(GroupLayoutTest, AFrameHookThatReplacesAnItemLaysOutAnew) {
  // What is tested: A horizontal group without spacing in a view of
  // 300 × 50 with a view of at least 40 × 20 and an item whose height
  // depends on its width. The view, when its size first changes, removes
  // and destroys that item and adds a view of at least 40 × 20, so that
  // the group keeps two items; laid out, then widened to 400 and laid out
  // again.
  // Success criteria: The first layout places the new view beside the
  // first one, (0, 0, 150, 50) and (150, 0, 300, 50); the second one
  // shares the 400 pixels between the two.
  // Why it matters: The layout noticed that a frame hook had changed its
  // items only by their count. With the count kept, it placed the new
  // view over the first one and kept the removed item in its lists, and
  // the next layout asked the destroyed item for its height (a use after
  // free).
  //
  // Given
  View owner({0, 0, 300, 50}, "owner");
  auto* group = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 0.0F)));
  auto* replacer = dynamic_cast<ReplacesOnResize*>(
      group->add_view(std::make_unique<ReplacesOnResize>())->view());
  replacer->set_explicit_min_size({40, 20});
  replacer->victim = group->add_item(std::make_unique<WrapItem>());
  replacer->layout = group;

  // When
  owner.layout(false);
  const std::int32_t count = group->count_items();
  View* added = replacer->added;
  ASSERT_NE(added, nullptr);
  const gfx::Rect first = replacer->frame();
  const gfx::Rect second = added->frame();
  owner.resize_to(400, 50);
  owner.relayout();

  // Then
  EXPECT_EQ(count, 2);
  EXPECT_EQ(first, (gfx::Rect{0, 0, 150, 50}));
  EXPECT_EQ(second, (gfx::Rect{150, 0, 300, 50}));
  EXPECT_EQ(replacer->frame(), (gfx::Rect{0, 0, 200, 50}));
  EXPECT_EQ(added->frame(), (gfx::Rect{200, 0, 400, 50}));
}

// A view with frame events that gives \a other a minimum width of 250 when
// its own size next changes.
class WidensOnResize : public View {
 public:
  WidensOnResize() : View("widener", ViewFlag::frame_events) {}

  void frame_resized(float /* newWidth*/, float /* newHeight*/) override {
    if (other != nullptr) {
      std::exchange(other, nullptr)->set_explicit_min_size({250, 10});
    }
  }

  View* other = nullptr;
};

TEST(GridLayoutTest, AFrameHookThatInvalidatesAnAlignedGridLaysOutAnew) {
  // What is tested: Two grids of two columns in two views of 300 × 50,
  // their columns aligned (align_layout_with(horizontal)), both laid out.
  // Then the first view is widened to 400; the item in its first column,
  // when the layout resizes it, gives the item in the first column of
  // the second grid a minimum width of 250.
  // Success criteria: The first grid is laid out with the new columns in
  // the same pass, (0, 0, 250, 50) and (250, 0, 400, 50); the second grid,
  // laid out afterwards in its 300 pixels, gets (0, 0, 250, 50).
  // Why it matters: Aligned grids share the layout of their columns. The
  // hook invalidated it through the second grid while the first one was
  // placing its items, and the first grid read the dropped layout for its
  // next item (a null dereference).
  //
  // Given
  View first({0, 0, 300, 50}, "first");
  View second({0, 0, 300, 50}, "second");
  auto* first_grid = dynamic_cast<layout::GridLayout*>(
      first.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  auto* second_grid = dynamic_cast<layout::GridLayout*>(
      second.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  auto* widener = dynamic_cast<WidensOnResize*>(
      first_grid->add_view(std::make_unique<WidensOnResize>(), 0, 0)->view());
  widener->set_explicit_min_size({10, 10});
  const View* beside = add_cell(first_grid, {10, 10}, 1, 0);
  View* narrow = add_cell(second_grid, {10, 10}, 0, 0);
  (void)add_cell(second_grid, {10, 10}, 1, 0);
  second_grid->align_layout_with(first_grid, layout::Orientation::horizontal);
  first.layout(false);
  second.layout(false);
  widener->other = narrow;

  // When
  first.resize_to(400, 50);
  first.relayout();
  const gfx::Rect widener_frame = widener->frame();
  const gfx::Rect beside_frame = beside->frame();
  second.layout(false);

  // Then
  EXPECT_EQ(widener_frame, (gfx::Rect{0, 0, 250, 50}));
  EXPECT_EQ(beside_frame, (gfx::Rect{250, 0, 400, 50}));
  EXPECT_EQ(narrow->frame(), (gfx::Rect{0, 0, 250, 50}));
}

TEST(GroupLayoutTest, ANestedGroupInvalidatedInALayoutTakesInvalidationsAgain) {
  // What is tested: A view of 300 × 100 with a column of two nested rows,
  // laid out. The first row holds two boxes with a minimum width of 10.
  // The view is widened to 320 and laid out; the view in the second row,
  // when that layout resizes it, gives the first box a minimum width of
  // 250, which invalidates the first row after it was laid out. After
  // that layout the first box gets a minimum width of 200 and the view is
  // laid out again.
  // Success criteria: The second change invalidates the view's layout, and
  // the layout that follows gives the first box its 200 pixels.
  // Why it matters: A layout in progress takes no invalidation, so the
  // column never learned of the first one. The row stayed marked as
  // invalid, and as a layout that is invalid already passes nothing on,
  // every later invalidation ended at it: the view was never laid out
  // again.
  //
  // Given
  View owner({0, 0, 300, 100}, "owner");
  auto* column = dynamic_cast<layout::GroupLayout*>(
      owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::vertical, 0.0F)));
  auto* upper = dynamic_cast<layout::GroupLayout*>(
      column->add_item(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 0.0F)));
  auto* lower = dynamic_cast<layout::GroupLayout*>(
      column->add_item(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 0.0F)));
  View* box = add_box(upper, {10, 10});
  (void)add_box(upper, {10, 10});
  auto* widener = dynamic_cast<WidensOnResize*>(
      lower->add_view(std::make_unique<WidensOnResize>())->view());
  widener->set_explicit_min_size({10, 10});
  owner.layout(false);
  widener->other = box;

  // When
  owner.resize_to(320, 100);
  owner.relayout();
  const bool valid_after_layout = owner.is_layout_valid();
  box->set_explicit_min_size({200, 10});
  const bool valid_after_change = owner.is_layout_valid();
  owner.layout(false);

  // Then
  EXPECT_EQ(widener->other, nullptr);
  EXPECT_TRUE(valid_after_layout);
  EXPECT_FALSE(valid_after_change);
  EXPECT_EQ(box->frame().width(), 200);
}

// An item of at least 20 wide without a height of its own (its minimum and
// maximum height are unset), but with one for its width: 2000 / width pixels.
class WrapOnlyItem : public WrapItem {
 public:
  gfx::Size base_min_size() override { return {20, layout::size_unset}; }

  gfx::Size base_max_size() override {
    return {layout::size_unlimited, layout::size_unset};
  }
};

TEST(GridLayoutTest, AHeightForWidthItemWithoutAHeightOfItsOwnIsLaidOut) {
  // What is tested: A grid in a view of 100 × 300 whose only item has no
  // minimum and no maximum height, but a height for its width
  // (2000 / width); the grid's height for the width 100; laid out.
  // Success criteria: The grid needs 20 pixels for 100; the item gets its
  // 20 pixels, centered in the 300: (0, 140, 100, 160).
  // Why it matters: A row without a limit of its own takes no part in the
  // layout until the heights for the width add one. The layout info was
  // made before that and belonged to a layouter without the row (a null
  // dereference when the row was laid out).
  //
  // Given
  View owner({0, 0, 100, 300}, "owner");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      owner.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  const auto* item = dynamic_cast<WrapOnlyItem*>(
      grid->add_item(std::make_unique<WrapOnlyItem>(), 0, 0));
  float at100 = 0;

  // When
  grid->get_height_for_width(100, &at100, nullptr, nullptr);
  owner.layout(false);

  // Then
  EXPECT_EQ(at100, 20);
  EXPECT_EQ(item->area, (gfx::Rect{0, 140, 100, 160}));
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
  View group_owner({0, 0, 300, 50}, "group");
  auto* group = dynamic_cast<layout::GroupLayout*>(
      group_owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, 10.0F)));
  const View* a = add_box(group, {40, 20}, {FLT_MAX, FLT_MAX});
  const View* b = add_box(group, {60, 20}, {100, layout::size_unlimited});
  View grid_owner({0, 0, 300, 50}, "grid");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      grid_owner.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  grid->set_max_column_width(0, FLT_MAX);
  const View* first = add_cell(grid, {40, 20}, 0, 0);
  View* second = add_cell(grid, {60, 20}, 1, 0);
  second->set_explicit_max_size({100, layout::size_unlimited});
  View* spanning = add_cell(grid, {0, 20}, 0, 1, 2);
  spanning->set_explicit_max_size(
      {std::numeric_limits<float>::quiet_NaN(), layout::size_unlimited});

  // When
  group_owner.layout(false);
  grid_owner.layout(false);

  // Then
  EXPECT_EQ(a->frame(), (gfx::Rect{0, 0, 190, 50}));
  EXPECT_EQ(b->frame(), (gfx::Rect{200, 0, 300, 50}));
  EXPECT_EQ(first->frame(), (gfx::Rect{0, 0, 200, 25}));
  EXPECT_EQ(second->frame(), (gfx::Rect{200, 0, 300, 25}));
  EXPECT_EQ(spanning->frame(), (gfx::Rect{0, 25, 300, 50}));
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
  View group_owner({0, 0, 300, 50}, "group");
  auto* group = dynamic_cast<layout::GroupLayout*>(
      group_owner.set_layout(std::make_unique<layout::GroupLayout>(
          layout::Orientation::horizontal, nan)));
  const View* a = add_box(group, {40, 20});
  const View* b = add_box(group, {40, 20});
  const View* c = add_box(group, {40, 20});
  group->set_item_weight(0, nan);
  group->set_item_weight(1, infinity);
  group->set_item_weight(2, -2);
  View grid_owner({0, 0, 300, 50}, "grid");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      grid_owner.set_layout(std::make_unique<layout::GridLayout>(nan, 0.0F)));
  const View* first = add_cell(grid, {40, 20}, 0, 0);
  const View* second = add_cell(grid, {40, 20}, 1, 0);
  const View* third = add_cell(grid, {40, 20}, 2, 0);
  (void)add_cell(grid, {0, 20}, 0, 1, 3);
  grid->set_column_weight(0, nan);
  grid->set_column_weight(1, infinity);
  grid->set_column_weight(2, -2);

  // When
  group_owner.layout(false);
  grid_owner.layout(false);

  // Then
  EXPECT_EQ(a->frame(), (gfx::Rect{0, 0, 40, 50}));
  EXPECT_EQ(b->frame(), (gfx::Rect{40, 0, 260, 50}));
  EXPECT_EQ(c->frame(), (gfx::Rect{260, 0, 300, 50}));
  EXPECT_EQ(first->frame(), (gfx::Rect{0, 0, 40, 25}));
  EXPECT_EQ(second->frame(), (gfx::Rect{40, 0, 260, 25}));
  EXPECT_EQ(third->frame(), (gfx::Rect{260, 0, 300, 25}));
  EXPECT_TRUE(std::isnan(group->item_weight(0)));
  EXPECT_EQ(grid->column_weight(1), infinity);
}

TEST(GroupLayoutTest, ASpacingThatIsNoNumberKeepsTheOldOne) {
  // What is tested: A group with spacing 4 and a grid with 5 and 6, then NaN
  //   set as each of the three, NaN and 8 set together on the grid, and
  //   infinity on the group.
  // Success criteria: The spacings stay 4, 5 and 6; the grid then has 5 and
  //   8, the group size_unlimited.
  // Why it matters: ADR-138: NaN keeps the old value. A split view did, group
  //   and grid took 0 for it.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  layout::GroupLayout group(layout::Orientation::horizontal, 4);
  layout::GridLayout grid(5, 6);

  // When
  group.set_spacing(nan);
  const float kept = group.spacing();
  grid.set_horizontal_spacing(nan);
  grid.set_vertical_spacing(nan);
  const gfx::Size both(grid.horizontal_spacing(), grid.vertical_spacing());
  grid.set_spacing(nan, 8);
  group.set_spacing(std::numeric_limits<float>::infinity());

  // Then
  EXPECT_EQ(kept, 4);
  EXPECT_EQ(both, (gfx::Size{5, 6}));
  EXPECT_EQ(grid.horizontal_spacing(), 5);
  EXPECT_EQ(grid.vertical_spacing(), 8);
  EXPECT_EQ(group.spacing(), layout::size_unlimited);
}

}  // namespace
