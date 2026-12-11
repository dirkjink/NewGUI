/*
 * Copyright 2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/widgets/abstract_spinner.hpp>

namespace ngui::widgets {

/*! A spinner for a decimal value (Haiku's BDecimalSpinner, a private class
    there): steps of step() (1 by default) within min_value() and max_value()
    (0 to 100), shown with precision() digits after the separator (2) in the
    user's number format, right-aligned; only digits, separators and signs
    typed. Every change of the value invokes it; its message's "be:value"
    is Control's int32 value, which DecimalSpinner leaves at 0, as Haiku.

    Differences to Haiku: the scripting properties ("MaxValue", "MinValue",
    "Precision", "Step", "Value") are answered (Haiku only listed them);
    no archiving.
*/
class NGUI_EXPORT DecimalSpinner : public AbstractSpinner {
 public:
  DecimalSpinner(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message,
                 BResizingMode resizing_mode = kFollowLeftTop,
                 BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A spinner at \a frame that sends \a message. */
  DecimalSpinner(std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message,
                 BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A spinner for a layout. */
  ~DecimalSpinner() override;

  std::expected<void, Error> GetSupportedSuites(BMessage* message) override;
  /*!< "suite/vnd.Haiku-decimal-spinner" and the abstract
       spinner's. */
  BHandler* ResolveSpecifier(BMessage* message, std::int32_t index,
                             const BMessage& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Itself for its properties. */
  void MessageReceived(BMessage* message) override;
  /*!< Scripting of "MaxValue", "MinValue", "Precision",
       "Step" and "Value" (doubles; "Precision" int32). */
  void AttachedToWindow() override;
  /*!< Shows the value. */

  void increment() override;
  /*!< The value plus step(). */
  void decrement() override;
  /*!< The value minus step(). */

  void set_enabled(bool enable) override;
  /*!< Also the buttons, as far as the range allows. */

  std::uint32_t precision() const;
  /*!< Digits after the decimal separator. */
  virtual void set_precision(std::uint32_t precision);
  /*!< Sets them (the text follows at the next change). */
  double min_value() const;
  /*!< The smallest value. */
  virtual void set_min_value(double min);
  /*!< Sets it; the value is clipped to the range. */
  double max_value() const;
  /*!< The largest value. */
  virtual void set_max_value(double max);
  /*!< Sets it; the value is clipped to the range. */
  void range(double* min, double* max) const;
  /*!< Both limits. */
  virtual void set_range(double min, double max);
  /*!< Sets both limits. */
  double step() const;
  /*!< What a step adds. */
  virtual void set_step(double step);
  /*!< Sets it. */

  double value() const;
  /*!< The value (it hides Control's int32 value()). */
  void set_value(std::int32_t value) override;
  /*!< As SetValue(double). */
  virtual void set_value(double value);
  /*!< Clipped to the range; shows it, enables the buttons
       that can still step, and invokes if it changed. */
  void set_value_from_text() override;
  /*!< The text in the user's number format, rounded to
       precision(); text that is no number is ignored. */

  // Accessibility
  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Also the value, the limits and the step as numbers. */

 private:
  void _InitObject();

  double min_value_ = 0;
  double max_value_ = 0;
  double step_ = 0;
  double value_ = 0;
  std::uint32_t precision_ = 0;
  locale::NumberFormat number_format_;
};

}  // namespace ngui::widgets
