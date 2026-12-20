/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Accessibility: what assistive technology such
/// as a screen reader learns of a window.
///
/// Each view says what it is (View::get_accessible_info()): a role, a name, a
/// value, its states and the actions it takes; the window makes a tree of them
/// (Window::get_accessible_tree(), test::WindowRef::accessible_tree()). Views
/// whose role is none (layout containers, the text view inside a text
/// control) are left out, their children are not. A platform passes the
/// tree to the system's accessibility interface and the actions back to the
/// window as accessible_action, which the view does
/// (View::perform_accessible_action()) on the window's thread.
///
/// Haiku has no accessibility; the roles and actions follow AccessKit's, which
/// maps them to AT-SPI, UI Automation and NSAccessibility.

#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::accessibility {

/// An action for a window from assistive technology: "node" (int64) the node's
/// id, "action" (int32) an AccessibleAction, for set_value "value" (string) or
/// "number" (double). A reply, if asked for, has "error" as scripting replies
/// have (0 for done).
inline constexpr std::uint32_t accessible_action = four_char_code("_ACA");

/// To a window (from any thread through its messenger): announce "text"
/// (string) to assistive technology, "live" (int32) an AccessibleLive, as
/// Window::announce() does.
inline constexpr std::uint32_t announce = four_char_code("_ANN");

/// From a platform to a window: assistive technology began to listen, the
/// window passes its whole accessibility tree on at its next update
/// (platform::extension::PlatformWindow::update_accessibility()).
inline constexpr std::uint32_t accessibility_requested = four_char_code("_ARQ");

/// What a view is to assistive technology.
enum class AccessibleRole : std::uint8_t {
  none,                  ///< Not exposed; its children are (layout containers).
  window,                ///< A window (the root).
  dialog,                ///< A modal window.
  alert,                 ///< An alert (Alert).
  group,                 ///< Views that belong together, e.g. a GroupBox.
  label,                 ///< Static text (Label).
  button,                ///< A push button.
  check_box,             ///< A check box.
  radio_button,          ///< A radio button.
  slider,                ///< A slider.
  text_input,            ///< A single-line text field (TextField).
  multiline_text_input,  ///< A text view of several lines.
  /// A text field that hides typing; its text is never exposed.
  password_input,
  combo_box,           ///< A pop-up menu field (MenuField).
  list,                ///< A list of items to choose from (ListView).
  list_item,           ///< An item of a list.
  tree,                ///< An outline list (OutlineListView).
  tree_item,           ///< An item of an outline list.
  menu_bar,            ///< A menu bar.
  menu,                ///< An open menu.
  menu_item,           ///< An item of a menu.
  scroll_bar,          ///< A scroll bar.
  scroll_view,         ///< A view that scrolls its target.
  tab_list,            ///< The tabs of a tab view.
  tab,                 ///< A tab.
  tab_panel,           ///< The view of the selected tab.
  progress_indicator,  ///< A status bar.
  splitter,            ///< The divider of a split view.
  image,               ///< An image or icon.
  generic,             ///< Something else with a name or actions.
  /// A piece of a text view's text (a line, or up to 255 characters of one), an
  /// item of the text's node: its value is the text, with the lengths and
  /// positions of its characters.
  text_run,
  table,          ///< Rows in columns (ColumnListView).
  tree_table,     ///< A table whose rows have subrows.
  row,            ///< A row of a table, its cells its items.
  cell,           ///< A cell of a row.
  column_header,  ///< The title of a column, in the first row.
  /// A number field with buttons that step it (a spinner).
  spin_button,
  color_well,     ///< A control that chooses a color; its value "#rrggbb".
  toggle_button,  ///< A button that stays on or off; checked while on.
  toggle_switch   ///< An on/off switch (Switch); checked while on.
};

/// How a screen reader announces changes of a view (a live region).
enum class AccessibleLive : std::uint8_t {
  off,       ///< Not at all (the default).
  polite,    ///< When the user is idle, e.g. a status line.
  assertive  ///< At once, interrupting, e.g. an error.
};

