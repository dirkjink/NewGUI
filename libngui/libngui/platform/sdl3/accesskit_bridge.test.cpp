/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/platform/sdl3/private/accesskit_tree.hpp>
#include <libngui/version.hpp>

#include <accesskit.h>
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform::details;

// \a update in AccessKit's own words (Rust's Debug), freed.
std::string debug_text(accesskit_tree_update* update) {
  char* text = accesskit_tree_update_debug(update);
  std::string result = text != nullptr ? text : "";
  accesskit_string_free(text);
  accesskit_tree_update_free(update);
  return result;
}

accessibility::AccessibleNode make_accessible_node(
    std::uint64_t id, accessibility::AccessibleRole role, std::string name,
    gfx::Rect bounds, std::vector<std::uint64_t> children = {}) {
  accessibility::AccessibleNode node;
  node.id = id;
  node.info.role = role;
  node.info.name = std::move(name);
  node.bounds = bounds;
  node.children = std::move(children);
  return node;
}

TEST(AccessKitBridgeTest, TreesBecomeAccessKitsUpdates) {
  // What is tested: make_tree_update() of a window at scale 2 with a check
  // box that is on, an unchecked radio button, a slider at 30 of 0 to 100
  // by 5, a password field, the default button and a disabled one, a
  // label, an expanded tree item at level 2, a toggle button that is
  // off, the focus on the check box; and make_placeholder_update().
  // Success criteria: In AccessKit's own description of the update: the
  // window is the root with its children, scaled by 2; each node has its
  // role (the default button default_button), label, bounds and actions;
  // the check box is toggled True, the radio button and the toggle button
  // (a Button) False; the slider has
  // its numbers (AccessKit orders the actions itself); the password
  // field no value; the disabled button is disabled; the label's text is
  // its value too (AccessKit's static text); the tree item has its level,
  // expanded, Collapse and live Polite; the focus is the check
  // box; the toolkit is NewGUI with its version. The placeholder is the
  // window alone, focused.
  // Why it matters: Screen readers get the tree as NewGUI has it, in
  // device pixels.
  //
  // Given
  accessibility::AccessibleTree tree;
  tree.nodes.push_back(make_accessible_node(
      7, accessibility::AccessibleRole::window, "Settings", {0, 0, 300, 200},
      {8, 9, 10, 11, 12, 13, 14, 15, 16}));
  accessibility::AccessibleNode check = make_accessible_node(
      8, accessibility::AccessibleRole::check_box, "Save", {10, 10, 110, 30});
  check.info.states = accessibility::AccessibleState::checked |
                      accessibility::AccessibleState::focusable;
  check.info.actions = accessibility::AccessibleAction::click |
                       accessibility::AccessibleAction::focus;
  tree.nodes.push_back(check);
  tree.nodes.push_back(
      make_accessible_node(9, accessibility::AccessibleRole::radio_button,
                           "Small", {10, 40, 110, 60}));
  accessibility::AccessibleNode slider = make_accessible_node(
      10, accessibility::AccessibleRole::slider, "Volume", {10, 70, 210, 90});
  slider.info.numeric_value = 30;
  slider.info.minimum = 0;
  slider.info.maximum = 100;
  slider.info.step = 5;
  slider.info.actions = accessibility::AccessibleAction::increment |
                        accessibility::AccessibleAction::decrement |
                        accessibility::AccessibleAction::set_value;
  tree.nodes.push_back(slider);
  tree.nodes.push_back(
      make_accessible_node(11, accessibility::AccessibleRole::password_input,
                           "Password:", {10, 100, 210, 120}));
  accessibility::AccessibleNode ok = make_accessible_node(
      12, accessibility::AccessibleRole::button, "OK", {200, 160, 290, 190});
  ok.info.states = accessibility::AccessibleState::is_default;
  tree.nodes.push_back(ok);
  accessibility::AccessibleNode off = make_accessible_node(
      13, accessibility::AccessibleRole::button, "Reset", {100, 160, 190, 190});
  off.info.states = accessibility::AccessibleState::disabled;
  tree.nodes.push_back(off);
  tree.nodes.push_back(
      make_accessible_node(14, accessibility::AccessibleRole::label,
                           "Not clicked yet", {10, 130, 210, 150}));
  accessibility::AccessibleNode fruit =
      make_accessible_node(15, accessibility::AccessibleRole::tree_item,
                           "Fruit", {220, 10, 290, 30});
  fruit.info.level = 2;
  fruit.info.states = accessibility::AccessibleState::expanded;
  fruit.info.actions = accessibility::AccessibleAction::collapse;
  fruit.info.live = accessibility::AccessibleLive::polite;
  tree.nodes.push_back(fruit);
  tree.nodes.push_back(
      make_accessible_node(16, accessibility::AccessibleRole::toggle_button,
                           "Mute", {220, 40, 290, 60}));
  tree.focus = 8;

  // When
  const std::string text =
      debug_text(platform::details::make_tree_update(tree, 2));
  const std::string placeholder =
      debug_text(platform::details::make_placeholder_update(5, "Main"));

  // Then
  const auto has = [&](const std::string& part) {
    return text.find(part) != std::string::npos;
  };
  EXPECT_TRUE(has(
      "(#7, Node { role: Window, children: [#8, #9, #10, #11, #12, #13, #14, "
      "#15, "
      "#16], "
      "label: \"Settings\", transform: Affine([2.0, 0.0, 0.0, 2.0, 0.0, 0.0]), "
      "bounds: Rect { x0: 0.0, y0: 0.0, x1: 300.0, y1: 200.0 } })"))
      << text;
  EXPECT_TRUE(has(
      "(#8, Node { role: CheckBox, actions: [Click, Focus], label: \"Save\", "
      "toggled: True, bounds: Rect { x0: 10.0, y0: 10.0, x1: 110.0, y1: 30.0 } "
      "})"));
  EXPECT_TRUE(has("role: RadioButton, label: \"Small\", toggled: False"));
  EXPECT_TRUE(has("(#16, Node { role: Button, label: \"Mute\", toggled: False"))
      << text;
  EXPECT_TRUE(
      has("role: Slider, actions: [Decrement, Increment, SetValue], "
          "label: \"Volume\", numeric_value: 30.0, min_numeric_value: 0.0, "
          "max_numeric_value: 100.0, numeric_value_step: 5.0"));
  EXPECT_TRUE(
      has("(#11, Node { role: PasswordInput, label: \"Password:\", bounds"));
  EXPECT_TRUE(has("role: DefaultButton, label: \"OK\""));
  EXPECT_TRUE(has("role: Button, is_disabled: true, label: \"Reset\"")) << text;
  EXPECT_TRUE(
      has("tree: Some(TreeInfo { root: #7, toolkit_name: Some(\"NewGUI\"), "
          "toolkit_version: Some(\"" +
          std::string(version_string) + "\") })"));
  EXPECT_TRUE(has(
      "role: Label, label: \"Not clicked yet\", value: \"Not clicked yet\""))
      << text;
  EXPECT_TRUE(has("role: TreeItem, actions: [Collapse], label: \"Fruit\""));
  EXPECT_TRUE(has("level: 2")) << text;
  EXPECT_TRUE(has("expanded: true")) << text;
  EXPECT_TRUE(has("live: Polite")) << text;
  EXPECT_TRUE(has("focus: #8 }"));
  EXPECT_NE(
      placeholder.find("nodes: [(#5, Node { role: Window, label: \"Main\" })]"),
      std::string::npos)
      << placeholder;
  EXPECT_NE(placeholder.find("focus: #5 }"), std::string::npos);
}

