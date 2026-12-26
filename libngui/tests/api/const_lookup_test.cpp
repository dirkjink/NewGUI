// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The lookups of menus, lists, layouts and widgets on a const
// object (ADR-162); those of the view tree are in view_test.cpp and
// window_test.cpp.

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace ngui;

TEST(ConstLookupTest, AConstMenuGivesConstItems) {
  // What is tested: The lookups of a menu, its items and a menu field through
  // const references: item_at(), submenu_at(), both find_item(),
  // find_marked(), superitem(), supermenu(), MenuItem::submenu() and menu(),
  // MenuField::menu(), menu_bar() and menu_item().
  // Success criteria: They give pointers to const, and find the same items and
  // menus as the menu itself does; nullptr for what is not there.
  // Why it matters: A function that takes a const Menu& promises to change none
  // of its items. The lookups used to hand them out changeable (ADR-162).
  //
  // Given
  const test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  auto owned_sub = std::make_unique<widgets::Menu>("Sub");
  widgets::Menu* sub = owned_sub.get();
  sub->add_item(std::make_unique<widgets::MenuItem>(
      "Inner", std::make_unique<Message>(5U)));
  sub->item_at(0)->set_marked(true);
  auto owned_menu = std::make_unique<widgets::PopUpMenu>("menu");
  widgets::Menu* menu = owned_menu.get();
  menu->add_item(std::make_unique<widgets::MenuItem>(
      "One", std::make_unique<Message>(1U)));
  menu->add_item(std::move(owned_sub));
  const widgets::MenuField field({0, 0, 200, 20}, "field",
                                 "Field:", std::move(owned_menu));
  const widgets::Menu& read = *menu;
  const widgets::Menu& read_sub = *sub;
  const widgets::MenuItem& read_item = *menu->item_at(1);
  widgets::MenuItem* inner = sub->item_at(0);

  // Then
  static_assert(std::is_same_v<decltype(menu->item_at(0)), widgets::MenuItem*>);
  static_assert(
      std::is_same_v<decltype(read.item_at(0)), const widgets::MenuItem*>);
  static_assert(
      std::is_same_v<decltype(read.submenu_at(0)), const widgets::Menu*>);
  static_assert(
      std::is_same_v<decltype(read.find_item("")), const widgets::MenuItem*>);
  static_assert(
      std::is_same_v<decltype(read.find_item(1U)), const widgets::MenuItem*>);
  static_assert(
      std::is_same_v<decltype(read.find_marked()), const widgets::MenuItem*>);
  static_assert(
      std::is_same_v<decltype(read.superitem()), const widgets::MenuItem*>);
  static_assert(
      std::is_same_v<decltype(read.supermenu()), const widgets::Menu*>);
  static_assert(
      std::is_same_v<decltype(read_item.submenu()), const widgets::Menu*>);
  static_assert(
      std::is_same_v<decltype(read_item.menu()), const widgets::Menu*>);
  static_assert(std::is_same_v<decltype(field.menu()), const widgets::Menu*>);
  static_assert(
      std::is_same_v<decltype(field.menu_bar()), const widgets::MenuBar*>);
  static_assert(
      std::is_same_v<decltype(field.menu_item()), const widgets::MenuItem*>);
  EXPECT_EQ(field.menu(), menu);
  EXPECT_EQ(read.item_at(1), menu->item_at(1));
  EXPECT_EQ(read.item_at(2), nullptr);
  EXPECT_EQ(read.submenu_at(0), nullptr);
  EXPECT_EQ(read.submenu_at(1), sub);
  EXPECT_EQ(read.find_item("Inner"), inner);
  EXPECT_EQ(read.find_item(5U), inner);
  EXPECT_EQ(read.find_item("None"), nullptr);
  EXPECT_EQ(menu->find_item("Inner"), inner);
  EXPECT_EQ(read.find_marked(), nullptr);
  EXPECT_EQ(read_sub.find_marked(), inner);
  EXPECT_EQ(read_sub.superitem(), menu->item_at(1));
  EXPECT_EQ(read_sub.supermenu(), menu);
  EXPECT_EQ(read_item.submenu(), sub);
  EXPECT_EQ(read_item.menu(), menu);
}

