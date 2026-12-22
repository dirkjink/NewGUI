/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/recording_looper.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;

std::unique_ptr<widgets::MenuItem> item(std::string_view label,
                                        std::uint32_t what) {
  return std::make_unique<widgets::MenuItem>(label,
                                             std::make_unique<Message>(what));
}

TEST(MenuItemTest, AMatrixMenuKeepsTheFramesItWasGiven) {
  // What is tested: A menu made for a matrix (name, width, height) with
  // an item added at (10, 5)-(60, 25) and a submenu at (0, 30)-(50, 50);
  // an item added by index; no item. A column menu given an item with a
  // frame, and no item; the matrix's preferred width alone.
  // Success criteria: The matrix takes the items with frames and keeps
  // them where they were put; its preferred size reaches to their right
  // and bottom edges (60 × 50), also asked for the width alone. It refuses
  // an item by index and no item; the column menu refuses an item with a
  // frame and no item.
  // Why it matters: Haiku's B_ITEMS_IN_MATRIX menus (e.g. a palette of
  // colors) place each item themselves; the other layouts place items.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Menu matrix("matrix", 0, 0);
  auto owned = item("First", 1);
  widgets::MenuItem* first = owned.get();
  auto sub = std::make_unique<widgets::Menu>("Sub");
  sub->add_item(item("Inner", 2));
  widgets::Menu column("column");

  // When
  const bool with_frame =
      matrix.add_item(std::move(owned), gfx::Rect{10, 5, 60, 25});
  const bool submenu_with_frame =
      matrix.add_item(std::move(sub), gfx::Rect{0, 30, 50, 50});
  const bool by_index = matrix.add_item(item("Third", 3), 0);
  const bool none = matrix.add_item(std::unique_ptr<widgets::MenuItem>(),
                                    gfx::Rect{0, 0, 1, 1});
  float width = 0;
  float height = 0;
  matrix.get_preferred_size(&width, &height);
  float width_only = 0;
  matrix.get_preferred_size(&width_only, nullptr);
  const bool in_column = column.add_item(item("x", 4), gfx::Rect{0, 0, 9, 9});
  const bool none_in_column =
      column.add_item(std::unique_ptr<widgets::MenuItem>());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(with_frame);
  EXPECT_TRUE(submenu_with_frame);
  EXPECT_FALSE(by_index);
  EXPECT_FALSE(none);
  EXPECT_FALSE(in_column);
  EXPECT_FALSE(none_in_column);
  EXPECT_EQ(width_only, 60);
  EXPECT_EQ(matrix.count_items(), 2);
  EXPECT_EQ(matrix.layout(), widgets::MenuLayout::in_matrix);
  EXPECT_EQ(first->frame(), (gfx::Rect{10, 5, 60, 25}));
  EXPECT_EQ(matrix.item_at(1)->label(), "Sub");
  EXPECT_EQ(width, 60);
  EXPECT_EQ(height, 50);
  EXPECT_EQ(column.count_items(), 0);
}

