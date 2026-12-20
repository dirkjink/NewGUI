/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the accessible tree of a window, its focus
// and actions. The other parts are in window.cpp and the other window_*.cpp
// files.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/drag_data.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_internal.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// The nodes of the items of \a view, whose node is at \a index and has the
// id \a token; \a offset moves a popup's views into window coordinates.
void add_accessible_items(accessibility::AccessibleTree& tree, const View& view,
                          std::uint64_t token, std::size_t index,
                          gfx::Point offset) {
  std::vector<accessibility::AccessibleItem> items;
  view.get_accessible_items(&items);
  // where each item's node is, for the items that lie in it
  std::vector<std::size_t> item_nodes;
  item_nodes.reserve(items.size());
  for (std::size_t i = 0; i < items.size(); i++) {
    accessibility::AccessibleNode item;
    item.id = (token << 32) | (static_cast<std::uint64_t>(i) + 1);
    item.info = std::move(items[i].info);
    item.bounds = view.convert_to_window(items[i].frame)
                      .offset_by_copy(offset.x, offset.y);
    const std::optional<std::int32_t> in = items[i].parent;
    const std::size_t parent_node =
        in.has_value() && *in >= 0 && std::cmp_less(*in, i)
            ? item_nodes[static_cast<std::size_t>(*in)]
            : index;
    tree.nodes[parent_node].children.push_back(item.id);
    item_nodes.push_back(tree.nodes.size());
    tree.nodes.push_back(std::move(item));
  }
}

}  // namespace

View* Window::last_view_child(View* parent) {
  while (true) {
    const std::int32_t count = parent->count_children();
    if (count == 0) {
      return parent;
    }
    parent = parent->child_at(count - 1);
  }
}

void Window::get_accessible_info(accessibility::AccessibleInfo* info) const {
  if (info == nullptr) {
    return;
  }
  const bool modal = feel_ == WindowFeel::modal_app;
  info->role = modal ? accessibility::AccessibleRole::dialog
                     : accessibility::AccessibleRole::window;
  info->name = title_;
  if (modal) {
    info->states |= accessibility::AccessibleState::modal;
  }
}

void Window::announce(std::string_view text,
                      accessibility::AccessibleLive live) {
  Message message(accessibility::announce);
  (void)message.add_string("text", text);
  (void)message.add_int32("live", static_cast<std::int32_t>(live));
  (void)post_message(message);
}

// The children of \a view in \a tree, under the node at \a parent.
void Window::add_accessible_children(accessibility::AccessibleTree& tree,
                                     const View* view, std::size_t parent,
                                     gfx::Point offset) {
  for (std::int32_t i = 0; i < view->count_children(); i++) {
    add_accessible_view(tree, view->child_at(i), parent, offset);
  }
}

// \a view in \a tree, if shown: a node if its role is not none, its items
// first; \a offset moves a popup's views into window coordinates.
void Window::add_accessible_view(accessibility::AccessibleTree& tree,
                                 const View* view, std::size_t parent,
                                 gfx::Point offset) {
  if (view == nullptr || view->is_hidden()) {
    return;
  }
  accessibility::AccessibleNode node;
  view->get_accessible_info(&node.info);
  if (node.info.role == accessibility::AccessibleRole::none) {
    add_accessible_children(tree, view, parent, offset);
    return;
  }
  const auto token =
      static_cast<std::uint64_t>(static_cast<const Handler*>(view)->token_);
  node.id = token;
  node.bounds = view->convert_to_window(view->bounds())
                    .offset_by_copy(offset.x, offset.y);
  tree.nodes[parent].children.push_back(node.id);
  const std::size_t index = tree.nodes.size();
  tree.nodes.push_back(std::move(node));
  add_accessible_items(tree, *view, token, index, offset);
  add_accessible_children(tree, view, index, offset);
}

// The open menus (not tooltips) in \a tree, where they are on the screen.
void Window::add_accessible_menus(accessibility::AccessibleTree& tree) const {
  const gfx::Point origin = surface_origin(nullptr);
  for (const std::unique_ptr<PopupSurface>& popup : popups_) {
    // a menu in its frame (MenuFrame), not a tooltip
    bool menu = false;
    details::for_each_view(popup->root.get(), [&](View* view) {
      menu = menu || dynamic_cast<const widgets::Menu*>(view) != nullptr;
    });
    if (!menu) {
      continue;
    }
    const gfx::Point at = surface_origin(popup->root.get());
    add_accessible_view(tree, popup->root.get(), 0,
                        {at.x - origin.x, at.y - origin.y});
  }
}

// The focus of \a tree: the node of the focus view or of a parent, or an
// item of it that has the focus itself (a table's focus row).
void Window::find_accessible_focus(accessibility::AccessibleTree& tree) const {
  for (const View* view = focus_; view != nullptr; view = view->parent()) {
    const auto id =
        static_cast<std::uint64_t>(static_cast<const Handler*>(view)->token_);
    if (tree.find(id) != nullptr) {
      tree.focus = id;
      break;
    }
  }
  if (tree.focus != tree.nodes.front().id) {
    for (const accessibility::AccessibleNode& node : tree.nodes) {
      if (node.id >> 32 == tree.focus &&
          node.info.states.has(accessibility::AccessibleState::focused)) {
        tree.focus = node.id;
        break;
      }
    }
  }
}

