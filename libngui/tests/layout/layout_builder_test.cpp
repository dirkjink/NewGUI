/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/layout/layout_builder.hpp>

#include <cmath>
#include <initializer_list>
#include <memory>

#include <gtest/gtest.h>

#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/card_view.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

namespace {

using namespace ngui;

// A view of exactly \a size, its pointer in \a stored.
std::unique_ptr<BView> Fixed(gfx::Size size, BView** stored) {
  auto view = std::make_unique<BView>("fixed");
  view->SetExplicitSize(size);
  *stored = view.get();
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
  BWindow window({0, 0, 300, 200}, "dialog");
  BView* label = nullptr;
  BView* cancel = nullptr;
  BView* ok = nullptr;
  layout::builder::Group<> builder(&window, BOrientation::Vertical, 5);

  // When
  layout::builder::Group<>& ended = builder.set_insets(10)
                                        .add(Fixed({100, 20}, &label))
                                        .add_glue()
                                        .add_group(BOrientation::Horizontal, 5)
                                        .add_glue()
                                        .add(Fixed({60, 24}, &cancel))
                                        .add(Fixed({60, 24}, &ok))
                                        .end();
  const gfx::Size min = window.RootView()->MinSize();
  window.Layout(false);

  // Then
  EXPECT_EQ(&ended, &builder);
  EXPECT_EQ(builder.view(), window.RootView());
  EXPECT_EQ(min, (gfx::Size{150, 74}));
  EXPECT_EQ(label->Frame(), (gfx::Rect{100, 10, 200, 30}));
  EXPECT_EQ(cancel->Frame(), (gfx::Rect{165, 166, 225, 190}));
  EXPECT_EQ(ok->Frame(), (gfx::Rect{230, 166, 290, 190}));
  EXPECT_EQ(ok->Parent(), window.RootView());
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
  BView view({0, 0, 200, 100}, "form");
  BView* inGroup = nullptr;
  BView* unused = nullptr;
  layout::builder::Grid<> builder(&view, 5, 5);

  // When
  BView* groupView = builder.add(Fixed({10, 10}, &unused), 0, 0)
                         .add(Fixed({10, 10}, &unused), 1, 0)
                         .add_group(BOrientation::Horizontal, 0, 0, 1, 2)
                         .add(Fixed({30, 10}, &inGroup))
                         .view();
  builder.add_glue(0, 2).set_column_weight(1, 2);
  layout::GridLayout* grid = builder;

  // Then
  EXPECT_EQ(grid->count_columns(), 2);
  EXPECT_EQ(grid->count_rows(), 3);
  EXPECT_NE(grid->item_at(0, 1), nullptr);
  EXPECT_EQ(grid->item_at(0, 1), grid->item_at(1, 1));
  EXPECT_EQ(groupView, nullptr);
  EXPECT_EQ(inGroup->Parent(), &view);
  EXPECT_EQ(grid->column_weight(1), 2);
  EXPECT_EQ(view.ViewColor(), look::Palette::get_default().get(
                                  look::ColorRole::panel_background));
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
  BView view({0, 0, 200, 100}, "pages");
  BView* first = nullptr;
  BView* second = nullptr;
  BView owner({0, 0, 100, 100}, "owner");

  // When
  layout::builder::Cards<>(&view)
      .add(Fixed({50, 40}, &first))
      .add([&] {
        auto page = std::make_unique<BView>("second");
        page->SetExplicitMinSize({80, 20});
        second = page.get();
        return page;
      }())
      .set_visible_item(1);
  view.Layout(false);
  BView* cardView = layout::builder::Group<>(&owner).add_cards().view();

  // Then
  EXPECT_TRUE(first->IsHidden());
  EXPECT_FALSE(second->IsHidden());
  EXPECT_EQ(view.MinSize(), (gfx::Size{80, 40}));
  EXPECT_EQ(second->Frame(), (gfx::Rect{0, 0, 200, 100}));
  ASSERT_NE(cardView, nullptr);
  EXPECT_EQ(cardView->Parent(), &owner);
  EXPECT_NE(dynamic_cast<layout::CardView*>(cardView), nullptr);
}

// An item whose height is 1000 / width, as wrapped text.
class WrapItem : public layout::AbstractLayoutItem {
 public:
  explicit WrapItem(float preferredFactor)
      : fPreferredFactor(preferredFactor) {}

