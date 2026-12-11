/*
 * Copyright 2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Spinner.cpp (commit b1d497bb69),
 * without archiving. NewGUI: the listed scripting properties are answered.
 *
 * Authors (Haiku):
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/spinner.hpp>

#include <algorithm>
#include <charconv>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <libngui/property_info.hpp>
#include <libngui/widgets/text_view.hpp>

#include <libngui/private/scripting_support.hpp>

namespace ngui::widgets {

namespace {

// Ported from Haiku's sProperties.
const std::vector<BPropertyInfoEntry> spinner_properties = {
    {"MaxValue",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The maximum value of the spinner.",
     0,
     {BTypeCode::Int32}},
    {"MinValue",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The minimum value of the spinner.",
     0,
     {BTypeCode::Int32}},
    {"Value",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The value of the spinner.",
     0,
     {BTypeCode::Int32}},
};

}  // namespace

Spinner::Spinner(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message, BResizingMode resizing_mode,
                 BViewFlags flags)
    : AbstractSpinner(frame, name, label, std::move(message), resizing_mode,
                      flags) {
  _InitObject();
}

Spinner::Spinner(std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message, BViewFlags flags)
    : AbstractSpinner(name, label, std::move(message), flags) {
  _InitObject();
}

Spinner::~Spinner() = default;

void Spinner::increment() {
  // NewGUI: not past the largest int32
  if (value() < max_value_) {
    set_value(value() + 1);
  }
}

void Spinner::decrement() {
  // NewGUI: not past the smallest int32
  if (value() > min_value_) {
    set_value(value() - 1);
  }
}

std::expected<void, Error> Spinner::GetSupportedSuites(BMessage* message) {
  if (message == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added =
          message->AddString("suites", "suite/vnd.Haiku-intenger-spinner");
      !added) {
    return added;
  }
  if (auto added = message->AddMessage(
          "messages", BPropertyInfo(spinner_properties).ToMessage());
      !added) {
    return added;
  }
  return AbstractSpinner::GetSupportedSuites(message);
}

BHandler* Spinner::ResolveSpecifier(BMessage* message, std::int32_t index,
                                    const BMessage& specifier,
                                    std::uint32_t form,
                                    std::string_view property) {
  if (property != "Value" &&
      BPropertyInfo(spinner_properties)
              .FindMatch(*message, 0, form, property) >= 0) {
    return this;
  }
  return AbstractSpinner::ResolveSpecifier(message, index, specifier, form,
                                           property);
}

void Spinner::MessageReceived(BMessage* message) {
  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value() && (specifier->property == "MinValue" ||
                                  specifier->property == "MaxValue")) {
      const bool minimum = specifier->property == "MinValue";
      BMessage reply(kReply);
      std::expected<void, Error> result;
      if (message->what == kGetProperty) {
        result = reply.AddInt32("result", minimum ? min_value_ : max_value_);
      } else if (const auto value = message->FindInt32("data")) {
        minimum ? set_min_value(*value) : set_max_value(*value);
      } else {
        result = Failure(ErrorCode::BadType, "the data is no int32");
      }
      detail::SendScriptingReply(*message, std::move(reply), result);
      return;
    }
  }
  AbstractSpinner::MessageReceived(message);
}

void Spinner::AttachedToWindow() {
  set_value(value());

  AbstractSpinner::AttachedToWindow();
}

void Spinner::set_enabled(bool enable) {
  if (is_enabled() == enable) {
    return;
  }

  set_increment_enabled(enable && value() < max_value_);
  set_decrement_enabled(enable && value() > min_value_);

  AbstractSpinner::set_enabled(enable);
}

std::int32_t Spinner::min_value() const { return min_value_; }

void Spinner::set_min_value(std::int32_t min) {
  min_value_ = min;
  set_value(value());
}

std::int32_t Spinner::max_value() const { return max_value_; }

void Spinner::set_max_value(std::int32_t max) {
  max_value_ = max;
  set_value(value());
}

void Spinner::range(std::int32_t* min, std::int32_t* max) const {
  if (min != nullptr) {
    *min = min_value_;
  }
  if (max != nullptr) {
    *max = max_value_;
  }
}

void Spinner::set_range(std::int32_t min, std::int32_t max) {
  set_min_value(min);
  set_max_value(max);
}

void Spinner::set_value(std::int32_t value) {
  // clip to range
  if (value < min_value_) {
    value = min_value_;
  } else if (value > max_value_) {
    value = max_value_;
  }

  // update the text view
  text_view()->set_text(std::to_string(value));

  // update the up and down arrows
  set_increment_enabled(is_enabled() && value < max_value_);
  set_decrement_enabled(is_enabled() && value > min_value_);

  if (value == this->value()) {
    return;
  }

  Control::set_value(value);

  value_changed();

  (void)Invoke();
  Invalidate();
}

void Spinner::set_value_from_text() {
  // NewGUI: read as atol() reads (white space, a sign, digits; else 0),
  // but in 64 bits and saturated, since atol() is undefined for a number
  // it cannot represent; then within int32
  std::string_view text = text_view()->text();
  const std::size_t start = text.find_first_not_of(" \t\n\v\f\r");
  text.remove_prefix(start != std::string_view::npos ? start : text.size());
  if (text.size() > 1 && text[0] == '+' && text[1] != '-') {
    text.remove_prefix(1);
  }
  std::int64_t value = 0;
  const std::from_chars_result result =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec == std::errc::result_out_of_range) {
    value = text.starts_with('-') ? std::numeric_limits<std::int64_t>::min()
                                  : std::numeric_limits<std::int64_t>::max();
  }
  set_value(static_cast<std::int32_t>(
      std::clamp<std::int64_t>(value, std::numeric_limits<std::int32_t>::min(),
                               std::numeric_limits<std::int32_t>::max())));
}

// #pragma mark - accessibility

void Spinner::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  AbstractSpinner::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->numeric_value = value();
  info->minimum = min_value_;
  info->maximum = max_value_;
  info->step = 1;
}

// #pragma mark - private

void Spinner::_InitObject() {
  min_value_ = std::numeric_limits<std::int32_t>::min();
  max_value_ = std::numeric_limits<std::int32_t>::max();

  text_view()->set_alignment(BHorizontalAlignment::Right);

  for (std::uint32_t c = 0; c <= 42; c++) {
    text_view()->disallow_char(c);
  }

  text_view()->disallow_char(',');

  for (std::uint32_t c = 46; c <= 47; c++) {
    text_view()->disallow_char(c);
  }

  for (std::uint32_t c = 58; c <= 127; c++) {
    text_view()->disallow_char(c);
  }
}

}  // namespace ngui::widgets