// The focus of \a tree while menus are tracked, the selected item of the
// innermost menu, and the focused state on the focus alone.
void Window::mark_accessible_focus(accessibility::AccessibleTree& tree) const {
  if (menu_tracking_ != nullptr) {
    for (const accessibility::AccessibleNode& node : tree.nodes) {
      if (node.info.role == accessibility::AccessibleRole::menu_item &&
          node.info.states.has(accessibility::AccessibleState::selected)) {
        tree.focus = node.id;
      }
    }
  }
  // only the focus is focused, while the window is active
  for (accessibility::AccessibleNode& node : tree.nodes) {
    if (is_active() && node.id == tree.focus && &node != &tree.nodes.front()) {
      node.info.states |= accessibility::AccessibleState::focused;
    } else {
      node.info.states.clear(accessibility::AccessibleState::focused);
    }
  }
}

accessibility::AccessibleTree Window::get_accessible_tree() const {
  accessibility::AccessibleTree tree;
  accessibility::AccessibleNode window;
  window.id =
      static_cast<std::uint64_t>(static_cast<const Handler*>(this)->token_);
  get_accessible_info(&window.info);
  window.bounds = {0, 0, frame_.width(), frame_.height()};
  tree.nodes.push_back(std::move(window));
  tree.focus = tree.nodes.front().id;

  if (root_ != nullptr) {
    add_accessible_children(tree, root_.get(), 0, {0, 0});
  }
  add_accessible_menus(tree);

  find_accessible_focus(tree);
  // the last announcement: a node of its own, new for each one
  if (!announcement_.empty()) {
    accessibility::AccessibleNode announcement;
    announcement.id = (tree.nodes.front().id << 32) | announcements_;
    announcement.info.role = accessibility::AccessibleRole::label;
    announcement.info.name = announcement_;
    announcement.info.live = announcement_live_;
    announcement.bounds = {0, 0, 0, 0};
    tree.nodes.front().children.push_back(announcement.id);
    tree.nodes.push_back(std::move(announcement));
  }

  mark_accessible_focus(tree);
  return tree;
}

View* Window::view_with_token(std::int32_t token) const {
  View* found = nullptr;
  const auto match = [&](View* view) {
    if (static_cast<const Handler*>(view)->token_ == token) {
      found = view;
    }
  };
  details::for_each_view(root_.get(), match);
  // and the views of open popups (menus)
  for (const std::unique_ptr<PopupSurface>& popup : popups_) {
    details::for_each_view(popup->root.get(), match);
  }
  return found;
}

// accessible_action: an action of assistive technology for a view.
void Window::accessible_action(Message* message) {
  const details::DispatchedMessage dispatched(this, message);
  const std::int64_t node = message->get_int64("node", 0);
  const auto action = static_cast<accessibility::AccessibleAction>(
      message->get_int32("action", 0));
  std::expected<void, Error> result;
  // a view's token, or its token times 2^32 plus one of its items' index + 1
  const auto id = static_cast<std::uint64_t>(node);
  const std::uint64_t token = id >> 32 != 0 ? id >> 32 : id;
  const auto item =
      static_cast<std::int64_t>(id >> 32 != 0 ? (id & 0xffffffffU) : 0) - 1;
  View* view =
      node > 0 && token <= static_cast<std::uint64_t>(
                               std::numeric_limits<std::int32_t>::max())
          ? view_with_token(static_cast<std::int32_t>(token))
          : nullptr;
  if (view == nullptr) {
    result = failure(ErrorCode::not_found, "no view is that node");
  } else if (item >= 0) {
    result = view->perform_accessible_item_action(
        static_cast<std::int32_t>(item), action, *message);
  } else {
    result = view->perform_accessible_action(action, *message);
  }
  // what changed reaches assistive technology at the next update, also
  // when nothing is drawn anew (a selection without the focus)
  schedule_update();
  // a message that the action's hook took is answered by whoever has it
  if (!dispatched.taken() && message->is_source_waiting()) {
    details::send_scripting_reply(*message, Message(msg_reply), result);
  }
}

// Passes the accessibility tree on to the platform when it changed, while
// assistive technology listens.
void Window::update_accessibility() {
  if (platform_window_ == nullptr ||
      !platform_window_->is_accessibility_active()) {
    accessible_tree_.reset();
    return;
  }
  accessibility::AccessibleTree tree = get_accessible_tree();
  if (accessible_tree_.has_value() && *accessible_tree_ == tree) {
    return;
  }
  if (decorator_ != nullptr) {
    // the platform's window has NewGUI's frame around the content
    accessibility::AccessibleTree in_window = tree;
    const gfx::Point offset = content_offset();
    for (accessibility::AccessibleNode& node : in_window.nodes) {
      node.bounds = {node.bounds.x0 + offset.x, node.bounds.y0 + offset.y,
                     node.bounds.x1 + offset.x, node.bounds.y1 + offset.y};
    }
    platform_window_->update_accessibility(in_window);
  } else {
    platform_window_->update_accessibility(tree);
  }
  accessible_tree_ = std::move(tree);
}

}  // namespace ngui
