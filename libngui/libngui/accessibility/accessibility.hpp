/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/message.hpp>

/*! \file
    Accessibility (toolkit scope 11.3): what assistive technology such as a
    screen reader learns of a window. Each view says what it is
    (BView::GetAccessibleInfo()): a role, a name, a value, its states and the
    actions it takes; the window makes a tree of them
    (BWindow::GetAccessibleTree(), test::WindowRef::AccessibleTree()). Views
    whose role is None (layout containers, the text view inside a text
    control) are left out, their children are not. A platform passes the
    tree to the system's accessibility interface and the actions back to the
    window as kAccessibleAction, which the view does
    (BView::PerformAccessibleAction()) on the window's thread.

    Haiku has no accessibility; the roles and actions follow AccessKit's,
    which maps them to AT-SPI, UI Automation and NSAccessibility.
*/

namespace ngui {

/*! An action for a window from assistive technology: "node" (int64) the
    node's id, "action" (int32) an AccessibleAction, for SetValue "value"
    (string) or "number" (double). A reply, if asked for, has "error" as
    scripting replies have (0 for done). */
inline constexpr std::uint32_t kAccessibleAction = FourCharCode("_ACA");

/*! To a window (from any thread through its messenger): announce "text"
    (string) to assistive technology, "live" (int32) an AccessibleLive, as
    BWindow::Announce() does. */
inline constexpr std::uint32_t kAnnounce = FourCharCode("_ANN");

/*! From a platform to a window: assistive technology began to listen, the
    window passes its whole accessibility tree on at its next update
    (platform::PlatformWindow::UpdateAccessibility()). */
inline constexpr std::uint32_t kAccessibilityRequested = FourCharCode("_ARQ");

/*! What a view is to assistive technology. */
enum class AccessibleRole : std::uint8_t {
  None,               /*!< Not exposed; its children are (layout containers). */
  Window,             /*!< A window (the root). */
  Dialog,             /*!< A modal window. */
  Alert,              /*!< An alert (BAlert). */
  Group,              /*!< Views that belong together, e.g. a BBox. */
  Label,              /*!< Static text (BStringView). */
  Button,             /*!< A push button. */
  CheckBox,           /*!< A check box. */
  RadioButton,        /*!< A radio button. */
  Slider,             /*!< A slider. */
  TextInput,          /*!< A single-line text field (BTextControl). */
  MultilineTextInput, /*!< A text view of several lines. */
  PasswordInput,      /*!< A text field that hides typing; its text is never
                           exposed. */
  ComboBox,           /*!< A pop-up menu field (BMenuField). */
  List,               /*!< A list of items to choose from (BListView). */
  ListItem,           /*!< An item of a list. */
  Tree,               /*!< An outline list (BOutlineListView). */
  TreeItem,           /*!< An item of an outline list. */
  MenuBar,            /*!< A menu bar. */
  Menu,               /*!< An open menu. */
  MenuItem,           /*!< An item of a menu. */
  ScrollBar,          /*!< A scroll bar. */
  ScrollView,         /*!< A view that scrolls its target. */
  TabList,            /*!< The tabs of a tab view. */
  Tab,                /*!< A tab. */
  TabPanel,           /*!< The view of the selected tab. */
  ProgressIndicator,  /*!< A status bar. */
  Splitter,           /*!< The divider of a split view. */
  Image,              /*!< An image or icon. */
  Generic,            /*!< Something else with a name or actions. */
  TextRun,            /*!< A piece of a text view's text (a line, or up to 255
                           characters of one), an item of the text's node: its
                           value is the text, with the lengths and positions of its
                           characters. */
  Table,              /*!< Rows in columns (BColumnListView). */
  TreeTable,          /*!< A table whose rows have subrows. */
  Row,                /*!< A row of a table, its cells its items. */
  Cell,               /*!< A cell of a row. */
  ColumnHeader,       /*!< The title of a column, in the first row. */
  SpinButton,         /*!< A number field with buttons that step it (a
                           spinner). */
  ColorWell,    /*!< A control that chooses a color; its value "#rrggbb". */
  ToggleButton, /*!< A button that stays on or off; Checked while on. */
  Switch        /*!< An on/off switch (BSwitch); Checked while on. */
};

/*! How a screen reader announces changes of a view (a live region). */
enum class AccessibleLive : std::uint8_t {
  Off,      /*!< Not at all (the default). */
  Polite,   /*!< When the user is idle, e.g. a status line. */
  Assertive /*!< At once, interrupting, e.g. an error. */
};

/*! A state of an accessible view. */
enum class AccessibleState : std::uint32_t {
  Disabled = 1u << 0,  /*!< It takes no input. */
  Focusable = 1u << 1, /*!< It can take the keyboard focus. */
  Focused = 1u << 2,   /*!< It has the keyboard focus (in the active window). */
  Checked = 1u << 3,   /*!< A check box or radio button that is on. */
  Mixed = 1u << 4,     /*!< A check box that is partly on. */
  Selected = 1u << 5,  /*!< A selected item. */
  Expanded = 1u << 6,  /*!< An item whose children show. */
  Collapsed = 1u << 7, /*!< An item whose children are hidden. */
  ReadOnly = 1u << 8,  /*!< A text that cannot be edited. */
  Default = 1u << 9,   /*!< The default button of its window. */
  Modal = 1u << 10     /*!< A window that blocks the others. */
};
NGUI_FLAG_ENUM(AccessibleState)

/*! A set of AccessibleState. */
using AccessibleStates = Flags<AccessibleState>;

/*! What assistive technology can ask an accessible view to do. */
enum class AccessibleAction : std::uint32_t {
  Click = 1u << 0,     /*!< Activate it, as Space does (BControl::KeyDown()). */
  Focus = 1u << 1,     /*!< Give it the keyboard focus. */
  Increment = 1u << 2, /*!< Step its value up (sliders, scroll bars). */
  Decrement = 1u << 3, /*!< Step its value down. */
  SetValue = 1u << 4,  /*!< Set its value: a text ("value") or a number
                            ("number"). */
  Expand = 1u << 5,    /*!< Show an item's children (outline lists). */
  Collapse = 1u << 6,  /*!< Hide an item's children. */
  SetTextSelection = 1u << 7,
  /*!< Select a text, or place the caret: "anchorItem",
       "anchorCharacter", "focusItem", "focusCharacter"
       (int32), positions in the node's text runs. */
  ReplaceSelectedText = 1u << 8
  /*!< Replace the selected text by "value" (string), as
       typing does. */
};
NGUI_FLAG_ENUM(AccessibleAction)

/*! A set of AccessibleAction. */
using AccessibleActions = Flags<AccessibleAction>;

/*! A place in the text of a node: a character of one of its text runs. */
struct AccessibleTextPosition {
  std::int32_t item = 0; /*!< The text run: its index among the node's
                              items. */
  std::int32_t character = 0;
  /*!< The character in the run; its number of
       characters at the end of the run. */

