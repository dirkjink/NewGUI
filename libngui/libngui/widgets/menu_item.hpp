// SPDX-FileCopyrightText: 2006-2025 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief MenuItem: an item of a Menu.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>

namespace ngui {
class Window;
}  // namespace ngui

namespace ngui::widgets::details {
class MenuTracker;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class Menu;

/// An item of a Menu (Haiku's BMenuItem): a label that sends its message when
/// chosen, or opens a submenu; it may be marked, disabled, have a keyboard
/// shortcut and a trigger character.
///
/// Differences to Haiku: the item owns its submenu and its message
/// (std::unique_ptr); the menu owns its items; the drawing hooks get the
/// DrawContext. The trigger index is a byte offset into the UTF-8 label.
/// frame() is half-open; internally the item keeps Haiku's inclusive rectangle,
/// so the layout arithmetic is Haiku's.
class LIBNGUI_EXPORT MenuItem : public Invoker {
 public:
  /// An item with \a label that sends \a message; \a shortcut is a character
  /// typed with \a modifiers.
  /// \param label The label; empty for none.
  /// \param message The message it sends when chosen; the item owns it. nullptr
  /// for none.
  /// \param shortcut The shortcut character; 0 for none.
  /// \param modifiers The shortcut's modifier keys; Command is added unless
  /// Modifier::no_command is given. Ignored without a shortcut.
  MenuItem(std::string_view label, std::unique_ptr<Message> message,
           std::uint32_t shortcut = 0, ModifierFlags modifiers = {});
  /// An item that opens \a menu; its label is the menu's name (or the marked
  /// item's label).
  /// \param menu The submenu, taken over by the item. nullptr gives a plain
  /// item without a label.
  /// \param message The message it sends when invoked; the item owns it.
  /// nullptr for none.
  explicit MenuItem(std::unique_ptr<Menu> menu,
                    std::unique_ptr<Message> message = nullptr);
  /// Destroys the item and its submenu.
  ~MenuItem() override;

  MenuItem(const MenuItem&) = delete;
  MenuItem& operator=(const MenuItem&) = delete;
  MenuItem(MenuItem&&) = delete;
  MenuItem& operator=(MenuItem&&) = delete;

  /// Sets the label.
  /// \param string The new label; empty for none.
  virtual void set_label(std::string_view string);
  /// Enables or disables the item (and its submenu). A disabled item with a
  /// submenu is not selected and does not open its submenu (Haiku: it did,
  /// ADR-117).
  /// \param enable true to enable the item, false to disable it.
  virtual void set_enabled(bool enable);
  /// Marks it with a check mark; in a radio menu the others lose theirs.
  /// \param mark true to mark the item, false to remove the mark.
  virtual void set_marked(bool mark);
  /// The character that chooses it from the keyboard; 0 for one chosen by the
  /// menu.
  /// \param trigger The trigger character, found in the label regardless of
  /// case; 0 for one chosen by the menu. With a character the label does not
  /// have, the item has no trigger, as in Haiku: the menu chooses none for
  /// it, and gives that character to no other item either.
  virtual void set_trigger(char trigger);
  /// The keyboard shortcut: \a shortcut with \a modifiers, always with Command
  /// unless Modifier::no_command is given; installed in the window of the
  /// item's menu (see Window::add_shortcut()).
  /// \param shortcut The shortcut character; 0 removes the shortcut.
  /// \param modifiers The modifier keys; Command is added unless
  /// Modifier::no_command is given. Ignored without a shortcut.
  void set_shortcut(std::uint32_t shortcut, ModifierFlags modifiers);

  /// The label.
  /// \return The label; empty if there is none.
  [[nodiscard]] const std::string& label() const;
  /// Enabled, and so are its submenu and its menu.
  /// \return true if the item can be chosen, false if it, its submenu or its
  /// menu is disabled.
  [[nodiscard]] bool is_enabled() const;
  /// Whether it is marked.
  /// \return true if the item is marked, false otherwise.
  [[nodiscard]] bool is_marked() const;
  /// The trigger set with set_trigger(), or 0.
  /// \return The trigger set with set_trigger(); 0 if none was set.
  [[nodiscard]] char trigger() const;
  /// The shortcut character; its modifiers in \a modifiers.
  /// \param modifiers Receives the shortcut's modifier keys; may be nullptr.
  /// \return The shortcut character; 0 if there is no shortcut.
  [[nodiscard]] std::uint32_t shortcut(
      ModifierFlags* modifiers = nullptr) const;
  /// The submenu, or nullptr.
  /// \return The submenu, owned by the item; nullptr if there is none.
  [[nodiscard]] Menu* submenu();
  /// As above, for a item that is only read (ADR-162).
  /// \return The submenu, owned by the item; nullptr if there is none.
  [[nodiscard]] const Menu* submenu() const;
  /// The menu it is in, or nullptr.
  /// \return The menu that owns the item; nullptr if it is in none.
  [[nodiscard]] Menu* menu();
  /// As above, for a item that is only read (ADR-162).
  /// \return The menu that owns the item; nullptr if it is in none.
  [[nodiscard]] const Menu* menu() const;
  /// Where it is in its menu.
  /// \return The item's frame, in the coordinates of its menu.
  [[nodiscard]] gfx::Rect frame() const;

