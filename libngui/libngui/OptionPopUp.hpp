/*
 * Copyright 2001-2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <expected>
#include <memory>
#include <string_view>

#include <libngui/Export.hpp>
#include <libngui/OptionControl.hpp>


namespace ngui {


class BMenuField;


/*!	A BOptionControl whose options are the items of a pop-up menu in a
	BMenuField (Haiku's BOptionPopUp): the field shows the label and the
	chosen option; the first option added is chosen.

	Differences to Haiku: the menu field is owned as a child of the control;
	sizes are pixel counts, one more than Haiku's. No archiving.
*/
class NGUI_EXPORT BOptionPopUp : public BOptionControl {
public:
								BOptionPopUp(gfx::Rect frame, std::string_view name,
									std::string_view label,
									std::unique_ptr<BMessage> message,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< A pop-up at \a frame whose menu field grows with its
										item. */
								BOptionPopUp(gfx::Rect frame, std::string_view name,
									std::string_view label,
									std::unique_ptr<BMessage> message, bool fixed,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< A pop-up at \a frame; with \a fixed the menu field
										never changes its size. */
								BOptionPopUp(std::string_view name, std::string_view label,
									std::unique_ptr<BMessage> message,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< A pop-up for a layout. */
								~BOptionPopUp() override;

			BMenuField*			MenuField();
									/*!< Its menu field. */

			bool				GetOptionAt(int32 index, std::string_view* name,
									int32* value) override;
									/*!< The item at \a index: its label and value. */
			void				RemoveOptionAt(int32 index) override;
									/*!< Removes and destroys the item at \a index. */
			int32				CountOptions() const override;
									/*!< How many items the menu has. */
			std::expected<void, Error> AddOptionAt(std::string_view name, int32 value,
									int32 index) override;
									/*!< Adds an item at \a index (OutOfRange if outside
										0 to CountOptions()); the first one is chosen. */

			void				AllAttached() override;
			void				AttachedToWindow() override;
									/*!< Places the divider after the label and targets
										the items at the control. */
			void				MessageReceived(BMessage* message) override;
									/*!< As BOptionControl's. */
			void				SetLabel(std::string_view text) override;
									/*!< Also the menu field's label; moves the divider. */
			void				SetValue(int32 value) override;
									/*!< Marks the item with \a value. */
			void				SetEnabled(bool enabled) override;
									/*!< Also the menu field. */
			void				GetPreferredSize(float* width, float* height) override;
									/*!< The menu field's, wider by the label and room for
										the menu's mark. */
			void				ResizeToPreferred() override;
									/*!< Resizes to the preferred size; moves the
										divider. */
			int32				SelectedOption(std::string_view* name = nullptr,
									int32* value = nullptr) const override;
									/*!< The marked item. */

	// Accessibility
			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Not exposed: the menu field is (ComboBox). */

private:
			BMenuField*			fMenuField = nullptr;
};


} // namespace ngui