TEST(MenuItemTest, MenusHaveTheListFunctionsOfListView) {
  // What is tested: A column menu: add_list() of "A" and "B" without an
  // index, then of "C" and nothing; has_item() of "A", of an item of
  // another menu and of nullptr; replace_item() of index 1 by "D", of
  // index 5, and with nullptr; make_empty(). A matrix menu with "M" at
  // (10, 5)-(60, 25): replace_item() of index 0 by "N".
  // Success criteria: add_list() appends "A" and "B" and refuses the list
  // holding nothing (no "C"). has_item() finds "A" only. replace_item()
  // gives "B" back and puts "D" in its place; index 5 and nullptr give
  // nullptr and change nothing. make_empty() leaves no items. In the
  // matrix "N" takes the frame of "M".
  // Why it matters: Menu lacked make_empty(), has_item(), replace_item()
  // and add_list() without an index, which ListView has (API consistency
  // analysis 2026-12-16T15-02-14, finding 79); ported code filled one and not
  // the other.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Menu menu("menu");
  widgets::Menu other("other");
  (void)other.add_item(item("Other", 9));
  std::vector<std::unique_ptr<widgets::MenuItem>> two;
  two.push_back(item("A", 1));
  two.push_back(item("B", 2));
  std::vector<std::unique_ptr<widgets::MenuItem>> with_null;
  with_null.push_back(item("C", 3));
  with_null.push_back(nullptr);
  widgets::Menu matrix("matrix", 0, 0);
  (void)matrix.add_item(item("M", 4), gfx::Rect{10, 5, 60, 25});

  // When
  const bool appended = menu.add_list(std::move(two));
  const bool refused = menu.add_list(std::move(with_null));
  const bool has_a = menu.has_item(menu.item_at(0));
  const bool has_other = menu.has_item(other.item_at(0));
  const bool has_null = menu.has_item(nullptr);
  const std::unique_ptr<widgets::MenuItem> replaced =
      menu.replace_item(1, item("D", 5));
  const std::unique_ptr<widgets::MenuItem> beyond =
      menu.replace_item(5, item("E", 6));
  const std::unique_ptr<widgets::MenuItem> none = menu.replace_item(0, nullptr);
  const std::int32_t count_before_empty = menu.count_items();
  const std::string second = std::string(menu.item_at(1)->label());
  menu.make_empty();
  const std::unique_ptr<widgets::MenuItem> old_m =
      matrix.replace_item(0, item("N", 7));
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(appended);
  EXPECT_FALSE(refused);
  EXPECT_TRUE(has_a);
  EXPECT_FALSE(has_other);
  EXPECT_FALSE(has_null);
  ASSERT_NE(replaced, nullptr);
  EXPECT_EQ(replaced->label(), "B");
  EXPECT_EQ(beyond, nullptr);
  EXPECT_EQ(none, nullptr);
  EXPECT_EQ(count_before_empty, 2);
  EXPECT_EQ(second, "D");
  EXPECT_EQ(menu.count_items(), 0);
  ASSERT_NE(old_m, nullptr);
  EXPECT_EQ(old_m->label(), "M");
  ASSERT_EQ(matrix.count_items(), 1);
  EXPECT_EQ(matrix.item_at(0)->label(), "N");
  EXPECT_EQ(matrix.item_at(0)->frame(), (gfx::Rect{10, 5, 60, 25}));
}