  bool operator==(const AccessibleTextPosition& other) const = default;
  /*!< Whether both are the same. */
};

/*! The selection in the text of a node, or its caret (anchor and focus the
    same). */
struct AccessibleTextSelection {
  AccessibleTextPosition anchor; /*!< Where the selection began. */
  AccessibleTextPosition focus;  /*!< Where it ends, the caret. */

  bool operator==(const AccessibleTextSelection& other) const = default;
  /*!< Whether both are the same. */
};

/*! What a view tells assistive technology (BView::GetAccessibleInfo()). */
struct AccessibleInfo {
  AccessibleRole role = AccessibleRole::None;
  /*!< What it is; None leaves it out. */
  std::string name; /*!< What it is called: a label or a title. */
  std::string description;
  /*!< More about it, e.g. its tooltip. */
  std::string value; /*!< Its value as text (a text field's text, a
                          menu field's choice); never a password. */
  std::optional<double> numericValue;
  /*!< Its value as a number (sliders, progress). */
  std::optional<double> minimum; /*!< The smallest number. */
  std::optional<double> maximum; /*!< The largest number. */
  std::optional<double> step;    /*!< What Increment() adds. */
  AccessibleStates states;       /*!< Its states. */
  AccessibleActions actions;     /*!< What it can be asked to do. */
  std::int32_t level = 0;        /*!< Its depth in an outline, from 1; 0 if it
                                      is in none. */
  std::optional<std::int32_t> rowCount;
  /*!< A table's rows, its title row too. */
  std::optional<std::int32_t> columnCount;
  /*!< A table's columns. */
  std::optional<std::int32_t> rowIndex;
  /*!< A row's or cell's row, from 0 (the titles). */
  std::optional<std::int32_t> columnIndex;
  /*!< A cell's or column header's column, from 0. */
  AccessibleLive live = AccessibleLive::Off;
  /*!< Whether a screen reader announces its name when
       it changes or the node comes. */
  std::optional<AccessibleTextSelection> textSelection;
  /*!< A text's selection or caret, in its text runs. */
  std::vector<std::uint8_t> characterLengths;
  /*!< A text run's characters (graphemes): their
       lengths in bytes of its value. */
  std::vector<std::uint8_t> wordStarts;
  /*!< A text run's characters that begin a word (after
       the white space of the one before). */
  std::vector<float> characterPositions;
  /*!< Where its characters begin, from the run's left
       edge. */
  std::vector<float> characterWidths;
  /*!< How wide they are. */