TEST(AccessKitBridgeTest, TextRunsAndTheirSelection) {
  // What is tested: make_tree_update() of a window with a text field (node
  // 16, "Ada" selected from character 1 to 3) and its text run (item 0:
  // node 16 times 2^32 plus 1) with lengths, word starts, positions and
  // widths; an empty field with an empty run; action_message() of a
  // SetTextSelection between two characters
  // of that run, and of one into another node's run.
  // Success criteria: The run is a TextRun with the value, lengths, word
  // starts, positions and widths; the empty run has an empty value (not
  // none, which AccessKit cannot read); the field's text selection names the
  // run's node; the action gives the item and characters, and item -1
  // for a run of another node.
  // Why it matters: Screen readers read and move the caret through
  // AccessKit's text runs.
  //
  // Given
  const std::uint64_t run_id = (std::uint64_t{16} << 32) | 1;
  accessibility::AccessibleTree tree;
  const std::uint64_t empty_run_id = (std::uint64_t{18} << 32) | 1;
  tree.nodes.push_back(
      make_accessible_node(7, accessibility::AccessibleRole::window, "Form",
                           {0, 0, 300, 200}, {16, 18}));
  accessibility::AccessibleNode field =
      make_accessible_node(16, accessibility::AccessibleRole::text_input,
                           "Name:", {10, 10, 210, 30}, {run_id});
  field.info.value = "Ada";
  field.info.text_selection = accessibility::AccessibleTextSelection{
      .anchor = {.item = 0, .character = 1},
      .focus = {.item = 0, .character = 3}};
  tree.nodes.push_back(field);
  accessibility::AccessibleNode run = make_accessible_node(
      run_id, accessibility::AccessibleRole::text_run, "", {60, 12, 81, 26});
  run.info.value = "Ada";
  run.info.character_lengths = {1, 1, 1};
  run.info.word_starts.push_back(0);
  run.info.character_positions = {0, 7, 14};
  run.info.character_widths = {7, 7, 7};
  tree.nodes.push_back(run);
  tree.nodes.push_back(
      make_accessible_node(18, accessibility::AccessibleRole::text_input,
                           "Empty", {10, 40, 210, 60}, {empty_run_id}));
  tree.nodes.push_back(make_accessible_node(
      empty_run_id, accessibility::AccessibleRole::text_run, "",
      {60, 42, 61, 56}));
  tree.focus = 16;
  accesskit_action_request select{};
  select.action = ACCESSKIT_ACTION_SET_TEXT_SELECTION;
  select.target_node = 16;
  select.data.has_value = true;
  select.data.value.tag = ACCESSKIT_ACTION_DATA_SET_TEXT_SELECTION;
  // AccessKit's C API: a tagged union
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  select.data.value.set_text_selection = {
      .anchor = {.node = run_id, .character_index = 0},
      .focus = {.node = run_id, .character_index = 2}};
  accesskit_action_request foreign = select;
  // AccessKit's C API: a tagged union
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  foreign.data.value.set_text_selection = {
      .anchor = {.node = (std::uint64_t{17} << 32) | 1, .character_index = 0},
      .focus = {.node = run_id, .character_index = 2}};

  // When
  const std::string text =
      debug_text(platform::details::make_tree_update(tree, 1));
  const auto selected = platform::details::action_message(select);
  const auto other = platform::details::action_message(foreign);

  // Then
  const auto has = [&](const std::string& part) {
    return text.find(part) != std::string::npos;
  };
  EXPECT_TRUE(has("role: TextRun")) << text;
  EXPECT_TRUE(has("value: \"Ada\"")) << text;
  EXPECT_TRUE(has("character_lengths: [1, 1, 1]")) << text;
  EXPECT_TRUE(has("word_starts: [0]")) << text;
  EXPECT_TRUE(has("character_positions: [0.0, 7.0, 14.0]")) << text;
  EXPECT_TRUE(has("character_widths: [7.0, 7.0, 7.0]")) << text;
  EXPECT_TRUE(has("(#" + std::to_string(empty_run_id) +
                  ", Node { role: TextRun, value: \"\""))
      << text;
  EXPECT_TRUE(has("#" + std::to_string(run_id))) << text;
  EXPECT_TRUE(has("character_index: 1")) << text;
  EXPECT_TRUE(has("character_index: 3")) << text;
  if (!selected.has_value()) {
    FAIL() << "selected has no value";
  }
  EXPECT_EQ(selected->get_int32("action", 0),
            static_cast<std::int32_t>(
                accessibility::AccessibleAction::set_text_selection));
  EXPECT_EQ(selected->get_int32("anchorItem", -2), 0);
  EXPECT_EQ(selected->get_int32("anchorCharacter", -2), 0);
  EXPECT_EQ(selected->get_int32("focusItem", -2), 0);
  EXPECT_EQ(selected->get_int32("focusCharacter", -2), 2);
  if (!other.has_value()) {
    FAIL() << "other has no value";
  }
  EXPECT_EQ(other->get_int32("anchorItem", -2), -1);
}

