/*
 * Copyright 2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/Control.hpp>
#include <libngui/Error.hpp>
#include <libngui/Export.hpp>


namespace ngui {


/*!	A control with several channels of independent int32 values, each with
	its minimum and maximum (Haiku's BChannelControl), for instance the
	volume of each speaker. The control's value is the current channel's.
	Each channel starts at 0 between 0 and 100. Subclasses draw it and say
	how many channels they can have (BChannelSlider).

	Invoke() adds "be:current_channel" to the message; InvokeChannel() also
	each channel's value as "be:channel_value" and whether it changed as
	"be:channel_changed".

	Differences to Haiku: the values are kept in vectors (Haiku's
	SetChannelCount() copied too few bytes, GetLimits() wrote one value per
	channel into its two pointers: NewGUI's gives channel 0's); errors as
	std::expected (OutOfRange for a channel, InvalidArgument for a minimum
	above its maximum); labels as std::string_view, empty for none. The
	scripting properties Haiku lists ("ChannelCount", "CurrentChannel",
	"MaxLimitLabel", "MinLimitLabel") are answered; Haiku only listed them.
	No archiving and no InvokeNotifyChannel() (no notices to watchers).
*/
class NGUI_EXPORT BChannelControl : public BControl {
public:
								BChannelControl(gfx::Rect frame, std::string_view name,
									std::string_view label, std::unique_ptr<BMessage> model,
									int32 channelCount = 1,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< A control at \a frame with \a channelCount
										channels that sends \a model. */
								BChannelControl(std::string_view name, std::string_view label,
									std::unique_ptr<BMessage> model, int32 channelCount = 1,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< A control for a layout. */
								~BChannelControl() override;

			void				Draw(DrawContext& context) override = 0;
			void				MouseDown(gfx::Point where) override = 0;
			void				KeyDown(std::string_view bytes) override = 0;
			void				GetPreferredSize(float* width, float* height) override = 0;

			void				MessageReceived(BMessage* message) override;
									/*!< Scripting of its properties; otherwise as
										BControl's. */
			BHandler*			ResolveSpecifier(BMessage* message, std::int32_t index,
									const BMessage& specifier, std::uint32_t form,
									std::string_view property) override;
									/*!< Itself for its properties. */
			std::expected<void, Error> GetSupportedSuites(BMessage* data) override;
									/*!< "suite/vnd.Be-channel-control" and BControl's. */

	virtual	void				SetModificationMessage(std::unique_ptr<BMessage> message);
									/*!< What it sends while a value is being changed;
										nullptr for nothing. */
			BMessage*			ModificationMessage() const;
									/*!< The modification message, or nullptr. */

			std::expected<void, Error> Invoke(const BMessage* message = nullptr) override;
									/*!< As BControl's, with "be:current_channel". */
	virtual	std::expected<void, Error> InvokeChannel(const BMessage* message = nullptr,
									int32 fromChannel = 0, int32 channelCount = -1,
									std::span<const bool> mask = {});
									/*!< As Invoke(), with the values of the channels from
										\a fromChannel (all to the end for -1) as
										"be:channel_value" and "be:channel_changed" (from
										\a mask, true without one). */

			void				SetValue(int32 value) override;
									/*!< The current channel's value, within its limits. */

	virtual	std::expected<void, Error> SetCurrentChannel(int32 channel);
									/*!< Which channel the control's value is;
										OutOfRange if there is none. */
			int32				CurrentChannel() const;
									/*!< The current channel. */
	virtual	int32				CountChannels() const;
									/*!< How many channels it has. */
	virtual	int32				MaxChannelCount() const = 0;
									/*!< How many it can have. */
	virtual	std::expected<void, Error> SetChannelCount(int32 count);
									/*!< Fewer or more channels (new ones at 0 from 0 to
										100); OutOfRange below 0 or from
										MaxChannelCount(). */

			int32				ValueFor(int32 channel) const;
									/*!< The value of \a channel, -1 if there is none. */
	virtual	int32				GetValue(std::span<int32> values, int32 fromChannel) const;
									/*!< The values from \a fromChannel into \a values;
										how many. */
			std::expected<void, Error> SetValueFor(int32 channel, int32 value);
									/*!< Sets \a channel's value; a value outside its
										limits is left out (Haiku's StuffValues()). */
	virtual	std::expected<void, Error> SetValue(int32 fromChannel,
									std::span<const int32> values);
									/*!< Sets the values from \a fromChannel, as
										SetValueFor(). */
			std::expected<void, Error> SetAllValue(int32 value);
									/*!< Every channel to \a value, each within its
										limits. */

			std::expected<void, Error> SetLimitsFor(int32 channel, int32 minimum,
									int32 maximum);
									/*!< \a channel's limits; its value moves into them. */
			std::expected<void, Error> GetLimitsFor(int32 channel, int32* minimum,
									int32* maximum) const;
									/*!< \a channel's limits. */
	virtual	std::expected<void, Error> SetLimitsFor(int32 fromChannel,
									std::span<const int32> minima,
									std::span<const int32> maxima);
									/*!< The limits from \a fromChannel. */
	virtual	std::expected<void, Error> GetLimitsFor(int32 fromChannel, std::span<int32> minima,
									std::span<int32> maxima) const;
									/*!< The limits from \a fromChannel. */
			std::expected<void, Error> SetLimits(int32 minimum, int32 maximum);
									/*!< Every channel's limits. */
			std::expected<void, Error> GetLimits(int32* minimum, int32* maximum) const;
									/*!< Channel 0's limits (NewGUI, see the class). */
	virtual	bool				SupportsIndividualLimits() const = 0;
									/*!< Whether channels may have limits of their own. */

	virtual	void				SetLimitLabels(std::string_view minLabel,
									std::string_view maxLabel);
									/*!< The labels at the ends of all channels. */
			const std::string&	MinLimitLabel() const;
									/*!< The label at the minimum. */
			const std::string&	MaxLimitLabel() const;
									/*!< The label at the maximum. */
	virtual	void				SetLimitLabelsFor(int32 channel, std::string_view minLabel,
									std::string_view maxLabel);
									/*!< Labels of \a channel's own. */
	virtual	void				SetLimitLabelsFor(int32 fromChannel, int32 channelCount,
									std::string_view minLabel, std::string_view maxLabel);
									/*!< Labels of the channels' own. */
			std::string_view	MinLimitLabelFor(int32 channel) const;
									/*!< \a channel's own label at the minimum, empty if it
										has none. */
			std::string_view	MaxLimitLabelFor(int32 channel) const;
									/*!< \a channel's own label at the maximum, empty if it
										has none. */

protected:
			std::span<const int32> MinLimitList() const;
									/*!< Every channel's minimum. */
			std::span<const int32> MaxLimitList() const;
									/*!< Every channel's maximum. */
			std::span<const int32> ValueList() const;
									/*!< Every channel's value. */

private:
	struct LimitLabel {
		std::string		minLabel;
		std::string		maxLabel;
	};

			std::expected<void, Error> _StuffValues(int32 fromChannel,
									std::span<const int32> values);

			int32				fCurrentChannel = 0;
			std::vector<int32>	fChannelMin;
			std::vector<int32>	fChannelMax;
			std::vector<int32>	fChannelValues;
			std::string			fMinLabel;
			std::string			fMaxLabel;
			std::map<int32, LimitLabel> fMultiLabels;
			std::unique_ptr<BMessage> fModificationMsg;
};


} // namespace ngui
