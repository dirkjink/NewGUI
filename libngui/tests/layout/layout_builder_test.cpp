/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/card_view.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;

// A view of exactly \a size, named \a name.
std::unique_ptr<View> fixed(gfx::Size size, std::string_view name) {
  auto view = std::make_unique<View>(name);
  view->set_explicit_size(size);
  return view;
}

TEST(LayoutBuilderTest, ADialogIsBuiltInOneExpression) {
  // What is tested: A window of 300 × 200 laid out by a builder: a
  // column with spacing 5 and insets 10 holding a label of 100 × 20, glue,
  // and a row with spacing 5 of glue and two buttons of 60 × 24; laid out.
  // Success criteria: The builder returns to its parent with end(). The
  // minimum is 150 × 74 (max(100, 60 + 5 + 60 + 5) + 2 · 10 wide,
  // 20 + 5 + 24 + 5 + 2 · 10 high). The label is centered at the top,
  // (100, 10, 200, 30); the glue takes the rest of the height; the row
  // sits at the bottom, its glue pushes the buttons right: cancel (165,
  // 166, 225, 190), ok (230, 166, 290, 190). The views are children of
  // the root view.
  // Why it matters: Haiku applications build their windows this way; the
  // builder must produce the same tree as the layout calls by hand.
  //
  // Given
  Window window({0, 0, 300, 200}, "dialog");
  layout::builder::Group<> builder(&window, layout::Orientation::vertical, 5);

  // When
  layout::builder::Group<> const& ended =
      builder.set_insets(10)
          .add(fixed({100, 20}, "label"))
          .add_glue()
          .add_group(layout::Orientation::horizontal, 5)
          .add_glue()
          .add(fixed({60, 24}, "cancel"))
          .add(fixed({60, 24}, "ok"))
          .end();
  const gfx::Size min = window.root_view()->min_size();
  window.layout(false);
  const View* label = window.find_view("label");
  const View* cancel = window.find_view("cancel");
  const View* ok = window.find_view("ok");

  // Then
  EXPECT_EQ(&ended, &builder);
  EXPECT_EQ(builder.view(), window.root_view());
  EXPECT_EQ(min, (gfx::Size{150, 74}));
  EXPECT_EQ(label->frame(), (gfx::Rect{100, 10, 200, 30}));
  EXPECT_EQ(cancel->frame(), (gfx::Rect{165, 166, 225, 190}));
  EXPECT_EQ(ok->frame(), (gfx::Rect{230, 166, 290, 190}));
  EXPECT_EQ(ok->parent(), window.root_view());
}

TEST(LayoutBuilderTest, GridsHoldNestedGroupsAndGlue) {
  // What is tested: A grid built on a view: views at (0, 0) and (1, 0), a
  // nested row spanning both columns of row 1 with a view in it, glue at
  // (0, 2), column 1 with weight 2.
  // Success criteria: The grid has 2 columns and 3 rows; both cells of
  // row 1 hold the nested group, whose builder has no view of its own;
  // the view in the group is a child of the grid's view; the column
  // weight is set; the view got the panel color.
  // Why it matters: Forms mix grids and groups; nested layouts share the
  // view of the outermost one.
  //
  // Given
  View view({0, 0, 200, 100}, "form");
  layout::builder::Grid<> builder(&view, 5, 5);

  // When
  View* group_view = builder.add(fixed({10, 10}, "left"), 0, 0)
                         .add(fixed({10, 10}, "right"), 1, 0)
                         .add_group(layout::Orientation::horizontal, 0, 0, 1, 2)
                         .add(fixed({30, 10}, "in group"))
                         .view();
  builder.add_glue(0, 2).set_column_weight(1, 2);
  layout::GridLayout* grid = builder;
  const View* in_group = view.find_view("in group");

  // Then
  EXPECT_EQ(grid->count_columns(), 2);
  EXPECT_EQ(grid->count_rows(), 3);
  EXPECT_NE(grid->item_at(0, 1), nullptr);
  EXPECT_EQ(grid->item_at(0, 1), grid->item_at(1, 1));
  EXPECT_EQ(group_view, nullptr);
  EXPECT_EQ(in_group->parent(), &view);
  EXPECT_EQ(grid->column_weight(1), 2);
  EXPECT_EQ(view.view_color(),
            look::Palette::light().get(look::ColorRole::panel_background));
}

TEST(LayoutBuilderTest, CardsShowOnePage) {
  // What is tested: Cards built on a view of 200 × 100 with a page of
  // 50 × 40 and a page of at least 80 × 20; the second made visible; laid
  // out; then a group view added with add_cards() to a group.
  // Success criteria: Only the visible page is shown; the view's minimum
  // is the largest of both pages (80 × 40), so switching does not resize;
  // the visible page fills the view (its maximum is unlimited). add_cards()
  // adds a card view whose builder is on its card layout.
  // Why it matters: Wizards and tab views switch pages this way (CardView
  // in Haiku's BTabView).
  //
  // Given
  View view({0, 0, 200, 100}, "pages");
  View owner({0, 0, 100, 100}, "owner");

  // When
  layout::builder::Cards<>(&view)
      .add(fixed({50, 40}, "first"))
      .add([] {
        auto page = std::make_unique<View>("second");
        page->set_explicit_min_size({80, 20});
        return page;
      }())
      .set_visible_item(1);
  view.layout(false);
  View* card_view = layout::builder::Group<>(&owner).add_cards().view();
  const View* first = view.find_view("first");
  const View* second = view.find_view("second");

  // Then
  EXPECT_TRUE(first->is_hidden());
  EXPECT_FALSE(second->is_hidden());
  EXPECT_EQ(view.min_size(), (gfx::Size{80, 40}));
  EXPECT_EQ(second->frame(), (gfx::Rect{0, 0, 200, 100}));
  ASSERT_NE(card_view, nullptr);
  EXPECT_EQ(card_view->parent(), &owner);
  EXPECT_NE(dynamic_cast<layout::CardView*>(card_view), nullptr);
}