TEST(AccessKitBridgeTest, ATextRunsLengthsDescribeTheValueAccessKitGets) {
  // What is tested: make_tree_update() of a window with five text runs of
  // three characters each, all with positions, widths and a word start:
  // one whose value has a byte that is no UTF-8 ("a\xff" "b"), one with a
  // NUL in it, one whose second length ends inside a code point ("\xc3\xa4"
  // "b" as 1 and 2 bytes), one whose lengths leave the last byte out, and
  // one in order ("Ada") but with two positions for three characters.
  // Success criteria: Every run's value is well-formed UTF-8 (U+FFFD for
  // the byte and for the NUL, nothing cut off) and its lengths add up to
  // that value, one per code point where the node's own did not fit:
  // [1, 3, 1], [1, 3, 1], [2, 1], [1, 1, 1]. A run with lengths of the
  // bridge's own has no positions, widths or word starts; the run in order
  // keeps its lengths, widths and word start and loses only the positions.
  // Why it matters: AccessKit cuts a run's value into characters by these
  // lengths when a screen reader reads the text, and a length that points
  // outside the value or into a code point makes it panic, which ends the
  // process. Its bindings read the value as a C string and replace what is
  // no UTF-8, so the value it holds is not the bytes of a text view that
  // was given such text.
  //
  // Given
  accessibility::AccessibleTree tree;
  tree.nodes.push_back(
      make_accessible_node(7, accessibility::AccessibleRole::window, "Form",
                           {0, 0, 300, 200}, {21, 22, 23, 24, 25}));
  const auto add_run = [&tree](std::uint64_t id, std::string value,
                               std::vector<std::uint8_t> lengths) {
    accessibility::AccessibleNode run = make_accessible_node(
        id, accessibility::AccessibleRole::text_run, "", {0, 0, 21, 14});
    run.info.value = std::move(value);
    run.info.character_lengths = std::move(lengths);
    run.info.word_starts.push_back(0);
    run.info.character_positions = {0, 7, 14};
    run.info.character_widths = {7, 7, 7};
    tree.nodes.push_back(run);
  };
  add_run(21,
          "a\xff"
          "b",
          {1, 1, 1});
  add_run(22, std::string("a\0b", 3), {1, 1, 1});
  add_run(23,
          "\xc3\xa4"
          "b",
          {1, 2});
  add_run(24, "abc", {1, 1});
  add_run(25, "Ada", {1, 1, 1});
  tree.nodes.back().info.character_positions = {0, 7};
  tree.focus = 7;

  // When
  const std::string text =
      debug_text(platform::details::make_tree_update(tree, 1));

  // Then
  // what the update says of the node \a id
  const auto node = [&text](std::uint64_t id) {
    const std::size_t begin = text.find("(#" + std::to_string(id) + ", Node {");
    if (begin == std::string::npos) {
      return std::string();
    }
    const std::size_t end = text.find("(#", begin + 1);
    return text.substr(begin, end == std::string::npos ? end : end - begin);
  };
  const auto has = [](const std::string& where, const std::string& part) {
    return where.find(part) != std::string::npos;
  };
  const std::string replaced =
      "value: \"a\xef\xbf\xbd"
      "b\"";
  for (const std::uint64_t id : {std::uint64_t{21}, std::uint64_t{22}}) {
    EXPECT_TRUE(has(node(id), replaced)) << node(id);
    EXPECT_TRUE(has(node(id), "character_lengths: [1, 3, 1]")) << node(id);
  }
  EXPECT_TRUE(has(node(23), "character_lengths: [2, 1]")) << node(23);
  EXPECT_TRUE(has(node(24), "value: \"abc\"")) << node(24);
  EXPECT_TRUE(has(node(24), "character_lengths: [1, 1, 1]")) << node(24);
  for (const std::uint64_t id : {std::uint64_t{21}, std::uint64_t{22},
                                 std::uint64_t{23}, std::uint64_t{24}}) {
    EXPECT_FALSE(has(node(id), "character_positions")) << node(id);
    EXPECT_FALSE(has(node(id), "character_widths")) << node(id);
    EXPECT_FALSE(has(node(id), "word_starts")) << node(id);
  }
  EXPECT_TRUE(has(node(25), "character_lengths: [1, 1, 1]")) << node(25);
  EXPECT_TRUE(has(node(25), "character_widths: [7.0, 7.0, 7.0]")) << node(25);
  EXPECT_TRUE(has(node(25), "word_starts: [0]")) << node(25);
  EXPECT_FALSE(has(node(25), "character_positions")) << node(25);
}