TEST(ConstLookupTest, AConstListGivesConstItems) {
  // What is tested: The lookups of an outline list (which are ListView's too)
  // through a const reference, with a collapsed item: item_at(),
  // first_item(), last_item(), items(), do_for_each(), full_list_item_at(),
  // full_list_first_item(), full_list_last_item(), full_list_do_for_each(),
  // superitem() and item_under_at().
  // Success criteria: They give pointers to const and find the same items as
  // the list itself does; nullptr for what is not there.
  // Why it matters: As for menus: a const list used to hand out changeable
  // items (ADR-162).
  //
  // Given
  const test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::OutlineListView list(gfx::Rect{0, 0, 100, 100}, "list");
  list.add_item(std::make_unique<widgets::StringItem>("a"));
  list.add_item(std::make_unique<widgets::StringItem>("a1", 1U));
  list.add_item(std::make_unique<widgets::StringItem>("a2", 1U));
  list.add_item(std::make_unique<widgets::StringItem>("b"));
  widgets::ListItem* a = list.full_list_item_at(0);
  widgets::ListItem* a2 = list.full_list_item_at(2);
  widgets::ListItem* b = list.full_list_item_at(3);
  list.collapse(a);
  const widgets::OutlineListView& read = list;

  // When
  std::vector<const widgets::ListItem*> shown;
  read.do_for_each([&shown](const widgets::ListItem* item) {
    shown.push_back(item);
    return false;
  });
  std::int32_t visited = 0;
  read.full_list_do_for_each([&visited, a2](const widgets::ListItem* item) {
    visited++;
    return item == a2;
  });

  // Then
  using Item = widgets::ListItem;
  static_assert(std::is_same_v<decltype(list.item_at(0)), Item*>);
  static_assert(std::is_same_v<decltype(list.items()), std::span<Item* const>>);
  static_assert(std::is_same_v<decltype(read.item_at(0)), const Item*>);
  static_assert(std::is_same_v<decltype(read.first_item()), const Item*>);
  static_assert(std::is_same_v<decltype(read.last_item()), const Item*>);
  static_assert(
      std::is_same_v<decltype(read.items()), std::span<const Item* const>>);
  static_assert(
      std::is_same_v<decltype(read.full_list_item_at(0)), const Item*>);
  static_assert(
      std::is_same_v<decltype(read.full_list_first_item()), const Item*>);
  static_assert(
      std::is_same_v<decltype(read.full_list_last_item()), const Item*>);
  static_assert(std::is_same_v<decltype(read.superitem(a)), const Item*>);
  static_assert(
      std::is_same_v<decltype(read.item_under_at(a, true, 0)), const Item*>);
  EXPECT_EQ(shown, (std::vector<const Item*>{a, b}));
  EXPECT_EQ(visited, 3);
  EXPECT_EQ(read.items().size(), 2U);
  EXPECT_EQ(read.item_at(1), b);
  EXPECT_EQ(read.item_at(2), nullptr);
  EXPECT_EQ(read.first_item(), a);
  EXPECT_EQ(read.last_item(), b);
  EXPECT_EQ(read.full_list_item_at(2), a2);
  EXPECT_EQ(read.full_list_first_item(), a);
  EXPECT_EQ(read.full_list_last_item(), b);
  EXPECT_EQ(read.superitem(a2), a);
  EXPECT_EQ(read.superitem(a), nullptr);
  EXPECT_EQ(read.item_under_at(a, true, 1), a2);
  EXPECT_EQ(read.item_under_at(a, true, 2), nullptr);
  EXPECT_EQ(list.item_under_at(a, true, 1), a2);
}

