/*
 * Copyright 2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Spinner: a spinner for an int32 value.

#include <libngui/export.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/range.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

namespace ngui::widgets {

/// A spinner for an int32 value (Haiku's BSpinner, a private class there):
/// steps of 1 within min_value() and max_value() (all of int32 by default), the
/// text right-aligned. Of ASCII, only digits, "+" and "-" can be typed; text
/// beyond ASCII is not filtered (as in Haiku). A change by the user (a step,
/// typed text) invokes it.
///
/// Differences to Haiku: the scripting properties "MinValue" and "MaxValue" are
/// answered (Haiku only listed them); no archiving. set_value() and the range
/// setters do not invoke (ADR-140; Haiku's SetValue() did).
class LIBNGUI_EXPORT Spinner : public AbstractSpinner {
 public:
  /// A spinner at \a frame that sends \a message.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label left of the text field; empty for none.
  /// \param message The message it sends when the value changes; the spinner
  /// owns it. nullptr for none.
  /// \param resizing_mode How it follows its parent's size.
  /// \param flags What it asks of its window, as for AbstractSpinner.
  Spinner(gfx::Rect frame, std::string_view name, std::string_view label,
          std::unique_ptr<Message> message,
          ResizingMode resizing_mode = follow_left_top,
          ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A spinner for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label The label left of the text field; empty for none.
  /// \param message The message it sends when the value changes; the spinner
  /// owns it. nullptr for none.
  /// \param flags What it asks of its window, as for AbstractSpinner.
  Spinner(std::string_view name, std::string_view label,
          std::unique_ptr<Message> message,
          ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);

  /// The value plus 1, as the user's step: invokes if it changed.
  void increment() override;
  /// The value minus 1, as the user's step: invokes if it changed.
  void decrement() override;

  /// "suite/vnd.Haiku-intenger-spinner" (sic) and the abstract spinner's.
  /// \param message The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a message is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* message) override;
  /// Itself for "MinValue" and "MaxValue".
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier.
  /// \param property The property it names.
  /// \return This spinner for "MinValue" and "MaxValue"; otherwise the abstract
  /// spinner's result.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// Scripting of "MinValue" and "MaxValue".
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Shows the value.
  void attached_to_window() override;
  /// Also the buttons, as far as the range allows.
  /// \param enable true to enable the spinner, false to disable it and its
  /// buttons.
  void set_enabled(bool enable) override;

  /// The smallest value.
  /// \return The lower limit, inclusive.
  [[nodiscard]] std::int32_t min_value() const;
  /// Sets it; the value is clipped to the range. The limits stay ordered: a
  /// minimum above max_value() raises the maximum to it (NewGUI; unlike
  /// set_range(), a single limit cannot be told from the first of two calls
  /// that give a new range, so it is taken).
  /// \param min The new lower limit, inclusive.
  virtual void set_min_value(std::int32_t min);
  /// The largest value.
  /// \return The upper limit, inclusive.
  [[nodiscard]] std::int32_t max_value() const;
  /// Sets it; the value is clipped to the range. The limits stay ordered: a
  /// maximum below min_value() lowers the minimum to it.
  /// \param max The new upper limit, inclusive.
  virtual void set_max_value(std::int32_t max);
  /// Both limits (ADR-141).
  /// \return min_value() and max_value().
  [[nodiscard]] Range<std::int32_t> range() const;
  /// Sets both limits, then clips the value once; a minimum above the maximum
  /// is a programming error, asserted and ignored (ADR-141).
  /// \param min The new lower limit, inclusive.
  /// \param max The new upper limit, inclusive; not below \a min.
  virtual void set_range(std::int32_t min, std::int32_t max);

  /// Clipped to the range; shows it and enables the buttons that can still
  /// step. Does not invoke (NewGUI, ADR-140: Haiku invoked if it changed).
  /// \param value The new value; clipped to min_value() and max_value().
  void set_value(std::int32_t value) override;
  /// The text as a decimal number, read as atol() reads it, as the user's
  /// input: invokes if the value changed. NewGUI: text that does not start
  /// with a number keeps the value (atol() gave 0).
  void set_value_from_text() override;

  // Accessibility
  /// Also the value, the limits and the step 1 as numbers.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 private:
  void init_object();
  // set_value() and invoke() if the value changed
  void set_value_by_user(std::int32_t value);
  // set_value()'s work; if the value changed, invoke() for \a by_user and
  // then value_changed(), after which the spinner may be gone
  void update_value(std::int32_t value, bool by_user);

  std::int32_t min_value_ = 0;
  std::int32_t max_value_ = 0;
};

}  // namespace ngui::widgets