TEST(AccessKitBridgeTest, TablesKeepTheirRowsAndColumns) {
  // What is tested: make_tree_update() of a window with a tree table (node
  // 20, 2 rows and 2 columns): its titles' row (item 0) with the column
  // header "Name" (column 0), and a row at level 1 (row 1) with the cell
  // "a" (column 0).
  // Success criteria: The roles become TreeGrid, Row, ColumnHeader and
  // Cell; the table has its row and column counts, the rows and cells
  // their row and column indices, the row its level; cells are children
  // of their row.
  // Why it matters: Screen readers announce a cell with its row and
  // column, and the column's title.
  //
  // Given
  const auto item = [](std::uint64_t index) {
    return (std::uint64_t{20} << 32) | index;
  };
  accessibility::AccessibleTree tree;
  tree.nodes.push_back(
      make_accessible_node(7, accessibility::AccessibleRole::window, "Files",
                           {0, 0, 300, 200}, {20}));
  accessibility::AccessibleNode table =
      make_accessible_node(20, accessibility::AccessibleRole::tree_table,
                           "Files", {10, 10, 290, 190}, {item(1), item(3)});
  table.info.row_count = 2;
  table.info.column_count = 2;
  tree.nodes.push_back(table);
  accessibility::AccessibleNode titles =
      make_accessible_node(item(1), accessibility::AccessibleRole::row, "",
                           {10, 10, 290, 29}, {item(2)});
  titles.info.row_index = 0;
  tree.nodes.push_back(titles);
  accessibility::AccessibleNode header = make_accessible_node(
      item(2), accessibility::AccessibleRole::column_header, "Name",
      {25, 10, 125, 29});
  header.info.row_index = 0;
  header.info.column_index = 0;
  tree.nodes.push_back(header);
  accessibility::AccessibleNode row =
      make_accessible_node(item(3), accessibility::AccessibleRole::row, "",
                           {10, 29, 290, 46}, {item(4)});
  row.info.row_index = 1;
  row.info.level = 1;
  tree.nodes.push_back(row);
  accessibility::AccessibleNode cell = make_accessible_node(
      item(4), accessibility::AccessibleRole::cell, "a", {25, 29, 125, 46});
  cell.info.row_index = 1;
  cell.info.column_index = 0;
  tree.nodes.push_back(cell);
  tree.focus = 20;

  // When
  const std::string text =
      debug_text(platform::details::make_tree_update(tree, 1));

  // Then
  const auto has = [&](const std::string& part) {
    return text.find(part) != std::string::npos;
  };
  EXPECT_TRUE(has("role: TreeGrid, children: [#" + std::to_string(item(1)) +
                  ", #" + std::to_string(item(3)) +
                  "], label: \"Files\", row_count: 2, column_count: 2"))
      << text;
  EXPECT_TRUE(has("role: Row, children: [#" + std::to_string(item(2)) + "]"))
      << text;
  EXPECT_TRUE(has("role: ColumnHeader")) << text;
  EXPECT_TRUE(has("role: Row, children: [#" + std::to_string(item(4)) + "]"))
      << text;
  EXPECT_TRUE(has("role: Cell")) << text;
  EXPECT_TRUE(has("row_index: 1")) << text;
  EXPECT_TRUE(has("column_index: 0")) << text;
  EXPECT_TRUE(has("level: 1")) << text;
}

