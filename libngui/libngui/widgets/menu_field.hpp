// SPDX-FileCopyrightText: 2006-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief MenuField: a label and a menu, shown as its chosen item.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/view.hpp>

#include <expected>
#include <memory>
#include <string>
#include <string_view>

namespace ngui::widgets::details {
template <class Owner>
class FieldLayoutItem;
template <class Owner>
class LabelLayoutItem;
class MenuFieldBar;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class Menu;
class MenuBar;
class MenuItem;

/// A label and a menu, shown as its chosen item (Haiku's BMenuField): clicking
/// the field, or Space, Down or Right while it has the focus, opens the menu,
/// placed so that the marked item of a PopUpMenu lies over the field.
/// Internally a menu bar with one item whose submenu is the menu.
///
/// In a grid, label and menu bar can take a column each
/// (create_label_layout_item(), create_menu_bar_layout_item(), or
/// layout::builder::Grid::add_menu_field()), so that the fields of a form line
/// up.
///
/// Differences to Haiku: the field owns its menu (taken as std::unique_ptr,
/// through its item in the menu bar); the bar's item copies only the label of
/// the item it starts with (Haiku: an archived copy, with its message and
/// shortcut). A disabled field does not open its menu with the mouse either.
/// The layout items are handed out once while they live (see
/// create_label_layout_item()). No archiving and scripting.
class LIBNGUI_EXPORT MenuField : public View {
 public:
  /// A field at \a frame whose menu bar grows with its item.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() looks it up.
  /// \param label The label left of the menu; empty for none.
  /// \param menu The menu, taken over by the field. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  MenuField(gfx::Rect frame, std::string_view name, std::string_view label,
            std::unique_ptr<Menu> menu,
            ResizingMode resizing_mode = follow_left_top,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A field at \a frame; with \a fixed_size the menu bar reaches to the right
  /// edge.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() looks it up.
  /// \param label The label left of the menu; empty for none.
  /// \param menu The menu, taken over by the field. nullptr for none.
  /// \param fixed_size Whether the menu bar reaches to the right edge instead
  /// of growing with its item.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  MenuField(gfx::Rect frame, std::string_view name, std::string_view label,
            std::unique_ptr<Menu> menu, bool fixed_size,
            ResizingMode resizing_mode = follow_left_top,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A field for a layout.
  /// \param name Its name, as find_view() looks it up.
  /// \param label The label left of the menu; empty for none.
  /// \param menu The menu, taken over by the field. nullptr for none.
  /// \param flags What it asks of its window (flags()).
  MenuField(std::string_view name, std::string_view label,
            std::unique_ptr<Menu> menu,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A field for a layout; without \a fixed_size the menu bar keeps to the
  /// left.
  /// \param name Its name, as find_view() looks it up.
  /// \param label The label left of the menu; empty for none.
  /// \param menu The menu, taken over by the field. nullptr for none.
  /// \param fixed_size Whether the menu bar takes the full width instead of
  /// keeping to the left.
  /// \param flags What it asks of its window (flags()).
  MenuField(std::string_view name, std::string_view label,
            std::unique_ptr<Menu> menu, bool fixed_size,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// An unnamed field for a layout.
  /// \param label The label left of the menu; empty for none.
  /// \param menu The menu, taken over by the field. nullptr for none.
  /// \param flags What it asks of its window (flags()).
  MenuField(std::string_view label, std::unique_ptr<Menu> menu,
            ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// Destroys the field, its menu bar and menu.
  ~MenuField() override;
  MenuField(const MenuField&) = delete;
  MenuField& operator=(const MenuField&) = delete;
  MenuField(MenuField&&) = delete;
  MenuField& operator=(MenuField&&) = delete;

  void draw(look::DrawContext& context) override;
  /// Takes its parent's view color.
  void attached_to_window() override;
  /// Without layout: fits its height to the menu bar.
  void all_attached() override;
  /// NewGUI: when the look changes, without layout the menu bar and the field
  /// take the heights of the new look's font (specification 18.7).
  /// \param message The message to handle; not nullptr.
  void message_received(Message* message) override;
  /// Opens the menu.
  /// \param where The mouse position, in its coordinates; unused, the menu
  /// opens at the field.
  void mouse_down(gfx::Point where) override;
  /// Space, Down or Right opens the menu.
  /// \param bytes The typed text, UTF-8; possibly empty.
  void key_down(std::string_view bytes) override;
  void make_focus(bool focused = true) override;
  void window_activated(bool active) override;
  void frame_resized(float new_width, float new_height) override;

  /// The menu.
  /// \return The menu, owned by the field; nullptr if it was made without one.
  [[nodiscard]] Menu* menu();
  /// As above, for a field that is only read (ADR-162).
  /// \return The menu, owned by the field; nullptr if it was made without one.
  [[nodiscard]] const Menu* menu() const;
  /// The menu bar inside the field.
  /// \return The menu bar, owned by the field.
  [[nodiscard]] MenuBar* menu_bar();
  /// As above, for a field that is only read (ADR-162).
  /// \return The menu bar, owned by the field.
  [[nodiscard]] const MenuBar* menu_bar() const;
  /// The bar's item, which shows the chosen label.
  /// \return The item, owned by the menu bar; nullptr if the field has no menu.
  [[nodiscard]] MenuItem* menu_item();
  /// As above, for a field that is only read (ADR-162).
  /// \return The item, owned by the menu bar; nullptr if the field has no menu.
  [[nodiscard]] const MenuItem* menu_item() const;

  /// The label left of the menu.
  /// \param label The new label; empty for none.
  void set_label(std::string_view label);
  /// The label.
  /// \return The label; empty if none is set.
  [[nodiscard]] const std::string& label() const;

  /// Enables or disables the field and its menu bar.
  /// \param on true to enable the field, false to disable it.
  void set_enabled(bool on);
  /// Whether it is enabled.
  /// \return true if enabled (the default), false if disabled.
  [[nodiscard]] bool is_enabled() const;

  /// How the label is aligned left of the divider.
  /// \param label The label's alignment, e.g. left (the default).
  void set_alignment(layout::HorizontalAlignment label);
  /// The label's alignment.
  /// \return The alignment; left by default.
  [[nodiscard]] layout::HorizontalAlignment alignment() const;
  /// Where the menu bar begins (without layout).
  /// \param position The x where the menu bar begins, in the field's
  /// coordinates; rounded to whole pixels.
  void set_divider(float position);
  /// Where the menu bar begins.
  /// \return The x where the menu bar begins, in the field's coordinates.
  [[nodiscard]] float divider() const;

  /// Shows the arrow right in the menu bar.
  void show_pop_up_marker();
  /// Hides the arrow.
  void hide_pop_up_marker();

  void resize_to_preferred() override;
  void get_preferred_size(float* width, float* height) override;

  gfx::Size min_size() override;
  /// Unlimited width.
  /// \return The maximum size, in logical pixels: the explicit maximum where
  /// set, otherwise the minimum height and layout::size_unlimited wide.
  gfx::Size max_size() override;
  gfx::Size preferred_size() override;

  /// An item for the label, to put into a layout beside
  /// create_menu_bar_layout_item(); the field then spans both. NewGUI: the
  /// layout owns it, so it is created once, and nullptr comes back while it
  /// lives (Haiku gave the same item again). A field without parent must come
  /// into the layout with one of its items (LayoutItem::take_view()).
  /// \return The item, owned by the caller; nullptr while one made before still
  /// lives.
  [[nodiscard]] std::unique_ptr<layout::LayoutItem> create_label_layout_item();
  /// An item for the menu bar, as create_label_layout_item(); unlimited in
  /// width.
  /// \return The item, owned by the caller; nullptr while one made before still
  /// lives.
  [[nodiscard]] std::unique_ptr<layout::LayoutItem>
  create_menu_bar_layout_item();

  // Accessibility

  /// Role combo_box: its label as name, the marked item as value; click.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// AccessibleAction::click opens its menu, as Space does.
  /// \param action The action asked for.
  /// \param data What the action needs; unused by click.
  /// \return Nothing on success; ErrorCode::not_supported for click while
  /// disabled; other actions as View's.
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;

 protected:
  void layout_invalidated(bool descendants) override;
  void do_layout() override;

 private:
  friend class details::MenuFieldBar;

  // Without layout: the menu bar's preferred height, the field fit
  // to it (the constructor and all_attached()).
  void fit_without_layout();

  friend class details::LabelLayoutItem<MenuField>;
  using LabelLayoutItem = details::LabelLayoutItem<MenuField>;
  friend class details::FieldLayoutItem<MenuField>;
  using MenuBarLayoutItem = details::FieldLayoutItem<MenuField>;
  // The sizes of the field's layout item (details::FieldLayoutItem): the
  // minimum after validate_layout_data(), and the maximum and the preferred
  // size of that minimum.
  [[nodiscard]] gfx::Size field_min_size() const;
  [[nodiscard]] static gfx::Size field_max_size(gfx::Size min);
  [[nodiscard]] static gfx::Size field_preferred_size(gfx::Size min);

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
  [[nodiscard]] float menu_bar_offset() const;
  [[nodiscard]] float menu_bar_width() const;
  void update_frame();

  std::string label_;
  Menu* menu_ = nullptr;
  MenuBar* menu_bar_ = nullptr;
  layout::HorizontalAlignment align_ = layout::HorizontalAlignment::left;
  float divider_ = 0;
  bool enabled_ = true;
  bool fixed_size_mb_ = false;
  LayoutData layout_data_;
};

}  // namespace ngui::widgets
