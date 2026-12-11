/*
 * Copyright 2003-2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/OptionControl.cpp (commit
 * b1d497bb69). NewGUI: errors as std::expected, names as string_view.
 *
 * Authors (Haiku):
 *      Stefano Ceccherini (burton666@libero.it)
 */

#include <libngui/widgets/option_control.hpp>

#include <utility>

namespace ngui::widgets {

OptionControl::OptionControl(gfx::Rect frame, std::string_view name,
                             std::string_view label,
                             std::unique_ptr<BMessage> message,
                             BResizingMode resizing_mode, BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags) {}

OptionControl::OptionControl(std::string_view name, std::string_view label,
                             std::unique_ptr<BMessage> message,
                             BViewFlags flags)
    : Control(name, label, std::move(message), flags) {}

OptionControl::~OptionControl() = default;

void OptionControl::MessageReceived(BMessage* message) {
  switch (message->what) {
    case option_control_value: {
      if (const auto value = message->FindInt32("be:value")) {
        set_value(*value);
        (void)Invoke();
      }
      break;
    }
    default:
      Control::MessageReceived(message);
      break;
  }
}

std::expected<void, Error> OptionControl::add_option(std::string_view name,
                                                     std::int32_t value) {
  const std::int32_t num_options = count_options();
  return add_option_at(name, value, num_options);
}

std::expected<void, Error> OptionControl::select_option_for(
    std::int32_t value) {
  // XXX: I wonder why this method was created in the first place,
  // since you can obtain the same result simply by calling set_value().
  // The only difference I can see is that this method iterates over
  // all the options contained in the control, and then selects the right one.
  const std::int32_t num_options = count_options();
  for (std::int32_t c = 0; c < num_options; c++) {
    std::int32_t option_value = 0;
    if (get_option_at(c, nullptr, &option_value) && option_value == value) {
      set_value(option_value);
      return {};
    }
  }

  return Failure(ErrorCode::NotFound, "no option with this value");
}

std::expected<void, Error> OptionControl::select_option_for(
    std::string_view name) {
  const std::int32_t num_options = count_options();
  for (std::int32_t c = 0; c < num_options; c++) {
    std::string_view option_name;
    std::int32_t option_value = 0;
    if (get_option_at(c, &option_name, &option_value) && option_name == name) {
      set_value(option_value);
      return {};
    }
  }

  return Failure(ErrorCode::NotFound, "no option with this name");
}

std::unique_ptr<BMessage> OptionControl::make_value_message(
    std::int32_t value) {
  auto message = std::make_unique<BMessage>(option_control_value);
  if (!message->AddInt32("be:value", value).has_value()) {
    return nullptr;
  }

  return message;
}

}  // namespace ngui::widgets
