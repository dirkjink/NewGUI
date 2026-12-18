/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Accessibility (toolkit scope 11.3): the tree of a window and its text.

#include <libngui/accessibility/accessibility.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <span>
#include <string>
#include <string_view>
namespace ngui::accessibility {

namespace {

struct Name {
  std::uint32_t flag;
  const char* name;
};

constexpr auto state_names = std::to_array<Name>(
    {{.flag = static_cast<std::uint32_t>(AccessibleState::disabled),
      .name = "disabled"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::focusable),
      .name = "focusable"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::focused),
      .name = "focused"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::checked),
      .name = "checked"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::mixed),
      .name = "mixed"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::selected),
      .name = "selected"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::expanded),
      .name = "expanded"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::collapsed),
      .name = "collapsed"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::read_only),
      .name = "readonly"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::is_default),
      .name = "default"},
     {.flag = static_cast<std::uint32_t>(AccessibleState::modal),
      .name = "modal"}});

constexpr auto action_names = std::to_array<Name>(
    {{.flag = static_cast<std::uint32_t>(AccessibleAction::click),
      .name = "click"},
     {.flag = static_cast<std::uint32_t>(AccessibleAction::focus),
      .name = "focus"},
     {.flag = static_cast<std::uint32_t>(AccessibleAction::increment),
      .name = "increment"},
     {.flag = static_cast<std::uint32_t>(AccessibleAction::decrement),
      .name = "decrement"},
     {.flag = static_cast<std::uint32_t>(AccessibleAction::set_value),
      .name = "setvalue"},
     {.flag = static_cast<std::uint32_t>(AccessibleAction::expand),
      .name = "expand"},
     {.flag = static_cast<std::uint32_t>(AccessibleAction::collapse),
      .name = "collapse"},
     {.flag = static_cast<std::uint32_t>(AccessibleAction::set_text_selection),
      .name = "settextselection"},
     {.flag =
          static_cast<std::uint32_t>(AccessibleAction::replace_selected_text),
      .name = "replaceselectedtext"}});

// The names of the flags \a bits, separated by ", ".
std::string names(std::uint32_t bits, std::span<const Name> names) {
  std::string text;
  for (const Name& name : names) {
    if ((bits & name.flag) != 0) {
      text += (text.empty() ? "" : ", ") + std::string(name.name);
    }
  }
  return text;
}

std::string number(double value) { return std::format("{:g}", value); }

// Appends the numeric value of \a info and its range to \a line.
void append_numeric_value(std::string& line, const AccessibleInfo& info) {
  if (info.numeric_value.has_value()) {
    line += " = " + number(*info.numeric_value);
    if (info.minimum.has_value() || info.maximum.has_value()) {
      line += " (" + (info.minimum ? number(*info.minimum) : std::string("?")) +
              ".." + (info.maximum ? number(*info.maximum) : std::string("?"));
      if (info.step.has_value()) {
        line += " by " + number(*info.step);
      }
      line += ")";
    }
  }
}

// Appends the level of \a info and its place in a table to \a line.
void append_level_and_grid(std::string& line, const AccessibleInfo& info) {
  if (info.level.has_value()) {
    line += " level " + std::to_string(*info.level);
  }
  if (info.row_count.has_value()) {
    line += " rows " + std::to_string(*info.row_count);
  }
  if (info.column_count.has_value()) {
    line += " columns " + std::to_string(*info.column_count);
  }
  if (info.row_index.has_value()) {
    line += " row " + std::to_string(*info.row_index);
  }
  if (info.column_index.has_value()) {
    line += " column " + std::to_string(*info.column_index);
  }
}

// Appends the text selection and text run of \a info to \a line.
void append_text(std::string& line, const AccessibleInfo& info) {
  if (info.text_selection.has_value()) {
    const AccessibleTextSelection& selection = *info.text_selection;
    line += " selection " + std::to_string(selection.anchor.item) + ":" +
            std::to_string(selection.anchor.character) + ".." +
            std::to_string(selection.focus.item) + ":" +
            std::to_string(selection.focus.character);
  }
  if (info.role == AccessibleRole::text_run) {
    line +=
        " (" + std::to_string(info.character_lengths.size()) + " characters";
    if (!info.word_starts.empty()) {
      line += ", words at";
      for (const std::uint8_t start : info.word_starts) {
        line += " " + std::to_string(start);
      }
    }
    line += ")";
  }
}

