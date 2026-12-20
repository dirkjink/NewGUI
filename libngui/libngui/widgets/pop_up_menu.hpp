/*
 * Copyright 2003-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief PopUpMenu: a menu that opens on its own, such as a context menu.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/widgets/menu.hpp>

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::widgets::details {
class MenuTracker;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

/// How PopUpMenu::go() tracks the menu (Haiku's arguments of Go()).
struct PopUpOptions {
  /// Invoke the chosen item (Haiku's autoInvoke).
  bool auto_invoke = false;
  /// Open in sticky mode, until a click (Haiku's keepOpen).
  bool keep_open = false;
  /// On the screen: releasing the mouse in it keeps the menu open (Haiku's
  /// openRect).
  std::optional<gfx::Rect> click_to_open = std::nullopt;
};

/// A menu that opens on its own, e.g. as a context menu, or as the menu of a
/// MenuField (Haiku's BPopUpMenu). By default in radio mode, its superitem
/// showing the marked item's label.
///
/// go() opens it at a point of the screen, in a popup of the window whose
/// message is being handled, and returns at once; the menu follows the mouse
/// and the keyboard as a menu bar's menus do. Pressed and released within the
/// click time, it stays open until the next click (sticky). go() also works on
/// a menu that has a supermenu, e.g. the menu of a MenuField: the tracking
/// stays in this menu and its submenus, and the supermenu (the field's bar) is
/// left as it was, with nothing selected.
///
/// Differences to Haiku: go() is asynchronous only (Haiku waits for the choice
/// and returns the item, unless asked to be asynchronous): the choice arrives
/// through the \a done callback and, with \a auto_invoke, through the item's
/// message. Haiku's SetAsyncAutoDestruct() is the overload that takes
/// ownership. Items without a target send to the window go() was called in
/// (Haiku: to the menu's own window). The menu's item shortcuts are not
/// installed in the window. Haiku gave the tracking of a menu opened with go()
/// back to its supermenu when the mouse left it, which ended go() at once.
class LIBNGUI_EXPORT PopUpMenu : public Menu {
 public:
  /// How go() tracks the menu.
  using GoOptions = PopUpOptions;

  /// Called when the menu closes, with the chosen item or nullptr. The item is
  /// valid during the call. The menu is closed by then; the call may destroy it
  /// (e.g. to build it anew next time).
  using DoneFunction = std::function<void(MenuItem* item)>;

  /// A pop-up menu named \a name.
  /// \param name The menu's name.
  /// \param radio_mode Whether marking an item unmarks the others (radio
  /// mode).
  /// \param label_from_marked Whether the superitem shows the marked item's
  /// label.
  /// \param layout How the items are arranged.
  explicit PopUpMenu(std::string_view name, bool radio_mode = true,
                     bool label_from_marked = true,
                     MenuLayout layout = MenuLayout::in_column);
  /// Closes it first if it is open.
  ~PopUpMenu() override;
  PopUpMenu(const PopUpMenu&) = delete;
  PopUpMenu& operator=(const PopUpMenu&) = delete;
  PopUpMenu(PopUpMenu&&) = delete;
  PopUpMenu& operator=(PopUpMenu&&) = delete;

  /// Opens the menu with its left top corner at \a where (on the screen, moved
  /// onto it if needed) and tracks it; returns at once. Call it on the window's
  /// thread (of the window it opens in), while that window handles a message
  /// (e.g. in mouse_down()). Fails if there is no such window, if menus of that
  /// window are open, or if this menu is. With a supermenu (a MenuField's
  /// menu), only this menu is tracked.
  /// \param where The menu's left top corner, in screen coordinates.
  /// \param options How the menu is tracked.
  /// \param done Called when the menu closes, with the chosen item or nullptr;
  /// may be empty.
  /// \return Nothing once the menu is open; ErrorCode::invalid_argument if no
  /// window is handling a message on the calling thread, if menus of that
  /// window or this menu are open, or if the menu cannot be shown.
  [[nodiscard]] std::expected<void, Error> go(gfx::Point where,
                                              GoOptions options = {},
                                              DoneFunction done = {});
  /// As above, owning \a menu: it is destroyed after it closed and \a done was
  /// called (Haiku's SetAsyncAutoDestruct()).
  /// \param menu The menu to open; ownership passes to the call. If it fails,
  /// the menu is destroyed on return.
  /// \param where The menu's left top corner, in screen coordinates.
  /// \param options How the menu is tracked.
  /// \param done Called when the menu closes, with the chosen item or nullptr,
  /// before the menu is destroyed; may be empty.
  /// \return Nothing once the menu is open; ErrorCode::invalid_argument if
  /// \a menu is nullptr or for the reasons of the other overload.
  [[nodiscard]] static std::expected<void, Error> go(
      std::unique_ptr<PopUpMenu> menu, gfx::Point where, GoOptions options = {},
      DoneFunction done = {});

  /// Whether it is open after go().
  /// \return true from a successful go() until the menu closes.
  [[nodiscard]] bool is_tracking() const;

 protected:
  /// Where go() opens it; in a MenuField, so that the marked item lies over the
  /// field.
  /// \return The left top corner, in screen coordinates: the point given to
  /// go(), else the superitem's corner moved up by the marked item's offset.
  gfx::Point screen_location() override;

 private:
  gfx::Point where_ = {0, 0};
  bool use_where_ = false;
  std::unique_ptr<details::MenuTracker> tracker_;
};

}  // namespace ngui::widgets
