/*
 * Copyright 2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief DecimalSpinner: a spinner for a decimal value.

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/widgets/abstract_spinner.hpp>

namespace ngui::widgets {

/// A spinner for a decimal value (Haiku's BDecimalSpinner, a private class
/// there): steps of step() (1 by default) within min_value() and max_value() (0
/// to 100), shown with precision() digits after the separator (2) in the user's
/// number format, right-aligned; only digits, separators and signs typed. Every
/// change of the value invokes it; its message's "be:value" is Control's int32
/// value, which DecimalSpinner leaves at 0, as Haiku.
///
/// Differences to Haiku: the scripting properties ("MaxValue", "MinValue",
/// "Precision", "Step", "Value") are answered (Haiku only listed them); no
/// archiving.
class LIBNGUI_EXPORT DecimalSpinner : public AbstractSpinner {
 public:
  /// A spinner at \a frame that sends \a message.
  DecimalSpinner(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message,
                 ResizingMode resizing_mode = follow_left_top,
                 ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A spinner for a layout.
  DecimalSpinner(std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message,
                 ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);

  /// "suite/vnd.Haiku-decimal-spinner" and the abstract spinner's.
  std::expected<void, Error> get_supported_suites(Message* message) override;
  /// Itself for its properties.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// Scripting of "MaxValue", "MinValue", "Precision", "Step" and "Value"
  /// (doubles; "Precision" int32).
  void message_received(Message* message) override;
  /// Shows the value.
  void attached_to_window() override;

  /// The value plus step().
  void increment() override;
  /// The value minus step().
  void decrement() override;

  /// Also the buttons, as far as the range allows.
  void set_enabled(bool enable) override;

  /// Digits after the decimal separator.
  [[nodiscard]] std::uint32_t precision() const;
  /// Sets them (the text follows at the next change).
  virtual void set_precision(std::uint32_t precision);
  /// The smallest value.
  [[nodiscard]] double min_value() const;
  /// Sets it; the value is clipped to the range.
  virtual void set_min_value(double min);
  /// The largest value.
  [[nodiscard]] double max_value() const;
  /// Sets it; the value is clipped to the range.
  virtual void set_max_value(double max);
  /// Both limits.
  void range(double* min, double* max) const;
  /// Sets both limits.
  virtual void set_range(double min, double max);
  /// What a step adds.
  [[nodiscard]] double step() const;
  /// Sets it.
  virtual void set_step(double step);

  /// The value (it hides Control's int32 value()).
  [[nodiscard]] double value() const;
  /// As SetValue(double).
  void set_value(std::int32_t value) override;
  /// Clipped to the range; shows it, enables the buttons that can still step,
  /// and invokes if it changed.
  virtual void set_value(double value);
  /// The text in the user's number format, rounded to precision(); text that is
  /// no number is ignored.
  void set_value_from_text() override;

  // Accessibility
  /// Also the value, the limits and the step as numbers.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  void init_object();
  std::expected<void, Error> script_precision(const Message& message, bool get,
                                              Message& reply);
  std::expected<void, Error> script_number(const Message& message,
                                           std::string_view property, bool get,
                                           Message& reply);

  double min_value_ = 0;
  double max_value_ = 0;
  double step_ = 0;
  double value_ = 0;
  std::uint32_t precision_ = 0;
  locale::NumberFormat number_format_;
};

}  // namespace ngui::widgets
