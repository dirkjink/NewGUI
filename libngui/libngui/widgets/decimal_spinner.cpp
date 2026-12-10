/*
 * Copyright 2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/DecimalSpinner.cpp (commit
 * b1d497bb69), without archiving. NewGUI: the listed scripting properties
 * are answered; the number format is the user's (BNumberFormat), parsed
 * with BNumberFormat::Parse().
 *
 * Authors (Haiku):
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/decimal_spinner.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <libngui/property_info.hpp>
#include <libngui/widgets/text_view.hpp>

#include <libngui/private/scripting_support.hpp>

namespace ngui {

namespace {

// Ported from Haiku's sProperties.
const std::vector<BPropertyInfoEntry> kDecimalProperties = {
    {"MaxValue",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The maximum value of the spinner.",
     0,
     {BTypeCode::Double}},
    {"MinValue",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The minimum value of the spinner.",
     0,
     {BTypeCode::Double}},
    {"Precision",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The number of decimal places of precision.",
     0,
     {BTypeCode::Int32}},
    {"Step",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The step size of the spinner.",
     0,
     {BTypeCode::Double}},
    {"Value",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The value of the spinner.",
     0,
     {BTypeCode::Double}},
};

double roundTo(double value, uint32 n) {
  return std::floor(value * std::pow(10.0, n) + 0.5) / std::pow(10.0, n);
}

}  // namespace

BDecimalSpinner::BDecimalSpinner(gfx::Rect frame, std::string_view name,
                                 std::string_view label,
                                 std::unique_ptr<BMessage> message,
                                 BResizingMode resizingMode, BViewFlags flags)
    : BAbstractSpinner(frame, name, label, std::move(message), resizingMode,
                       flags) {
  _InitObject();
}

BDecimalSpinner::BDecimalSpinner(std::string_view name, std::string_view label,
                                 std::unique_ptr<BMessage> message,
                                 BViewFlags flags)
    : BAbstractSpinner(name, label, std::move(message), flags) {
  _InitObject();
}

BDecimalSpinner::~BDecimalSpinner() = default;

std::expected<void, Error> BDecimalSpinner::GetSupportedSuites(
    BMessage* message) {
  if (message == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added =
          message->AddString("suites", "suite/vnd.Haiku-decimal-spinner");
      !added) {
    return added;
  }
  if (auto added = message->AddMessage(
          "messages", BPropertyInfo(kDecimalProperties).ToMessage());
      !added) {
    return added;
  }
  return BAbstractSpinner::GetSupportedSuites(message);
}

BHandler* BDecimalSpinner::ResolveSpecifier(BMessage* message,
                                            std::int32_t index,
                                            const BMessage& specifier,
                                            std::uint32_t form,
                                            std::string_view property) {
  if (BPropertyInfo(kDecimalProperties)
          .FindMatch(*message, 0, form, property) >= 0) {
    return this;
  }
  return BAbstractSpinner::ResolveSpecifier(message, index, specifier, form,
                                            property);
}

void BDecimalSpinner::MessageReceived(BMessage* message) {
  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    const std::string_view property =
        specifier.has_value() ? std::string_view(specifier->property)
                              : std::string_view();
    const bool get = message->what == kGetProperty;
    BMessage reply(kReply);
    std::optional<std::expected<void, Error>> result;
    if (property == "Precision") {
      if (get) {
        result = reply.AddInt32("result", static_cast<int32>(fPrecision));
      } else if (const auto precision = message->FindInt32("data");
                 precision.has_value() && *precision >= 0) {
        SetPrecision(static_cast<uint32>(*precision));
        result = std::expected<void, Error>();
      } else {
        result =
            Failure(ErrorCode::BadType, "the data is no int32 of at least 0");
      }
    } else if (property == "MaxValue" || property == "MinValue" ||
               property == "Step" || property == "Value") {
      if (get) {
        const double value = property == "MaxValue"   ? fMaxValue
                             : property == "MinValue" ? fMinValue
                             : property == "Step"     ? fStep
                                                      : fValue;
        result = reply.AddDouble("result", value);
      } else if (const auto value = message->FindDouble("data")) {
        if (property == "MaxValue") {
          SetMaxValue(*value);
        } else if (property == "MinValue") {
          SetMinValue(*value);
        } else if (property == "Step") {
          SetStep(*value);
        } else {
          SetValue(*value);
        }
        result = std::expected<void, Error>();
      } else {
        result = Failure(ErrorCode::BadType, "the data is no double");
      }
    }
    if (result.has_value()) {
      detail::SendScriptingReply(*message, std::move(reply), *result);
      return;
    }
  }
  BAbstractSpinner::MessageReceived(message);
}

void BDecimalSpinner::AttachedToWindow() {
  SetValue(fValue);

  BAbstractSpinner::AttachedToWindow();
}

void BDecimalSpinner::Decrement() { SetValue(Value() - Step()); }

void BDecimalSpinner::Increment() { SetValue(Value() + Step()); }

void BDecimalSpinner::SetEnabled(bool enable) {
  if (IsEnabled() == enable) {
    return;
  }

  SetIncrementEnabled(enable && Value() < fMaxValue);
  SetDecrementEnabled(enable && Value() > fMinValue);

  BAbstractSpinner::SetEnabled(enable);
}

uint32 BDecimalSpinner::Precision() const { return fPrecision; }

void BDecimalSpinner::SetPrecision(uint32 precision) {
  if (precision == fPrecision) {
    return;
  }

  fPrecision = precision;
  // NewGUI: the precision is an argument of BNumberFormat::Format()
}

double BDecimalSpinner::MinValue() const { return fMinValue; }

void BDecimalSpinner::SetMinValue(double min) {
  fMinValue = min;
  SetValue(Value());
}

double BDecimalSpinner::MaxValue() const { return fMaxValue; }

void BDecimalSpinner::SetMaxValue(double max) {
  fMaxValue = max;
  SetValue(Value());
}

void BDecimalSpinner::Range(double* min, double* max) const {
  if (min != nullptr) {
    *min = fMinValue;
  }
  if (max != nullptr) {
    *max = fMaxValue;
  }
}

void BDecimalSpinner::SetRange(double min, double max) {
  SetMinValue(min);
  SetMaxValue(max);
}

double BDecimalSpinner::Step() const { return fStep; }

void BDecimalSpinner::SetStep(double step) { fStep = step; }

double BDecimalSpinner::Value() const { return fValue; }

void BDecimalSpinner::SetValue(int32 value) {
  SetValue(static_cast<double>(value));
}

void BDecimalSpinner::SetValue(double value) {
  // clip to range
  if (value < fMinValue) {
    value = fMinValue;
  } else if (value > fMaxValue) {
    value = fMaxValue;
  }

  // update the text view
  TextView()->SetText(
      fNumberFormat.Format(value, static_cast<int>(fPrecision)));

  // update the up and down arrows
  SetIncrementEnabled(IsEnabled() && value < fMaxValue);
  SetDecrementEnabled(IsEnabled() && value > fMinValue);

  if (value == fValue) {
    return;
  }

  fValue = value;
  ValueChanged();

  (void)Invoke();
  Invalidate();
}

void BDecimalSpinner::SetValueFromText() {
  const auto parsedValue = fNumberFormat.Parse(TextView()->Text());
  if (parsedValue.has_value()) {
    SetValue(roundTo(*parsedValue, Precision()));
  } else {
    // NewGUI: the text of the value again (Haiku kept what was typed)
    SetValue(fValue);
  }
}

// #pragma mark - accessibility

void BDecimalSpinner::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BAbstractSpinner::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->numeric_value = fValue;
  info->minimum = fMinValue;
  info->maximum = fMaxValue;
  info->step = fStep;
}

// #pragma mark - private

void BDecimalSpinner::_InitObject() {
  fMinValue = 0.0;
  fMaxValue = 100.0;
  fPrecision = 2;
  fStep = 1.0;
  fValue = 0.0;

  TextView()->SetAlignment(BHorizontalAlignment::Right);

  for (uint32 c = 0; c <= 42; c++) {
    TextView()->DisallowChar(c);
  }

  TextView()->DisallowChar('/');
  for (uint32 c = 58; c <= 127; c++) {
    TextView()->DisallowChar(c);
  }
}

}  // namespace ngui