TEST(AccessKitBridgeTest, ActionRequestsBecomeMessages) {
  // What is tested: action_message() of AccessKit's requests: Click of
  // node 8; SetValue of node 10 with the number 80; SetValue of node 11
  // with the text "Grace"; Increment; Expand; a ScrollDown, which NewGUI
  // does not take.
  // Success criteria: accessible_action with "node" and "action" as
  // AccessibleAction; the number as "number", the text as "value";
  // nothing for ScrollDown.
  // Why it matters: What a screen reader asks of a control reaches its
  // window as the toolkit's own message.
  //
  // Given
  accesskit_action_request click{};
  click.action = ACCESSKIT_ACTION_CLICK;
  click.target_node = 8;
  accesskit_action_request number{};
  number.action = ACCESSKIT_ACTION_SET_VALUE;
  number.target_node = 10;
  number.data.has_value = true;
  number.data.value.tag = ACCESSKIT_ACTION_DATA_NUMERIC_VALUE;
  // AccessKit's C API: a tagged union
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  number.data.value.numeric_value = 80;
  std::string grace = "Grace";
  accesskit_action_request text{};
  text.action = ACCESSKIT_ACTION_SET_VALUE;
  text.target_node = 11;
  text.data.has_value = true;
  text.data.value.tag = ACCESSKIT_ACTION_DATA_VALUE;
  // AccessKit's C API: a tagged union
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  text.data.value.value = grace.data();
  accesskit_action_request increment{};
  increment.action = ACCESSKIT_ACTION_INCREMENT;
  increment.target_node = 10;
  accesskit_action_request expand{};
  expand.action = ACCESSKIT_ACTION_EXPAND;
  expand.target_node = 15;
  accesskit_action_request scroll{};
  scroll.action = ACCESSKIT_ACTION_SCROLL_DOWN;
  scroll.target_node = 10;

  // When
  const auto clicked = platform::details::action_message(click);
  const auto numbered = platform::details::action_message(number);
  const auto texted = platform::details::action_message(text);
  const auto incremented = platform::details::action_message(increment);
  const auto expanded = platform::details::action_message(expand);
  const auto scrolled = platform::details::action_message(scroll);

  // Then
  if (!clicked.has_value()) {
    FAIL() << "clicked has no value";
  }
  EXPECT_EQ(clicked->what, accessibility::accessible_action);
  EXPECT_EQ(clicked->get_int64("node", 0), 8);
  EXPECT_EQ(clicked->get_int32("action", 0),
            static_cast<std::int32_t>(accessibility::AccessibleAction::click));
  if (!numbered.has_value()) {
    FAIL() << "numbered has no value";
  }
  EXPECT_EQ(
      numbered->get_int32("action", 0),
      static_cast<std::int32_t>(accessibility::AccessibleAction::set_value));
  EXPECT_EQ(numbered->get_double("number", 0), 80.0);
  if (!texted.has_value()) {
    FAIL() << "texted has no value";
  }
  EXPECT_EQ(texted->get_string("value", ""), "Grace");
  if (!incremented.has_value()) {
    FAIL() << "incremented has no value";
  }
  EXPECT_EQ(
      incremented->get_int32("action", 0),
      static_cast<std::int32_t>(accessibility::AccessibleAction::increment));
  if (!expanded.has_value()) {
    FAIL() << "expanded has no value";
  }
  EXPECT_EQ(expanded->get_int32("action", 0),
            static_cast<std::int32_t>(accessibility::AccessibleAction::expand));
  EXPECT_FALSE(scrolled.has_value());
}

