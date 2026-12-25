// SPDX-FileCopyrightText: 2008 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ChannelControl: a control with several channels of values.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/range.hpp>

#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::widgets {

/// A control with several channels of independent int32 values, each with its
/// minimum and maximum (Haiku's BChannelControl), for instance the volume of
/// each speaker. The control's value is the current channel's. Each channel
/// starts at 0 between 0 and 100. Subclasses draw it and say how many channels
/// they can have (ChannelSlider).
///
/// invoke() adds "be:current_channel" to the message; invoke_channel() also
/// each channel's value as "be:channel_value" and whether it changed as
/// "be:channel_changed".
///
/// Differences to Haiku: the values are kept in vectors (Haiku's
/// SetChannelCount() copied too few bytes, GetLimits() wrote one value per
/// channel into its two pointers: NewGUI's gives channel 0's); errors as
/// std::expected (out_of_range for a channel, invalid_argument for a minimum
/// above its maximum); labels as std::string_view, empty for none. The
/// scripting properties Haiku lists ("ChannelCount", "CurrentChannel",
/// "MaxLimitLabel", "MinLimitLabel") are answered; Haiku only listed them. No
/// archiving and no InvokeNotifyChannel() (no notices to watchers). The
/// constructors make it navigable by default, as Slider (API consistency
/// analysis 2026-12-16T15-02-14, finding 82).
class LIBNGUI_EXPORT ChannelControl : public Control {
 public:
  /// A control at \a frame with \a channel_count channels that sends \a
  /// message.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label Its label, UTF-8; empty for none.
  /// \param message The message invoke() sends, taken over; nullptr for none.
  /// \param channel_count How many channels it has; a negative count gives
  /// none.
  /// \param resizing_mode How it follows its parent's size.
  /// \param flags What it asks of its window.
  ChannelControl(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message,
                 std::int32_t channel_count = 1,
                 ResizingMode resizing_mode = follow_left_top,
                 ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);
  /// A control for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param label Its label, UTF-8; empty for none.
  /// \param message The message invoke() sends, taken over; nullptr for none.
  /// \param channel_count How many channels it has; a negative count gives
  /// none.
  /// \param flags What it asks of its window.
  ChannelControl(std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message,
                 std::int32_t channel_count = 1,
                 ViewFlags flags = ViewFlag::will_draw | ViewFlag::navigable);

  void draw(look::DrawContext& context) override = 0;
  void mouse_down(gfx::Point where) override = 0;
  void key_down(std::string_view bytes) override = 0;
  void get_preferred_size(float* width, float* height) override = 0;

  /// Scripting of its properties; otherwise as Control's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Itself for its properties.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier or index_specifier.
  /// \param property The property it names.
  /// \return This control for its own properties, otherwise Control's answer.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-channel-control" and Control's.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

  /// What it sends while a value is being changed; nullptr for nothing.
  /// \param message The message, taken over; nullptr for none.
  virtual void set_modification_message(std::unique_ptr<Message> message);
  /// The modification message, or nullptr.
  /// \return The message, owned by the control; nullptr if none is set.
  [[nodiscard]] Message* modification_message();
  /// As above, for a control that is only read (ADR-162).
  /// \return The message, owned by the control; nullptr if none is set.
  [[nodiscard]] const Message* modification_message() const;

  /// As Control's, with "be:current_channel".
  /// \param message The message to send a copy of, which stays the caller's;
  /// nullptr for message().
  /// \return Nothing on success; otherwise the error of Control::invoke().
  [[nodiscard]] std::expected<void, Error> invoke(
      const Message* message = nullptr) override;
  /// As invoke(), with the values of the channels from \a from_channel (all to
  /// the end for -1) as "be:channel_value" and "be:channel_changed" (from
  /// \a mask, true without one).
  /// \param message The message to send a copy of, which stays the caller's;
  /// nullptr for message().
  /// \param from_channel The first channel whose value is added.
  /// \param channel_count How many channels; -1, or more than there are, for
  /// all
  /// to the end.
  /// \param mask Per channel from \a from_channel, whether it changed; empty
  /// for
  /// all changed, missing entries count as unchanged.
  /// \return Nothing on success; ErrorCode::out_of_range for a \a from_channel
  /// beyond the channels, otherwise the error of Control::invoke().
  [[nodiscard]] virtual std::expected<void, Error> invoke_channel(
      const Message* message = nullptr, std::int32_t from_channel = 0,
      std::int32_t channel_count = -1, std::span<const bool> mask = {});

  /// The current channel's value, within its limits.
  /// \param value The new value; clamped to the current channel's limits.
  void set_value(std::int32_t value) override;