// An item whose height is 1000 / width, as wrapped text.
class WrapItem : public layout::AbstractLayoutItem {
 public:
  explicit WrapItem(float preferred_factor)
      : preferred_factor_(preferred_factor) {}

  bool has_height_for_width() override { return true; }

  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override {
    const float height = std::ceil(1000 / width);
    if (min != nullptr) {
      *min = height;
    }
    if (max != nullptr) {
      *max = layout::size_unlimited;
    }
    if (preferred != nullptr) {
      *preferred = height * preferred_factor_;
    }
  }

  bool is_visible() override { return visible_; }

  void set_visible(bool visible) override { visible_ = visible; }

  gfx::Rect frame() override { return {0, 0, 0, 0}; }

  void set_frame(gfx::Rect /*frame*/) override {}

 private:
  float preferred_factor_;
  bool visible_ = true;
};

TEST(CardLayoutTest, SizesCoverAllPages) {
  // What is tested: A card layout with two pages whose height depends on
  // the width (1000 / width, preferred 2 and 3 times that), asked for
  // the heights at width 100; a page that is not in the layout made
  // visible.
  // Success criteria: The minimum height is 10, the preferred height the
  // largest of the pages, 30 (Haiku took the smallest, 20). A foreign
  // item is ignored: the visible page stays.
  // Why it matters: A card layout must be large enough for every page, or
  // the window resizes when the user switches pages.
  //
  // Given
  View view({0, 0, 100, 100}, "pages");
  auto* cards = dynamic_cast<layout::CardLayout*>(
      view.set_layout(std::make_unique<layout::CardLayout>()));
  layout::LayoutItem* first_page =
      cards->add_item(std::make_unique<WrapItem>(2.0F));
  (void)cards->add_item(std::make_unique<WrapItem>(3.0F));
  WrapItem foreign(1);
  float min = 0;
  float preferred = 0;

  // When
  cards->get_height_for_width(100, &min, nullptr, &preferred);
  cards->set_visible_item(&foreign);

  // Then
  EXPECT_TRUE(cards->has_height_for_width());
  EXPECT_EQ(min, 10);
  EXPECT_EQ(preferred, 30);
  EXPECT_EQ(cards->visible_item(), first_page);
  EXPECT_EQ(cards->visible_index(), 0);
}

// A pop-up menu with the items \a labels, the first marked.
std::unique_ptr<widgets::PopUpMenu> choices(
    std::initializer_list<const char*> labels) {
  auto menu = std::make_unique<widgets::PopUpMenu>("choices");
  for (const char* label : labels) {
    menu->add_item(std::make_unique<widgets::MenuItem>(label, nullptr));
  }
  menu->item_at(0)->set_marked(true);
  return menu;
}

TEST(LayoutBuilderTest, MenuFieldsLineUpInAGrid) {
  // What is tested: A grid on a window of 300 × 200 (spacing 5, no
  // insets) with two menu fields added by add_menu_field(), "Size:" in row
  // 0 and "Orientation:" in row 1; laid out. Then a field's label item
  // asked for again, and the first field removed from its layout.
  // Success criteria: Each field is a child of the root view and spans
  // both columns: its frame begins at x 0 and reaches to the right edge
  // (the menu bar column is unlimited). The labels take column 0, as wide
  // as the wider label; both menu bars begin at the same x (the dividers
  // are equal, column 1's left edge). A label item is handed out once
  // while it lives. Removing the field's items takes the field out of the
  // window, and it can make new items.
  // Why it matters: Forms of several menu fields are aligned this way in
  // Haiku's preferences; the field must follow its two items.
  //
  // Given
  Window window({0, 0, 300, 200}, "form");
  auto size = std::make_unique<widgets::MenuField>(
      "size", "Size:", choices({"Small", "Large"}));
  auto orientation = std::make_unique<widgets::MenuField>(
      "orientation", "Orientation:", choices({"Portrait", "Landscape"}));

  // When
  layout::builder::Grid<>(&window, 5, 5)
      .add_menu_field(std::move(size), 0, 0)
      .add_menu_field(std::move(orientation), 0, 1);
  window.layout(false);
  auto* first = dynamic_cast<widgets::MenuField*>(window.find_view("size"));
  auto* second =
      dynamic_cast<widgets::MenuField*>(window.find_view("orientation"));
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  const auto bar_left = [](widgets::MenuField* field) {
    return field->frame().x0 + field->menu_bar()->frame().x0;
  };
  const std::unique_ptr<layout::LayoutItem> again =
      first->create_label_layout_item();
  auto* grid =
      dynamic_cast<layout::GridLayout*>(window.root_view()->get_layout());
  layout::LayoutItem* column1 = grid->item_at(1, 1);
  const float column1_left = column1->frame().x0;
  const std::unique_ptr<View> removed = grid->remove_view(first);
  const bool new_items = first->create_label_layout_item() != nullptr &&
                         first->create_menu_bar_layout_item() != nullptr;

  // Then
  EXPECT_EQ(second->parent(), window.root_view());
  EXPECT_EQ(grid->count_columns(), 2);
  EXPECT_EQ(grid->count_rows(), 2);
  EXPECT_EQ(second->frame().x0, 0);
  EXPECT_EQ(second->frame().x1, 300);
  EXPECT_EQ(second->divider(), column1_left);
  EXPECT_EQ(bar_left(second), column1_left + 2);
  EXPECT_EQ(again, nullptr);
  EXPECT_EQ(removed.get(), first);
  EXPECT_EQ(first->parent(), nullptr);
  EXPECT_TRUE(new_items);
}

