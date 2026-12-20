/*
 * Copyright 2001-2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief OptionControl: the base of controls that offer a choice of options.

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::widgets {

/// What an option of an OptionControl sends to it: its value as "be:value"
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
///
/// The control itself is not navigable by default: the keyboard reaches the
/// view a subclass shows its options in (OptionPopUp: the menu field), and a
/// second stop on the control would do nothing (API consistency analysis
/// 2026-12-16T15-02-14, finding 82).
class LIBNGUI_EXPORT OptionControl : public Control {
 public:
  /// A control at \a frame that sends \a message.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when an option is chosen; the control
  /// owns it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  OptionControl(gfx::Rect frame, std::string_view name, std::string_view label,
                std::unique_ptr<Message> message,
                ResizingMode resizing_mode = follow_left_top,
                ViewFlags flags = ViewFlag::will_draw);
  /// A control for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label; empty for none.
  /// \param message The message it sends when an option is chosen; the control
  /// owns it. nullptr for none.
  /// \param flags What it asks of its window (flags()).
  OptionControl(std::string_view name, std::string_view label,
                std::unique_ptr<Message> message,
                ViewFlags flags = ViewFlag::will_draw);

  /// option_control_value: takes its "be:value" and invokes; otherwise as
  /// Control's.
  /// \param message The message to handle; owned by the looper, not nullptr. An
  /// option_control_value without "be:value" is ignored.
  void message_received(Message* message) override;

  /// Adds an option after the last.
  /// \param name The option's name, shown to the user.
  /// \param value The value the control takes when the option is chosen.
  /// \return Nothing on success; the error of add_option_at() otherwise.
  [[nodiscard]] std::expected<void, Error> add_option(std::string_view name,
                                                      std::int32_t value);
  /// An option: the name shown and the value the control takes.
  struct Option {
    std::string name;  ///< The option's name, shown to the user.
    /// The value the control takes when it is chosen; std::nullopt for an
    /// entry a program added without one, which is no option to choose.
    std::optional<std::int32_t> value;

    /// Same name and value.
    /// \param other The option to compare with.
    /// \return true if name and value are equal.
    bool operator==(const Option& other) const = default;
  };

  /// The option at \a index (Haiku's GetOptionAt()).
  /// \param index The option's index, from 0.
  /// \return The option; std::nullopt if there is none (NewGUI: Haiku's
  /// GetOptionAt() returns a bool and fills out-parameters).
  [[nodiscard]] virtual std::optional<Option> option_at(
      std::int32_t index) const = 0;
  /// Removes the option at \a index.
  /// \param index The option's index, from 0.
  /// \return Nothing on success; ErrorCode::out_of_range if there is no option
  /// at \a index (NewGUI: Haiku's RemoveOptionAt() says nothing).
  [[nodiscard]] virtual std::expected<void, Error> remove_option_at(
      std::int32_t index) = 0;
  /// How many options there are.
  /// \return The number of options; 0 for none.
  [[nodiscard]] virtual std::int32_t count_options() const = 0;
  /// Adds an option at \a index (0 to count_options()).
  /// \param name The option's name, shown to the user.
  /// \param value The value the control takes when the option is chosen.
  /// \param index Where to insert the option, from 0 to count_options().
  /// \return Nothing on success; ErrorCode::out_of_range if \a index is outside
  /// 0 to count_options(), or another error if the option cannot be added.
  [[nodiscard]] virtual std::expected<void, Error> add_option_at(
      std::string_view name, std::int32_t value, std::int32_t index) = 0;
  /// The index of the chosen option, -1 if none.
  /// \param name Receives the chosen option's name, valid until the option
  /// changes; may be nullptr.
  /// \param value Receives the chosen option's value; may be nullptr.
  /// \return The index of the chosen option, from 0; -1 if none is chosen (then
  /// nothing is written).
  virtual std::int32_t selected_option(std::string_view* name = nullptr,
                                       std::int32_t* value = nullptr) const = 0;
  /// Chooses the option with \a value (set_value()); not_found if there is
  /// none.
  /// \param value The value of the option to choose.
  /// \return Nothing on success; ErrorCode::not_found if no option has
  /// \a value.
  [[nodiscard]] virtual std::expected<void, Error> select_option_for(
      std::int32_t value);
  /// Chooses the option named \a name; not_found if there is none.
  /// \param name The name of the option to choose; the first option with that
  /// name is chosen.
  /// \return Nothing on success; ErrorCode::not_found if no option is named
  /// \a name.
  [[nodiscard]] virtual std::expected<void, Error> select_option_for(
      std::string_view name);

 protected:
  /// option_control_value with \a value as "be:value".
  /// \param value The option's value.
  /// \return The new message, owned by the caller; nullptr if the value cannot
  /// be added.
  [[nodiscard]] static std::unique_ptr<Message> make_value_message(
      std::int32_t value);
};

}  // namespace ngui::widgets