  /// Sends the message with "index", "when" and "source"; marks the item in a
  /// radio menu. Fails for a disabled item or without a message.
  /// \param message The message to send a copy of, which stays the caller's;
  /// nullptr for the item's own message.
  /// \return Nothing on success; ErrorCode::not_supported for a disabled item,
  /// ErrorCode::invalid_argument without a message, or the error of
  /// Invoker::invoke().
  [[nodiscard]] std::expected<void, Error> invoke(
      const Message* message = nullptr) override;

 protected:
  /// The size of the label (Haiku's measure).
  /// \param width Receives the width of the label, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the height of the menu's font, in logical pixels;
  /// may be nullptr.
  virtual void get_content_size(float* width, float* height);
  /// The label shortened in the middle to \a max_width.
  /// \param max_width The width to fit, in logical pixels.
  /// \return The label, shortened in the middle if it is wider than
  /// \a max_width.
  virtual std::string truncate_label(float max_width);
  /// The label at content_location(), and its trigger.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw_content(look::DrawContext& context);
  /// Background when selected, content, mark, shortcut and submenu arrow.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw(look::DrawContext& context);
  /// Draws it anew when it is selected or deselected.
  /// \param highlight true if the item was selected, false if it was
  /// deselected.
  virtual void highlight(bool highlight);
  /// Whether it is the selected item of its menu.
  /// \return true if the item is the selected item of its menu, false
  /// otherwise.
  [[nodiscard]] bool is_selected() const;
  /// Where the content starts: the frame's left top corner plus the menu's item
  /// margins.
  /// \return The start of the content, in the coordinates of the menu.
  [[nodiscard]] gfx::Point content_location() const;

  /// The background color: selected or not.
  /// \param context The context whose palette gives the color.
  /// \return The palette's menu_selected_background while the item is selected
  /// and enabled, otherwise its menu_background.
  [[nodiscard]] gfx::Color low_color(const look::DrawContext& context) const;
  /// The text color: selected, enabled or disabled.
  /// \param context The context whose palette gives the color.
  /// \return The palette's text color for the item's state.
  [[nodiscard]] gfx::Color high_color(const look::DrawContext& context) const;

 private:
  friend class Menu;
  friend class MenuBar;
  friend class details::MenuTracker;

  void install(Window* window);
  void uninstall();
  // The shortcut was pressed: false if the item cannot be chosen now.
  bool invoke_by_shortcut();
  void set_super(Menu* super_menu);
  void select(bool select);
  void set_automatic_trigger(std::int32_t index, std::uint32_t trigger);

  static std::uint64_t next_serial();
  void init_menu_data(std::unique_ptr<Menu> menu);
  [[nodiscard]] bool is_activated() const;
  void draw_mark_symbol(look::DrawContext& context);
  void draw_shortcut_symbol(look::DrawContext& context, bool submenus);
  void draw_submenu_symbol(look::DrawContext& context);

  std::string label_;
  Menu* submenu_ = nullptr;
  // null while the submenu is shown (its popup has it)
  std::unique_ptr<Menu> owned_submenu_;
  Window* window_ = nullptr;
  Menu* super_ = nullptr;
  // Haiku's inclusive rectangle
  gfx::Rect bounds_ = {0, 0, -1, -1};
  ModifierFlags modifiers_;
  std::int32_t trigger_index_ = -1;
  char user_trigger_ = 0;
  bool mark_ = false;
  bool enabled_ = true;
  bool selected_ = false;
  std::uint32_t trigger_ = 0;
  std::uint32_t shortcut_ = 0;
  // NewGUI: unique in the process, never reused, so
  // that an item is found again after a hook that may
  // have destroyed it: a new item may get its address
  const std::uint64_t serial_ = next_serial();
};

}  // namespace ngui::widgets