TEST(LayoutBuilderTest, MenusAreBuiltInOneExpression) {
  // What is tested: A menu bar filled by a Menu builder: "File" with
  // New (1, Command+N), Open (2, disabled), a separator and the submenu
  // "Recent" with a.txt (3, marked); "Edit" with Cut (a message 4,
  // Command+X), its item stored with get_item().
  // Success criteria: The bar has File and Edit; File has its four
  // items in order, Open disabled, the separator third, Recent's a.txt
  // marked; New has its shortcut; get_item() gave Cut, whose message is 4.
  // end() leads back from a submenu to its menu and from a menu to the
  // bar's builder.
  // Why it matters: Haiku applications build their menus this way.
  //
  // Given
  widgets::MenuBar bar({0, 0, 300, 20}, "bar");
  widgets::MenuItem* cut = nullptr;

  // When
  layout::builder::Menu<>(&bar)
      .add_menu("File")
      .add_item("New", 1, 'N')
      .add_item("Open", 2)
      .set_enabled(false)
      .add_separator()
      .add_menu("Recent")
      .add_item("a.txt", 3)
      .set_marked(true)
      .end()
      .end()
      .add_menu("Edit")
      .add_item("Cut", std::make_unique<Message>(4), 'X')
      .get_item(cut)
      .end();
  widgets::Menu* file = bar.submenu_at(0);
  ModifierFlags modifiers;

  // Then
  ASSERT_EQ(bar.count_items(), 2);
  ASSERT_NE(file, nullptr);
  EXPECT_EQ(file->name(), "File");
  EXPECT_EQ(bar.submenu_at(1)->name(), "Edit");
  ASSERT_EQ(file->count_items(), 4);
  EXPECT_EQ(file->item_at(0)->label(), "New");
  EXPECT_EQ(file->item_at(0)->shortcut(&modifiers),
            static_cast<std::uint32_t>('N'));
  EXPECT_FALSE(file->item_at(1)->is_enabled());
  EXPECT_NE(dynamic_cast<widgets::SeparatorItem*>(file->item_at(2)), nullptr);
  ASSERT_NE(file->submenu_at(3), nullptr);
  EXPECT_TRUE(file->submenu_at(3)->item_at(0)->is_marked());
  ASSERT_NE(cut, nullptr);
  EXPECT_EQ(cut->label(), "Cut");
  EXPECT_EQ(cut->message()->what, 4U);
}

TEST(LayoutBuilderTest, AFailedMenuAddAddsNothing) {
  // What is tested: A menu bar builder with the submenu "Grid" laid out as
  // a matrix (it refuses items without a frame), filled by the builder:
  // an item that is disabled, marked, given a target and stored with
  // get_item(); a separator; the submenu "Sub" with an item, a nested
  // submenu and a separator, its menu stored with get_menu(); an item for
  // a submenu. Then "After" added to the bar.
  // Success criteria: "Grid" is added and stays empty; get_item() stored
  // nullptr, get_menu() of "Sub" nullptr; the setters of the refused item
  // do nothing; end() returns to the bar's builder, which adds "After"
  // as its second item.
  // Why it matters: The menu builder went on with the refused submenu,
  // which the menu had destroyed (a use-after-free), and set up refused
  // items through a null pointer; the layout builders already cope with
  // failed adds this way.
  //
  // Given
  widgets::MenuBar bar({0, 0, 300, 20}, "bar");
  widgets::Menu* grid = nullptr;
  widgets::Menu* sub = &bar;
  widgets::MenuItem placeholder("placeholder", nullptr);
  widgets::MenuItem* item = &placeholder;

  // When
  layout::builder::Menu<>(&bar)
      .add_menu("Grid", widgets::MenuLayout::in_matrix)
      .get_menu(grid)
      .add_item("a", 1)
      .set_enabled(false)
      .set_marked(true)
      .set_target(Messenger())
      .get_item(item)
      .add_separator()
      .add_menu("Sub")
      .get_menu(sub)
      .add_item("b", 2)
      .set_marked(true)
      .add_menu("Deeper")
      .add_item("c", 3)
      .end()
      .add_separator()
      .end()
      .add_item(std::make_unique<widgets::Menu>("X"))
      .end()
      .add_item("After", 4);

  // Then
  ASSERT_EQ(bar.count_items(), 2);
  EXPECT_EQ(bar.submenu_at(0), grid);
  ASSERT_NE(grid, nullptr);
  EXPECT_EQ(grid->count_items(), 0);
  EXPECT_EQ(item, nullptr);
  EXPECT_EQ(sub, nullptr);
  EXPECT_EQ(bar.item_at(1)->label(), "After");
}

