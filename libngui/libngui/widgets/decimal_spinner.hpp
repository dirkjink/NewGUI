/*
 * Copyright 2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief DecimalSpinner: a spinner for a decimal value.

#include <libngui/export.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/range.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

namespace ngui::widgets {

/// A spinner for a decimal value (Haiku's BDecimalSpinner, a private class
/// there): steps of step() (1 by default) within min_value() and max_value() (0
/// to 100), shown with precision() digits after the separator (2) in the user's
/// number format, right-aligned; only digits, separators and signs typed. A
/// change by the user (a step, typed text) invokes it; its message's
/// "be:value" is Control's int32 value, which DecimalSpinner leaves at 0, as
/// Haiku.
///
/// Differences to Haiku: the scripting properties ("MaxValue", "MinValue",
/// "Precision", "Step", "Value") are answered (Haiku only listed them); no
/// archiving. set_value() and the range setters do not invoke (ADR-140;
/// Haiku's SetValue() did).
class LIBNGUI_EXPORT DecimalSpinner : public AbstractSpinner {
 public:
  /// A spinner at \a frame that sends \a message.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label left of the text field; empty for none.
  /// \param message The message it sends when the value changes; the spinner
  /// owns it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  DecimalSpinner(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message,
                 ResizingMode resizing_mode = follow_left_top,
                 ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A spinner for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label left of the text field; empty for none.
  /// \param message The message it sends when the value changes; the spinner
  /// owns it. nullptr for none.
  /// \param flags What it asks of its window (flags()).
  DecimalSpinner(std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message,
                 ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);

  /// "suite/vnd.Haiku-decimal-spinner" and the abstract spinner's.
  /// \param message The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a message is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* message) override;
  /// Itself for its properties.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier or index_specifier.
  /// \param property The property it names.
  /// \return This spinner for its own properties, else the abstract
  /// spinner's answer; nullptr after an error was replied to \a message.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// Scripting of "MaxValue", "MinValue", "Precision", "Step" and "Value"
  /// (doubles; "Precision" int32).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Shows the value.
  void attached_to_window() override;

  /// The value plus step(), as the user's step: invokes if it changed.
  void increment() override;
  /// The value minus step(), as the user's step: invokes if it changed.
  void decrement() override;

  /// Also the buttons, as far as the range allows.
  /// \param enable true to enable, false to disable.
  void set_enabled(bool enable) override;

  /// Digits after the decimal separator.
  /// \return The number of digits; 2 by default.
  [[nodiscard]] std::uint32_t precision() const;
  /// Sets them (the text follows at the next change).
  /// \param precision The number of digits after the decimal separator; any
  /// number is taken. The text shows as many as NumberFormat::format() gives,
  /// and typed text is rounded only as far as a double has digits.
  virtual void set_precision(std::uint32_t precision);
  /// The smallest value.
  /// \return The lower limit; 0 by default.
  [[nodiscard]] double min_value() const;
  /// Sets it; the value is clipped to the range. The limits stay ordered: a
  /// minimum above max_value() raises the maximum to it (NewGUI; unlike
  /// set_range(), a single limit cannot be told from the first of two calls
  /// that give a new range, so it is taken).
  /// \param min The new lower limit; NaN keeps the limit.
  virtual void set_min_value(double min);
  /// The largest value.
  /// \return The upper limit; 100 by default.
  [[nodiscard]] double max_value() const;
  /// Sets it; the value is clipped to the range. The limits stay ordered: a
  /// maximum below min_value() lowers the minimum to it.
  /// \param max The new upper limit; NaN keeps the limit.
  virtual void set_max_value(double max);
  /// Both limits (NewGUI, ADR-141: two out-parameters before, API
  /// consistency finding 78).
  /// \return The lower and the upper limit.
  [[nodiscard]] Range<double> range() const;
  /// Sets both limits, then clips the value once; a minimum above the maximum
  /// or NaN is a programming error, asserted and ignored (ADR-141).
  /// \param min The new lower limit.
  /// \param max The new upper limit; not below \a min.
  virtual void set_range(double min, double max);
  /// What a step adds.
  /// \return The step; 1 by default.
  [[nodiscard]] double step() const;
  /// Sets it.
  /// \param step What increment() adds and decrement() subtracts; NaN keeps
  /// the step.
  virtual void set_step(double step);

  /// The value (it hides Control's int32 value()).
  /// \return The value, within the range.
  [[nodiscard]] double value() const;
  /// As set_value(double).
  /// \param value The new value, converted to double.
  void set_value(std::int32_t value) override;
  /// Clipped to the range; shows it and enables the buttons that can still
  /// step. Does not invoke (NewGUI, ADR-140: Haiku invoked if it changed).
  /// \param value The new value; clipped to min_value() and max_value(), NaN
  /// keeps the value.
  virtual void set_value(double value);
  /// The text in the user's number format, rounded to precision(), as the
  /// user's input: invokes if the value changed; text that is no number is
  /// ignored.
  void set_value_from_text() override;

  // Accessibility
  /// Also the value, the limits and the step as numbers.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  void init_object();
  // set_value() and invoke() if the value changed
  void set_value_by_user(double value);
  // set_value()'s work; if the value changed, invoke() for \a by_user and
  // then value_changed(), after which the spinner may be gone
  void update_value(double value, bool by_user);
  [[nodiscard]] std::expected<void, Error> script_precision(
      const Message& message, bool get, Message& reply);
  [[nodiscard]] std::expected<void, Error> script_number(
      const Message& message, std::string_view property, bool get,
      Message& reply);

  double min_value_ = 0;
  double max_value_ = 0;
  double step_ = 0;
  double value_ = 0;
  std::uint32_t precision_ = 0;
  locale::NumberFormat number_format_;
};

}  // namespace ngui::widgets