std::string node_line(const AccessibleNode& node) {
  const AccessibleInfo& info = node.info;
  std::string line(accessible_role_name(info.role));
  if (!info.name.empty()) {
    line += " \"" + info.name + "\"";
  }
  if (!info.value.empty()) {
    line += " = \"" + info.value + "\"";
  }
  append_numeric_value(line, info);
  append_level_and_grid(line, info);
  append_text(line, info);
  if (info.live == AccessibleLive::polite) {
    line += " live polite";
  } else if (info.live == AccessibleLive::assertive) {
    line += " live assertive";
  }
  if (!info.description.empty()) {
    line += " \"" + info.description + "\"";
  }
  const std::string states = names(info.states.raw(), state_names);
  if (!states.empty()) {
    line += " [" + states + "]";
  }
  const std::string actions = names(info.actions.raw(), action_names);
  if (!actions.empty()) {
    line += " {" + actions + "}";
  }
  return line;
}

}  // namespace

std::string_view accessible_role_name(AccessibleRole role) {
  switch (role) {
    case AccessibleRole::none:
      return "none";
    case AccessibleRole::window:
      return "window";
    case AccessibleRole::dialog:
      return "dialog";
    case AccessibleRole::alert:
      return "alert";
    case AccessibleRole::group:
      return "group";
    case AccessibleRole::label:
      return "label";
    case AccessibleRole::button:
      return "button";
    case AccessibleRole::check_box:
      return "checkbox";
    case AccessibleRole::radio_button:
      return "radiobutton";
    case AccessibleRole::slider:
      return "slider";
    case AccessibleRole::text_input:
      return "textinput";
    case AccessibleRole::multiline_text_input:
      return "multilinetextinput";
    case AccessibleRole::password_input:
      return "passwordinput";
    case AccessibleRole::combo_box:
      return "combobox";
    case AccessibleRole::list:
      return "list";
    case AccessibleRole::list_item:
      return "listitem";
    case AccessibleRole::tree:
      return "tree";
    case AccessibleRole::tree_item:
      return "treeitem";
    case AccessibleRole::menu_bar:
      return "menubar";
    case AccessibleRole::menu:
      return "menu";
    case AccessibleRole::menu_item:
      return "menuitem";
    case AccessibleRole::scroll_bar:
      return "scrollbar";
    case AccessibleRole::scroll_view:
      return "scrollview";
    case AccessibleRole::tab_list:
      return "tablist";
    case AccessibleRole::tab:
      return "tab";
    case AccessibleRole::tab_panel:
      return "tabpanel";
    case AccessibleRole::progress_indicator:
      return "progressindicator";
    case AccessibleRole::splitter:
      return "splitter";
    case AccessibleRole::image:
      return "image";
    case AccessibleRole::generic:
      return "generic";
    case AccessibleRole::text_run:
      return "textrun";
    case AccessibleRole::table:
      return "table";
    case AccessibleRole::tree_table:
      return "treetable";
    case AccessibleRole::row:
      return "row";
    case AccessibleRole::cell:
      return "cell";
    case AccessibleRole::column_header:
      return "columnheader";
    case AccessibleRole::spin_button:
      return "spinbutton";
    case AccessibleRole::color_well:
      return "colorwell";
    case AccessibleRole::toggle_button:
      return "togglebutton";
    case AccessibleRole::toggle_switch:
      return "switch";
  }
  return "none";
}

const AccessibleNode* AccessibleTree::find(std::uint64_t id) const {
  for (const AccessibleNode& node : nodes) {
    if (node.id == id) {
      return &node;
    }
  }
  return nullptr;
}

const AccessibleNode* AccessibleTree::find_by_name(
    std::string_view name) const {
  for (const AccessibleNode& node : nodes) {
    if (node.info.name == name) {
      return &node;
    }
  }
  return nullptr;
}

std::string AccessibleTree::text() const {
  std::string text;
  if (nodes.empty()) {
    return text;
  }
  const std::function<void(const AccessibleNode&, int)> add =
      [&](const AccessibleNode& node, int depth) {
        text += std::string(static_cast<std::size_t>(depth) * 2, ' ') +
                node_line(node) + "\n";
        for (const std::uint64_t child : node.children) {
          if (const AccessibleNode* found = find(child)) {
            add(*found, depth + 1);
          }
        }
      };
  add(nodes.front(), 0);
  return text;
}

}  // namespace ngui::accessibility