TEST(MenuItemTest, SubmenusAreFoundAndRemovedByTheirMenu) {
  // What is tested: A column menu with the item One and the submenu Sub
  // (Inner, 5) added by index 0: index_of() and remove_item() with Sub
  // with a menu that is not in it and with nullptr; find_item() by the
  // commands 5 and
  // 6; find_marked_index(); set_target_for_items() with a messenger.
  // Success criteria: Sub is at index 0; the other menu and nullptr are
  // at -1 and remove nothing (nullptr found the plain item One, API
  // consistency analysis 2026-12-16T15-02-14, finding 28). Command 5 is found
  // in the submenu, 6 nowhere; no item is marked (-1). The target reaches every
  // item. Removed, Sub's item comes back with Sub, and One is left.
  // Why it matters: Haiku's BMenu finds and removes submenus by their
  // menu, and gives all items one target.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Menu menu("menu");
  menu.add_item(item("One", 1));
  auto owned = std::make_unique<widgets::Menu>("Sub");
  widgets::Menu* sub = owned.get();
  sub->add_item(item("Inner", 5));
  widgets::Menu other("other");
  auto record = std::make_shared<test::LooperRecord>();
  const Messenger target =
      *Looper::run(std::make_unique<test::RecordingLooper>(record));

  // When
  const bool added = menu.add_item(std::move(owned), 0);
  const std::int32_t index = menu.index_of(sub);
  const std::int32_t other_index = menu.index_of(&other);
  const std::int32_t null_index =
      menu.index_of(static_cast<const widgets::Menu*>(nullptr));
  const bool null_removed =
      menu.remove_item(static_cast<widgets::Menu*>(nullptr)) != nullptr;
  const widgets::MenuItem* inner = menu.find_item(5U);
  const widgets::MenuItem* missing = menu.find_item(6U);
  const std::int32_t marked = menu.find_marked_index();
  menu.set_target_for_items(target);
  const bool targets = menu.item_at(0)->messenger() == target &&
                       menu.item_at(1)->messenger() == target;
  const bool other_removed = menu.remove_item(&other) != nullptr;
  const std::unique_ptr<widgets::MenuItem> removed = menu.remove_item(sub);
  (void)target.send_message(msg_quit_requested);
  EXPECT_TRUE(target.wait_for_looper_quit(std::chrono::seconds(5)).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(added);
  EXPECT_EQ(index, 0);
  EXPECT_EQ(other_index, -1);
  EXPECT_EQ(null_index, -1);
  EXPECT_FALSE(null_removed);
  ASSERT_NE(inner, nullptr);
  EXPECT_EQ(inner->label(), "Inner");
  EXPECT_EQ(missing, nullptr);
  EXPECT_EQ(marked, -1);
  EXPECT_TRUE(targets);
  EXPECT_FALSE(other_removed);
  ASSERT_NE(removed, nullptr);
  EXPECT_EQ(removed->submenu(), sub);
  EXPECT_EQ(menu.count_items(), 1);
  EXPECT_EQ(menu.item_at(0)->label(), "One");
}

TEST(MenuItemTest, ALooseItemWorksWithoutAMenu) {
  // What is tested: An item in no menu: is_enabled(), set_trigger("x"),
  // set_trigger(0); invoke() with an explicit message to a looper,
  // disabled, and without any message; shortcut() without asking for the
  // modifiers; set_shortcut() to Option+M.
  // Success criteria: It is enabled until disabled. The trigger is what
  // was set, then none. The explicit message arrives (not the item's),
  // with index -1; disabled it is "not_supported", without a message
  // "invalid_argument". shortcut() gives the key alone; the new shortcut
  // is kept with its modifiers, though no window has it.
  // Why it matters: Items are made, set up and sometimes invoked before
  // they are added to a menu, as in Haiku.
  //
  // Given
  widgets::MenuItem loose("Loose", nullptr, 'L', Modifier::shift);
  auto record = std::make_shared<test::LooperRecord>();
  std::int32_t index = 0;
  auto looper = std::make_unique<test::RecordingLooper>(record);
  looper->action = [&index](Message& message) {
    index = message.get_int32("index", 0);
  };
  const Messenger target = *Looper::run(std::move(looper));
  loose.set_target(target);

  // When
  const bool enabled = loose.is_enabled();
  loose.set_trigger('x');
  const char trigger = loose.trigger();
  loose.set_trigger(0);
  const char no_trigger = loose.trigger();
  const Message explicit_message(42);
  const std::expected<void, Error> sent = loose.invoke(&explicit_message);
  const bool arrived = record->wait_for(1);
  const std::expected<void, Error> without = loose.invoke();
  loose.set_enabled(false);
  const bool disabled = loose.is_enabled();
  const std::expected<void, Error> refused = loose.invoke(&explicit_message);
  const std::uint32_t key = loose.shortcut();
  loose.set_shortcut('M', Modifier::option);
  ModifierFlags modifiers;
  const std::uint32_t changed_key = loose.shortcut(&modifiers);
  (void)target.send_message(msg_quit_requested);
  EXPECT_TRUE(target.wait_for_looper_quit(std::chrono::seconds(5)).has_value());

  // Then
  EXPECT_TRUE(enabled);
  EXPECT_EQ(trigger, 'x');
  EXPECT_EQ(no_trigger, 0);
  EXPECT_TRUE(sent.has_value());
  EXPECT_TRUE(arrived);
  EXPECT_EQ(record->all_received(), (std::vector<std::string>{"looper:42"}));
  EXPECT_EQ(index, -1);
  ASSERT_FALSE(without.has_value());
  EXPECT_EQ(without.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(disabled);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::not_supported);
  EXPECT_EQ(key, static_cast<std::uint32_t>('L'));
  EXPECT_EQ(changed_key, static_cast<std::uint32_t>('M'));
  EXPECT_EQ(modifiers, ModifierFlags(Modifier::option));
}

TEST(MenuItemTest, ShortcutsFollowTheirItemInAWindow) {
  // What is tested: An item Save (Command+S) in a menu of a bar in a
  // window; set_shortcut() to Option+D while installed; set_shortcut(0)
  // with Shift; set_shortcut('O') on the item Open, which had none.
  // Success criteria: The window has Command+S at first. After the change
  // it has Command+Option+D and no longer Command+S (shortcuts of the
  // window always include Command). After set_shortcut(0) it has neither,
  // and the item has no key and no modifiers. Open's new shortcut is the
  // window's (Command+O).
  // Why it matters: Haiku's BMenuItem::SetShortcut() replaces the
  // window's shortcut of an installed item; a stale one would still fire.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 200}, "shortcuts");
  auto bar =
      std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 300, 20}, "bar");
  auto file = std::make_unique<widgets::Menu>("File");
  auto owned = std::make_unique<widgets::MenuItem>(
      "Save", std::make_unique<Message>(1), 'S');
  widgets::MenuItem* save = owned.get();
  file->add_item(std::move(owned));
  auto plain =
      std::make_unique<widgets::MenuItem>("Open", std::make_unique<Message>(2));
  widgets::MenuItem* open = plain.get();
  file->add_item(std::move(plain));
  bar->add_item(std::move(file));
  window.add_child(std::move(bar));

  // When
  const bool first = window.has_shortcut('s', Modifier::command);
  save->set_shortcut('D', Modifier::option);
  const bool old_one = window.has_shortcut('s', Modifier::command);
  const bool new_one = window.has_shortcut(
      'd', ModifierFlags(Modifier::command) | Modifier::option);
  save->set_shortcut(0, Modifier::shift);
  const bool after_none = window.has_shortcut(
      'd', ModifierFlags(Modifier::command) | Modifier::option);
  open->set_shortcut('O', {});
  const bool open_added = window.has_shortcut('o', Modifier::command);
  ModifierFlags modifiers = Modifier::control;
  const std::uint32_t key = save->shortcut(&modifiers);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(first);
  EXPECT_FALSE(old_one);
  EXPECT_TRUE(new_one);
  EXPECT_FALSE(after_none);
  EXPECT_TRUE(open_added);
  EXPECT_EQ(key, 0U);
  EXPECT_EQ(modifiers.raw(), 0U);
}