/// A state of an accessible view.
enum class AccessibleState : std::uint32_t {
  disabled = 1U << 0,    ///< It takes no input.
  focusable = 1U << 1,   ///< It can take the keyboard focus.
  focused = 1U << 2,     ///< It has the keyboard focus (in the active window).
  checked = 1U << 3,     ///< A check box or radio button that is on.
  mixed = 1U << 4,       ///< A check box that is partly on.
  selected = 1U << 5,    ///< A selected item.
  expanded = 1U << 6,    ///< An item whose children show.
  collapsed = 1U << 7,   ///< An item whose children are hidden.
  read_only = 1U << 8,   ///< A text that cannot be edited.
  is_default = 1U << 9,  ///< The default button of its window.
  modal = 1U << 10       ///< A window that blocks the others.
};
LIBNGUI_FLAG_ENUM(AccessibleState)

/// A set of AccessibleState.
using AccessibleStates = Flags<AccessibleState>;

/// What assistive technology can ask an accessible view to do.
enum class AccessibleAction : std::uint32_t {
  click = 1U << 0,      ///< Activate it, as Space does (Control::key_down()).
  focus = 1U << 1,      ///< Give it the keyboard focus.
  increment = 1U << 2,  ///< Step its value up (sliders, scroll bars).
  decrement = 1U << 3,  ///< Step its value down.
  /// Set its value: a text ("value") or a number ("number").
  set_value = 1U << 4,
  expand = 1U << 5,    ///< Show an item's children (outline lists).
  collapse = 1U << 6,  ///< Hide an item's children.
  /// Select a text, or place the caret: "anchorItem", "anchorCharacter",
  /// "focusItem", "focusCharacter" (int32), positions in the node's text runs.
  set_text_selection = 1U << 7,
  /// Replace the selected text by "value" (string), as typing does.
  replace_selected_text = 1U << 8
};
LIBNGUI_FLAG_ENUM(AccessibleAction)

/// A set of AccessibleAction.
using AccessibleActions = Flags<AccessibleAction>;

/// A place in the text of a node: a character of one of its text runs.
struct AccessibleTextPosition {
  /// The text run: its index among the node's items.
  std::int32_t item = 0;
  /// The character in the run; its number of characters at the end of the run.
  std::int32_t character = 0;

  /// Whether both are the same.
  /// \param other The position to compare with.
  /// \return Whether item and character are equal.
  bool operator==(const AccessibleTextPosition& other) const = default;
};

/// The selection in the text of a node, or its caret (anchor and focus the
/// same).
struct AccessibleTextSelection {
  AccessibleTextPosition anchor;  ///< Where the selection began.
  AccessibleTextPosition focus;   ///< Where it ends, the caret.

  /// Whether both are the same.
  /// \param other The selection to compare with.
  /// \return Whether anchor and focus are equal.
  bool operator==(const AccessibleTextSelection& other) const = default;
};

/// What a view tells assistive technology (View::get_accessible_info()).
struct AccessibleInfo {
  /// What it is; none leaves it out.
  AccessibleRole role = AccessibleRole::none;
  std::string name;  ///< What it is called: a label or a title.
  /// More about it, e.g. its tooltip.
  std::string description;
  /// Its value as text (a text field's text, a menu field's choice); never a
  /// password.
  std::string value;
  /// Its value as a number (sliders, progress).
  std::optional<double> numeric_value;
  std::optional<double> minimum;  ///< The smallest number.
  std::optional<double> maximum;  ///< The largest number.
  std::optional<double> step;     ///< What AccessibleAction::increment adds.
  AccessibleStates states;        ///< Its states.
  AccessibleActions actions;      ///< What it can be asked to do.
  /// Its depth in an outline, from 1; std::nullopt if it is in none (NewGUI: 0
  /// before; every "none" of the info is std::nullopt, API consistency finding
  /// 58).
  std::optional<std::int32_t> level;
  /// A table's rows, its title row too.
  std::optional<std::int32_t> row_count;
  /// A table's columns.
  std::optional<std::int32_t> column_count;
  /// A row's or cell's row, from 0 (the titles).
  std::optional<std::int32_t> row_index;
  /// A cell's or column header's column, from 0.
  std::optional<std::int32_t> column_index;
  /// Whether a screen reader announces its name when it changes or the node
  /// comes.
  AccessibleLive live = AccessibleLive::off;
  /// A text's selection or caret, in its text runs.
  std::optional<AccessibleTextSelection> text_selection;
  /// A text run's characters: their lengths in bytes of its value, which add
  /// up to its length. A character is a grapheme; one of more than 255 bytes
  /// is given in pieces.
  std::vector<std::uint8_t> character_lengths;
  /// A text run's characters that begin a word (after the white space of the
  /// one before).
  std::vector<std::uint8_t> word_starts;
  /// Where its characters begin, from the run's left edge.
  std::vector<float> character_positions;
  /// How wide they are.
  std::vector<float> character_widths;

