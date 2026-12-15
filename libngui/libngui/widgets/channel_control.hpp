/*
 * Copyright 2008, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ChannelControl: a control with several channels of values.

#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/widgets/control.hpp>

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
/// SetChannelCount() copied too few bytes, get_limits() wrote one value per
/// channel into its two pointers: NewGUI's gives channel 0's); errors as
/// std::expected (out_of_range for a channel, invalid_argument for a minimum
/// above its maximum); labels as std::string_view, empty for none. The
/// scripting properties Haiku lists ("ChannelCount", "current_channel",
/// "MaxLimitLabel", "MinLimitLabel") are answered; Haiku only listed them. No
/// archiving and no InvokeNotifyChannel() (no notices to watchers).
class LIBNGUI_EXPORT ChannelControl : public Control {
 public:
  /// A control at \a frame with \a channel_count channels that sends \a model.
  ChannelControl(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<Message> model, std::int32_t channel_count = 1,
                 ResizingMode resizing_mode = follow_left_top,
                 ViewFlags flags = ViewFlag::will_draw);
  /// A control for a layout.
  ChannelControl(std::string_view name, std::string_view label,
                 std::unique_ptr<Message> model, std::int32_t channel_count = 1,
                 ViewFlags flags = ViewFlag::will_draw);

  void draw(look::DrawContext& context) override = 0;
  void mouse_down(gfx::Point where) override = 0;
  void key_down(std::string_view bytes) override = 0;
  void get_preferred_size(float* width, float* height) override = 0;

  /// Scripting of its properties; otherwise as Control's.
  void message_received(Message* message) override;
  /// Itself for its properties.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-channel-control" and Control's.
  std::expected<void, Error> get_supported_suites(Message* data) override;

  /// What it sends while a value is being changed; nullptr for nothing.
  virtual void set_modification_message(std::unique_ptr<Message> message);
  /// The modification message, or nullptr.
  [[nodiscard]] Message* modification_message() const;

  /// As Control's, with "be:current_channel".
  std::expected<void, Error> invoke(const Message* message = nullptr) override;
  /// As invoke(), with the values of the channels from \a from_channel (all to
  /// the end for -1) as "be:channel_value" and "be:channel_changed" (from \a
  /// mask, true without one).
  virtual std::expected<void, Error> invoke_channel(
      const Message* message = nullptr, std::int32_t from_channel = 0,
      std::int32_t channel_count = -1, std::span<const bool> mask = {});

  /// The current channel's value, within its limits.
  void set_value(std::int32_t value) override;

  /// Which channel the control's value is; out_of_range if there is none.
  virtual std::expected<void, Error> set_current_channel(std::int32_t channel);
  /// The current channel.
  [[nodiscard]] std::int32_t current_channel() const;
  /// How many channels it has.
  [[nodiscard]] virtual std::int32_t count_channels() const;
  /// How many it can have.
  [[nodiscard]] virtual std::int32_t max_channel_count() const = 0;
  /// Fewer or more channels (new ones at 0 from 0 to 100); out_of_range below 0
  /// or from max_channel_count().
  virtual std::expected<void, Error> set_channel_count(std::int32_t count);

  /// The value of \a channel, -1 if there is none.
  [[nodiscard]] std::int32_t value_for(std::int32_t channel) const;
  /// The values from \a from_channel into \a values; how many.
  [[nodiscard]] virtual std::int32_t get_value(std::span<std::int32_t> values,
                                               std::int32_t from_channel) const;
  /// Sets \a channel's value; a value outside its limits is left out (Haiku's
  /// StuffValues()).
  std::expected<void, Error> set_value_for(std::int32_t channel,
                                           std::int32_t value);
  /// Sets the values from \a from_channel, as set_value_for().
  virtual std::expected<void, Error> set_value(
      std::int32_t from_channel, std::span<const std::int32_t> values);
  /// Every channel to \a value, each within its limits.
  std::expected<void, Error> set_all_value(std::int32_t value);

  /// \a channel's limits; its value moves into them.
  std::expected<void, Error> set_limits_for(std::int32_t channel,
                                            std::int32_t minimum,
                                            std::int32_t maximum);
  /// \a channel's limits.
  std::expected<void, Error> get_limits_for(std::int32_t channel,
                                            std::int32_t* minimum,
                                            std::int32_t* maximum) const;
  /// The limits from \a from_channel.
  virtual std::expected<void, Error> set_limits_for(
      std::int32_t from_channel, std::span<const std::int32_t> minima,
      std::span<const std::int32_t> maxima);
  /// The limits from \a from_channel.
  [[nodiscard]] virtual std::expected<void, Error> get_limits_for(
      std::int32_t from_channel, std::span<std::int32_t> minima,
      std::span<std::int32_t> maxima) const;
  /// Every channel's limits.
  std::expected<void, Error> set_limits(std::int32_t minimum,
                                        std::int32_t maximum);
  /// Channel 0's limits (NewGUI, see the class).
  std::expected<void, Error> get_limits(std::int32_t* minimum,
                                        std::int32_t* maximum) const;
  /// Whether channels may have limits of their own.
  [[nodiscard]] virtual bool supports_individual_limits() const = 0;

  /// The labels at the ends of all channels.
  virtual void set_limit_labels(std::string_view min_label,
                                std::string_view max_label);
  /// The label at the minimum.
  [[nodiscard]] const std::string& min_limit_label() const;
  /// The label at the maximum.
  [[nodiscard]] const std::string& max_limit_label() const;
  /// Labels of \a channel's own.
  virtual void set_limit_labels_for(std::int32_t channel,
                                    std::string_view min_label,
                                    std::string_view max_label);
  /// Labels of the channels' own.
  virtual void set_limit_labels_for(std::int32_t from_channel,
                                    std::int32_t channel_count,
                                    std::string_view min_label,
                                    std::string_view max_label);
  /// \a channel's own label at the minimum, empty if it has none.
  [[nodiscard]] std::string_view min_limit_label_for(
      std::int32_t channel) const;
  /// \a channel's own label at the maximum, empty if it has none.
  [[nodiscard]] std::string_view max_limit_label_for(
      std::int32_t channel) const;

 protected:
  /// Every channel's minimum.
  [[nodiscard]] std::span<const std::int32_t> min_limit_list() const;
  /// Every channel's maximum.
  [[nodiscard]] std::span<const std::int32_t> max_limit_list() const;
  /// Every channel's value.
  [[nodiscard]] std::span<const std::int32_t> value_list() const;

 private:
  struct LimitLabel {
    std::string min_label;
    std::string max_label;
  };

  std::expected<void, Error> stuff_values(std::int32_t from_channel,
                                          std::span<const std::int32_t> values);
  std::expected<void, Error> script_channel_property(const Message& message,
                                                     bool get, bool count,
                                                     Message& reply);
  std::expected<void, Error> script_limit_label(const Message& message,
                                                bool get, bool max,
                                                Message& reply);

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