TEST(LayoutBuilderTest, AFailedGridAddAddsNothing) {
  // What is tested: A grid on a window with views in the cells (0, 0) and
  // (2, 1). Added by the grid builder: a text control into (0, 0), a text
  // control whose label cell (1, 1) is free but whose field cell (2, 1) is
  // taken, a menu field into (0, 0), a view into column 2000; a nested
  // group (as layout and as view), grid (as layout and as view), split
  // view and cards into (0, 0), each built on with views, glue, insets
  // and a further nested group before end().
  // Success criteria: None of these adds changes the grid: it keeps its
  // two items and the root view its two children. The builders of the
  // failed nested adds have no layout or view (nullptr), take the views
  // added to them without adding them anywhere, and end() returns to the
  // grid builder. The window still lays out.
  // Why it matters: A taken or out-of-range cell is an easy slip; the
  // grid reports it with nullptr and destroys what it did not add. The
  // builder used the destroyed control and views afterwards (a
  // use-after-free) and handed out builders on them.
  //
  // Given
  Window window({0, 0, 300, 200}, "form");
  layout::builder::Grid<> grid(&window, 5, 5);
  grid.add(std::make_unique<View>("first"), 0, 0)
      .add(std::make_unique<View>("second"), 2, 1);
  const auto field = [] {
    return std::make_unique<widgets::TextField>("text", "Label:", "text",
                                                nullptr);
  };
  layout::GroupLayout* group_layout = nullptr;
  View* group_view = nullptr;
  layout::GridLayout* grid_layout = nullptr;
  layout::SplitView* split_view = nullptr;
  layout::CardLayout* card_layout = nullptr;

  // When
  grid.add_text_control(field(), 0, 0)
      .add_text_control(field(), 1, 1)
      .add_menu_field(std::make_unique<widgets::MenuField>(
                          "menu", "Menu:", choices({"a", "b"})),
                      0, 0)
      .add(std::make_unique<View>("far"), 2000, 0);
  layout::builder::Grid<> const& after_group =
      grid.add_group(layout::Orientation::vertical, 5.0F, 0, 0)
          .get_layout(&group_layout)
          .add(std::make_unique<View>("inner"))
          .add_glue()
          .set_insets(3)
          .add_group(layout::Orientation::horizontal)
          .add(std::make_unique<View>("deeper"))
          .end()
          .end();
  layout::builder::Grid<> const& after_group_view =
      grid.add_group(std::make_unique<layout::GroupView>(), 0, 0)
          .get_view(&group_view)
          .add(std::make_unique<View>("inner"))
          .end();
  layout::builder::Grid<> const& after_grid =
      grid.add_grid(5.0F, 5.0F, 0, 0)
          .get_layout(&grid_layout)
          .add_text_control(field(), 0, 0)
          .add_cards(0, 1)
          .add(std::make_unique<View>("page"))
          .set_visible_item(0)
          .end()
          .end();
  layout::builder::Grid<> const& after_grid_view =
      grid.add_grid(std::make_unique<layout::GridView>(), 0, 0)
          .add(std::make_unique<View>("inner"), 0, 0)
          .end();
  layout::builder::Grid<> const& after_split =
      grid.add_split(std::make_unique<layout::SplitView>(), 0, 0)
          .get_split_view(&split_view)
          .add(std::make_unique<View>("pane"))
          .add_group(layout::Orientation::vertical)
          .add(std::make_unique<View>("inner"))
          .end()
          .set_collapsible(true)
          .end();
  layout::builder::Grid<> const& after_cards =
      grid.add_cards(0, 0)
          .get_layout(&card_layout)
          .add(std::make_unique<View>("page"))
          .add_split(layout::Orientation::horizontal)
          .add(std::make_unique<View>("pane"))
          .end()
          .set_visible_item(0)
          .end();
  window.layout(false);

  // Then
  EXPECT_EQ(grid.layout()->count_items(), 2);
  EXPECT_EQ(window.root_view()->count_children(), 2);
  EXPECT_EQ(window.root_view()->find_view("text"), nullptr);
  EXPECT_EQ(window.root_view()->find_view("menu"), nullptr);
  EXPECT_EQ(group_layout, nullptr);
  EXPECT_EQ(group_view, nullptr);
  EXPECT_EQ(grid_layout, nullptr);
  EXPECT_EQ(split_view, nullptr);
  EXPECT_EQ(card_layout, nullptr);
  EXPECT_EQ(&after_group, &grid);
  EXPECT_EQ(&after_group_view, &grid);
  EXPECT_EQ(&after_grid, &grid);
  EXPECT_EQ(&after_grid_view, &grid);
  EXPECT_EQ(&after_split, &grid);
  EXPECT_EQ(&after_cards, &grid);
}

// Runs every add and setter of a group builder on \a builder, from
// views, items, layouts and views of every kind, and null views.
void fill_group(layout::builder::Group<>& builder) {
  builder.add(std::make_unique<View>("v"))
      .add(std::make_unique<View>("weighted"), 2.0F)
      .add(layout::SpaceLayoutItem::create_glue())
      .add(layout::SpaceLayoutItem::create_glue(), 2.0F)
      .add_group(layout::Orientation::vertical)
      .add(std::make_unique<View>("in group"))
      .end()
      .add_group(std::make_unique<layout::GroupView>())
      .end()
      .add_group(std::unique_ptr<layout::GroupView>())
      .end()
      .add_grid()
      .end()
      .add_grid(std::make_unique<layout::GridView>())
      .end()
      .add_grid(std::unique_ptr<layout::GridView>())
      .end()
      .add_split(layout::Orientation::horizontal)
      .end()
      .add_split(std::unique_ptr<layout::SplitView>())
      .end()
      .add_cards()
      .end()
      .add_cards(std::make_unique<layout::CardLayout>())
      .end()
      .add_cards(std::unique_ptr<layout::CardView>())
      .end()
      .add_glue()
      .add_strut(5)
      .set_insets(1, 2, 3, 4)
      .set_insets(1, 2)
      .set_insets(1)
      .set_explicit_min_size({10, 10})
      .set_explicit_max_size({500, 500})
      .set_explicit_preferred_size({100, 100})
      .set_explicit_alignment({.horizontal = layout::HorizontalAlignment::left,
                               .vertical = layout::VerticalAlignment::top});
}