TEST(AccessKitBridgeTest, EveryRoleAndStateHasAccessKitsName) {
  // What is tested: make_tree_update() of a window whose children have
  // every role not covered by the other tests, and nodes with the states
  // mixed, selected, collapsed, read-only and modal, a description, an
  // assertive live region and a toggle switch that is off; and of an empty
  // tree.
  // Success criteria: Each role becomes AccessKit's matching one (a node
  // without a role or a generic one a GenericContainer); the states,
  // the description and the live region appear as AccessKit's fields; the
  // switch is toggled False; the empty tree gives the placeholder window.
  // Why it matters: Screen readers announce a control by its role and
  // states; a role mapped wrong reads a menu as a group or a slider as a
  // button.
  //
  // Given
  using Role = accessibility::AccessibleRole;
  const std::vector<std::pair<Role, std::string>> roles = {
      {Role::dialog, "Dialog"},
      {Role::alert, "AlertDialog"},
      {Role::group, "Group"},
      {Role::text_input, "TextInput"},
      {Role::multiline_text_input, "MultilineTextInput"},
      {Role::combo_box, "ComboBox"},
      {Role::list, "ListBox"},
      {Role::list_item, "ListBoxOption"},
      {Role::tree, "Tree"},
      {Role::menu_bar, "MenuBar"},
      {Role::menu, "Menu"},
      {Role::menu_item, "MenuItem"},
      {Role::scroll_bar, "ScrollBar"},
      {Role::scroll_view, "ScrollView"},
      {Role::tab_list, "TabList"},
      {Role::tab, "Tab"},
      {Role::tab_panel, "TabPanel"},
      {Role::progress_indicator, "ProgressIndicator"},
      {Role::splitter, "Splitter"},
      {Role::image, "Image"},
      {Role::table, "Table"},
      {Role::spin_button, "SpinButton"},
      {Role::color_well, "ColorWell"},
      {Role::toggle_switch, "Switch"},
      {Role::none, "GenericContainer"},
      {Role::generic, "GenericContainer"}};
  accessibility::AccessibleTree tree;
  tree.nodes.push_back(
      make_accessible_node(1, Role::window, "All", {0, 0, 100, 100}, {}));
  std::uint64_t id = 100;
  for (const auto& role : roles) {
    tree.nodes.push_back(
        make_accessible_node(id, role.first, "", {0, 0, 10, 10}));
    id++;
  }
  accessibility::AccessibleNode mixed =
      make_accessible_node(2, Role::check_box, "Some", {0, 0, 10, 10});
  mixed.info.states = accessibility::AccessibleState::mixed |
                      accessibility::AccessibleState::selected |
                      accessibility::AccessibleState::read_only;
  mixed.info.description = "Some of the files";
  tree.nodes.push_back(mixed);
  accessibility::AccessibleNode folded =
      make_accessible_node(3, Role::tree_item, "Folded", {0, 0, 10, 10});
  folded.info.states = accessibility::AccessibleState::collapsed;
  folded.info.live = accessibility::AccessibleLive::assertive;
  tree.nodes.push_back(folded);
  accessibility::AccessibleNode modal =
      make_accessible_node(4, Role::dialog, "Modal", {0, 0, 10, 10});
  modal.info.states = accessibility::AccessibleState::modal;
  tree.nodes.push_back(modal);
  tree.focus = 1;

  // When
  const std::string text =
      debug_text(platform::details::make_tree_update(tree, 1));
  const std::string empty = debug_text(
      platform::details::make_tree_update(accessibility::AccessibleTree{}, 1));

  // Then
  const auto has = [&](const std::string& part) {
    return text.find(part) != std::string::npos;
  };
  id = 100;
  for (const auto& role : roles) {
    EXPECT_TRUE(
        has("(#" + std::to_string(id) + ", Node { role: " + role.second + ","))
        << role.second << " in " << text;
    id++;
  }
  EXPECT_TRUE(has("role: Switch, toggled: False")) << text;
  EXPECT_TRUE(has("toggled: Mixed")) << text;
  EXPECT_TRUE(has("is_selected: true")) << text;
  EXPECT_TRUE(has("is_read_only: true")) << text;
  EXPECT_TRUE(has("description: \"Some of the files\"")) << text;
  EXPECT_TRUE(has("expanded: false")) << text;
  EXPECT_TRUE(has("live: Assertive")) << text;
  EXPECT_TRUE(has("is_modal: true")) << text;
  EXPECT_NE(empty.find("role: Window"), std::string::npos) << empty;
  EXPECT_EQ(empty.find("GenericContainer"), std::string::npos) << empty;
}

