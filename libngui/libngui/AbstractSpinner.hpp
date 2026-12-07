/*
 * Copyright 2004-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/Control.hpp>
#include <libngui/Export.hpp>
#include <libngui/InterfaceDefs.hpp>


namespace ngui {


class BTextView;


/*!	What the two buttons of a spinner show (Haiku's spinner_button_style). */
enum class BSpinnerButtonStyle : std::uint8_t {
	HorizontalArrows,	/*!< SPINNER_BUTTON_HORIZONTAL_ARROWS: left and right */
	VerticalArrows,		/*!< SPINNER_BUTTON_VERTICAL_ARROWS: up and down */
	PlusMinus			/*!< SPINNER_BUTTON_PLUS_MINUS: − and + (the default) */
};


/*!	A text field with a label and two small buttons on its right that nudge
	its value down and up (Haiku's BAbstractSpinner, a private class there).
	Subclasses say what a step is (Increment(), Decrement()) and how the
	text becomes the value (SetValueFromText()): BSpinner for int32,
	BDecimalSpinner for decimal numbers.

	The text field takes Enter and Space as "take the text", the up and
	down arrows as steps (with horizontal arrow buttons: Control with the
	left and right arrows, as the plain arrows move the caret); leaving it
	takes the text too. A button steps when it is pressed and again every
	200 ms while it stays pressed.

	Differences to Haiku: the text view, the buttons and the layout items
	are owned (CreateLabelLayoutItem() and CreateTextViewLayoutItem() hand
	them over once, as BTextControl's); Navigable given to the constructor
	goes to the text field (BView::SetFlags() is no hook: Haiku moved it
	there in SetFlags() as well); sizes are pixel counts, one more than
	Haiku's. The scripting properties are implemented: Haiku lists
	"Align", "ButtonStyle" and "Divider" but answers only BControl's; the
	"Message" property is left out (a message is no scripting value
	here). No archiving.
*/
class NGUI_EXPORT BAbstractSpinner : public BControl {
public:
								BAbstractSpinner(gfx::Rect frame, std::string_view name,
									std::string_view label,
									std::unique_ptr<BMessage> message,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A spinner at \a frame that sends \a message. */
								BAbstractSpinner(std::string_view name, std::string_view label,
									std::unique_ptr<BMessage> message,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A spinner for a layout. */
								~BAbstractSpinner() override;

			std::expected<void, Error> GetSupportedSuites(BMessage* message) override;
									/*!< "suite/vnd.Haiku-spinner" and BControl's. */
			BHandler*			ResolveSpecifier(BMessage* message, std::int32_t index,
									const BMessage& specifier, std::uint32_t form,
									std::string_view property) override;
									/*!< Itself for "Align", "ButtonStyle" and "Divider". */

			void				AttachedToWindow() override;
									/*!< Sets the text and the buttons from the value. */
			void				Draw(DrawContext& context) override;
									/*!< The label and the frame of the text field. */
			void				FrameResized(float width, float height) override;
	virtual	void				ValueChanged();
									/*!< Hook: the value changed (by a step or the text). */
			void				MessageReceived(BMessage* message) override;
									/*!< Scripting ("Align", "ButtonStyle", "Divider");
										otherwise as BControl's. */

	virtual	void				Decrement() = 0;
									/*!< One step down. */
	virtual	void				Increment() = 0;
									/*!< One step up. */

			void				MakeFocus(bool focus = true) override;
									/*!< Focuses the text field. */
			void				ResizeToPreferred() override;
									/*!< Also puts the divider after the label. */
			void				WindowActivated(bool active) override;
									/*!< Draws the focus anew. */

			BHorizontalAlignment Alignment() const;
									/*!< How the label is aligned left of the divider. */
	virtual	void				SetAlignment(BHorizontalAlignment align);
									/*!< Aligns the label. */
			BSpinnerButtonStyle	ButtonStyle() const;
									/*!< What the buttons show. */
	virtual	void				SetButtonStyle(BSpinnerButtonStyle buttonStyle);
									/*!< Arrows or plus and minus. */
			float				Divider() const;
									/*!< Where the text field begins. */
	virtual	void				SetDivider(float position);
									/*!< Moves the text field's left edge. */

			void				SetEnabled(bool enable) override;
									/*!< Also the text field (editable, navigable) and its
										colors. */
			void				SetLabel(std::string_view label) override;

	virtual	void				SetValueFromText() = 0;
									/*!< Takes the text field's text as the value. */

			bool				IsDecrementEnabled() const;
									/*!< Whether the down button works. */
	virtual	void				SetDecrementEnabled(bool enable);
									/*!< Enables or disables the down button. */
			bool				IsIncrementEnabled() const;
									/*!< Whether the up button works. */
	virtual	void				SetIncrementEnabled(bool enable);
									/*!< Enables or disables the up button. */

			gfx::Size			MinSize() override;
									/*!< Label, spacing and a field for "99999" with its two
										buttons. */
			gfx::Size			MaxSize() override;
									/*!< Unlimited in width. */
			gfx::Size			PreferredSize() override;
									/*!< The minimum size. */
			BAlignment			LayoutAlignment() override;
									/*!< Left, vertically centered. */

			std::unique_ptr<BLayoutItem> CreateLabelLayoutItem();
									/*!< The label's part, for a grid; nullptr after the
										first call. */
			std::unique_ptr<BLayoutItem> CreateTextViewLayoutItem();
									/*!< The field's part, with the buttons; nullptr after
										the first call. */

			BTextView*			TextView() const;
									/*!< The text field. */

	// Accessibility
			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Role SpinButton, its label as name, its text as
										value; Increment, Decrement and SetValue while
										enabled. */
			std::expected<void, Error> PerformAccessibleAction(AccessibleAction action,
									const BMessage& data) override;
									/*!< Increment and Decrement step as the buttons do (if
										enabled); SetValue ("value") takes it as the text
										would be taken; Focus focuses the text field. */

protected:
			void				LayoutInvalidated(bool descendants) override;
			void				DoLayout() override;

private:
			class Button;
			class Field;
			class LabelLayoutItem;
			class TextViewLayoutItem;
	friend class Button;
	friend class Field;

	struct LayoutData {
		LabelLayoutItem*	labelLayoutItem = nullptr;
		TextViewLayoutItem*	textViewLayoutItem = nullptr;
		float				labelWidth = 0;
		float				labelHeight = 0;
		float				textViewWidth = 0;
		float				textViewHeight = 0;
		gfx::Size			min = {0, 0};
		bool				valid = false;
	};

			void				_DrawLabel(DrawContext& context);
			void				_DrawTextView(DrawContext& context);
			void				_Geometry(const gfx::Rect& rect, gfx::Rect& textFrame,
									gfx::Rect& decrementFrame,
									gfx::Rect& incrementFrame) const;
			void				_InitObject();
			void				_LayoutTextView();
			void				_UpdateFrame();
			void				_UpdateTextViewColors(bool enable);
			void				_ValidateLayoutData();

			BHorizontalAlignment fAlignment = BHorizontalAlignment::Left;
			BSpinnerButtonStyle	fButtonStyle = BSpinnerButtonStyle::PlusMinus;
			float				fDivider = 0;
			LayoutData			fLayoutData;
			Field*				fTextView = nullptr;
			Button*				fIncrement = nullptr;
			Button*				fDecrement = nullptr;
};


} // namespace ngui