TEST(MenuItemTest, AnItemAddedWhileItsBarIsOutOfTheWindowIsNotInstalled) {
  // What is tested: A bar 100 wide in a window, with four menus of which
  // none fits (they are in the overflow menu); the bar taken out of the
  // window, the item Late (Command+L) added to the last menu, and the bar
  // added to the window again.
  // Success criteria: While the bar is out of the window, the window does
  // not have Command+L; with the bar back in, it has.
  // Why it matters: Shortcuts are installed in the window of the item's
  // menu. The stand-in of a menu in the overflow menu kept the window the
  // bar had left, and an item added to that menu installed its shortcut
  // and its target there: a shortcut of menus that are gone, and a pointer
  // to a window that may be destroyed before the bar.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 100, 100}, "overflow");
  auto owned =
      std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 100, 20}, "bar");
  for (const char* name : {"Alpha", "Beta", "Gamma", "Delta"}) {
    auto menu = std::make_unique<widgets::Menu>(name);
    menu->add_item(std::make_unique<widgets::MenuItem>(
        "Item", std::make_unique<Message>(1)));
    owned->add_item(std::move(menu));
  }
  View* const bar = window.add_child(std::move(owned));
  widgets::Menu* const last =
      dynamic_cast<widgets::MenuBar*>(bar)->item_at(3)->submenu();

  // When
  std::unique_ptr<View> removed = window.remove_child(bar);
  last->add_item(std::make_unique<widgets::MenuItem>(
      "Late", std::make_unique<Message>(2), 'L'));
  const bool while_out = window.has_shortcut('l', Modifier::command);
  window.add_child(std::move(removed));
  const bool back_in = window.has_shortcut('l', Modifier::command);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_FALSE(while_out);
  EXPECT_TRUE(back_in);
}

