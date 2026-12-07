/*
 * Copyright 2001-2013, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include <libngui/Control.hpp>
#include <libngui/Export.hpp>
#include <libngui/Picture.hpp>


namespace ngui {


/*!	How a BPictureButton keeps its value (Haiku's B_ONE_STATE_BUTTON and
	B_TWO_STATE_BUTTON). */
enum class BPictureButtonBehavior : std::uint8_t {
	OneState,	/*!< B_ONE_STATE_BUTTON: on while pressed, as a push button. */
	TwoState	/*!< B_TWO_STATE_BUTTON: each click toggles it, as a switch. */
};


/*!	A button that shows pictures instead of a label (Haiku's
	BPictureButton): one when it is off and one when it is on, and two of
	their own while it is disabled. A one-state button is on while it is
	pressed and sends its message when it is released over it; a two-state
	button toggles with each click. Enter and space do the same with the
	focus, which shows as a frame in the keyboard navigation color.

	Differences to Haiku: the pictures are BPicture values (made from a
	recording or a bitmap, see BPicture), copied as in Haiku; a picture
	that is not set draws nothing (Haiku stopped in the debugger without
	the disabled ones). The button does not pause (snooze()) when it is
	pressed by key or released. While a press is followed, leaving the
	button shows the value from before the press and coming back the new
	one, for both behaviors (Haiku set a two-state button on when the mouse
	came back, whatever the press had made of it, and kept a press that
	ended outside it); a disabled button ignores keys. GetPreferredSize()
	gives the size of the larger enabled picture (Haiku: the control's
	size); a constructor for layouts. No archiving.
*/
class NGUI_EXPORT BPictureButton : public BControl {
public:
								BPictureButton(gfx::Rect frame, std::string_view name,
									const BPicture& off, const BPicture& on,
									std::unique_ptr<BMessage> message,
									BPictureButtonBehavior behavior
										= BPictureButtonBehavior::OneState,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A button at \a frame showing \a off and \a on while
										enabled. */
								BPictureButton(std::string_view name, const BPicture& off,
									const BPicture& on, std::unique_ptr<BMessage> message,
									BPictureButtonBehavior behavior
										= BPictureButtonBehavior::OneState,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< NewGUI: a button for a layout. */
								~BPictureButton() override;

			void				Draw(DrawContext& context) override;
									/*!< The picture of its state, and the focus frame. */
			void				KeyDown(std::string_view bytes) override;
									/*!< Enter and space press it (a one-state button goes
										on and off) and invoke. */
			void				MouseDown(gfx::Point where) override;
									/*!< Presses it: on, or toggled for a two-state button. */
			void				MouseUp(gfx::Point where) override;
									/*!< Over it: a one-state button off again, then it
										invokes. */
			void				MouseMoved(gfx::Point where, BMouseTransit transit,
									const BMessage* dragMessage) override;
									/*!< While pressed: the value from before the press
										outside it, the new one over it. */
			void				GetPreferredSize(float* width, float* height) override;
									/*!< NewGUI: the size of the larger enabled picture. */

	virtual	void				SetEnabledOn(const BPicture& picture);
									/*!< What it shows when on and enabled. */
	virtual	void				SetEnabledOff(const BPicture& picture);
									/*!< What it shows when off and enabled. */
	virtual	void				SetDisabledOn(const BPicture& picture);
									/*!< What it shows when on and disabled. */
	virtual	void				SetDisabledOff(const BPicture& picture);
									/*!< What it shows when off and disabled. */
			const BPicture*		EnabledOn() const;
									/*!< The picture when on and enabled, nullptr if not
										set. */
			const BPicture*		EnabledOff() const;
									/*!< The picture when off and enabled, nullptr if not
										set. */
			const BPicture*		DisabledOn() const;
									/*!< The picture when on and disabled, nullptr if not
										set. */
			const BPicture*		DisabledOff() const;
									/*!< The picture when off and disabled, nullptr if not
										set. */

	virtual	void				SetBehavior(BPictureButtonBehavior behavior);
									/*!< One-state or two-state. */
			BPictureButtonBehavior Behavior() const;
									/*!< One-state or two-state. */

	// Accessibility
			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Role Button; a two-state button ToggleButton,
										Checked while on. */

private:
			const BPicture*		_PictureNow() const;

			std::optional<BPicture> fEnabledOff;
			std::optional<BPicture> fEnabledOn;
			std::optional<BPicture> fDisabledOff;
			std::optional<BPicture> fDisabledOn;
			BPictureButtonBehavior fBehavior;
			int32				fValueBefore = kControlOff;
									// while pressed: the value before the press
			int32				fValuePressed = kControlOn;
									// while pressed: the value the press gives
};


} // namespace ngui
