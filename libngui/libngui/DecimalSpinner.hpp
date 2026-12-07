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

#include <libngui/AbstractSpinner.hpp>
#include <libngui/Export.hpp>
#include <libngui/NumberFormat.hpp>


namespace ngui {


/*!	A spinner for a decimal value (Haiku's BDecimalSpinner, a private class
	there): steps of Step() (1 by default) within MinValue() and MaxValue()
	(0 to 100), shown with Precision() digits after the separator (2) in the
	user's number format, right-aligned; only digits, separators and signs
	typed. Every change of the value invokes it; its message's "be:value"
	is BControl's int32 value, which BDecimalSpinner leaves at 0, as Haiku.

	Differences to Haiku: the scripting properties ("MaxValue", "MinValue",
	"Precision", "Step", "Value") are answered (Haiku only listed them);
	no archiving.
*/
class NGUI_EXPORT BDecimalSpinner : public BAbstractSpinner {
public:
								BDecimalSpinner(gfx::Rect frame, std::string_view name,
									std::string_view label,
									std::unique_ptr<BMessage> message,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A spinner at \a frame that sends \a message. */
								BDecimalSpinner(std::string_view name, std::string_view label,
									std::unique_ptr<BMessage> message,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A spinner for a layout. */
								~BDecimalSpinner() override;

			std::expected<void, Error> GetSupportedSuites(BMessage* message) override;
									/*!< "suite/vnd.Haiku-decimal-spinner" and the abstract
										spinner's. */
			BHandler*			ResolveSpecifier(BMessage* message, std::int32_t index,
									const BMessage& specifier, std::uint32_t form,
									std::string_view property) override;
									/*!< Itself for its properties. */
			void				MessageReceived(BMessage* message) override;
									/*!< Scripting of "MaxValue", "MinValue", "Precision",
										"Step" and "Value" (doubles; "Precision" int32). */
			void				AttachedToWindow() override;
									/*!< Shows the value. */

			void				Increment() override;
									/*!< The value plus Step(). */
			void				Decrement() override;
									/*!< The value minus Step(). */

			void				SetEnabled(bool enable) override;
									/*!< Also the buttons, as far as the range allows. */

			uint32				Precision() const;
									/*!< Digits after the decimal separator. */
	virtual	void				SetPrecision(uint32 precision);
									/*!< Sets them (the text follows at the next change). */
			double				MinValue() const;
									/*!< The smallest value. */
	virtual	void				SetMinValue(double min);
									/*!< Sets it; the value is clipped to the range. */
			double				MaxValue() const;
									/*!< The largest value. */
	virtual	void				SetMaxValue(double max);
									/*!< Sets it; the value is clipped to the range. */
			void				Range(double* min, double* max) const;
									/*!< Both limits. */
	virtual	void				SetRange(double min, double max);
									/*!< Sets both limits. */
			double				Step() const;
									/*!< What a step adds. */
	virtual	void				SetStep(double step);
									/*!< Sets it. */

			double				Value() const;
									/*!< The value (it hides BControl's int32 Value()). */
			void				SetValue(int32 value) override;
									/*!< As SetValue(double). */
	virtual	void				SetValue(double value);
									/*!< Clipped to the range; shows it, enables the buttons
										that can still step, and invokes if it changed. */
			void				SetValueFromText() override;
									/*!< The text in the user's number format, rounded to
										Precision(); text that is no number is ignored. */

	// Accessibility
			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Also the value, the limits and the step as numbers. */

private:
			void				_InitObject();

			double				fMinValue = 0;
			double				fMaxValue = 0;
			double				fStep = 0;
			double				fValue = 0;
			uint32				fPrecision = 0;
			BNumberFormat		fNumberFormat;
};


} // namespace ngui