TEST(LayoutBuilderTest, AGroupBuilderWithoutLayoutOrTargetAddsNothing) {
  // What is tested: Every add and setter of the group builder on a builder
  // without layout, on a builder whose layout has no target view (each
  // add fails), and on a vertical column of a view; nested groups, grids,
  // splits and cards as layouts and as views, and null views. Group
  // builders on a view whose set_layout() refuses (a split view), on a
  // view without a color, on a group view and on no group view.
  // Success criteria: Without layout nothing happens and layout() and
  // view() are nullptr; without a target the layout stays empty; on the
  // view, every add but those of null views lands (13 items, a vertical
  // strut of 5) and the setters reach the layout. A builder on a split
  // view or on no group view has no layout; one on a group view builds
  // its layout; a view without a color keeps none.
  // Why it matters: Builders are chained in one expression; one failed
  // step must neither crash nor leak into other parts of the window.
  //
  // Given
  layout::builder::Group<> without(static_cast<layout::GroupLayout*>(nullptr));
  layout::GroupLayout detached_layout(layout::Orientation::horizontal);
  layout::builder::Group<> detached(&detached_layout);
  View owner({0, 0, 300, 300}, "owner");
  layout::builder::Group<> column(&owner, layout::Orientation::vertical, 0);
  layout::SplitView split;
  View colorless("colorless");
  colorless.set_view_color(std::nullopt);
  layout::GroupView group_view;

  // When
  fill_group(without);
  fill_group(detached);
  fill_group(column);
  const layout::builder::Group<> on_split(static_cast<View*>(&split));
  const layout::builder::Group<> on_colorless(&colorless);
  const layout::builder::Group<> on_group_view(&group_view);
  const layout::builder::Group<> on_no_group_view(
      static_cast<layout::GroupView*>(nullptr));
  owner.layout(true);

  // Then
  EXPECT_EQ(without.layout(), nullptr);
  EXPECT_EQ(without.view(), nullptr);
  EXPECT_EQ(detached_layout.count_items(), 0);
  EXPECT_EQ(detached.view(), nullptr);
  ASSERT_NE(column.layout(), nullptr);
  EXPECT_EQ(column.layout()->count_items(), 13);
  EXPECT_EQ(column.layout()->item_at(12)->min_size(), (gfx::Size{0, 5}));
  EXPECT_EQ(column.layout()->item_weight(1), 2.0F);
  EXPECT_EQ(column.layout()->min_size(), (gfx::Size{10, 10}));
  EXPECT_EQ(on_split.layout(), nullptr);
  EXPECT_FALSE(colorless.view_color().has_value());
  EXPECT_NE(on_colorless.layout(), nullptr);
  EXPECT_EQ(on_group_view.layout(), group_view.group_layout());
  EXPECT_EQ(on_no_group_view.layout(), nullptr);
}

// Runs every add and setter of a grid builder on \a builder; the cells
// (0, 0) .. (4, 4) are expected to be free, so that each add fails a
// second time.
void fill_grid(layout::builder::Grid<>& builder) {
  const auto text = [] {
    return std::make_unique<widgets::TextField>("text", "Text:", "", nullptr);
  };
  const auto menu = [] {
    return std::make_unique<widgets::MenuField>("menu",
                                                "Menu:", choices({"a", "b"}));
  };
  for (int pass = 0; pass < 2; pass++) {
    builder.add(std::make_unique<View>("v"), 0, 0)
        .add(layout::SpaceLayoutItem::create_glue(), 1, 0)
        .add_text_control(text(), 2, 0)
        .add_menu_field(menu(), 0, 1, layout::HorizontalAlignment::right)
        .add_group(layout::Orientation::vertical, 0.0F, 2, 1)
        .end()
        .add_group(std::make_unique<layout::GroupView>(), 3, 1)
        .end()
        .add_grid(0.0F, 0.0F, 0, 2)
        .end()
        .add_grid(std::make_unique<layout::GridView>(), 1, 2)
        .end()
        .add_split(layout::Orientation::horizontal, 0.0F, 2, 2)
        .end()
        .add_cards(3, 2)
        .end()
        .add_cards(std::make_unique<layout::CardLayout>(), 0, 3)
        .end()
        .add_glue(1, 3);
  }
  builder.set_horizontal_spacing(1)
      .set_vertical_spacing(2)
      .set_spacing(3, 4)
      .set_column_weight(0, 2)
      .set_row_weight(0, 3)
      .set_insets(1, 2, 3, 4)
      .set_insets(1, 2)
      .set_insets(1)
      .set_explicit_min_size({10, 10})
      .set_explicit_max_size({500, 500})
      .set_explicit_preferred_size({100, 100})
      .set_explicit_alignment({.horizontal = layout::HorizontalAlignment::left,
                               .vertical = layout::VerticalAlignment::top});
}

