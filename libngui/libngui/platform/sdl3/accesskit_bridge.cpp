/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The bridge to AccessKit: a window's accessibility
// tree as AccessKit's tree updates, AccessKit's action requests as
// accessible_action for the window. Modeled on AccessKit's SDL example
// (accesskit-c, examples/sdl/hello_world.c):
// - The adapter is made on the main thread while the window is still
//   hidden (the Windows adapter requires it).
// - Assistive technology that begins to listen gets the tree the window
//   passed on last, or the window alone, and the window is asked for its
//   whole tree (accessibility_requested).
// - Bounds are in logical pixels, which the window's node scales to device
//   pixels, as AccessKit wants them.

#include <libngui/platform/sdl3/private/accesskit_bridge.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/sdl3/private/accesskit_tree.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/version.hpp>

#include <accesskit.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if LIBNGUI_IS(OS_MACOS)
#  include <objc/runtime.h>
#endif

namespace ngui::platform::details {

namespace {

// Far from the tokens of views and windows: the window alone, before it
// passed its tree on.
constexpr std::uint64_t placeholder_id = std::uint64_t{1} << 62;

accesskit_role role_of(const accessibility::AccessibleInfo& info) {
  switch (info.role) {
    case accessibility::AccessibleRole::window:
      return ACCESSKIT_ROLE_WINDOW;
    case accessibility::AccessibleRole::dialog:
      return ACCESSKIT_ROLE_DIALOG;
    case accessibility::AccessibleRole::alert:
      return ACCESSKIT_ROLE_ALERT_DIALOG;
    case accessibility::AccessibleRole::group:
      return ACCESSKIT_ROLE_GROUP;
    case accessibility::AccessibleRole::label:
      return ACCESSKIT_ROLE_LABEL;
    case accessibility::AccessibleRole::button:
      return info.states.has(accessibility::AccessibleState::is_default)
                 ? ACCESSKIT_ROLE_DEFAULT_BUTTON
                 : ACCESSKIT_ROLE_BUTTON;
    case accessibility::AccessibleRole::check_box:
      return ACCESSKIT_ROLE_CHECK_BOX;
    case accessibility::AccessibleRole::radio_button:
      return ACCESSKIT_ROLE_RADIO_BUTTON;
    case accessibility::AccessibleRole::slider:
      return ACCESSKIT_ROLE_SLIDER;
    case accessibility::AccessibleRole::text_input:
      return ACCESSKIT_ROLE_TEXT_INPUT;
    case accessibility::AccessibleRole::multiline_text_input:
      return ACCESSKIT_ROLE_MULTILINE_TEXT_INPUT;
    case accessibility::AccessibleRole::password_input:
      return ACCESSKIT_ROLE_PASSWORD_INPUT;
    case accessibility::AccessibleRole::combo_box:
      return ACCESSKIT_ROLE_COMBO_BOX;
    case accessibility::AccessibleRole::list:
      return ACCESSKIT_ROLE_LIST_BOX;
    case accessibility::AccessibleRole::list_item:
      return ACCESSKIT_ROLE_LIST_BOX_OPTION;
    case accessibility::AccessibleRole::tree:
      return ACCESSKIT_ROLE_TREE;
    case accessibility::AccessibleRole::tree_item:
      return ACCESSKIT_ROLE_TREE_ITEM;
    case accessibility::AccessibleRole::menu_bar:
      return ACCESSKIT_ROLE_MENU_BAR;
    case accessibility::AccessibleRole::menu:
      return ACCESSKIT_ROLE_MENU;
    case accessibility::AccessibleRole::menu_item:
      return ACCESSKIT_ROLE_MENU_ITEM;
    case accessibility::AccessibleRole::scroll_bar:
      return ACCESSKIT_ROLE_SCROLL_BAR;
    case accessibility::AccessibleRole::scroll_view:
      return ACCESSKIT_ROLE_SCROLL_VIEW;
    case accessibility::AccessibleRole::tab_list:
      return ACCESSKIT_ROLE_TAB_LIST;
    case accessibility::AccessibleRole::tab:
      return ACCESSKIT_ROLE_TAB;
    case accessibility::AccessibleRole::tab_panel:
      return ACCESSKIT_ROLE_TAB_PANEL;
    case accessibility::AccessibleRole::progress_indicator:
      return ACCESSKIT_ROLE_PROGRESS_INDICATOR;
    case accessibility::AccessibleRole::splitter:
      return ACCESSKIT_ROLE_SPLITTER;
    case accessibility::AccessibleRole::image:
      return ACCESSKIT_ROLE_IMAGE;
    case accessibility::AccessibleRole::text_run:
      return ACCESSKIT_ROLE_TEXT_RUN;
    case accessibility::AccessibleRole::table:
      return ACCESSKIT_ROLE_TABLE;
    case accessibility::AccessibleRole::tree_table:
      return ACCESSKIT_ROLE_TREE_GRID;
    case accessibility::AccessibleRole::row:
      return ACCESSKIT_ROLE_ROW;
    case accessibility::AccessibleRole::cell:
      return ACCESSKIT_ROLE_CELL;
    case accessibility::AccessibleRole::column_header:
      return ACCESSKIT_ROLE_COLUMN_HEADER;
    case accessibility::AccessibleRole::spin_button:
      return ACCESSKIT_ROLE_SPIN_BUTTON;
    case accessibility::AccessibleRole::color_well:
      return ACCESSKIT_ROLE_COLOR_WELL;
    case accessibility::AccessibleRole::toggle_button:
      // a button with a toggled state (AT-SPI: toggle button)
      return ACCESSKIT_ROLE_BUTTON;
    case accessibility::AccessibleRole::toggle_switch:
      return ACCESSKIT_ROLE_SWITCH;
    case accessibility::AccessibleRole::none:
    case accessibility::AccessibleRole::generic:
      break;
  }
  return ACCESSKIT_ROLE_GENERIC_CONTAINER;
}

struct ActionPair {
  accessibility::AccessibleAction ours;
  accesskit_action theirs;
};

constexpr auto actions = std::to_array<ActionPair>(
    {{.ours = accessibility::AccessibleAction::click,
      .theirs = ACCESSKIT_ACTION_CLICK},
     {.ours = accessibility::AccessibleAction::focus,
      .theirs = ACCESSKIT_ACTION_FOCUS},
     {.ours = accessibility::AccessibleAction::increment,
      .theirs = ACCESSKIT_ACTION_INCREMENT},
     {.ours = accessibility::AccessibleAction::decrement,
      .theirs = ACCESSKIT_ACTION_DECREMENT},
     {.ours = accessibility::AccessibleAction::set_value,
      .theirs = ACCESSKIT_ACTION_SET_VALUE},
     {.ours = accessibility::AccessibleAction::expand,
      .theirs = ACCESSKIT_ACTION_EXPAND},
     {.ours = accessibility::AccessibleAction::collapse,
      .theirs = ACCESSKIT_ACTION_COLLAPSE},
     {.ours = accessibility::AccessibleAction::set_text_selection,
      .theirs = ACCESSKIT_ACTION_SET_TEXT_SELECTION},
     {.ours = accessibility::AccessibleAction::replace_selected_text,
      .theirs = ACCESSKIT_ACTION_REPLACE_SELECTED_TEXT}});

// The node of item \a item of the node \a owner (window.cpp gives items such
// ids).
std::uint64_t item_id(std::uint64_t owner, std::int32_t item) {
  return (owner << 32) | (static_cast<std::uint64_t>(item) + 1);
}

accesskit_tree_info* tree_info(std::uint64_t root) {
  accesskit_tree_info* info = accesskit_tree_info_new(root);
  accesskit_tree_info_set_toolkit_name(info, "NewGUI");
  accesskit_tree_info_set_toolkit_version(info, version_string);
  return info;
}

// The bridges by the number their adapter's handlers get instead of their
// address: freeing an adapter on Linux only queues its removal for
// AccessKit's thread (accesskit_unix 0.24, Adapter::drop), which may still
// call the handlers while and after the bridge goes. A handler finds its
// bridge under live_bridges_lock, which a bridge takes to leave.
std::mutex& live_bridges_lock() {
  static std::mutex value;
  return value;
}
std::map<std::uintptr_t, AccessKitBridge*>& live_bridges() {
  static std::map<std::uintptr_t, AccessKitBridge*> value;
  return value;
}
std::uintptr_t& last_bridge() {
  static std::uintptr_t value = 0;
  return value;
}

// The bridge of a handler's \a userdata, nullptr once it is gone; under
// live_bridges_lock.
AccessKitBridge* bridge_of(void* userdata) {
  const auto found =
      live_bridges().find(std::bit_cast<std::uintptr_t>(userdata));
  return found != live_bridges().end() ? found->second : nullptr;
}

// A text run's text as AccessKit can take it. AccessKit gets the value as
// a C string, which ends at a NUL and whose bytes that are no UTF-8 its
// bindings replace by longer ones, and cuts it into characters by the
// lengths; lengths that do not fit the value it reads make it panic, which
// ends the process. A text view holds whatever bytes it was given, so the
// value is made well-formed here, and the lengths are the node's only if
// they describe that value.
struct RunText {
  // well-formed UTF-8 without a NUL
  std::string value;
  // the bytes of each character of `value`; their sum is its size and
  // each ends where a code point ends
  std::vector<std::uint8_t> lengths;
  // Whether `lengths` are the node's own. Otherwise they are one per code
  // point, and what counts the node's characters (positions, widths, word
  // starts) fits no longer.
  bool as_given = true;
};

// Whether \a lengths cut \a value, well-formed UTF-8, into characters:
// none empty, each ending where a code point ends, all of them the value.
bool describes(std::span<const std::uint8_t> lengths, std::string_view value) {
  std::size_t at = 0;
  for (const std::uint8_t length : lengths) {
    if (length == 0 || length > value.size() - at) {
      return false;
    }
    at += length;
    if (at < value.size() &&
        (static_cast<unsigned char>(value[at]) & 0xc0U) == 0x80U) {
      return false;
    }
  }
  return at == value.size();
}

RunText run_text(const accessibility::AccessibleInfo& info) {
  RunText run;
  std::string without_nul = info.value;
  std::ranges::replace(without_nul, '\0', '\xff');
  // every byte that is no UTF-8, the NULs among them, becomes U+FFFD
  run.value = ngui::details::well_formed_utf8(without_nul);
  if (run.value == info.value && describes(info.character_lengths, run.value)) {
    run.lengths = info.character_lengths;
    return run;
  }
  run.as_given = false;
  for (std::size_t at = 0; at < run.value.size();) {
    const std::size_t length =
        ngui::details::utf8_sequence_length(run.value, at);
    run.lengths.push_back(static_cast<std::uint8_t>(length));
    at += length;
  }
  return run;
}

// Sets the label, description and value of \a made; \a run is its text if
// it is a text run.
void set_texts(accesskit_node* made, const accessibility::AccessibleInfo& info,
               const std::optional<RunText>& run) {
  if (!info.name.empty()) {
    accesskit_node_set_label(made, info.name.c_str());
  }
  if (!info.description.empty()) {
    accesskit_node_set_description(made, info.description.c_str());
  }
  // a text run always has a value, empty for an empty line (AccessKit
  // panics without one when assistive technology reads its text)
  if (run.has_value()) {
    accesskit_node_set_value(made, run->value.c_str());
  } else if (!info.value.empty()) {
    accesskit_node_set_value(made, info.value.c_str());
  } else if (info.role == accessibility::AccessibleRole::label &&
             !info.name.empty()) {
    // AccessKit reads static text from the value (AT-SPI's name and text)
    accesskit_node_set_value(made, info.name.c_str());
  }
}

// Sets the numeric value, its range and step, the level and the table
// position of \a made.
void set_numbers(accesskit_node* made,
                 const accessibility::AccessibleInfo& info) {
  if (info.numeric_value.has_value()) {
    accesskit_node_set_numeric_value(made, *info.numeric_value);
  }
  if (info.minimum.has_value()) {
    accesskit_node_set_min_numeric_value(made, *info.minimum);
  }
  if (info.maximum.has_value()) {
    accesskit_node_set_max_numeric_value(made, *info.maximum);
  }
  if (info.step.has_value()) {
    accesskit_node_set_numeric_value_step(made, *info.step);
  }
  if (info.level.has_value() && *info.level > 0) {
    accesskit_node_set_level(made, static_cast<std::size_t>(*info.level));
  }
  // tables
  const auto count = [](std::int32_t value) {
    return static_cast<std::size_t>(std::max(value, 0));
  };
  if (info.row_count.has_value()) {
    accesskit_node_set_row_count(made, count(*info.row_count));
  }
  if (info.column_count.has_value()) {
    accesskit_node_set_column_count(made, count(*info.column_count));
  }
  if (info.row_index.has_value()) {
    accesskit_node_set_row_index(made, count(*info.row_index));
  }
  if (info.column_index.has_value()) {
    accesskit_node_set_column_index(made, count(*info.column_index));
  }
}

// Sets the text run geometry of \a made and the selection in its runs.
void set_text_runs(accesskit_node* made,
                   const accessibility::AccessibleNode& node,
                   const std::optional<RunText>& run) {
  const accessibility::AccessibleInfo& info = node.info;
  // text runs and the selection in them
  if (run.has_value()) {
    const std::size_t characters = run->lengths.size();
    if (characters > 0) {
      accesskit_node_set_character_lengths(made, characters,
                                           run->lengths.data());
    }
    // what counts the characters is told only if it counts these: AccessKit
    // looks a character's position and width up by its index
    const bool counted = run->as_given;
    if (counted && !info.word_starts.empty() &&
        std::ranges::all_of(info.word_starts, [characters](std::uint8_t at) {
          return at < characters;
        })) {
      accesskit_node_set_word_starts(made, info.word_starts.size(),
                                     info.word_starts.data());
    }
    if (counted && characters > 0 &&
        info.character_positions.size() == characters) {
      accesskit_node_set_character_positions(made, characters,
                                             info.character_positions.data());
    }
    if (counted && characters > 0 &&
        info.character_widths.size() == characters) {
      accesskit_node_set_character_widths(made, characters,
                                          info.character_widths.data());
    }
  }
  if (info.text_selection.has_value()) {
    const accessibility::AccessibleTextSelection& selection =
        *info.text_selection;
    accesskit_node_set_text_selection(
        made, {.anchor = {.node = item_id(node.id, selection.anchor.item),
                          .character_index = static_cast<std::size_t>(
                              std::max(selection.anchor.character, 0))},
               .focus = {.node = item_id(node.id, selection.focus.item),
                         .character_index = static_cast<std::size_t>(
                             std::max(selection.focus.character, 0))}});
  }
}

// Sets the states of \a made.
void set_states(accesskit_node* made,
                const accessibility::AccessibleInfo& info) {
  const accessibility::AccessibleStates states = info.states;
  if (states.has(accessibility::AccessibleState::disabled)) {
    accesskit_node_set_disabled(made);
  }
  if (states.has(accessibility::AccessibleState::mixed)) {
    accesskit_node_set_toggled(made, ACCESSKIT_TOGGLED_MIXED);
  } else if (states.has(accessibility::AccessibleState::checked)) {
    accesskit_node_set_toggled(made, ACCESSKIT_TOGGLED_TRUE);
  } else if (info.role == accessibility::AccessibleRole::check_box ||
             info.role == accessibility::AccessibleRole::radio_button ||
             info.role == accessibility::AccessibleRole::toggle_button ||
             info.role == accessibility::AccessibleRole::toggle_switch) {
    accesskit_node_set_toggled(made, ACCESSKIT_TOGGLED_FALSE);
  }
  if (states.has(accessibility::AccessibleState::selected)) {
    accesskit_node_set_selected(made, true);
  }
  if (states.has(accessibility::AccessibleState::expanded)) {
    accesskit_node_set_expanded(made, true);
  } else if (states.has(accessibility::AccessibleState::collapsed)) {
    accesskit_node_set_expanded(made, false);
  }
  if (states.has(accessibility::AccessibleState::read_only)) {
    accesskit_node_set_read_only(made);
  }
  if (states.has(accessibility::AccessibleState::modal)) {
    accesskit_node_set_modal(made);
  }
}

}  // namespace

accesskit_node* make_node(const accessibility::AccessibleNode& node, bool root,
                          double scale) {
  const accessibility::AccessibleInfo& info = node.info;
  accesskit_node* made = accesskit_node_new(role_of(info));
  // a node with characters is read as a text run whatever its role says
  const std::optional<RunText> run =
      info.role == accessibility::AccessibleRole::text_run ||
              !info.character_lengths.empty()
          ? std::optional<RunText>(run_text(info))
          : std::nullopt;
  set_texts(made, info, run);
  set_numbers(made, info);
  set_text_runs(made, node, run);
  if (info.live == accessibility::AccessibleLive::polite) {
    accesskit_node_set_live(made, ACCESSKIT_LIVE_POLITE);
  } else if (info.live == accessibility::AccessibleLive::assertive) {
    accesskit_node_set_live(made, ACCESSKIT_LIVE_ASSERTIVE);
  }

  set_states(made, info);
  for (const ActionPair& action : actions) {
    if (info.actions.has(action.ours)) {
      accesskit_node_add_action(made, action.theirs);
    }
  }

  accesskit_node_set_bounds(made, {.x0 = node.bounds.x0,
                                   .y0 = node.bounds.y0,
                                   .x1 = node.bounds.x1,
                                   .y1 = node.bounds.y1});
  if (root) {
    accesskit_node_set_transform(made, accesskit_affine_scale(scale));
  }
  for (const std::uint64_t child : node.children) {
    accesskit_node_push_child(made, child);
  }
  return made;
}

accesskit_tree_update* make_tree_update(
    const accessibility::AccessibleTree& tree, double scale) {
  if (tree.nodes.empty()) {
    return make_placeholder_update(placeholder_id, {});
  }
  accesskit_tree_update* update = accesskit_tree_update_with_capacity_and_focus(
      tree.nodes.size(), tree.focus);
  for (std::size_t i = 0; i < tree.nodes.size(); i++) {
    accesskit_tree_update_push_node(update, tree.nodes[i].id,
                                    make_node(tree.nodes[i], i == 0, scale));
  }
  accesskit_tree_update_set_tree_info(update, tree_info(tree.nodes.front().id));
  return update;
}

accesskit_tree_update* make_placeholder_update(std::uint64_t id,
                                               const std::string& title) {
  accesskit_tree_update* update =
      accesskit_tree_update_with_capacity_and_focus(1, id);
  accesskit_node* window = accesskit_node_new(ACCESSKIT_ROLE_WINDOW);
  if (!title.empty()) {
    accesskit_node_set_label(window, title.c_str());
  }
  accesskit_tree_update_push_node(update, id, window);
  accesskit_tree_update_set_tree_info(update, tree_info(id));
  return update;
}

std::optional<Message> action_message(const accesskit_action_request& request) {
  const ActionPair* pair = nullptr;
  for (const ActionPair& action : actions) {
    if (action.theirs == request.action) {
      pair = &action;
    }
  }
  constexpr auto largest =
      static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
  if (pair == nullptr || request.target_node > largest) {
    return std::nullopt;
  }
  Message message(accessibility::accessible_action);
  (void)message.add_int64("node",
                          static_cast<std::int64_t>(request.target_node));
  (void)message.add_int32("action", static_cast<std::int32_t>(pair->ours));
  if (request.data.has_value) {
    const accesskit_action_data& data = request.data.value;
    // AccessKit's C API: a tagged union, read by its tag
    // NOLINTBEGIN(cppcoreguidelines-pro-type-union-access)
    if (data.tag == ACCESSKIT_ACTION_DATA_VALUE && data.value != nullptr) {
      (void)message.add_string("value", data.value);
    } else if (data.tag == ACCESSKIT_ACTION_DATA_NUMERIC_VALUE) {
      (void)message.add_double("number", data.numeric_value);
    } else if (data.tag == ACCESSKIT_ACTION_DATA_SET_TEXT_SELECTION) {
      // positions in text runs: items of the target's node
      const accesskit_text_selection& selection = data.set_text_selection;
      const auto item = [&](accesskit_node_id id) -> std::int32_t {
        if (id >> 32 != request.target_node) {
          return -1;
        }
        return static_cast<std::int32_t>(id & 0xffffffffU) - 1;
      };
      const auto character = [](std::size_t index) {
        return static_cast<std::int32_t>(std::min<std::size_t>(
            index, static_cast<std::size_t>(
                       std::numeric_limits<std::int32_t>::max())));
      };
      (void)message.add_int32("anchorItem", item(selection.anchor.node));
      (void)message.add_int32("anchorCharacter",
                              character(selection.anchor.character_index));
      (void)message.add_int32("focusItem", item(selection.focus.node));
      (void)message.add_int32("focusCharacter",
                              character(selection.focus.character_index));
    }
    // NOLINTEND(cppcoreguidelines-pro-type-union-access)
  }
  return message;
}

AccessKitBridge::AccessKitBridge(Messenger target, std::string title)
    : target_(std::move(target)), title_(std::move(title)) {
  const std::scoped_lock bridges(live_bridges_lock());
  // Counted under the bridges' lock.
  // NOLINTNEXTLINE(cppcoreguidelines-prefer-member-initializer)
  number_ = ++last_bridge();
  live_bridges().emplace(number_, this);
}

std::unique_ptr<AccessKitBridge> AccessKitBridge::create(SDL_Window* window,
                                                         Messenger target,
                                                         std::string title) {
  if constexpr (!has_accesskit_adapter) {
    return nullptr;
  }
  std::unique_ptr<AccessKitBridge> bridge(
      new AccessKitBridge(std::move(target), std::move(title)));
  // NOLINTNEXTLINE(performance-no-int-to-ptr): a number, never dereferenced
  void* handlers = std::bit_cast<void*>(bridge->number_);
#if LIBNGUI_IS(OS_WINDOWS)
  auto* hwnd = static_cast<HWND>(
      SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                             SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  if (hwnd == nullptr) {
    return nullptr;
  }
  bridge->adapter_ = accesskit_windows_subclassing_adapter_new(
      hwnd, &activated, handlers, &action, handlers);
#elif LIBNGUI_IS(OS_LINUX)
  (void)window;
  bridge->adapter_ = accesskit_unix_adapter_new(
      &activated, handlers, &action, handlers, &deactivated, handlers);
#elif LIBNGUI_IS(OS_MACOS)
  // SDL's Cocoa window; none with the offscreen driver
  void* ns_window =
      SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                             SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  if (ns_window == nullptr) {
    return nullptr;
  }
  // SDL keeps the keyboard focus on the window, not on its content view:
  // its class asks the view for the focused element (once per class; it
  // cannot be undone, AccessKit is linked statically).
  static std::once_flag forwarder;
  std::call_once(forwarder, [ns_window] {
    accesskit_macos_add_focus_forwarder_to_window_class(
        object_getClassName(static_cast<id>(ns_window)));
  });
  bridge->adapter_ = accesskit_macos_subclassing_adapter_for_window(
      ns_window, &activated, handlers, &action, handlers);
#else
  (void)window;
  (void)handlers;
#endif
  return bridge;
}

AccessKitBridge::~AccessKitBridge() {
  // a handler running now ends first; later ones find no bridge
  {
    const std::scoped_lock bridges(live_bridges_lock());
    live_bridges().erase(number_);
  }
#if LIBNGUI_IS(OS_WINDOWS)
  if (adapter_ != nullptr) {
    accesskit_windows_subclassing_adapter_free(adapter_);
  }
#elif LIBNGUI_IS(OS_LINUX)
  if (adapter_ != nullptr) {
    accesskit_unix_adapter_free(adapter_);
  }
#elif LIBNGUI_IS(OS_MACOS)
  if (adapter_ != nullptr) {
    accesskit_macos_subclassing_adapter_free(adapter_);
  }
#endif
}

bool AccessKitBridge::is_active() const { return active_.load(); }

void AccessKitBridge::set_target(Messenger target) {
  const std::scoped_lock lock(lock_);
  target_ = std::move(target);
}

void AccessKitBridge::set_tree(const accessibility::AccessibleTree& tree,
                               double scale) {
  const std::scoped_lock lock(lock_);
  tree_ = tree;
  scale_ = scale;
}

void AccessKitBridge::push() {
  // without the lock: the adapter asks update() for the tree
#if LIBNGUI_IS(OS_WINDOWS)
  if (adapter_ == nullptr) {
    return;
  }
  if (accesskit_windows_queued_events* events =
          accesskit_windows_subclassing_adapter_update_if_active(
              adapter_, &update, this)) {
    accesskit_windows_queued_events_raise(events);
  }
#elif LIBNGUI_IS(OS_LINUX)
  if (adapter_ != nullptr) {
    accesskit_unix_adapter_update_if_active(adapter_, &update, this);
  }
#elif LIBNGUI_IS(OS_MACOS)
  if (adapter_ == nullptr) {
    return;
  }
  if (accesskit_macos_queued_events* events =
          accesskit_macos_subclassing_adapter_update_if_active(adapter_,
                                                               &update, this)) {
    accesskit_macos_queued_events_raise(events);
  }
#endif
}

void AccessKitBridge::set_focused(bool focused) {
#if LIBNGUI_IS(OS_LINUX)
  if (adapter_ != nullptr) {
    accesskit_unix_adapter_update_window_focus_state(adapter_, focused);
  }
#else
  // the subclassing adapter follows the window's focus itself
  (void)focused;
#endif
}

void AccessKitBridge::set_bounds(double x0, double y0, double x1, double y1) {
#if LIBNGUI_IS(OS_LINUX)
  if (adapter_ != nullptr) {
    const accesskit_rect bounds{x0, y0, x1, y1};
    accesskit_unix_adapter_set_root_window_bounds(adapter_, bounds, bounds);
  }
#else
  (void)x0;
  (void)y0;
  (void)x1;
  (void)y1;
#endif
}

accesskit_tree_update* AccessKitBridge::current_update() {
  const std::scoped_lock lock(lock_);
  if (tree_.has_value() && !tree_->nodes.empty()) {
    return make_tree_update(*tree_, scale_);
  }
  return make_placeholder_update(placeholder_id, title_);
}

// Assistive technology begins to listen (on Linux on AccessKit's thread,
// on Windows and macOS on the window's, the main thread).
accesskit_tree_update* AccessKitBridge::activated(void* userdata) noexcept {
  Messenger target;
  {
    const std::scoped_lock bridges(live_bridges_lock());
    AccessKitBridge* bridge = bridge_of(userdata);
    // gone: no tree, AccessKit removes the adapter next
    if (bridge == nullptr) {
      return nullptr;
    }
    bridge->active_ = true;
    const std::scoped_lock lock(bridge->lock_);
    target = bridge->target_;
  }
  // sent without live_bridges_lock, which a bridge going elsewhere waits for
  (void)target.send_message(accessibility::accessibility_requested);
  const std::scoped_lock bridges(live_bridges_lock());
  AccessKitBridge* bridge = bridge_of(userdata);
  return bridge != nullptr ? bridge->current_update() : nullptr;
}

void AccessKitBridge::action(accesskit_action_request* request,
                             void* userdata) noexcept {
  std::optional<Message> message = action_message(*request);
  accesskit_action_request_free(request);
  if (!message.has_value()) {
    return;
  }
  Messenger target;
  {
    const std::scoped_lock bridges(live_bridges_lock());
    AccessKitBridge* bridge = bridge_of(userdata);
    if (bridge == nullptr) {
      return;
    }
    const std::scoped_lock lock(bridge->lock_);
    target = bridge->target_;
  }
  (void)target.send_message(*message);
}

void AccessKitBridge::deactivated(void* userdata) noexcept {
  const std::scoped_lock bridges(live_bridges_lock());
  if (AccessKitBridge* bridge = bridge_of(userdata)) {
    bridge->active_ = false;
  }
}

accesskit_tree_update* AccessKitBridge::update(void* userdata) noexcept {
  return static_cast<AccessKitBridge*>(userdata)->current_update();
}

}  // namespace ngui::platform::details