  /// Whether all of it is the same.
  /// \param other The info to compare with.
  /// \return Whether every member is equal.
  bool operator==(const AccessibleInfo& other) const = default;
};

/// A part of a view that is no view of its own, for assistive technology: a
/// list item, a tab, a menu item, a row of a table and its cells
/// (View::get_accessible_items()). An item with the state
/// AccessibleState::focused takes the focus while its view has it (a table's
/// focus row).
struct AccessibleItem {
  AccessibleInfo info;  ///< What it is.
  gfx::Rect frame{};    ///< Where it is, in its view's coordinates.
  /// The index of the earlier item it lies in (a row for its cells);
  /// std::nullopt: the view (NewGUI: -1 before, API consistency finding 58).
  std::optional<std::int32_t> parent;

  /// Whether all of it is the same.
  /// \param other The item to compare with.
  /// \return Whether info, frame and parent are equal.
  bool operator==(const AccessibleItem& other) const = default;
};

/// A node of a window's accessibility tree.
struct AccessibleNode {
  /// Stable while the view lives: its token; for item i of a view, the view's
  /// token times 2^32 plus i + 1. The node of the window's last announcement
  /// (Window::announce()) has the form of an item of the window, its token
  /// times 2^32 plus the number of announcements, and is new for each one.
  std::uint64_t id = 0;
  AccessibleInfo info;  ///< What it is.
  /// Where it is, in window coordinates (logical pixels).
  gfx::Rect bounds{};
  /// Its children's ids, in order.
  std::vector<std::uint64_t> children;

  /// Whether all of it is the same.
  /// \param other The node to compare with.
  /// \return Whether id, info, bounds and children are equal.
  bool operator==(const AccessibleNode& other) const = default;
};

/// The accessibility tree of a window: its nodes, the window first.
struct LIBNGUI_EXPORT AccessibleTree {
  /// All nodes, parents before their children.
  std::vector<AccessibleNode> nodes;
  /// The node with the focus, the window's if no view has it.
  std::uint64_t focus = 0;

  /// The node \a id, nullptr if there is none.
  /// \param id The node's id (AccessibleNode::id).
  /// \return The node in #nodes, valid while #nodes is unchanged; nullptr if
  /// no node has \a id.
  [[nodiscard]] const AccessibleNode* find(std::uint64_t id) const;
  /// The first node called \a name, or nullptr.
  /// \param name The name to look for, compared exactly with
  /// AccessibleInfo::name.
  /// \return The first such node in #nodes, valid while #nodes is unchanged;
  /// nullptr if there is none.
  [[nodiscard]] const AccessibleNode* find_by_name(std::string_view name) const;
  /// A line per node, indented by depth: role, name, value, states and actions
  /// (the accessibility snapshot). Stable across platforms.
  /// \return The lines, each ending in a newline, indented by two spaces per
  /// level, from the first node down its children; empty if there are no
  /// nodes.
  [[nodiscard]] std::string text() const;

  /// Whether nodes and focus are the same (a window passes a tree on only when
  /// it changed).
  /// \param other The tree to compare with.
  /// \return Whether nodes and focus are equal.
  bool operator==(const AccessibleTree& other) const = default;
};

/// The name of \a role in AccessibleTree::text(), e.g. "checkbox".
/// \param role The role to name.
/// \return The lowercase name, a static string; "none" for an unknown value.
LIBNGUI_EXPORT
std::string_view accessible_role_name(AccessibleRole role);

}  // namespace ngui::accessibility