TEST(MenuItemTest, ASubmenuItemShowsTheMarkedLabel) {
  // What is tested: Items made from pop-up menus in radio mode with labels
  // from the marked item: one with B marked, one with nothing marked; and
  // from a plain menu with B marked.
  // Success criteria: The first item is labeled B; the others carry their
  // menu's name.
  // Why it matters: Haiku's BMenuItem shows the marked choice of such a
  // menu from the start, as a menu field does.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const auto choices = [](bool radio, bool mark) {
    auto menu = std::make_unique<widgets::PopUpMenu>("Choices", radio, radio);
    menu->add_item(item("A", 1));
    menu->add_item(item("B", 2));
    if (mark) {
      menu->item_at(1)->set_marked(true);
    }
    return menu;
  };

  // When
  const widgets::MenuItem marked(choices(true, true));
  const widgets::MenuItem unmarked(choices(true, false));
  const widgets::MenuItem plain(choices(false, true));
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(marked.label(), "B");
  EXPECT_EQ(unmarked.label(), "Choices");
  EXPECT_EQ(plain.label(), "Choices");
}

// A separator whose content size can be asked for.
class MeasuredSeparator : public widgets::SeparatorItem {
 public:
  using widgets::SeparatorItem::get_content_size;
};

TEST(MenuItemTest, SeparatorsAreThinInEitherDirection) {
  // What is tested: A separator in no menu, one in a column menu and one
  // in a row menu: their content sizes, also into no variables; enabling
  // one.
  // Success criteria: Each is 2 wide. In a row it is 2 high; in a column
  // or alone, 0.8 of the menu's (or the plain) font size rounded down to
  // an even number, at least 4: 8 for the plain size of 12 (Haiku's
  // sizes). Asking into no variables changes nothing. It stays disabled.
  // Why it matters: Separators keep menus readable; in a bar they stand
  // upright and must not take a line's height.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  MeasuredSeparator loose;
  widgets::Menu column("column");
  auto in_column = std::make_unique<MeasuredSeparator>();
  MeasuredSeparator* column_separator = in_column.get();
  column.add_item(std::move(in_column));
  widgets::Menu row("row", widgets::MenuLayout::in_row);
  auto in_row = std::make_unique<MeasuredSeparator>();
  MeasuredSeparator* row_separator = in_row.get();
  row.add_item(std::move(in_row));
  const auto size_of = [](MeasuredSeparator& separator) {
    gfx::Size size{};
    separator.get_content_size(&size.w, &size.h);
    separator.get_content_size(nullptr, nullptr);
    return size;
  };

  // When
  const gfx::Size alone = size_of(loose);
  const gfx::Size columned = size_of(*column_separator);
  const gfx::Size rowed = size_of(*row_separator);
  loose.set_enabled(true);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(alone, (gfx::Size{2, 8}));
  EXPECT_EQ(columned, (gfx::Size{2, 8}));
  EXPECT_EQ(rowed, (gfx::Size{2, 2}));
  EXPECT_FALSE(loose.is_enabled());
}

// The message of \a result's error, "ok" if it succeeded.
std::string outcome(const std::expected<void, Error>& result) {
  return result.has_value() ? "ok" : result.error().message;
}

