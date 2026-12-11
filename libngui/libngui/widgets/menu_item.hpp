/*
 * Copyright 2006-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/support_defs.hpp>
#include <libngui/view.hpp>

namespace ngui {
class BWindow;
}  // namespace ngui

namespace ngui::widgets::details {
class MenuTracker;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class Menu;

/*! An item of a Menu (Haiku's BMenuItem): a label that sends its message
    when chosen, or opens a submenu; it may be marked, disabled, have a
    keyboard shortcut and a trigger character.

    Differences to Haiku: the item owns its submenu and its message
    (std::unique_ptr); the menu owns its items; the drawing hooks get the
    DrawContext. The trigger index is a byte offset into the UTF-8 label.
    Frame() is half-open; internally the item keeps Haiku's inclusive
    rectangle, so the layout arithmetic is Haiku's.
*/
class NGUI_EXPORT MenuItem : public BInvoker {
 public:
  MenuItem(std::string_view label, std::unique_ptr<BMessage> message,
           std::uint32_t shortcut = 0, BModifierFlags modifiers = {});
  /*!< An item with \a label that sends \a message;
       \a shortcut is a character typed with
       \a modifiers. */
  explicit MenuItem(std::unique_ptr<Menu> menu,
                    std::unique_ptr<BMessage> message = nullptr);
  /*!< An item that opens \a menu; its label is the
       menu's name (or the marked item's label). */
  virtual ~MenuItem();
  /*!< Destroys the item and its submenu. */

  MenuItem(const MenuItem&) = delete;
  MenuItem& operator=(const MenuItem&) = delete;

  virtual void set_label(std::string_view label);
  /*!< Sets the label. */
  virtual void set_enabled(bool enable);
  /*!< Enables or disables the item (and its submenu). A
       disabled item with a submenu is not selected and
       does not open its submenu (Haiku: it did, ADR-117). */
  virtual void set_marked(bool mark);
  /*!< Marks it with a check mark; in a radio menu the
       others lose theirs. */
  virtual void set_trigger(char trigger);
  /*!< The character that chooses it from the keyboard;
       0 for one chosen by the menu. */
  void set_shortcut(std::uint32_t shortcut, BModifierFlags modifiers);
  /*!< The keyboard shortcut: \a shortcut with
       \a modifiers, always with Command unless
       BModifier::NoCommand is given; installed in
       the window of the item's menu (see
       BWindow::AddShortcut()). */

  const std::string& label() const;
  /*!< The label. */
  bool is_enabled() const;
  /*!< Enabled, and so are its submenu and its menu. */
  bool is_marked() const;
  /*!< Whether it is marked. */
  char trigger() const;
  /*!< The trigger set with set_trigger(), or 0. */
  std::uint32_t shortcut(BModifierFlags* modifiers = nullptr) const;
  /*!< The shortcut character; its modifiers in
       \a modifiers. */
  Menu* submenu() const;
  /*!< The submenu, or nullptr. */
  Menu* menu() const;
  /*!< The menu it is in, or nullptr. */
  gfx::Rect frame() const;
  /*!< Where it is in its menu. */

  std::expected<void, Error> Invoke(const BMessage* message = nullptr) override;
  /*!< Sends the message with "index", "when" and
       "source"; marks the item in a radio menu. Fails
       for a disabled item or without a message. */

 protected:
  virtual void get_content_size(float* width, float* height);
  /*!< The size of the label (Haiku's measure). */
  virtual std::string truncate_label(float max_width);
  /*!< The label shortened in the middle to \a max_width. */
  virtual void draw_content(look::DrawContext& context);
  /*!< The label at content_location(), and its trigger. */
  virtual void draw(look::DrawContext& context);
  /*!< Background when selected, content, mark, shortcut
       and submenu arrow. */
  virtual void highlight(bool highlight);
  /*!< Draws it anew when it is selected or deselected. */
  bool is_selected() const;
  /*!< Whether it is the selected item of its menu. */
  gfx::Point content_location() const;
  /*!< Where the content starts: the frame's left top
       corner plus the menu's item margins. */

  gfx::Color low_color(const look::DrawContext& context) const;
  /*!< The background color: selected or not. */
  gfx::Color high_color(const look::DrawContext& context) const;
  /*!< The text color: selected, enabled or disabled. */

 private:
  friend class Menu;
  friend class MenuBar;
  friend class details::MenuTracker;

  void install(BWindow* window);
  void uninstall();
  void set_super(Menu* super_menu);
  void select(bool select);
  void set_automatic_trigger(std::int32_t index, std::uint32_t trigger);

  static std::uint64_t next_serial();
  void init_menu_data(std::unique_ptr<Menu> menu);
  bool is_activated() const;
  void draw_mark_symbol(look::DrawContext& context);
  void draw_shortcut_symbol(look::DrawContext& context, bool submenus);
  void draw_submenu_symbol(look::DrawContext& context);

  std::string label_;
  Menu* submenu_ = nullptr;
  std::unique_ptr<Menu> owned_submenu_;
  // null while the submenu is shown (its popup has it)
  BWindow* window_ = nullptr;
  Menu* super_ = nullptr;
  gfx::Rect bounds_ = {0, 0, -1, -1};
  // Haiku's inclusive rectangle
  BModifierFlags modifiers_;
  float cached_width_ = 0;
  std::int32_t trigger_index_ = -1;
  char user_trigger_ = 0;
  bool mark_ = false;
  bool enabled_ = true;
  bool selected_ = false;
  std::uint32_t trigger_ = 0;
  std::uint32_t shortcut_ = 0;
  const std::uint64_t serial_ = next_serial();
  // NewGUI: unique in the process, never reused, so
  // that an item is found again after a hook that may
  // have destroyed it: a new item may get its address
};

}  // namespace ngui::widgets
