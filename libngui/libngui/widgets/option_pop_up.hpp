/*
 * Copyright 2001-2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief OptionPopUp: options as the items of a pop-up menu.

#include <expected>
#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/widgets/option_control.hpp>

namespace ngui::widgets {

class MenuField;

/// A OptionControl whose options are the items of a pop-up menu in a MenuField
/// (Haiku's BOptionPopUp): the field shows the label and the chosen option; the
/// first option added is chosen.
///
/// Differences to Haiku: the menu field is owned as a child of the control;
/// sizes are pixel counts, one more than Haiku's. No archiving.
class LIBNGUI_EXPORT OptionPopUp : public OptionControl {
 public:
  /// A pop-up at \a frame whose menu field grows with its item.
  OptionPopUp(gfx::Rect frame, std::string_view name, std::string_view label,
              std::unique_ptr<Message> message,
              ResizingMode resizing_mode = follow_left_top,
              ViewFlags flags = ViewFlag::will_draw);
  /// A pop-up at \a frame; with \a fixed the menu field never changes its size.
  OptionPopUp(gfx::Rect frame, std::string_view name, std::string_view label,
              std::unique_ptr<Message> message, bool fixed,
              ResizingMode resizing_mode = follow_left_top,
              ViewFlags flags = ViewFlag::will_draw);
  /// A pop-up for a layout.
  OptionPopUp(std::string_view name, std::string_view label,
              std::unique_ptr<Message> message,
              ViewFlags flags = ViewFlag::will_draw);

  /// Its menu field.
  MenuField* menu_field();

  /// The item at \a index: its label and value.
  bool get_option_at(std::int32_t index, std::string_view* name,
                     std::int32_t* value) override;
  /// Removes and destroys the item at \a index.
  void remove_option_at(std::int32_t index) override;
  /// How many items the menu has.
  [[nodiscard]] std::int32_t count_options() const override;
  /// Adds an item at \a index (out_of_range if outside 0 to count_options());
  /// the first one is chosen.
  std::expected<void, Error> add_option_at(std::string_view name,
                                           std::int32_t value,
                                           std::int32_t index) override;

  void all_attached() override;
  /// Places the divider after the label and targets the items at the control.
  void attached_to_window() override;
  /// As OptionControl's.
  void message_received(Message* message) override;
  /// Also the menu field's label; moves the divider.
  void set_label(std::string_view text) override;
  /// Marks the item with \a value.
  void set_value(std::int32_t value) override;
  /// Also the menu field.
  void set_enabled(bool state) override;
  /// The menu field's, wider by the label and room for the menu's mark.
  void get_preferred_size(float* width, float* height) override;
  /// Resizes to the preferred size; moves the divider.
  void resize_to_preferred() override;
  /// The marked item.
  std::int32_t selected_option(std::string_view* name = nullptr,
                               std::int32_t* value = nullptr) const override;

  // Accessibility
  /// Not exposed: the menu field is (combo_box).
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  MenuField* menu_field_ = nullptr;
};

}  // namespace ngui::widgets