TEST(MenuBarPartsTest, BordersAndTheMaximumSizeAreKept) {
  // What is tested: A menu bar with an item: border() and borders() at
  // first, set_border(contents), set_borders(top and bottom);
  // max_size() without and with an explicit maximum of 100 × 10;
  // set_uses_system_menu_bar() with the value it has, then false twice;
  // assistive technology clicking its item outside a window, and with the
  // bar disabled; its accessible info, also into nothing; an item added
  // and removed.
  // Success criteria: It starts with the frame border on all sides and
  // keeps what is set. Its maximum is unlimited in width and its
  // preferred height, or the explicit one. The system menu bar flag
  // follows the calls. Outside a window the click is taken (nothing can
  // open); disabled, "the item is disabled". It is a menu bar to
  // assistive technology. The item comes and goes.
  // Why it matters: Ported code sets Haiku's border values; layouts
  // stretch a bar across its window but not higher than it is.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::MenuBar bar({0, 0, 300, 20}, "bar");
  bar.add_item(item("Item", 1));

  // When
  const widgets::MenuBarBorder initial_border = bar.border();
  const look::BorderFlags initial_borders = bar.borders();
  bar.set_border(widgets::MenuBarBorder::contents);
  bar.set_borders(look::Border::top | look::Border::bottom);
  const gfx::Size unlimited = bar.max_size();
  const float preferred_height = bar.preferred_size().h;
  bar.set_explicit_max_size({100, 10});
  const gfx::Size limited = bar.max_size();
  const bool initial_system = bar.uses_system_menu_bar();
  bar.set_uses_system_menu_bar(true);
  bar.set_uses_system_menu_bar(false);
  bar.set_uses_system_menu_bar(false);
  const std::string outside_window = outcome(bar.perform_accessible_item_action(
      0, accessibility::AccessibleAction::click, Message()));
  bar.set_enabled(false);
  const std::string disabled = outcome(bar.perform_accessible_item_action(
      0, accessibility::AccessibleAction::click, Message()));
  bar.get_accessible_info(nullptr);
  accessibility::AccessibleInfo info;
  bar.get_accessible_info(&info);
  bar.add_item(item("Second", 2));
  const bool removed = bar.remove_item(1) != nullptr;
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(initial_border, widgets::MenuBarBorder::frame);
  EXPECT_EQ(initial_borders, look::all_borders);
  EXPECT_EQ(bar.border(), widgets::MenuBarBorder::contents);
  EXPECT_EQ(bar.borders(), look::Border::top | look::Border::bottom);
  EXPECT_EQ(unlimited.w, layout::size_unlimited);
  EXPECT_EQ(unlimited.h, preferred_height);
  EXPECT_EQ(limited, (gfx::Size{100, 10}));
  EXPECT_TRUE(initial_system);
  EXPECT_FALSE(bar.uses_system_menu_bar());
  EXPECT_EQ(outside_window, "ok");
  EXPECT_EQ(disabled, "the item is disabled");
  EXPECT_EQ(info.role, accessibility::AccessibleRole::menu_bar);
  EXPECT_TRUE(removed);
  EXPECT_EQ(bar.count_items(), 1);
}

// The display list of \a view as text, recorded anew.
std::string dump_of(View& view) {
  const gfx::extension::Caps caps;
  view.invalidate();
  return gfx::dump_text(
      *view.record_tree({.caps = caps,
                         .palette = look::Palette::current(),
                         .text = text::TextSystem::get_default(),
                         .scale = 1}));
}

TEST(MenuItemTest, AMenuShownAsAViewDrawsItsState) {
  // What is tested: A menu with One and Two shown as a view in a box
  // inside a window (not touching its top or bottom), focusable: drawn
  // enabled, disabled, and enabled with the focus. Then given a card
  // layout: its minimum, maximum and preferred size; laid out.
  // Success criteria: Disabled, the labels are drawn in a lighter color
  // than enabled; with the focus the menu draws as enabled. With the
  // layout the sizes are the layout's (0 × 0 minimum of an empty card
  // layout), not the items' (preferred width + 1).
  // Why it matters: Haiku's BMenu can be a view of its own (e.g. a list
  // of choices); it draws its state and defers to a layout set on it.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 200}, "menus");
  View* box = window.add_child(std::make_unique<View>(
      gfx::Rect{0, 10, 300, 190}, "box", follow_left_top, ViewFlags{}));
  auto owned = std::make_unique<widgets::Menu>("shown");
  owned->add_item(item("One", 1));
  owned->add_item(item("Two", 2));
  owned->set_flags(owned->flags() | ViewFlag::navigable);
  auto* menu = dynamic_cast<widgets::Menu*>(box->add_child(std::move(owned)));
  menu->resize_to_preferred();
  window.layout(false);

  // When
  const gfx::Size own_minimum = menu->min_size();
  const std::string enabled = dump_of(*menu);
  menu->set_enabled(false);
  const std::string disabled = dump_of(*menu);
  menu->set_enabled(true);
  menu->make_focus();
  const std::string focused = dump_of(*menu);
  const bool has_focus = menu->is_focus();
  menu->set_layout(std::make_unique<layout::CardLayout>());
  const gfx::Size minimum = menu->min_size();
  const gfx::Size maximum = menu->max_size();
  const gfx::Size preferred = menu->preferred_size();
  window.layout(true);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_NE(enabled.find("color=(0 0 0 1) glyphs="), std::string::npos);
  EXPECT_EQ(disabled.find("color=(0 0 0 1) glyphs="), std::string::npos);
  EXPECT_NE(disabled.find("glyphs="), std::string::npos);
  EXPECT_TRUE(has_focus);
  EXPECT_EQ(focused, enabled);
  EXPECT_GT(own_minimum.w, 0);
  EXPECT_EQ(minimum, (gfx::Size{0, 0}));
  EXPECT_GE(maximum.w, minimum.w);
  EXPECT_GE(preferred.w, minimum.w);
}

