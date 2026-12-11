/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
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
#include <libngui/layout/layout_item.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets::details {
class MenuFieldBar;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class Menu;
class MenuBar;
class MenuItem;

/*! A label and a menu, shown as its chosen item (Haiku's BMenuField):
    clicking the field, or Space, Down or Right while it has the focus,
    opens the menu, placed so that the marked item of a PopUpMenu lies
    over the field. Internally a menu bar with one item whose submenu is
    the menu.

    In a grid, label and menu bar can take a column each
    (create_label_layout_item(), create_menu_bar_layout_item(), or
    layout::builder::Grid::add_menu_field()), so that the fields of a form
    line up.

    Differences to Haiku: the field owns its menu (taken as
    std::unique_ptr, through its item in the menu bar); the bar's item
    copies only the label of the item it starts with (Haiku: an archived
    copy, with its message and shortcut). A disabled field does not open
    its menu with the mouse either. The layout items are handed over once
    (see create_label_layout_item()). No archiving and scripting.
*/
class NGUI_EXPORT MenuField : public BView {
 public:
  MenuField(gfx::Rect frame, std::string_view name, std::string_view label,
            std::unique_ptr<Menu> menu,
            BResizingMode resizing_mode = kFollowLeftTop,
            BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A field at \a frame whose menu bar grows with its
       item. */
  MenuField(gfx::Rect frame, std::string_view name, std::string_view label,
            std::unique_ptr<Menu> menu, bool fixed_size,
            BResizingMode resizing_mode = kFollowLeftTop,
            BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A field at \a frame; with \a fixed_size the menu bar
       reaches to the right edge. */
  MenuField(std::string_view name, std::string_view label,
            std::unique_ptr<Menu> menu,
            BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A field for a layout. */
  MenuField(std::string_view name, std::string_view label,
            std::unique_ptr<Menu> menu, bool fixed_size,
            BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A field for a layout; without \a fixed_size the menu
       bar keeps to the left. */
  MenuField(std::string_view label, std::unique_ptr<Menu> menu,
            BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< An unnamed field for a layout. */
  ~MenuField() override;
  /*!< Destroys the field, its menu bar and menu. */

  void Draw(look::DrawContext& context) override;
  void AttachedToWindow() override;
  /*!< Takes its parent's view color. */
  void AllAttached() override;
  /*!< Without layout: fits its height to the menu bar. */
  void MessageReceived(BMessage* message) override;
  /*!< NewGUI: when the look changes, without layout the
       menu bar and the field take the heights of the new
       look's font (specification 18.7). */
  void MouseDown(gfx::Point where) override;
  /*!< Opens the menu. */
  void KeyDown(std::string_view bytes) override;
  /*!< Space, Down or Right opens the menu. */
  void MakeFocus(bool focused = true) override;
  void WindowActivated(bool active) override;
  void FrameResized(float new_width, float new_height) override;

  Menu* menu() const;
  /*!< The menu. */
  MenuBar* menu_bar() const;
  /*!< The menu bar inside the field. */
  MenuItem* menu_item() const;
  /*!< The bar's item, which shows the chosen label. */

  void set_label(std::string_view label);
  /*!< The label left of the menu. */
  const std::string& label() const;
  /*!< The label. */

  void set_enabled(bool on);
  /*!< Enables or disables the field and its menu bar. */
  bool is_enabled() const;
  /*!< Whether it is enabled. */

  void set_alignment(BHorizontalAlignment label);
  /*!< How the label is aligned left of the divider. */
  BHorizontalAlignment alignment() const;
  /*!< The label's alignment. */
  void set_divider(float position);
  /*!< Where the menu bar begins (without layout). */
  float divider() const;
  /*!< Where the menu bar begins. */

  void show_pop_up_marker();
  /*!< Shows the arrow right in the menu bar. */
  void hide_pop_up_marker();
  /*!< Hides the arrow. */

  void ResizeToPreferred() override;
  void GetPreferredSize(float* width, float* height) override;

  gfx::Size MinSize() override;
  gfx::Size MaxSize() override;
  /*!< Unlimited width. */
  gfx::Size PreferredSize() override;

  std::unique_ptr<layout::LayoutItem> create_label_layout_item();
  /*!< An item for the label, to put into a layout
       beside create_menu_bar_layout_item(); the field then
       spans both. NewGUI: the layout owns it, so it is
       created once, and nullptr comes back while it
       lives (Haiku gave the same item again). A field
       without parent must come into the layout with one
       of its items (LayoutItem::take_view()). */
  std::unique_ptr<layout::LayoutItem> create_menu_bar_layout_item();
  /*!< An item for the menu bar, as
       create_label_layout_item(); unlimited in width. */

  // Accessibility

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role combo_box: its label as name, the marked item
       as value; click. */
  std::expected<void, Error> PerformAccessibleAction(
      accessibility::AccessibleAction action, const BMessage& data) override;
  /*!< Click opens its menu, as Space does. */

 protected:
  void LayoutInvalidated(bool descendants) override;
  void DoLayout() override;

 private:
  friend class details::MenuFieldBar;

  // Without layout: the menu bar's preferred height, the field fit
  // to it (the constructor and AllAttached()).
  void fit_without_layout();

  class LabelLayoutItem;
  class MenuBarLayoutItem;

  struct LayoutData {
    LabelLayoutItem* label_layout_item = nullptr;
    MenuBarLayoutItem* menu_bar_layout_item = nullptr;
    float previous_height = -1;
    float label_width = 0;
    float label_height = 0;
    gfx::Size min = {0, 0};
    gfx::Size menu_bar_min = {0, 0};
    bool valid = false;
  };

  void init_object(std::string_view label);
  void init_object2();
  void draw_label(look::DrawContext& context);
  void draw_menu_bar(look::DrawContext& context);
  void init_menu_bar(std::unique_ptr<Menu> menu, gfx::Rect frame,
                     bool fixed_size);
  void add_menu(std::unique_ptr<Menu> menu);
  void validate_layout_data();
  float menu_bar_offset() const;
  float menu_bar_width() const;
  void update_frame();

  std::string label_;
  Menu* menu_ = nullptr;
  MenuBar* menu_bar_ = nullptr;
  BHorizontalAlignment align_ = BHorizontalAlignment::Left;
  float divider_ = 0;
  bool enabled_ = true;
  bool fixed_size_mb_ = false;
  LayoutData layout_data_;
};

}  // namespace ngui::widgets