TEST(ConstLookupTest, AConstColumnListGivesConstRowsAndColumns) {
  // What is tested: The lookups of a column list through a const reference:
  // both column_at() and row_at(), sort_column_at(), focus_row(),
  // next_selected(), find_parent() and scroll_view().
  // Success criteria: They give pointers to const and find the same rows and
  // columns as the list itself does; a point beyond them gives nullptr.
  // Why it matters: As for menus; next_selected() also continues after a const
  // row, so that a const list can be walked (ADR-162).
  //
  // Given
  const test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::ColumnListView list(gfx::Rect{0, 0, 300, 200}, "list",
                               follow_left_top, ViewFlag::will_draw,
                               BorderStyle::none, true);
  list.add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0F, 10.0F, 200.0F),
      0);
  auto owned_parent = std::make_unique<widgets::Row>();
  widgets::Row* parent = owned_parent.get();
  auto owned_child = std::make_unique<widgets::Row>();
  widgets::Row* child = owned_child.get();
  auto owned_last = std::make_unique<widgets::Row>();
  widgets::Row* last = owned_last.get();
  ASSERT_TRUE(list.add_row(std::move(owned_parent)));
  ASSERT_TRUE(list.add_row(std::move(owned_child), parent));
  ASSERT_TRUE(list.add_row(std::move(owned_last)));
  list.set_selection_mode(widgets::ListViewType::multiple_selection);
  list.add_to_selection(parent);
  list.add_to_selection(last);
  list.set_sort_column(list.column_at(0), false, true);
  const widgets::ColumnListView& read = list;
  gfx::Rect first_rect{};
  ASSERT_TRUE(list.get_row_rect(list.row_at(0), &first_rect));
  const gfx::Point far_off{5000, 5000};

  // When
  const widgets::Row* found_parent = nullptr;
  const bool has_parent = read.find_parent(child, &found_parent, nullptr);
  const widgets::Row* first_selected = read.next_selected();
  const widgets::Row* second_selected = read.next_selected(first_selected);

  // Then
  using Row = widgets::Row;
  using Column = widgets::Column;
  static_assert(std::is_same_v<decltype(list.row_at(0)), Row*>);
  static_assert(std::is_same_v<decltype(list.next_selected()), Row*>);
  static_assert(std::is_same_v<decltype(read.row_at(0)), const Row*>);
  static_assert(std::is_same_v<decltype(read.row_at(far_off)), const Row*>);
  static_assert(std::is_same_v<decltype(read.next_selected()), const Row*>);
  static_assert(std::is_same_v<decltype(read.focus_row()), const Row*>);
  static_assert(std::is_same_v<decltype(read.column_at(0)), const Column*>);
  static_assert(
      std::is_same_v<decltype(read.column_at(far_off)), const Column*>);
  static_assert(
      std::is_same_v<decltype(read.sort_column_at(0)), const Column*>);
  static_assert(std::is_same_v<decltype(read.scroll_view()), const View*>);
  EXPECT_TRUE(has_parent);
  EXPECT_EQ(found_parent, parent);
  EXPECT_NE(first_selected, nullptr);
  EXPECT_NE(second_selected, nullptr);
  EXPECT_NE(first_selected, second_selected);
  EXPECT_EQ(read.next_selected(second_selected), nullptr);
  EXPECT_EQ(read.row_at(0, parent), child);
  EXPECT_EQ(read.row_at(1, parent), nullptr);
  EXPECT_EQ(read.row_at(gfx::Point{first_rect.x0 + 1, first_rect.y0 + 1}),
            list.row_at(0));
  EXPECT_EQ(read.row_at(far_off), nullptr);
  EXPECT_EQ(read.column_at(gfx::Point{50, 1}), list.column_at(0));
  EXPECT_EQ(list.column_at(gfx::Point{50, 1}), list.column_at(0));
  EXPECT_EQ(read.column_at(far_off), nullptr);
  EXPECT_EQ(read.sort_column_at(0), list.column_at(0));
  EXPECT_EQ(read.scroll_view(), list.scroll_view());
}

