/*
 * Copyright 2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <expected>
#include <memory>
#include <string_view>
#include <vector>

#include <libngui/ChannelControl.hpp>
#include <libngui/Export.hpp>
#include <libngui/InterfaceDefs.hpp>


namespace ngui {


/*!	Sliders for the channels of a BChannelControl side by side (Haiku's
	BChannelSlider), as in a mixer: the label on top, the limit labels at
	the ends, one groove and thumb per channel, all drawn through the look
	(its slider bar and thumb). Up to 32 channels share their limits. A
	drag with the primary button moves all channels to the same value, with
	the secondary button only the one under the mouse; while dragging, the
	value shows as a tooltip and the modification message (if any) is sent,
	at the end the message.

	Differences to Haiku: the mouse maps the position along the groove to
	the value (Haiku's horizontal mapping was off, a TODO there) and a value
	beyond the limits is clamped; the grooves begin at the thumb's half
	size (Haiku moved them by some odd pixels); no knob bitmaps and no
	ThumbFor() (Haiku drew through the look too and used them only for
	their size: 12 × 15 pixels, 15 × 12 lying; DrawThumb() and
	ThumbFrameFor() are the hooks here); no backing bitmap; Space and Enter do not set
	the current channel to 0 or 1 (BControl::KeyDown()). Sizes are pixel
	counts, one more than Haiku's. No archiving.
*/
class NGUI_EXPORT BChannelSlider : public BChannelControl {
public:
								BChannelSlider(gfx::Rect area, std::string_view name,
									std::string_view label, std::unique_ptr<BMessage> message,
									int32 channels = 1,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< Sliders at \a area, vertical if it is higher than
										wide. */
								BChannelSlider(gfx::Rect area, std::string_view name,
									std::string_view label, std::unique_ptr<BMessage> message,
									BOrientation orientation, int32 channels = 1,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< Sliders at \a area in \a orientation. */
								BChannelSlider(std::string_view name, std::string_view label,
									std::unique_ptr<BMessage> message,
									BOrientation orientation, int32 channels = 1,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< Sliders for a layout. */
								~BChannelSlider() override;

			void				AttachedToWindow() override;
									/*!< Takes its parent's colors. */
			void				MessageReceived(BMessage* message) override;
									/*!< Scripting of "Orientation"; otherwise as
										BChannelControl's. */
			void				Draw(DrawContext& context) override;
									/*!< Labels and channels. */
			void				MouseDown(gfx::Point where) override;
									/*!< Starts dragging the channel under it. */
			void				MouseUp(gfx::Point where) override;
									/*!< Ends the drag and invokes. */
			void				MouseMoved(gfx::Point where, BMouseTransit transit,
									const BMessage* dragMessage) override;
									/*!< Follows the drag. */
			void				KeyDown(std::string_view bytes) override;
									/*!< As BView's (see the class). */
			void				FrameResized(float width, float height) override;
			void				MakeFocus(bool focusState = true) override;
			void				GetPreferredSize(float* width, float* height) override;
									/*!< Room for the labels and 11 pixels a channel; a
										vertical one 147 high plus three lines of text. */
			BHandler*			ResolveSpecifier(BMessage* message, std::int32_t index,
									const BMessage& specifier, std::uint32_t form,
									std::string_view property) override;
									/*!< Itself for "Orientation". */
			std::expected<void, Error> GetSupportedSuites(BMessage* data) override;
									/*!< "suite/vnd.Be-channel-slider" and the channel
										control's. */

	virtual	BOrientation		Orientation() const;
									/*!< Horizontal or vertical. */
			void				SetOrientation(BOrientation orientation);
									/*!< Lays the sliders out anew. */
			int32				MaxChannelCount() const override;
									/*!< 32. */
			bool				SupportsIndividualLimits() const override;
									/*!< false. */

	virtual	void				DrawChannel(DrawContext& context, int32 channel,
									gfx::Rect area, bool pressed);
									/*!< \a channel's groove and thumb in \a area (its
										thumb frame at the start of the groove). */
	virtual	void				DrawGroove(DrawContext& context, int32 channel,
									gfx::Point leftTop, gfx::Point rightBottom);
									/*!< The look's slider bar along the line. */
	virtual	void				DrawThumb(DrawContext& context, int32 channel,
									gfx::Point where, bool pressed);
									/*!< The look's slider thumb centered at \a where. */
	virtual	gfx::Rect			ThumbFrameFor(int32 channel);
									/*!< Where \a channel's thumb is at the start of its
										groove (left, or top), in the view. */
	virtual	float				ThumbDeltaFor(int32 channel);
									/*!< How far \a channel's thumb is from there (a
										vertical one's maximum is at the top). */
	virtual	float				ThumbRangeFor(int32 channel);
									/*!< How far a thumb can move. */
	virtual	void				UpdateToolTip(int32 currentValue);
									/*!< Sets the tooltip to \a currentValue. */

	// Accessibility
			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Role Group, its label as name. */
			void				GetAccessibleItems(std::vector<AccessibleItem>* items)
									const override;
									/*!< A Slider per channel ("Channel 1" …), its value,
										limits and step 1; Increment, Decrement and
										SetValue ("number") while enabled. */
			std::expected<void, Error> PerformAccessibleItemAction(int32 index,
									AccessibleAction action, const BMessage& data) override;
									/*!< Steps or sets that channel and invokes as a drag
										of it would. */

private:
			void				_InitData();
			void				_FinishChange(bool update = false);
			void				_UpdateFontDimens();
			gfx::Rect			_ChannelArea() const;
			gfx::Size			_ThumbSize() const;
			int32				_ValueAt(int32 channel, gfx::Point where);
			void				_MouseMovedCommon(gfx::Point where);

			float				fBaseLine = 0;
			float				fLineFeed = 0;
			bool				fIsVertical = false;
			int32				fDragChannel = -1;	// Haiku: fCurrentChannel
			bool				fAllChannels = false;
			bool				fChanging = false;
};


} // namespace ngui