TEST(MenuItemTest, MenusDescribeThemselvesToAssistiveTechnology) {
  // What is tested: A menu with One, a separator, Two (disabled) and the
  // submenu Sub: its accessible info and items, enabled and disabled;
  // a null info and a null item list.
  // Success criteria: The menu is a menu, disabled only when it is.
  // Enabled, One and Sub can be clicked, Two is disabled, the separator
  // is a splitter, Sub is collapsed. Disabled, every item is disabled and
  // none can be clicked. The null arguments are ignored.
  // Why it matters: Screen readers read menus from this; a disabled menu
  // must not offer items that do nothing.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Menu menu("menu");
  menu.add_item(item("One", 1));
  menu.add_separator_item();
  menu.add_item(item("Two", 2));
  menu.item_at(2)->set_enabled(false);
  auto sub = std::make_unique<widgets::Menu>("Sub");
  sub->add_item(item("Inner", 3));
  menu.add_item(std::move(sub));
  const auto describe = [&menu] {
    accessibility::AccessibleInfo info;
    menu.get_accessible_info(&info);
    std::vector<accessibility::AccessibleItem> items;
    menu.get_accessible_items(&items);
    std::string out = info.states.has(accessibility::AccessibleState::disabled)
                          ? "menu disabled:"
                          : "menu:";
    for (const accessibility::AccessibleItem& entry : items) {
      out += " ";
      out += entry.info.role == accessibility::AccessibleRole::splitter
                 ? "|"
                 : entry.info.name;
      if (entry.info.states.has(accessibility::AccessibleState::disabled)) {
        out += "(disabled)";
      }
      if (entry.info.states.has(accessibility::AccessibleState::collapsed)) {
        out += "(collapsed)";
      }
      if (entry.info.actions.has(accessibility::AccessibleAction::click)) {
        out += "(click)";
      }
    }
    return out;
  };

  // When
  const std::string enabled = describe();
  menu.set_enabled(false);
  const std::string disabled = describe();
  menu.get_accessible_info(nullptr);
  menu.get_accessible_items(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(enabled, "menu: One(click) | Two(disabled) Sub(collapsed)(click)");
  EXPECT_EQ(disabled,
            "menu disabled: One(disabled) | Two(disabled) "
            "Sub(disabled)(collapsed)");
}

TEST(MenuItemTest, ModesAndStatesReachTheirOwners) {
  // What is tested: A pop-up menu in radio mode with labels from the
  // marked item: set_radio_mode(false). A menu field's menu disabled
  // through the menu.
  // Success criteria: Leaving radio mode ends the labels from the marked
  // item. The field is disabled with its menu.
  // Why it matters: Haiku's SetRadioMode(false) turns off
  // SetLabelFromMarked(), which needs it; a field whose menu is disabled
  // must not look as if it could be opened.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::PopUpMenu radio("radio");
  auto choices = std::make_unique<widgets::PopUpMenu>("choices");
  choices->add_item(item("A", 1));
  const widgets::MenuField field({0, 0, 200, 20}, "field",
                                 "Field:", std::move(choices));

  // When
  const bool from_marked = radio.is_label_from_marked();
  radio.set_radio_mode(false);
  field.menu()->set_enabled(false);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(from_marked);
  EXPECT_FALSE(radio.is_radio_mode());
  EXPECT_FALSE(radio.is_label_from_marked());
  EXPECT_FALSE(field.is_enabled());
}

}  // namespace