  bool operator==(const AccessibleInfo& other) const = default;
  /*!< Whether all of it is the same. */
};

/*! A part of a view that is no view of its own, for assistive technology:
    a list item, a tab, a menu item, a row of a table and its cells
    (BView::GetAccessibleItems()). An item with the state Focused takes the
    focus while its view has it (a table's focus row). */
struct AccessibleItem {
  AccessibleInfo info; /*!< What it is. */
  gfx::Rect frame;     /*!< Where it is, in its view's coordinates. */
  std::int32_t parent = -1;
  /*!< The earlier item it lies in (a row for its
       cells), or -1: the view. */

  bool operator==(const AccessibleItem& other) const = default;
  /*!< Whether all of it is the same. */
};

/*! A node of a window's accessibility tree. */
struct AccessibleNode {
  std::uint64_t id = 0; /*!< Stable while the view lives: its token;
                             for item i of a view, the view's token
                             times 2^32 plus i + 1. */
  AccessibleInfo info;  /*!< What it is. */
  gfx::Rect bounds;     /*!< Where it is, in window coordinates
                             (logical pixels). */
  std::vector<std::uint64_t> children;
  /*!< Its children's ids, in order. */

  bool operator==(const AccessibleNode& other) const = default;
  /*!< Whether all of it is the same. */
};

/*! The accessibility tree of a window: its nodes, the window first. */
struct NGUI_EXPORT AccessibleTree {
  std::vector<AccessibleNode> nodes;
  /*!< All nodes, parents before their children. */
  std::uint64_t focus = 0; /*!< The node with the focus, the window's if no
                                view has it. */

  const AccessibleNode* Find(std::uint64_t id) const;
  /*!< The node \a id, nullptr if there is none. */
  const AccessibleNode* FindByName(std::string_view name) const;
  /*!< The first node called \a name, or nullptr. */
  std::string Text() const;
  /*!< A line per node, indented by depth: role, name,
       value, states and actions (the accessibility
       snapshot). Stable across platforms. */

  bool operator==(const AccessibleTree& other) const = default;
  /*!< Whether nodes and focus are the same (a window
       passes a tree on only when it changed). */
};

/*! The name of \a role in AccessibleTree::Text(), e.g. "checkbox". */
NGUI_EXPORT
std::string_view AccessibleRoleName(AccessibleRole role);

}  // namespace ngui