  /// Which channel the control's value is; out_of_range if there is none.
  /// \param channel The channel's index, from 0.
  /// \return Nothing on success; ErrorCode::out_of_range if there is no such
  /// channel.
  [[nodiscard]] virtual std::expected<void, Error> set_current_channel(
      std::int32_t channel);
  /// The current channel.
  /// \return The current channel's index, from 0.
  [[nodiscard]] std::int32_t current_channel() const;
  /// How many channels it has.
  /// \return The number of channels.
  [[nodiscard]] virtual std::int32_t count_channels() const;
  /// How many it can have.
  /// \return The limit; set_channel_count() accepts up to this many channels.
  [[nodiscard]] virtual std::int32_t max_channel_count() const = 0;
  /// Fewer or more channels (new ones at 0 from 0 to 100); out_of_range below 0
  /// or above max_channel_count(). NewGUI: max_channel_count() itself is
  /// accepted (Haiku refused it).
  /// \param count The new number of channels.
  /// \return Nothing on success; ErrorCode::out_of_range for a negative count
  /// or one above max_channel_count().
  [[nodiscard]] virtual std::expected<void, Error> set_channel_count(
      std::int32_t count);

  /// The value of \a channel, if there is one.
  /// \param channel The channel's index, from 0.
  /// \return The value; std::nullopt if there is no such channel (NewGUI:
  /// Haiku's ValueFor() gives -1, which negative limits make a value; ADR-139).
  [[nodiscard]] std::optional<std::int32_t> value_for(
      std::int32_t channel) const;
  /// The values from \a from_channel into \a values; how many.
  /// \param values Receives the values, one per channel; its size is the most
  /// that are read.
  /// \param from_channel The first channel's index, from 0.
  /// \return How many values were written; 0 if \a from_channel is out of
  /// range.
  [[nodiscard]] virtual std::int32_t get_value(std::span<std::int32_t> values,
                                               std::int32_t from_channel) const;
  /// Sets \a channel's value, clamped to its limits as set_value(std::int32_t)
  /// and set_all_value() do (NewGUI: Haiku's StuffValues() left a value
  /// outside them out; ADR-138).
  /// \param channel The channel's index, from 0.
  /// \param value The new value; clamped to the channel's limits.
  /// \return Nothing on success; ErrorCode::out_of_range if there is no such
  /// channel.
  [[nodiscard]] std::expected<void, Error> set_value_for(std::int32_t channel,
                                                         std::int32_t value);
  /// Sets the values from \a from_channel, as set_value_for().
  /// \param from_channel The first channel's index, from 0.
  /// \param values The new values, one per channel; each is clamped to its
  /// channel's limits.
  /// \return Nothing on success; ErrorCode::out_of_range if the channels do not
  /// all exist.
  [[nodiscard]] virtual std::expected<void, Error> set_value(
      std::int32_t from_channel, std::span<const std::int32_t> values);
  /// Every channel to \a value, each within its limits.
  /// \param value The new value; clamped to each channel's limits.
  /// \return Always nothing (success).
  [[nodiscard]] std::expected<void, Error> set_all_value(std::int32_t value);

  /// \a channel's range; its value moves into it.
  /// \param channel The channel's index, from 0.
  /// \param minimum The new minimum.
  /// \param maximum The new maximum; not below \a minimum.
  /// \return Nothing on success; ErrorCode::out_of_range if there is no such
  /// channel, ErrorCode::invalid_argument for a minimum above the maximum.
  [[nodiscard]] std::expected<void, Error> set_range_for(std::int32_t channel,
                                                         std::int32_t minimum,
                                                         std::int32_t maximum);
  /// \a channel's range (NewGUI, ADR-141: Haiku's GetLimitsFor() writes two
  /// out-parameters).
  /// \param channel The channel's index, from 0.
  /// \return The channel's minimum and maximum; ErrorCode::out_of_range if
  /// there is no such channel.
  [[nodiscard]] std::expected<Range<std::int32_t>, Error> range_for(
      std::int32_t channel) const;
  /// The ranges from \a from_channel.
  /// \param from_channel The first channel's index, from 0.
  /// \param minima The new minima, one per channel.
  /// \param maxima The new maxima, one per channel; the shorter span decides
  /// how many channels change, those beyond the last channel are left out.
  /// \return Nothing on success; ErrorCode::out_of_range if \a from_channel
  /// does not exist, ErrorCode::invalid_argument for a minimum above its
  /// maximum (then no channel changes).
  [[nodiscard]] virtual std::expected<void, Error> set_range_for(
      std::int32_t from_channel, std::span<const std::int32_t> minima,
      std::span<const std::int32_t> maxima);
  /// The ranges from \a from_channel (NewGUI: get_limits_for() before).
  /// \param from_channel The first channel's index, from 0.
  /// \param minima Receives the minima, one per channel.
  /// \param maxima Receives the maxima, one per channel; the shorter span
  /// decides how many are written.
  /// \return Nothing on success; ErrorCode::out_of_range if \a from_channel
  /// does not exist.
  [[nodiscard]] virtual std::expected<void, Error> range_for(
      std::int32_t from_channel, std::span<std::int32_t> minima,
      std::span<std::int32_t> maxima) const;
  /// Every channel's range.
  /// \param minimum The new minimum of every channel.
  /// \param maximum The new maximum of every channel; not below \a minimum.
  /// \return Nothing on success; ErrorCode::invalid_argument for a minimum
  /// above the maximum.
  [[nodiscard]] std::expected<void, Error> set_range(std::int32_t minimum,
                                                     std::int32_t maximum);
  /// Channel 0's range (NewGUI, see the class; get_limits() before).
  /// \return Channel 0's minimum and maximum; ErrorCode::out_of_range if
  /// there are no channels.
  [[nodiscard]] std::expected<Range<std::int32_t>, Error> range() const;
  /// Whether channels may have ranges of their own (NewGUI:
  /// supports_individual_limits() before).
  /// \return true if each channel may have its own range.
  [[nodiscard]] virtual bool supports_individual_ranges() const = 0;