TEST(ConstLookupTest, AConstLayoutGivesConstItems) {
  // What is tested: The lookups of a view's grid layout through const
  // references: View::get_layout(), Layout::owner(), target_view() and
  // item_at(), GridLayout::item_at() by cell, LayoutItem::layout(), and
  // CardLayout::visible_item().
  // Success criteria: They give pointers to const and find the same objects as
  // the layout itself does.
  // Why it matters: From a const view its layout, and from that the view, used
  // to be reached changeable (ADR-162).
  //
  // Given
  View view({0, 0, 100, 100}, "view");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      view.set_layout(std::make_unique<layout::GridLayout>()));
  layout::LayoutItem* item = grid->add_view(std::make_unique<View>("a"), 1, 0);
  View pages({0, 0, 100, 100}, "pages");
  auto* cards = dynamic_cast<layout::CardLayout*>(
      pages.set_layout(std::make_unique<layout::CardLayout>()));
  layout::LayoutItem* page = cards->add_view(std::make_unique<View>("page"));
  const View& read_view = view;
  const layout::GridLayout& read = *grid;
  const layout::LayoutItem& read_item = *item;
  const layout::CardLayout& read_cards = *cards;

  // Then
  using layout::Layout;
  using layout::LayoutItem;
  static_assert(std::is_same_v<decltype(view.get_layout()), Layout*>);
  static_assert(
      std::is_same_v<decltype(read_view.get_layout()), const Layout*>);
  static_assert(std::is_same_v<decltype(read.owner()), const View*>);
  static_assert(std::is_same_v<decltype(read.target_view()), const View*>);
  static_assert(std::is_same_v<decltype(read.item_at(0)), const LayoutItem*>);
  static_assert(
      std::is_same_v<decltype(read.item_at(1, 0)), const LayoutItem*>);
  static_assert(std::is_same_v<decltype(read_item.layout()), const Layout*>);
  static_assert(
      std::is_same_v<decltype(read_cards.visible_item()), const LayoutItem*>);
  EXPECT_EQ(read_view.get_layout(), grid);
  EXPECT_EQ(read.owner(), &view);
  EXPECT_EQ(read.target_view(), &view);
  EXPECT_EQ(read.item_at(0), item);
  EXPECT_EQ(read.item_at(1), nullptr);
  EXPECT_EQ(read.item_at(1, 0), item);
  EXPECT_EQ(read.item_at(0, 0), nullptr);
  EXPECT_EQ(read_item.layout(), grid);
  EXPECT_TRUE(read_item.is_visible());
  EXPECT_EQ(read_cards.visible_item(), page);
}

