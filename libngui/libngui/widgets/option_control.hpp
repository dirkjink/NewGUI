/*
 * Copyright 2001-2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui {

/*! What an option of a BOptionControl sends to it: its value as "be:value"
    (Haiku's B_OPTION_CONTROL_VALUE). */
inline constexpr std::uint32_t kOptionControlValue = FourCharCode("_BMV");

/*! A control that chooses one of several named options, each with an int32
    value (Haiku's BOptionControl); its value is the chosen option's value.
    Subclasses keep the options (BOptionPopUp: as items of a pop-up menu);
    choosing one sends kOptionControlValue to the control, which takes the
    value and invokes.

    Differences to Haiku: names come as std::string_view (valid until the
    option changes), errors as std::expected (NotFound, OutOfRange).
*/
class NGUI_EXPORT BOptionControl : public BControl {
 public:
  BOptionControl(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message,
                 BResizingMode resizingMode = kFollowLeftTop,
                 BViewFlags flags = BViewFlag::WillDraw);
  /*!< A control at \a frame that sends \a message. */
  BOptionControl(std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message,
                 BViewFlags flags = BViewFlag::WillDraw);
  /*!< A control for a layout. */
  ~BOptionControl() override;

  void MessageReceived(BMessage* message) override;
  /*!< kOptionControlValue: takes its "be:value" and
       invokes; otherwise as BControl's. */

  std::expected<void, Error> AddOption(std::string_view name, int32 value);
  /*!< Adds an option after the last. */
  virtual bool GetOptionAt(int32 index, std::string_view* name,
                           int32* value) = 0;
  /*!< The option at \a index; false if there is none. */
  virtual void RemoveOptionAt(int32 index) = 0;
  /*!< Removes the option at \a index. */
  virtual int32 CountOptions() const = 0;
  /*!< How many options there are. */
  virtual std::expected<void, Error> AddOptionAt(std::string_view name,
                                                 int32 value, int32 index) = 0;
  /*!< Adds an option at \a index (0 to CountOptions()). */
  virtual int32 SelectedOption(std::string_view* name = nullptr,
                               int32* value = nullptr) const = 0;
  /*!< The index of the chosen option, -1 if none. */
  virtual std::expected<void, Error> SelectOptionFor(int32 value);
  /*!< Chooses the option with \a value (SetValue());
       NotFound if there is none. */
  virtual std::expected<void, Error> SelectOptionFor(std::string_view name);
  /*!< Chooses the option named \a name; NotFound if there
       is none. */

 protected:
  std::unique_ptr<BMessage> MakeValueMessage(int32 value);
  /*!< kOptionControlValue with \a value as "be:value". */
};

}  // namespace ngui
