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


namespace ngui {


/*!	A spinner for an int32 value (Haiku's BSpinner, a private class there):
	steps of 1 within MinValue() and MaxValue() (all of int32 by default),
	the text right-aligned, only digits and "-" typed. Every change of the
	value invokes it.

	Differences to Haiku: the scripting properties "MinValue" and "MaxValue"
	are answered (Haiku only listed them); no archiving.
*/
class NGUI_EXPORT BSpinner : public BAbstractSpinner {
public:
								BSpinner(gfx::Rect frame, std::string_view name,
									std::string_view label,
									std::unique_ptr<BMessage> message,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A spinner at \a frame that sends \a message. */
								BSpinner(std::string_view name, std::string_view label,
									std::unique_ptr<BMessage> message,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A spinner for a layout. */
								~BSpinner() override;

			void				Increment() override;
									/*!< The value plus 1. */
			void				Decrement() override;
									/*!< The value minus 1. */

			std::expected<void, Error> GetSupportedSuites(BMessage* message) override;
									/*!< "suite/vnd.Haiku-intenger-spinner" (sic) and the
										abstract spinner's. */
			BHandler*			ResolveSpecifier(BMessage* message, std::int32_t index,
									const BMessage& specifier, std::uint32_t form,
									std::string_view property) override;
									/*!< Itself for "MinValue" and "MaxValue". */
			void				MessageReceived(BMessage* message) override;
									/*!< Scripting of "MinValue" and "MaxValue". */
			void				AttachedToWindow() override;
									/*!< Shows the value. */
			void				SetEnabled(bool enable) override;
									/*!< Also the buttons, as far as the range allows. */

			int32				MinValue() const;
									/*!< The smallest value. */
	virtual	void				SetMinValue(int32 min);
									/*!< Sets it; the value is clipped to the range. */
			int32				MaxValue() const;
									/*!< The largest value. */
	virtual	void				SetMaxValue(int32 max);
									/*!< Sets it; the value is clipped to the range. */
			void				Range(int32* min, int32* max) const;
									/*!< Both limits. */
	virtual	void				SetRange(int32 min, int32 max);
									/*!< Sets both limits. */

			void				SetValue(int32 value) override;
									/*!< Clipped to the range; shows it, enables the buttons
										that can still step, and invokes if it changed. */
			void				SetValueFromText() override;
									/*!< The text as a decimal number (atol(): what is not
										a number is 0). */

	// Accessibility
			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Also the value, the limits and the step 1 as
										numbers. */

private:
			void				_InitObject();

			int32				fMinValue = 0;
			int32				fMaxValue = 0;
};


} // namespace ngui
