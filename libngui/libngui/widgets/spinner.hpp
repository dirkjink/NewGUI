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
#include <libngui/widgets/abstract_spinner.hpp>

namespace ngui::widgets {

/*! A spinner for an int32 value (Haiku's BSpinner, a private class there):
    steps of 1 within min_value() and max_value() (all of int32 by default),
    the text right-aligned, only digits and "-" typed. Every change of the
    value invokes it.

    Differences to Haiku: the scripting properties "MinValue" and "MaxValue"
    are answered (Haiku only listed them); no archiving.
*/
class NGUI_EXPORT Spinner : public AbstractSpinner {
 public:
  Spinner(gfx::Rect frame, std::string_view name, std::string_view label,
          std::unique_ptr<BMessage> message,
          BResizingMode resizing_mode = kFollowLeftTop,
          BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A spinner at \a frame that sends \a message. */
  Spinner(std::string_view name, std::string_view label,
          std::unique_ptr<BMessage> message,
          BViewFlags flags = BViewFlag::WillDraw | BViewFlag::Navigable);
  /*!< A spinner for a layout. */
  ~Spinner() override;

  void increment() override;
  /*!< The value plus 1. */
  void decrement() override;
  /*!< The value minus 1. */

  std::expected<void, Error> GetSupportedSuites(BMessage* message) override;
  /*!< "suite/vnd.Haiku-intenger-spinner" (sic) and the
       abstract spinner's. */
  BHandler* ResolveSpecifier(BMessage* message, std::int32_t index,
                             const BMessage& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Itself for "MinValue" and "MaxValue". */
  void MessageReceived(BMessage* message) override;
  /*!< Scripting of "MinValue" and "MaxValue". */
  void AttachedToWindow() override;
  /*!< Shows the value. */
  void set_enabled(bool enable) override;
  /*!< Also the buttons, as far as the range allows. */

  std::int32_t min_value() const;
  /*!< The smallest value. */
  virtual void set_min_value(std::int32_t min);
  /*!< Sets it; the value is clipped to the range. */
  std::int32_t max_value() const;
  /*!< The largest value. */
  virtual void set_max_value(std::int32_t max);
  /*!< Sets it; the value is clipped to the range. */
  void range(std::int32_t* min, std::int32_t* max) const;
  /*!< Both limits. */
  virtual void set_range(std::int32_t min, std::int32_t max);
  /*!< Sets both limits. */

  void set_value(std::int32_t value) override;
  /*!< Clipped to the range; shows it, enables the buttons
       that can still step, and invokes if it changed. */
  void set_value_from_text() override;
  /*!< The text as a decimal number (atol(): what is not
       a number is 0). */

  // Accessibility
  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Also the value, the limits and the step 1 as
       numbers. */

 private:
  void _InitObject();

  std::int32_t min_value_ = 0;
  std::int32_t max_value_ = 0;
};

}  // namespace ngui::widgets
