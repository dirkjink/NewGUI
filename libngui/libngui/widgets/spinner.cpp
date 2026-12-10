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

namespace ngui {

namespace {

// Ported from Haiku's sProperties.
const std::vector<BPropertyInfoEntry> kSpinnerProperties = {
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

BSpinner::BSpinner(gfx::Rect frame, std::string_view name,
                   std::string_view label, std::unique_ptr<BMessage> message,
                   BResizingMode resizingMode, BViewFlags flags)
    : BAbstractSpinner(frame, name, label, std::move(message), resizingMode,
                       flags) {
  _InitObject();
}

BSpinner::BSpinner(std::string_view name, std::string_view label,
                   std::unique_ptr<BMessage> message, BViewFlags flags)
    : BAbstractSpinner(name, label, std::move(message), flags) {
  _InitObject();
}

BSpinner::~BSpinner() = default;

void BSpinner::Increment() {
  // NewGUI: not past the largest int32
  if (Value() < fMaxValue) {
    SetValue(Value() + 1);
  }
}

void BSpinner::Decrement() {
  // NewGUI: not past the smallest int32
  if (Value() > fMinValue) {
    SetValue(Value() - 1);
  }
}

std::expected<void, Error> BSpinner::GetSupportedSuites(BMessage* message) {
  if (message == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added =
          message->AddString("suites", "suite/vnd.Haiku-intenger-spinner");
      !added) {
    return added;
  }
  if (auto added = message->AddMessage(
          "messages", BPropertyInfo(kSpinnerProperties).ToMessage());
      !added) {
    return added;
  }
  return BAbstractSpinner::GetSupportedSuites(message);
}

BHandler* BSpinner::ResolveSpecifier(BMessage* message, std::int32_t index,
                                     const BMessage& specifier,
                                     std::uint32_t form,
                                     std::string_view property) {
  if (property != "Value" &&
      BPropertyInfo(kSpinnerProperties)
              .FindMatch(*message, 0, form, property) >= 0) {
    return this;
  }
  return BAbstractSpinner::ResolveSpecifier(message, index, specifier, form,
                                            property);
}

void BSpinner::MessageReceived(BMessage* message) {
  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value() && (specifier->property == "MinValue" ||
                                  specifier->property == "MaxValue")) {
      const bool minimum = specifier->property == "MinValue";
      BMessage reply(kReply);
      std::expected<void, Error> result;
      if (message->what == kGetProperty) {
        result = reply.AddInt32("result", minimum ? fMinValue : fMaxValue);
      } else if (const auto value = message->FindInt32("data")) {
        minimum ? SetMinValue(*value) : SetMaxValue(*value);
      } else {
        result = Failure(ErrorCode::BadType, "the data is no int32");
      }
      detail::SendScriptingReply(*message, std::move(reply), result);
      return;
    }
  }
  BAbstractSpinner::MessageReceived(message);
}

void BSpinner::AttachedToWindow() {
  SetValue(Value());

  BAbstractSpinner::AttachedToWindow();
}

void BSpinner::SetEnabled(bool enable) {
  if (IsEnabled() == enable) {
    return;
  }

  SetIncrementEnabled(enable && Value() < fMaxValue);
  SetDecrementEnabled(enable && Value() > fMinValue);

  BAbstractSpinner::SetEnabled(enable);
}

int32 BSpinner::MinValue() const { return fMinValue; }

void BSpinner::SetMinValue(int32 min) {
  fMinValue = min;
  SetValue(Value());
}

int32 BSpinner::MaxValue() const { return fMaxValue; }

void BSpinner::SetMaxValue(int32 max) {
  fMaxValue = max;
  SetValue(Value());
}

void BSpinner::Range(int32* min, int32* max) const {
  if (min != nullptr) {
    *min = fMinValue;
  }
  if (max != nullptr) {
    *max = fMaxValue;
  }
}

void BSpinner::SetRange(int32 min, int32 max) {
  SetMinValue(min);
  SetMaxValue(max);
}

void BSpinner::SetValue(int32 value) {
  // clip to range
  if (value < fMinValue) {
    value = fMinValue;
  } else if (value > fMaxValue) {
    value = fMaxValue;
  }

  // update the text view
  TextView()->SetText(std::to_string(value));

  // update the up and down arrows
  SetIncrementEnabled(IsEnabled() && value < fMaxValue);
  SetDecrementEnabled(IsEnabled() && value > fMinValue);

  if (value == Value()) {
    return;
  }

  BControl::SetValue(value);

  ValueChanged();

  (void)Invoke();
  Invalidate();
}

void BSpinner::SetValueFromText() {
  // NewGUI: read as atol() reads (white space, a sign, digits; else 0),
  // but in 64 bits and saturated, since atol() is undefined for a number
  // it cannot represent; then within int32
  std::string_view text = TextView()->Text();
  const std::size_t start = text.find_first_not_of(" \t\n\v\f\r");
  text.remove_prefix(start != std::string_view::npos ? start : text.size());
  if (text.size() > 1 && text[0] == '+' && text[1] != '-') {
    text.remove_prefix(1);
  }
  int64 value = 0;
  const std::from_chars_result result =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec == std::errc::result_out_of_range) {
    value = text.starts_with('-') ? std::numeric_limits<int64>::min()
                                  : std::numeric_limits<int64>::max();
  }
  SetValue(static_cast<int32>(
      std::clamp<int64>(value, std::numeric_limits<int32>::min(),
                        std::numeric_limits<int32>::max())));
}

// #pragma mark - accessibility

void BSpinner::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BAbstractSpinner::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->numeric_value = Value();
  info->minimum = fMinValue;
  info->maximum = fMaxValue;
  info->step = 1;
}

// #pragma mark - private

void BSpinner::_InitObject() {
  fMinValue = std::numeric_limits<int32>::min();
  fMaxValue = std::numeric_limits<int32>::max();

  TextView()->SetAlignment(BHorizontalAlignment::Right);

  for (uint32 c = 0; c <= 42; c++) {
    TextView()->DisallowChar(c);
  }

  TextView()->DisallowChar(',');

  for (uint32 c = 46; c <= 47; c++) {
    TextView()->DisallowChar(c);
  }

  for (uint32 c = 58; c <= 127; c++) {
    TextView()->DisallowChar(c);
  }
}

}  // namespace ngui
