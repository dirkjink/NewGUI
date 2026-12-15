/*
 * Copyright 2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Spinner: a spinner for an int32 value.

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/widgets/abstract_spinner.hpp>

namespace ngui::widgets {

/// A spinner for an int32 value (Haiku's BSpinner, a private class there):
/// steps of 1 within min_value() and max_value() (all of int32 by default), the
/// text right-aligned, only digits and "-" typed. Every change of the value
/// invokes it.
///
/// Differences to Haiku: the scripting properties "MinValue" and "MaxValue" are
/// answered (Haiku only listed them); no archiving.
class LIBNGUI_EXPORT Spinner : public AbstractSpinner {
 public:
  /// A spinner at \a frame that sends \a message.
  Spinner(gfx::Rect frame, std::string_view name, std::string_view label,
          std::unique_ptr<Message> message,
          ResizingMode resizing_mode = follow_left_top,
          ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A spinner for a layout.
  Spinner(std::string_view name, std::string_view label,
          std::unique_ptr<Message> message,
          ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);

  /// The value plus 1.
  void increment() override;
  /// The value minus 1.
  void decrement() override;

  /// "suite/vnd.Haiku-intenger-spinner" (sic) and the abstract spinner's.
  std::expected<void, Error> get_supported_suites(Message* message) override;
  /// Itself for "MinValue" and "MaxValue".
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// Scripting of "MinValue" and "MaxValue".
  void message_received(Message* message) override;
  /// Shows the value.
  void attached_to_window() override;
  /// Also the buttons, as far as the range allows.
  void set_enabled(bool enable) override;

  /// The smallest value.
  [[nodiscard]] std::int32_t min_value() const;
  /// Sets it; the value is clipped to the range.
  virtual void set_min_value(std::int32_t min);
  /// The largest value.
  [[nodiscard]] std::int32_t max_value() const;
  /// Sets it; the value is clipped to the range.
  virtual void set_max_value(std::int32_t max);
  /// Both limits.
  void range(std::int32_t* min, std::int32_t* max) const;
  /// Sets both limits.
  virtual void set_range(std::int32_t min, std::int32_t max);

  /// Clipped to the range; shows it, enables the buttons that can still step,
  /// and invokes if it changed.
  void set_value(std::int32_t value) override;
  /// The text as a decimal number (atol(): what is not a number is 0).
  void set_value_from_text() override;

  // Accessibility
  /// Also the value, the limits and the step 1 as numbers.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  void init_object();

  std::int32_t min_value_ = 0;
  std::int32_t max_value_ = 0;
};

}  // namespace ngui::widgets