TEST(LayoutBuilderTest, ANullWindowViewOrDestinationIsAProgrammingError) {
  // What is tested: Group, grid and card builders made for a null window
  // and for a null view; the getters of the group, grid, split and card
  // builders with a null destination; add_menu_field() and
  // add_text_control() of a grid builder with a null control.
  // Success criteria: A null control adds nothing, as a null view does:
  // the grid stays empty. In a debug build each of the other calls
  // asserts; in a release build the builders have no layout and the
  // getters do nothing.
  // Why it matters: nullptr where an object is required is a programming
  // error, which asserts and is ignored (ADR-138); the builders
  // dereferenced it.
  //
  // Given
  View owner({0, 0, 100, 100}, "owner");
  layout::builder::Grid<> grid(&owner);
  layout::GroupLayout group_layout(layout::Orientation::horizontal);
  layout::builder::Group<> group(&group_layout);
  layout::SplitView split_view;
  layout::builder::Split<> split(&split_view);
  layout::CardLayout card_layout;
  layout::builder::Cards<> cards(&card_layout);
  Window* const no_window = nullptr;
  View* const no_view = nullptr;

  // When
  grid.add_menu_field(nullptr, 0, 0).add_text_control(nullptr, 0, 1);

  // Then
  ASSERT_NE(grid.layout(), nullptr);
  EXPECT_EQ(grid.layout()->count_items(), 0);
#ifdef NDEBUG
  const layout::builder::Group<> group_on_window(no_window);
  const layout::builder::Group<> group_on_view(no_view);
  const layout::builder::Grid<> grid_on_window(no_window);
  const layout::builder::Grid<> grid_on_view(no_view);
  const layout::builder::Cards<> cards_on_window(no_window);
  const layout::builder::Cards<> cards_on_view(no_view);
  group.get_layout(nullptr).get_view(nullptr);
  grid.get_layout(nullptr).get_view(nullptr);
  split.get_view(nullptr).get_split_view(nullptr);
  cards.get_layout(nullptr).get_view(nullptr);

  EXPECT_EQ(group_on_window.layout(), nullptr);
  EXPECT_EQ(group_on_view.layout(), nullptr);
  EXPECT_EQ(grid_on_window.layout(), nullptr);
  EXPECT_EQ(grid_on_view.layout(), nullptr);
  EXPECT_EQ(cards_on_window.layout(), nullptr);
  EXPECT_EQ(cards_on_view.layout(), nullptr);
#else
  EXPECT_DEATH((void)layout::builder::Group<>(no_window), "window is nullptr");
  EXPECT_DEATH((void)layout::builder::Group<>(no_view), "view is nullptr");
  EXPECT_DEATH((void)layout::builder::Grid<>(no_window), "window is nullptr");
  EXPECT_DEATH((void)layout::builder::Grid<>(no_view), "view is nullptr");
  EXPECT_DEATH((void)layout::builder::Cards<>(no_window), "window is nullptr");
  EXPECT_DEATH((void)layout::builder::Cards<>(no_view), "view is nullptr");
  EXPECT_DEATH(group.get_layout(nullptr), "get_layout\\(\\): nullptr");
  EXPECT_DEATH(group.get_view(nullptr), "get_view\\(\\): nullptr");
  EXPECT_DEATH(grid.get_layout(nullptr), "get_layout\\(\\): nullptr");
  EXPECT_DEATH(grid.get_view(nullptr), "get_view\\(\\): nullptr");
  EXPECT_DEATH(split.get_view(nullptr), "get_view\\(\\): nullptr");
  EXPECT_DEATH(split.get_split_view(nullptr), "get_split_view\\(\\): nullptr");
  EXPECT_DEATH(cards.get_layout(nullptr), "get_layout\\(\\): nullptr");
  EXPECT_DEATH(cards.get_view(nullptr), "get_view\\(\\): nullptr");
#endif
}

TEST(LayoutBuilderTest, AGridBuilderFillsFreeCellsOnly) {
  // What is tested: Every add and setter of the grid builder, twice into
  // the same cells, on a builder without layout and on a grid of a view;
  // a text control and a menu field whose label items exist already, and
  // a menu field whose menu bar cell is taken; grid builders on a view
  // that refuses layouts, on a grid view and on no grid view.
  // Success criteria: Without layout nothing happens. On the view the
  // first pass adds 14 items (the text control and the menu field add
  // two each) and the second pass, into taken cells, adds nothing;
  // the setters reach the layout. A control whose label item exists
  // already is not added; a menu field whose menu bar cell is taken is
  // not added at all. A builder on a split view or no grid view has no
  // layout; one on a grid view builds its layout.
  // Why it matters: Grid cells are easily mixed up in a long builder
  // expression; a taken cell must leave the grid as it was.
  //
  // Given
  layout::builder::Grid<> without(static_cast<layout::GridLayout*>(nullptr));
  View owner({0, 0, 300, 300}, "owner");
  layout::builder::Grid<> grid(&owner, 0, 0);
  auto labeled =
      std::make_unique<widgets::TextField>("labeled", "Label:", "", nullptr);
  const std::unique_ptr<layout::LayoutItem> text_label =
      labeled->create_label_layout_item();
  auto labeled_menu = std::make_unique<widgets::MenuField>(
      "labeled menu", "Menu:", choices({"a"}));
  const std::unique_ptr<layout::LayoutItem> menu_label =
      labeled_menu->create_label_layout_item();
  layout::SplitView split;
  layout::GridView grid_view;

  // When
  fill_grid(without);
  fill_grid(grid);
  const std::int32_t filled = grid.layout()->count_items();
  grid.add_text_control(std::move(labeled), 4, 4)
      .add_menu_field(std::move(labeled_menu), 4, 5)
      .add(std::make_unique<View>("blocker"), 5, 6)
      .add_menu_field(
          std::make_unique<widgets::MenuField>("blocked", "B:", choices({"a"})),
          4, 6);
  const layout::builder::Grid<> on_split(static_cast<View*>(&split));
  const layout::builder::Grid<> on_grid_view(&grid_view);
  const layout::builder::Grid<> on_no_grid_view(
      static_cast<layout::GridView*>(nullptr));
  owner.layout(true);

  // Then
  EXPECT_EQ(without.layout(), nullptr);
  EXPECT_EQ(filled, 14);
  EXPECT_EQ(grid.layout()->count_items(), 15);
  EXPECT_EQ(owner.find_view("labeled"), nullptr);
  EXPECT_EQ(owner.find_view("labeled menu"), nullptr);
  EXPECT_EQ(owner.find_view("blocked"), nullptr);
  EXPECT_EQ(grid.layout()->item_at(4, 6), nullptr);
  EXPECT_EQ(grid.layout()->horizontal_spacing(), 3);
  EXPECT_EQ(grid.layout()->vertical_spacing(), 4);
  EXPECT_EQ(grid.layout()->column_weight(0), 2);
  EXPECT_EQ(grid.layout()->row_weight(0), 3);
  EXPECT_EQ(on_split.layout(), nullptr);
  EXPECT_EQ(on_grid_view.layout(), grid_view.grid_layout());
  EXPECT_EQ(on_no_grid_view.layout(), nullptr);
}

