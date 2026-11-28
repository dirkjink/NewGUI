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
 *		John Scipione, jscipione@gmail.com
 */


#include <ngui/Spinner.h>

#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <ngui/PropertyInfo.h>
#include <ngui/TextView.h>

#include "ScriptingSupport.h"


namespace ngui {


namespace {


// Ported from Haiku's sProperties.
const std::vector<BPropertyInfoEntry> kSpinnerProperties = {
	{"MaxValue", {kGetProperty, kSetProperty}, {kDirectSpecifier},
		"The maximum value of the spinner.", 0, {BTypeCode::Int32}},
	{"MinValue", {kGetProperty, kSetProperty}, {kDirectSpecifier},
		"The minimum value of the spinner.", 0, {BTypeCode::Int32}},
	{"Value", {kGetProperty, kSetProperty}, {kDirectSpecifier},
		"The value of the spinner.", 0, {BTypeCode::Int32}},
};


} // namespace


BSpinner::BSpinner(gfx::Rect frame, std::string_view name, std::string_view label,
	std::unique_ptr<BMessage> message, BResizingMode resizingMode, BViewFlags flags)
	:
	BAbstractSpinner(frame, name, label, std::move(message), resizingMode, flags)
{
	_InitObject();
}


BSpinner::BSpinner(std::string_view name, std::string_view label,
	std::unique_ptr<BMessage> message, BViewFlags flags)
	:
	BAbstractSpinner(name, label, std::move(message), flags)
{
	_InitObject();
}


BSpinner::~BSpinner() = default;


void
BSpinner::Increment()
{
	// NewGUI: not past the largest int32
	if (Value() < fMaxValue)
		SetValue(Value() + 1);
}


void
BSpinner::Decrement()
{
	// NewGUI: not past the smallest int32
	if (Value() > fMinValue)
		SetValue(Value() - 1);
}


std::expected<void, Error>
BSpinner::GetSupportedSuites(BMessage* message)
{
	if (message == nullptr)
		return Failure(ErrorCode::InvalidArgument, "no message for the suites");
	if (auto added = message->AddString("suites", "suite/vnd.Haiku-intenger-spinner"); !added)
		return added;
	if (auto added = message->AddMessage("messages",
			BPropertyInfo(kSpinnerProperties).ToMessage()); !added) {
		return added;
	}
	return BAbstractSpinner::GetSupportedSuites(message);
}


BHandler*
BSpinner::ResolveSpecifier(BMessage* message, std::int32_t index, const BMessage& specifier,
	std::uint32_t form, std::string_view property)
{
	if (property != "Value"
		&& BPropertyInfo(kSpinnerProperties).FindMatch(*message, 0, form, property) >= 0) {
		return this;
	}
	return BAbstractSpinner::ResolveSpecifier(message, index, specifier, form, property);
}


void
BSpinner::MessageReceived(BMessage* message)
{
	if ((message->what == kGetProperty || message->what == kSetProperty)
		&& message->HasSpecifiers()) {
		const auto specifier = message->GetCurrentSpecifier();
		if (specifier.has_value()
			&& (specifier->property == "MinValue" || specifier->property == "MaxValue")) {
			const bool minimum = specifier->property == "MinValue";
			BMessage reply(kReply);
			std::expected<void, Error> result;
			if (message->what == kGetProperty)
				result = reply.AddInt32("result", minimum ? fMinValue : fMaxValue);
			else if (const auto value = message->FindInt32("data")) {
				minimum ? SetMinValue(*value) : SetMaxValue(*value);
			} else
				result = Failure(ErrorCode::BadType, "the data is no int32");
			detail::SendScriptingReply(*message, std::move(reply), result);
			return;
		}
	}
	BAbstractSpinner::MessageReceived(message);
}


void
BSpinner::AttachedToWindow()
{
	SetValue(Value());

	BAbstractSpinner::AttachedToWindow();
}


void
BSpinner::SetEnabled(bool enable)
{
	if (IsEnabled() == enable)
		return;

	SetIncrementEnabled(enable && Value() < fMaxValue);
	SetDecrementEnabled(enable && Value() > fMinValue);

	BAbstractSpinner::SetEnabled(enable);
}


int32
BSpinner::MinValue() const
{
	return fMinValue;
}


void
BSpinner::SetMinValue(int32 min)
{
	fMinValue = min;
	SetValue(Value());
}


int32
BSpinner::MaxValue() const
{
	return fMaxValue;
}


void
BSpinner::SetMaxValue(int32 max)
{
	fMaxValue = max;
	SetValue(Value());
}


void
BSpinner::Range(int32* min, int32* max) const
{
	if (min != nullptr)
		*min = fMinValue;
	if (max != nullptr)
		*max = fMaxValue;
}


void
BSpinner::SetRange(int32 min, int32 max)
{
	SetMinValue(min);
	SetMaxValue(max);
}


void
BSpinner::SetValue(int32 value)
{
	// clip to range
	if (value < fMinValue)
		value = fMinValue;
	else if (value > fMaxValue)
		value = fMaxValue;

	// update the text view
	TextView()->SetText(std::to_string(value));

	// update the up and down arrows
	SetIncrementEnabled(IsEnabled() && value < fMaxValue);
	SetDecrementEnabled(IsEnabled() && value > fMinValue);

	if (value == Value())
		return;

	BControl::SetValue(value);

	ValueChanged();

	(void)Invoke();
	Invalidate();
}


void
BSpinner::SetValueFromText()
{
	// NewGUI: atol() of a copy (the text is a string_view), within int32
	const std::string text(TextView()->Text());
	const long value = std::atol(text.c_str());
	SetValue(static_cast<int32>(std::clamp<long>(value, std::numeric_limits<int32>::min(),
		std::numeric_limits<int32>::max())));
}


// #pragma mark - accessibility


void
BSpinner::GetAccessibleInfo(AccessibleInfo* info) const
{
	BAbstractSpinner::GetAccessibleInfo(info);
	if (info == nullptr)
		return;
	info->numericValue = Value();
	info->minimum = fMinValue;
	info->maximum = fMaxValue;
	info->step = 1;
}


// #pragma mark - private


void
BSpinner::_InitObject()
{
	fMinValue = std::numeric_limits<int32>::min();
	fMaxValue = std::numeric_limits<int32>::max();

	TextView()->SetAlignment(BHorizontalAlignment::Right);

	for (uint32 c = 0; c <= 42; c++)
		TextView()->DisallowChar(c);

	TextView()->DisallowChar(',');

	for (uint32 c = 46; c <= 47; c++)
		TextView()->DisallowChar(c);

	for (uint32 c = 58; c <= 127; c++)
		TextView()->DisallowChar(c);
}


} // namespace ngui