  bool has_height_for_width() override { return true; }

  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override {
    const float height = std::ceil(1000 / width);
    if (min) {
      *min = height;
    }
    if (max) {
      *max = layout::size_unlimited;
    }
    if (preferred) {
      *preferred = height * fPreferredFactor;
    }
  }

  bool is_visible() override { return fVisible; }

  void set_visible(bool visible) override { fVisible = visible; }

  gfx::Rect frame() override { return {0, 0, 0, 0}; }

  void set_frame(gfx::Rect) override {}

 private:
  float fPreferredFactor;
  bool fVisible = true;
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
  BView view({0, 0, 100, 100}, "pages");
  auto* cards = static_cast<layout::CardLayout*>(
      view.SetLayout(std::make_unique<layout::CardLayout>()));
  layout::LayoutItem* firstPage =
      cards->add_item(std::make_unique<WrapItem>(2.0f));
  (void)cards->add_item(std::make_unique<WrapItem>(3.0f));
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
  EXPECT_EQ(cards->visible_item(), firstPage);
  EXPECT_EQ(cards->visible_index(), 0);
}

// A pop-up menu with the items \a labels, the first marked.
std::unique_ptr<widgets::PopUpMenu> Choices(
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
  BWindow window({0, 0, 300, 200}, "form");
  auto size = std::make_unique<widgets::MenuField>(
      "size", "Size:", Choices({"Small", "Large"}));
  auto orientation = std::make_unique<widgets::MenuField>(
      "orientation", "Orientation:", Choices({"Portrait", "Landscape"}));
  widgets::MenuField* first = size.get();
  widgets::MenuField* second = orientation.get();

  // When
  layout::builder::Grid<>(&window, 5, 5)
      .add_menu_field(std::move(size), 0, 0)
      .add_menu_field(std::move(orientation), 0, 1);
  window.Layout(false);
  const auto barLeft = [](widgets::MenuField* field) {
    return field->Frame().x0 + field->menu_bar()->Frame().x0;
  };
  const std::unique_ptr<layout::LayoutItem> again =
      first->create_label_layout_item();
  layout::GridLayout* grid =
      static_cast<layout::GridLayout*>(window.RootView()->GetLayout());
  layout::LayoutItem* column1 = grid->item_at(1, 1);
  const float column1Left = column1->frame().x0;
  std::unique_ptr<BView> removed = grid->remove_view(first);
  const bool newItems = first->create_label_layout_item() != nullptr &&
                        first->create_menu_bar_layout_item() != nullptr;

  // Then
  EXPECT_EQ(second->Parent(), window.RootView());
  EXPECT_EQ(grid->count_columns(), 2);
  EXPECT_EQ(grid->count_rows(), 2);
  EXPECT_EQ(second->Frame().x0, 0);
  EXPECT_EQ(second->Frame().x1, 300);
  EXPECT_EQ(second->divider(), column1Left);
  EXPECT_EQ(barLeft(second), column1Left + 2);
  EXPECT_EQ(again, nullptr);
  EXPECT_EQ(removed.get(), first);
  EXPECT_EQ(first->Parent(), nullptr);
  EXPECT_TRUE(newItems);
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
      .add_item("Cut", std::make_unique<BMessage>(4), 'X')
      .get_item(cut)
      .end();
  widgets::Menu* file = bar.submenu_at(0);
  BModifierFlags modifiers;

  // Then
  ASSERT_EQ(bar.count_items(), 2);
  ASSERT_NE(file, nullptr);
  EXPECT_EQ(file->Name(), "File");
  EXPECT_EQ(bar.submenu_at(1)->Name(), "Edit");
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
  EXPECT_EQ(cut->Message()->what, 4u);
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
      .set_target(BMessenger())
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
  BWindow window({0, 0, 300, 200}, "form");
  layout::builder::Grid<> grid(&window, 5, 5);
  grid.add(std::make_unique<BView>("first"), 0, 0)
      .add(std::make_unique<BView>("second"), 2, 1);
  const auto field = [] {
    return std::make_unique<widgets::TextField>("text", "Label:", "text",
                                                nullptr);
  };
  layout::GroupLayout* groupLayout = nullptr;
  BView* groupView = nullptr;
  layout::GridLayout* gridLayout = nullptr;
  layout::SplitView* splitView = nullptr;
  layout::CardLayout* cardLayout = nullptr;

  // When
  grid.add_text_control(field(), 0, 0)
      .add_text_control(field(), 1, 1)
      .add_menu_field(std::make_unique<widgets::MenuField>(
                          "menu", "Menu:", Choices({"a", "b"})),
                      0, 0)
      .add(std::make_unique<BView>("far"), 2000, 0);
  layout::builder::Grid<>& afterGroup =
      grid.add_group(BOrientation::Vertical, 5.0f, 0, 0)
          .get_layout(&groupLayout)
          .add(std::make_unique<BView>("inner"))
          .add_glue()
          .set_insets(3)
          .add_group(BOrientation::Horizontal)
          .add(std::make_unique<BView>("deeper"))
          .end()
          .end();
  layout::builder::Grid<>& afterGroupView =
      grid.add_group(std::make_unique<layout::GroupView>(), 0, 0)
          .get_view(&groupView)
          .add(std::make_unique<BView>("inner"))
          .end();
  layout::builder::Grid<>& afterGrid = grid.add_grid(5.0f, 5.0f, 0, 0)
                                           .get_layout(&gridLayout)
                                           .add_text_control(field(), 0, 0)
                                           .add_cards(0, 1)
                                           .add(std::make_unique<BView>("page"))
                                           .set_visible_item(0)
                                           .end()
                                           .end();
  layout::builder::Grid<>& afterGridView =
      grid.add_grid(std::make_unique<layout::GridView>(), 0, 0)
          .add(std::make_unique<BView>("inner"), 0, 0)
          .end();
  layout::builder::Grid<>& afterSplit =
      grid.add_split(std::make_unique<layout::SplitView>(), 0, 0)
          .get_split_view(&splitView)
          .add(std::make_unique<BView>("pane"))
          .add_group(BOrientation::Vertical)
          .add(std::make_unique<BView>("inner"))
          .end()
          .set_collapsible(true)
          .end();
  layout::builder::Grid<>& afterCards =
      grid.add_cards(0, 0)
          .get_layout(&cardLayout)
          .add(std::make_unique<BView>("page"))
          .add_split(BOrientation::Horizontal)
          .add(std::make_unique<BView>("pane"))
          .end()
          .set_visible_item(0)
          .end();
  window.Layout(false);

  // Then
  EXPECT_EQ(grid.layout()->count_items(), 2);
  EXPECT_EQ(window.RootView()->CountChildren(), 2);
  EXPECT_EQ(window.RootView()->FindView("text"), nullptr);
  EXPECT_EQ(window.RootView()->FindView("menu"), nullptr);
  EXPECT_EQ(groupLayout, nullptr);
  EXPECT_EQ(groupView, nullptr);
  EXPECT_EQ(gridLayout, nullptr);
  EXPECT_EQ(splitView, nullptr);
  EXPECT_EQ(cardLayout, nullptr);
  EXPECT_EQ(&afterGroup, &grid);
  EXPECT_EQ(&afterGroupView, &grid);
  EXPECT_EQ(&afterGrid, &grid);
  EXPECT_EQ(&afterGridView, &grid);
  EXPECT_EQ(&afterSplit, &grid);
  EXPECT_EQ(&afterCards, &grid);
}

}  // namespace
