/*
 * Copyright 2001-2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief OptionControl: the base of controls that offer a choice of options.

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets {

/// What an option of a OptionControl sends to it: its value as "be:value"
/// (Haiku's B_OPTION_CONTROL_VALUE).
inline constexpr std::uint32_t option_control_value = four_char_code("_BMV");

/// A control that chooses one of several named options, each with an int32
/// value (Haiku's BOptionControl); its value is the chosen option's value.
/// Subclasses keep the options (OptionPopUp: as items of a pop-up menu);
/// choosing one sends option_control_value to the control, which takes the
/// value and invokes.
///
/// Differences to Haiku: names come as std::string_view (valid until the option
/// changes), errors as std::expected (not_found, out_of_range).
class LIBNGUI_EXPORT OptionControl : public Control {
 public:
  /// A control at \a frame that sends \a message.
  OptionControl(gfx::Rect frame, std::string_view name, std::string_view label,
                std::unique_ptr<Message> message,
                ResizingMode resizing_mode = follow_left_top,
                ViewFlags flags = ViewFlag::will_draw);
  /// A control for a layout.
  OptionControl(std::string_view name, std::string_view label,
                std::unique_ptr<Message> message,
                ViewFlags flags = ViewFlag::will_draw);

  /// option_control_value: takes its "be:value" and invokes; otherwise as
  /// Control's.
  void message_received(Message* message) override;

  /// Adds an option after the last.
  std::expected<void, Error> add_option(std::string_view name,
                                        std::int32_t value);
  /// The option at \a index; false if there is none.
  virtual bool get_option_at(std::int32_t index, std::string_view* name,
                             std::int32_t* value) = 0;
  /// Removes the option at \a index.
  virtual void remove_option_at(std::int32_t index) = 0;
  /// How many options there are.
  [[nodiscard]] virtual std::int32_t count_options() const = 0;
  /// Adds an option at \a index (0 to count_options()).
  virtual std::expected<void, Error> add_option_at(std::string_view name,
                                                   std::int32_t value,
                                                   std::int32_t index) = 0;
  /// The index of the chosen option, -1 if none.
  virtual std::int32_t selected_option(std::string_view* name = nullptr,
                                       std::int32_t* value = nullptr) const = 0;
  /// Chooses the option with \a value (set_value()); not_found if there is
  /// none.
  virtual std::expected<void, Error> select_option_for(std::int32_t value);
  /// Chooses the option named \a name; not_found if there is none.
  virtual std::expected<void, Error> select_option_for(std::string_view name);

 protected:
  /// option_control_value with \a value as "be:value".
  static std::unique_ptr<Message> make_value_message(std::int32_t value);
};

}  // namespace ngui::widgets
