// SPDX-FileCopyrightText: 2001-2006 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief OptionPopUp: options as the items of a pop-up menu.

#include <libngui/export.hpp>
#include <libngui/widgets/option_control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui::widgets {

class MenuField;

/// An OptionControl whose options are the items of a pop-up menu in a MenuField
/// (Haiku's BOptionPopUp): the field shows the label and the chosen option; the
/// first option added is chosen.
///
/// Differences to Haiku: the menu field is owned as a child of the control;
/// sizes are pixel counts, one more than Haiku's. No archiving. The keyboard
/// reaches the menu field, not the control (see OptionControl).
class LIBNGUI_EXPORT OptionPopUp : public OptionControl {
 public:
  /// A pop-up at \a frame whose menu field grows with its item.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label of the control and of its menu field; empty for
  /// none.
  /// \param message The message it sends when an option is chosen; the control
  /// owns it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  OptionPopUp(gfx::Rect frame, std::string_view name, std::string_view label,
              std::unique_ptr<Message> message,
              ResizingMode resizing_mode = follow_left_top,
              ViewFlags flags = ViewFlag::will_draw);
  /// A pop-up at \a frame; with \a fixed the menu field never changes its size.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label of the control and of its menu field; empty for
  /// none.
  /// \param message The message it sends when an option is chosen; the control
  /// owns it. nullptr for none.
  /// \param fixed true to keep the menu field's size, false to let it grow with
  /// its item.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  OptionPopUp(gfx::Rect frame, std::string_view name, std::string_view label,
              std::unique_ptr<Message> message, bool fixed,
              ResizingMode resizing_mode = follow_left_top,
              ViewFlags flags = ViewFlag::will_draw);
  /// A pop-up for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label of the control and of its menu field; empty for
  /// none.
  /// \param message The message it sends when an option is chosen; the control
  /// owns it. nullptr for none.
  /// \param flags What it asks of its window (flags()).
  OptionPopUp(std::string_view name, std::string_view label,
              std::unique_ptr<Message> message,
              ViewFlags flags = ViewFlag::will_draw);

  /// Its menu field.
  /// \return The menu field, a child owned by the control.
  [[nodiscard]] MenuField* menu_field();
  /// As above, for a control that is only read (ADR-162).
  /// \return The menu field, a child owned by the control.
  [[nodiscard]] const MenuField* menu_field() const;

  /// The item at \a index: its label and value.
  /// \param index The item's index, from 0.
  /// \return The item's label and its "be:value" (std::nullopt for an item
  /// without one); std::nullopt if there is no item at \a index.
  [[nodiscard]] std::optional<Option> option_at(
      std::int32_t index) const override;
  /// Removes and destroys the item at \a index.
  /// \param index The item's index, from 0.
  /// \return Nothing on success; ErrorCode::out_of_range if there is no item at
  /// \a index.
  [[nodiscard]] std::expected<void, Error> remove_option_at(
      std::int32_t index) override;
  /// How many items the menu has.
  /// \return The number of items; 0 for none.
  [[nodiscard]] std::int32_t count_options() const override;
  /// Adds an item at \a index (out_of_range if outside 0 to count_options());
  /// the first one is chosen.
  /// \param name The item's label.
  /// \param value The value the control takes when the item is chosen.
  /// \param index Where to insert the item, from 0 to count_options().
  /// \return Nothing on success; ErrorCode::out_of_range for a bad \a index,
  /// ErrorCode::not_found without a menu, ErrorCode::out_of_memory if the item
  /// cannot be made or added.
  [[nodiscard]] std::expected<void, Error> add_option_at(
      std::string_view name, std::int32_t value, std::int32_t index) override;

  void all_attached() override;
  /// Places the divider after the label and targets the items at the control.
  void attached_to_window() override;
  /// As OptionControl's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Also the menu field's label; moves the divider.
  /// \param text The new label; empty for none.
  void set_label(std::string_view text) override;
  /// Marks the item with \a value.
  /// \param value The new value; the first option with this value is marked.
  /// A menu item without a value is no option and is passed over.
  void set_value(std::int32_t value) override;
  /// Also the menu field.
  /// \param state true to enable the control and the menu field, false to
  /// disable them.
  void set_enabled(bool state) override;
  /// The menu field's, wider by the label and room for the menu's mark.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// Resizes to the preferred size; moves the divider.
  void resize_to_preferred() override;
  /// The marked item.
  /// \param name Receives the marked item's label, valid until the item
  /// changes; may be nullptr.
  /// \param value Receives the marked item's value; may be nullptr, and is left
  /// unchanged if the item has none.
  /// \return The index of the marked item, from 0; -1 if none is marked or
  /// there is no menu.
  std::int32_t selected_option(std::string_view* name = nullptr,
                               std::int32_t* value = nullptr) const override;

  // Accessibility
  /// Not exposed: the menu field is (combo_box).
  /// \param info Receives the description, with the role none; nothing happens
  /// for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  MenuField* menu_field_ = nullptr;
};

}  // namespace ngui::widgets