// Runs every add and setter of a split builder on \a builder.
void fill_split(layout::builder::Split<>& builder) {
  View* stored = nullptr;
  layout::SplitView* stored_split = nullptr;
  builder.get_view(&stored)
      .get_split_view(&stored_split)
      .add(std::make_unique<View>("v"))
      .add(std::make_unique<View>("weighted"), 2.0F)
      .add(layout::SpaceLayoutItem::create_glue())
      .add(layout::SpaceLayoutItem::create_glue(), 2.0F)
      .add_group(layout::Orientation::vertical)
      .end()
      .add_group(std::make_unique<layout::GroupView>())
      .end()
      .add_group(std::unique_ptr<layout::GroupView>())
      .end()
      .add_grid()
      .end()
      .add_grid(std::make_unique<layout::GridView>())
      .end()
      .add_grid(std::unique_ptr<layout::GridView>())
      .end()
      .add_grid(std::make_unique<layout::GridLayout>())
      .end()
      .add_split(layout::Orientation::vertical)
      .end()
      .add_split(std::unique_ptr<layout::SplitView>())
      .end()
      .add_cards()
      .end()
      .add_cards(std::make_unique<layout::CardLayout>())
      .end()
      .add_cards(std::unique_ptr<layout::CardView>())
      .end()
      .set_collapsible(false)
      .set_collapsible(1, true)
      .set_collapsible(2, 3, true)
      .set_insets(1, 2, 3, 4)
      .set_insets(1, 2)
      .set_insets(1);
}

TEST(LayoutBuilderTest, ASplitBuilderSkipsNullViews) {
  // What is tested: Every add and setter of the split builder on a
  // builder without split view and on a split view; nested groups,
  // grids, splits and cards as layouts and views, and null views.
  // Success criteria: Without a split view nothing happens and the
  // conversion gives nullptr. On the split view every add but those of
  // null views lands (12 items); the collapsible settings reach it (item
  // 0 not collapsible, items 1 to 3 collapsible); the insets are 1.
  // Why it matters: Split panes are built from many parts; a part that
  // is missing must not take the others along.
  //
  // Given
  layout::builder::Split<> without(nullptr);
  layout::SplitView split;
  layout::builder::Split<> builder(&split);

  // When
  fill_split(without);
  fill_split(builder);
  float left = 0;
  left = split.insets().left;

  // Then
  EXPECT_EQ(static_cast<layout::SplitView*>(without), nullptr);
  EXPECT_EQ(static_cast<layout::SplitView*>(builder), &split);
  EXPECT_EQ(split.count_items(), 12);
  EXPECT_FALSE(split.is_collapsible(0));
  EXPECT_TRUE(split.is_collapsible(1));
  EXPECT_TRUE(split.is_collapsible(3));
  EXPECT_FALSE(split.is_collapsible(4));
  EXPECT_EQ(left, 1);
}

// Runs every add and setter of a card builder on \a builder.
void fill_cards(layout::builder::Cards<>& builder) {
  layout::CardLayout* stored = nullptr;
  View* stored_view = nullptr;
  builder.get_layout(&stored)
      .get_view(&stored_view)
      .add(std::make_unique<View>("v"))
      .add(layout::SpaceLayoutItem::create_glue())
      .add_group(layout::Orientation::vertical)
      .end()
      .add_group(std::make_unique<layout::GroupView>())
      .end()
      .add_group(std::unique_ptr<layout::GroupView>())
      .end()
      .add_grid()
      .end()
      .add_grid(std::make_unique<layout::GridView>())
      .end()
      .add_grid(std::unique_ptr<layout::GridView>())
      .end()
      .add_split(layout::Orientation::vertical)
      .end()
      .add_split(std::unique_ptr<layout::SplitView>())
      .end()
      .add_cards()
      .end()
      .add_cards(std::make_unique<layout::CardLayout>())
      .end()
      .add_cards(std::unique_ptr<layout::CardView>())
      .end()
      .set_explicit_min_size({10, 10})
      .set_explicit_max_size({500, 500})
      .set_explicit_preferred_size({100, 100})
      .set_explicit_alignment({.horizontal = layout::HorizontalAlignment::left,
                               .vertical = layout::VerticalAlignment::top})
      .set_visible_item(1);
}