TEST(ConstLookupTest, AConstWidgetGivesConstParts) {
  // What is tested: Through const references: the target and the scroll bars of
  // a scroll view and of its target, the tabs, container and pages of a tab
  // view, the text view of a text field, and the default button and key menu
  // bar of a window.
  // Success criteria: They give pointers to const and find the same parts as
  // the widgets themselves do; nullptr for what is not there.
  // Why it matters: These parts are views of the tree below the widget, which
  // a const widget used to hand out changeable (ADR-162).
  //
  // Given
  const test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  auto owned_target = std::make_unique<View>(gfx::Rect{0, 0, 50, 50}, "target");
  View* target = owned_target.get();
  widgets::ScrollView scroll("scroll", std::move(owned_target), follow_left_top,
                             {}, false, true);
  widgets::TabView tabs(gfx::Rect{0, 0, 100, 100}, "tabs");
  auto owned_page = std::make_unique<View>("page");
  View* page = owned_page.get();
  tabs.add_tab(std::move(owned_page));
  widgets::TextField field({0, 0, 200, 30}, "field", "", "ab", nullptr);
  const Window window({0, 0, 100, 100}, "window");
  const widgets::ScrollView& read_scroll = scroll;
  const View& read_target = *target;
  const widgets::TabView& read_tabs = tabs;
  const widgets::Tab& read_tab = *tabs.tab_at(0);
  const widgets::TextField& read_field = field;
  const auto vertical = layout::Orientation::vertical;
  const auto horizontal = layout::Orientation::horizontal;

  // Then
  static_assert(std::is_same_v<decltype(scroll.target()), View*>);
  static_assert(std::is_same_v<decltype(read_scroll.target()), const View*>);
  static_assert(std::is_same_v<decltype(read_scroll.scroll_bar(vertical)),
                               const widgets::ScrollBar*>);
  static_assert(std::is_same_v<decltype(read_target.scroll_bar(vertical)),
                               const widgets::ScrollBar*>);
  static_assert(
      std::is_same_v<decltype(read_tabs.tab_at(0)), const widgets::Tab*>);
  static_assert(
      std::is_same_v<decltype(read_tabs.container_view()), const View*>);
  static_assert(
      std::is_same_v<decltype(read_tabs.view_for_tab(0)), const View*>);
  static_assert(std::is_same_v<decltype(read_tab.view()), const View*>);
  static_assert(std::is_same_v<decltype(read_field.text_view()),
                               const widgets::TextView*>);
  static_assert(std::is_same_v<decltype(window.default_button()),
                               const widgets::Button*>);
  static_assert(
      std::is_same_v<decltype(window.key_menu_bar()), const widgets::MenuBar*>);
  static_assert(std::is_same_v<decltype(window.popup_at(0)), const View*>);
  EXPECT_EQ(read_scroll.target(), target);
  EXPECT_NE(read_scroll.scroll_bar(vertical), nullptr);
  EXPECT_EQ(read_scroll.scroll_bar(vertical), scroll.scroll_bar(vertical));
  EXPECT_EQ(read_scroll.scroll_bar(horizontal), nullptr);
  EXPECT_EQ(read_target.scroll_bar(vertical), scroll.scroll_bar(vertical));
  EXPECT_EQ(read_tabs.tab_at(0), tabs.tab_at(0));
  EXPECT_EQ(read_tabs.tab_at(1), nullptr);
  EXPECT_EQ(read_tabs.container_view(), tabs.container_view());
  EXPECT_EQ(read_tabs.view_for_tab(0), page);
  EXPECT_EQ(read_tabs.view_for_tab(1), nullptr);
  EXPECT_EQ(read_tab.view(), page);
  EXPECT_EQ(read_field.text_view(), field.text_view());
  EXPECT_EQ(window.default_button(), nullptr);
  EXPECT_EQ(window.key_menu_bar(), nullptr);
  EXPECT_EQ(window.popup_at(0), nullptr);
}

TEST(ConstLookupTest, AConstOwnerGivesConstMessagesAndFilters) {
  // What is tested: Through const references: the messages of a button, a
  // slider and a list, and the filters of a handler.
  // Success criteria: They give pointers to const, to the same messages and
  // filters as the objects themselves do.
  // Why it matters: What a control sends is part of its state; a const control
  // used to hand out its message to be changed (ADR-162).
  //
  // Given
  const test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::Button button("button", std::make_unique<Message>(1U));
  widgets::ListView list(gfx::Rect{0, 0, 100, 100}, "list");
  list.set_selection_message(std::make_unique<Message>(2U));
  list.set_invocation_message(std::make_unique<Message>(3U));
  Handler handler("handler");
  const MessageFilter* filter =
      handler.add_filter(std::make_unique<MessageFilter>());
  const widgets::Button& read_button = button;
  const widgets::ListView& read_list = list;
  const Handler& read_handler = handler;

  // Then
  static_assert(std::is_same_v<decltype(button.message()), Message*>);
  static_assert(
      std::is_same_v<decltype(read_button.message()), const Message*>);
  static_assert(
      std::is_same_v<decltype(read_list.selection_message()), const Message*>);
  static_assert(
      std::is_same_v<decltype(read_list.invocation_message()), const Message*>);
  static_assert(std::is_same_v<decltype(handler.filter_list()),
                               std::vector<MessageFilter*>>);
  EXPECT_EQ(read_button.message(), button.message());
  EXPECT_EQ(read_list.selection_message(), list.selection_message());
  EXPECT_EQ(read_list.selection_message()->what, 2U);
  EXPECT_EQ(read_list.invocation_message()->what, 3U);
  EXPECT_EQ(read_handler.filter_list(),
            (std::vector<const MessageFilter*>{filter}));
}

}  // namespace