TEST(AccessKitBridgeTest, RequestsNewGuiCannotTakeGiveNoMessage) {
  // What is tested: action_message() of a Click of a node beyond the
  // int64 range; of a SetValue whose text is null; of a SetValue with data
  // of another kind (a custom action).
  // Success criteria: The node beyond int64 gives no message; the two
  // SetValues give accessible_action messages for their node with neither
  // "value" nor "number".
  // Why it matters: Requests that do not fit NewGUI's messages must not
  // reach a window with a wrong node or a value that was never sent.
  //
  // Given
  accesskit_action_request beyond{};
  beyond.action = ACCESSKIT_ACTION_CLICK;
  beyond.target_node = std::uint64_t{1} << 63;
  accesskit_action_request null_text{};
  null_text.action = ACCESSKIT_ACTION_SET_VALUE;
  null_text.target_node = 11;
  null_text.data.has_value = true;
  null_text.data.value.tag = ACCESSKIT_ACTION_DATA_VALUE;
  // AccessKit's C API: a tagged union
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  null_text.data.value.value = nullptr;
  accesskit_action_request custom{};
  custom.action = ACCESSKIT_ACTION_SET_VALUE;
  custom.target_node = 12;
  custom.data.has_value = true;
  custom.data.value.tag = ACCESSKIT_ACTION_DATA_CUSTOM_ACTION;

  // When
  const auto beyond_message = platform::details::action_message(beyond);
  const auto null_message = platform::details::action_message(null_text);
  const auto custom_message = platform::details::action_message(custom);

  // Then
  EXPECT_FALSE(beyond_message.has_value());
  if (!null_message.has_value() || !custom_message.has_value()) {
    FAIL() << "a SetValue gave no message";
  }
  EXPECT_EQ(null_message->get_int64("node", 0), 11);
  EXPECT_FALSE(null_message->has_string("value"));
  EXPECT_EQ(custom_message->get_int64("node", 0), 12);
  EXPECT_FALSE(custom_message->has_string("value"));
  EXPECT_FALSE(custom_message->has_double("number"));
}

}  // namespace