TEST(LayoutBuilderTest, ACardBuilderSkipsNullViews) {
  // What is tested: Every add and setter of the card builder on a builder
  // without layout and on cards of a window; card builders on a view
  // that refuses layouts, on a card view and on no card view; the view
  // of nested cards.
  // Success criteria: Without layout nothing happens and view() is
  // nullptr. On the window every page but the null views lands (9
  // pages, 10 with the nested cards), page 1 is shown and the explicit
  // minimum is kept. A builder on a split view or no card view has no
  // layout; one on a card view builds its layout; nested cards have no
  // view of their own.
  // Why it matters: Card stacks (tab contents, wizards) are filled in one
  // expression; a missing page must not break the others.
  //
  // Given
  layout::builder::Cards<> without(static_cast<layout::CardLayout*>(nullptr));
  Window window({0, 0, 300, 200}, "cards");
  layout::builder::Cards<> cards(&window);
  layout::SplitView split;
  layout::CardView card_view;

  // When
  fill_cards(without);
  fill_cards(cards);
  View* nested_view = &split;
  cards.add_cards(std::make_unique<layout::CardLayout>())
      .get_view(&nested_view)
      .end();
  const layout::builder::Cards<> on_split(static_cast<View*>(&split));
  const layout::builder::Cards<> on_card_view(&card_view);
  const layout::builder::Cards<> on_no_card_view(
      static_cast<layout::CardView*>(nullptr));

  // Then
  EXPECT_EQ(without.view(), nullptr);
  ASSERT_NE(cards.layout(), nullptr);
  EXPECT_EQ(cards.layout()->count_items(), 10);
  EXPECT_EQ(cards.layout()->visible_index(), 1);
  EXPECT_EQ(cards.layout()->min_size().w, 10);
  EXPECT_EQ(nested_view, nullptr);
  EXPECT_EQ(on_split.layout(), nullptr);
  EXPECT_EQ(on_card_view.layout(), card_view.card_layout());
  EXPECT_EQ(on_no_card_view.layout(), nullptr);
}

TEST(LayoutBuilderTest, AMenuBuilderWithoutMenuAddsNothing) {
  // What is tested: Every add of the menu builder on a builder without
  // menu: items, an item for a submenu, items by message and by code, a
  // submenu, a separator; then on a menu: an item for a submenu, an item
  // given a target.
  // Success criteria: Without menu nothing is added, the item builders
  // have no item and the submenu builder no menu. On the menu the
  // submenu item is the menu's last item with the submenu; the target
  // reaches the item.
  // Why it matters: A menu builder may be given no menu (a menu bar that
  // was not created); building on it must be harmless.
  //
  // Given
  layout::builder::Menu<> without(nullptr);
  widgets::Menu menu("menu");
  widgets::MenuItem placeholder("placeholder", nullptr);
  widgets::MenuItem* stored = &placeholder;
  widgets::Menu* stored_menu = &menu;
  Looper looper("target");
  const Messenger target(&looper, &looper);

  // When
  without.add_item(std::make_unique<widgets::MenuItem>("a", nullptr))
      .get_item(stored)
      .add_item(std::make_unique<widgets::Menu>("sub"))
      .add_item("b", std::make_unique<Message>(1U), 'b')
      .add_item("c", 2U)
      .add_menu("submenu")
      .get_menu(stored_menu)
      .end();
  without.add_separator();
  widgets::MenuItem* target_item = nullptr;
  layout::builder::Menu<>(&menu)
      .add_item(std::make_unique<widgets::Menu>("sub"))
      .add_item("d", 3U)
      .set_target(target)
      .get_item(target_item);

  // Then
  EXPECT_EQ(stored, nullptr);
  EXPECT_EQ(stored_menu, nullptr);
  ASSERT_EQ(menu.count_items(), 2);
  EXPECT_NE(menu.submenu_at(0), nullptr);
  ASSERT_NE(target_item, nullptr);
  EXPECT_EQ(target_item->messenger(), target);
}

// Whether \a Builder has an end() to call.
template <typename Builder>
concept has_end = requires(Builder& builder) { builder.end(); };

TEST(LayoutBuilderTest, OnlyANestedBuilderHasEnd) {
  // What is tested: Whether end() can be called on the builders made from
  // a window, view, layout or menu (parent type void*) and on the builders
  // that add_group(), add_grid(), add_split(), add_cards() and add_menu()
  // return.
  // Success criteria: The root builders have no end(); the nested ones of
  // each kind have one.
  // Why it matters: end() on a root builder dereferenced a null parent;
  // the constraint turns that undefined behavior into a compile error
  // (code style analysis 2026-12-20T01-18-36, open question 55).
  static_assert(!has_end<layout::builder::Group<>>);
  static_assert(!has_end<layout::builder::Grid<>>);
  static_assert(!has_end<layout::builder::Split<>>);
  static_assert(!has_end<layout::builder::Cards<>>);
  static_assert(!has_end<layout::builder::Menu<>>);
  static_assert(has_end<layout::builder::Group<layout::builder::Group<>>>);
  static_assert(has_end<layout::builder::Grid<layout::builder::Group<>>>);
  static_assert(has_end<layout::builder::Split<layout::builder::Grid<>>>);
  static_assert(has_end<layout::builder::Cards<layout::builder::Split<>>>);
  static_assert(has_end<layout::builder::Menu<layout::builder::Menu<>>>);
  SUCCEED();
}

}  // namespace
