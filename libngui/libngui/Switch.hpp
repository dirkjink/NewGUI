/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <memory>
#include <string_view>

#include <libngui/Control.hpp>
#include <libngui/Export.hpp>


namespace ngui {


/*!	A switch that is on or off, with a label beside it (NewGUI; Haiku has
	none). A click, Enter or space switches it and invokes its message, as
	BCheckBox does; its value is kControlOn or kControlOff. The look draws it
	(ControlLook::DrawSwitch(), specification 18.14) at the look's size
	(ControlLook::SwitchSize()), the label after it.
*/
class NGUI_EXPORT BSwitch : public BControl {
public:
								BSwitch(gfx::Rect frame, std::string_view name,
									std::string_view label,
									std::unique_ptr<BMessage> message,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A switch at \a frame. */
								BSwitch(std::string_view name, std::string_view label,
									std::unique_ptr<BMessage> message,
									BViewFlags flags = BViewFlag::WillDraw
										| BViewFlag::Navigable);
									/*!< A switch for a layout. */
								~BSwitch() override;
									/*!< Destroys the switch. */

			void				Draw(DrawContext& context) override;
									/*!< The switch and the label by the look. */
			void				KeyDown(std::string_view bytes) override;
									/*!< Enter and space switch it. */
			void				MouseDown(gfx::Point where) override;
									/*!< Marks it pressed and follows the mouse. */
			void				MouseUp(gfx::Point where) override;
									/*!< Switches it if released inside. */
			void				MouseMoved(gfx::Point where, BMouseTransit transit,
									const BMessage* dragMessage) override;
									/*!< Pressed while the mouse is inside. */
			void				AttachedToWindow() override;
									/*!< Measures it anew with the window's look. */

			void				GetPreferredSize(float* width, float* height) override;
									/*!< The switch, the label spacing and the label. */
			gfx::Size			MinSize() override;
									/*!< The preferred size unless set explicitly. */
			gfx::Size			MaxSize() override;
									/*!< The preferred size unless set explicitly. */
			gfx::Size			PreferredSize() override;
									/*!< The switch, the label spacing and the label. */
			BAlignment			LayoutAlignment() override;
									/*!< Left, vertically centered. */
			void				SetValue(int32 value) override;
									/*!< kControlOff, or on for any other value. */

	// Accessibility

			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Role Switch, Checked when on. */

protected:
			void				LayoutInvalidated(bool descendants = false) override;
									/*!< Drops the cached preferred size. */

private:
			gfx::Rect			_SwitchFrame() const;
			gfx::Size			_ValidatePreferredSize();
			void				_Toggle();

			gfx::Size			fPreferredSize = kUnsetSize;
			bool				fPressed = false;
};


} // namespace ngui