  /// The labels at the ends of all channels.
  /// \param min_label The label at the minimum, UTF-8; empty for none.
  /// \param max_label The label at the maximum, UTF-8; empty for none.
  virtual void set_limit_labels(std::string_view min_label,
                                std::string_view max_label);
  /// The label at the minimum.
  /// \return The label, UTF-8; empty if none.
  [[nodiscard]] const std::string& min_limit_label() const;
  /// The label at the maximum.
  /// \return The label, UTF-8; empty if none.
  [[nodiscard]] const std::string& max_limit_label() const;
  /// Labels of \a channel's own; also for a channel that is added later.
  /// \param channel The channel's index, from 0 and below
  /// max_channel_count(); any other index is refused, the call does nothing.
  /// \param min_label Its label at the minimum, UTF-8; empty for none.
  /// \param max_label Its label at the maximum, UTF-8; empty for none.
  virtual void set_limit_labels_for(std::int32_t channel,
                                    std::string_view min_label,
                                    std::string_view max_label);
  /// Labels of the channels' own. Only the channels of the range that the
  /// control can have (0 to max_channel_count() - 1) get them.
  /// \param from_channel The first channel's index, from 0.
  /// \param channel_count How many channels get the labels.
  /// \param min_label Their label at the minimum, UTF-8; empty for none.
  /// \param max_label Their label at the maximum, UTF-8; empty for none.
  virtual void set_limit_labels_for(std::int32_t from_channel,
                                    std::int32_t channel_count,
                                    std::string_view min_label,
                                    std::string_view max_label);
  /// \a channel's own label at the minimum, empty if it has none.
  /// \param channel The channel's index, from 0.
  /// \return The label, UTF-8; valid until the labels change.
  [[nodiscard]] std::string_view min_limit_label_for(
      std::int32_t channel) const;
  /// \a channel's own label at the maximum, empty if it has none.
  /// \param channel The channel's index, from 0.
  /// \return The label, UTF-8; valid until the labels change.
  [[nodiscard]] std::string_view max_limit_label_for(
      std::int32_t channel) const;

 protected:
  /// Every channel's minimum.
  /// \return One minimum per channel; valid until the channels change.
  [[nodiscard]] std::span<const std::int32_t> min_limit_list() const;
  /// Every channel's maximum.
  /// \return One maximum per channel; valid until the channels change.
  [[nodiscard]] std::span<const std::int32_t> max_limit_list() const;
  /// Every channel's value.
  /// \return One value per channel; valid until the channels change.
  [[nodiscard]] std::span<const std::int32_t> value_list() const;

 private:
  struct LimitLabel {
    std::string min_label;
    std::string max_label;
  };

  // After new limits: value() from the current channel, drawn anew.
  void limits_changed();
  [[nodiscard]] std::expected<void, Error> stuff_values(
      std::int32_t from_channel, std::span<const std::int32_t> values);
  [[nodiscard]] std::expected<void, Error> script_channel_property(
      const Message& message, bool get, bool count, Message& reply);
  [[nodiscard]] std::expected<void, Error> script_limit_label(
      const Message& message, bool get, bool max, Message& reply);

  std::int32_t current_channel_ = 0;
  std::vector<std::int32_t> channel_min_;
  std::vector<std::int32_t> channel_max_;
  std::vector<std::int32_t> channel_values_;
  std::string min_label_;
  std::string max_label_;
  std::map<std::int32_t, LimitLabel> multi_labels_;
  std::unique_ptr<Message> modification_msg_;
};

}  // namespace ngui::widgets
