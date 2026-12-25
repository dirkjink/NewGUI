// SPDX-FileCopyrightText: 2005-2015 Haiku Inc. All Rights Reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stefano Ceccherini <stefano.ceccherini@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/ChannelControl.cpp (commit
// b1d497bb69), without archiving. NewGUI: vectors instead of arrays;
// errors as std::expected; the listed scripting properties answered.

#include <libngui/widgets/channel_control.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/message.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/range.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// Ported from Haiku's sPropertyInfo.
const std::vector<PropertyInfoEntry> channel_properties = {
    {.name = "ChannelCount",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "How many channels it has.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "CurrentChannel",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The channel its value is.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "MaxLimitLabel",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The label at the maximum.",
     .extra_data = 0,
     .types = {TypeCode::string}},
    {.name = "MinLimitLabel",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The label at the minimum.",
     .extra_data = 0,
     .types = {TypeCode::string}},
};

}  // namespace

ChannelControl::ChannelControl(gfx::Rect frame, std::string_view name,
                               std::string_view label,
                               std::unique_ptr<Message> message,
                               std::int32_t channel_count,
                               ResizingMode resizing_mode, ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags),
      channel_min_(static_cast<std::size_t>(std::max(channel_count, 0)), 0),
      channel_max_(static_cast<std::size_t>(std::max(channel_count, 0)), 100),
      channel_values_(static_cast<std::size_t>(std::max(channel_count, 0)), 0) {
}

ChannelControl::ChannelControl(std::string_view name, std::string_view label,
                               std::unique_ptr<Message> message,
                               std::int32_t channel_count, ViewFlags flags)
    : Control(name, label, std::move(message), flags),
      channel_min_(static_cast<std::size_t>(std::max(channel_count, 0)), 0),
      channel_max_(static_cast<std::size_t>(std::max(channel_count, 0)), 100),
      channel_values_(static_cast<std::size_t>(std::max(channel_count, 0)), 0) {
}

void ChannelControl::message_received(Message* message) {
  if ((message->what == msg_get_property ||
       message->what == msg_set_property) &&
      message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value()) {
      const std::string_view property = specifier->property;
      const bool get = message->what == msg_get_property;
      Message reply(msg_reply);
      std::optional<std::expected<void, Error>> result;
      if (property == "ChannelCount" || property == "CurrentChannel") {
        result = script_channel_property(*message, get,
                                         property == "ChannelCount", reply);
      } else if (property == "MaxLimitLabel" || property == "MinLimitLabel") {
        result = script_limit_label(*message, get, property == "MaxLimitLabel",
                                    reply);
      }
      if (result.has_value()) {
        ngui::details::send_scripting_reply(*message, std::move(reply),
                                            *result);
        return;
      }
    }
  }
  Control::message_received(message);
}

// Scripting: gets or sets the channel count (\a count) or the current
// channel.
std::expected<void, Error> ChannelControl::script_channel_property(
    const Message& message, bool get, bool count, Message& reply) {
  if (get) {
    return reply.add_int32("result",
                           count ? count_channels() : current_channel_);
  }
  if (const auto value = message.find_int32("data")) {
    return count ? set_channel_count(*value) : set_current_channel(*value);
  }
  return failure(ErrorCode::bad_type, "the data is no int32");
}

// Scripting: gets or sets the label at the maximum (\a max) or minimum.
std::expected<void, Error> ChannelControl::script_limit_label(
    const Message& message, bool get, bool max, Message& reply) {
  if (get) {
    return reply.add_string("result", max ? max_label_ : min_label_);
  }
  if (const auto label = message.find_string("data")) {
    set_limit_labels(max ? std::string_view(min_label_) : *label,
                     max ? *label : std::string_view(max_label_));
    return {};
  }
  return failure(ErrorCode::bad_type, "the data is no string");
}

Handler* ChannelControl::resolve_specifier(Message* message, std::int32_t index,
                                           const Message& specifier,
                                           std::uint32_t form,
                                           std::string_view property) {
  if (PropertyInfo(channel_properties)
          .find_match(*message, 0, form, property) >= 0) {
    return this;
  }
  return Control::resolve_specifier(message, index, specifier, form, property);
}

std::expected<void, Error> ChannelControl::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-channel-control");
      !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(channel_properties).to_message());
      !added) {
    return added;
  }
  return Control::get_supported_suites(data);
}

void ChannelControl::set_modification_message(
    std::unique_ptr<Message> message) {
  modification_msg_ = std::move(message);
}

Message* ChannelControl::modification_message() {
  return modification_msg_.get();
}

const Message* ChannelControl::modification_message() const {
  return modification_msg_.get();
}

std::expected<void, Error> ChannelControl::invoke(const Message* message) {
  if (message == nullptr) {
    message = this->message();
  }
  if (message == nullptr) {
    return Control::invoke(nullptr);
  }

  Message invoke_message(*message);
  (void)invoke_message.add_int32("be:current_channel", current_channel_);
  return Control::invoke(&invoke_message);
}

std::expected<void, Error> ChannelControl::invoke_channel(
    const Message* message, std::int32_t from_channel,
    std::int32_t channel_count, std::span<const bool> mask) {
  if (message == nullptr) {
    message = this->message();
  }
  if (message == nullptr) {
    return Control::invoke(nullptr);
  }
  if (from_channel < 0 || from_channel > count_channels()) {
    return failure(ErrorCode::out_of_range, "no such channel");
  }

  Message invoke_message(*message);
  (void)invoke_message.add_int32("be:current_channel", current_channel_);

  // against what is left from the channel on: the sum of channel and count
  // overflows for a huge count
  // (ChannelControlTest.InvokedMessagesCarryTheChannels)
  if (channel_count < 0 || channel_count > count_channels() - from_channel) {
    channel_count = count_channels() - from_channel;
  }

  for (std::int32_t i = 0; i < channel_count; i++) {
    (void)invoke_message.add_int32(
        "be:channel_value",
        // A valid index in int.
        // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
        channel_values_[static_cast<std::size_t>(from_channel + i)]);
    const auto index = static_cast<std::size_t>(i);
    (void)invoke_message.add_bool(
        "be:channel_changed",
        mask.empty() || (index < mask.size() && mask[index]));
  }

  return Control::invoke(&invoke_message);
}

void ChannelControl::set_value(std::int32_t value) {
  if (channel_values_.empty()) {
    return;
  }
  const auto current = static_cast<std::size_t>(current_channel_);
  value = std::clamp(value, channel_min_[current],
                     std::max(channel_min_[current], channel_max_[current]));

  if (value != channel_values_[current]) {
    const std::array<std::int32_t, 1> values = {value};
    (void)stuff_values(current_channel_, values);
    Control::set_value(value);
  }
}

std::expected<void, Error> ChannelControl::set_current_channel(
    std::int32_t channel) {
  if (channel < 0 || channel >= count_channels()) {
    return failure(ErrorCode::out_of_range, "no such channel");
  }

  if (channel != current_channel_) {
    current_channel_ = channel;
    Control::set_value(
        channel_values_[static_cast<std::size_t>(current_channel_)]);
  }

  return {};
}

std::int32_t ChannelControl::current_channel() const {
  return current_channel_;
}

std::int32_t ChannelControl::count_channels() const {
  return static_cast<std::int32_t>(channel_values_.size());
}

std::expected<void, Error> ChannelControl::set_channel_count(
    std::int32_t count) {
  // NewGUI: max_channel_count() itself too (Haiku refused it)
  if (count < 0 || count > max_channel_count()) {
    return failure(ErrorCode::out_of_range, "too many channels");
  }

  const auto size = static_cast<std::size_t>(count);
  channel_min_.resize(size, 0);
  channel_max_.resize(size, 100);
  channel_values_.resize(size, 0);
  if (current_channel_ >= count) {
    current_channel_ = std::max(count - 1, 0);
  }
  // NewGUI: the control's value is the current channel's whenever there is
  // one: also when the channel that was current went, and when channels
  // come after there were none
  // (ChannelControlTest.ChannelsAndLimitsOutOfRangeAreRefused,
  // ChannelControlTest.TheValueFollowsTheChannelsThroughNone); without
  // channels it stays
  if (count > 0) {
    Control::set_value(
        channel_values_[static_cast<std::size_t>(current_channel_)]);
  }

  return {};
}

std::optional<std::int32_t> ChannelControl::value_for(
    std::int32_t channel) const {
  std::int32_t value = 0;
  if (get_value(std::span(&value, 1), channel) <= 0) {
    return std::nullopt;
  }

  return value;
}

std::int32_t ChannelControl::get_value(std::span<std::int32_t> values,
                                       std::int32_t from_channel) const {
  std::int32_t i = 0;
  for (; std::cmp_less(i, values.size()); i++) {
    if (from_channel < 0 || from_channel + i >= count_channels()) {
      break;
    }
    // NOLINTBEGIN(bugprone-misplaced-widening-cast): a valid index in int
    values[static_cast<std::size_t>(i)] =
        channel_values_[static_cast<std::size_t>(from_channel + i)];
    // NOLINTEND(bugprone-misplaced-widening-cast)
  }
  return i;
}

std::expected<void, Error> ChannelControl::set_value_for(std::int32_t channel,
                                                         std::int32_t value) {
  const std::array<std::int32_t, 1> values = {value};
  return set_value(channel, values);
}

std::expected<void, Error> ChannelControl::set_value(
    std::int32_t from_channel, std::span<const std::int32_t> values) {
  return stuff_values(from_channel, values);
}

std::expected<void, Error> ChannelControl::set_all_value(std::int32_t value) {
  for (std::size_t i = 0; i < channel_values_.size(); i++) {
    std::int32_t limited_value = std::max(value, channel_min_[i]);
    limited_value = std::min(limited_value, channel_max_[i]);
    channel_values_[i] = limited_value;
  }

  if (!channel_values_.empty()) {
    Control::set_value(
        channel_values_[static_cast<std::size_t>(current_channel_)]);
  }

  return {};
}

std::expected<void, Error> ChannelControl::set_range_for(std::int32_t channel,
                                                         std::int32_t minimum,
                                                         std::int32_t maximum) {
  const std::array<std::int32_t, 1> minima = {minimum};
  const std::array<std::int32_t, 1> maxima = {maximum};
  return set_range_for(channel, minima, maxima);
}

std::expected<Range<std::int32_t>, Error> ChannelControl::range_for(
    std::int32_t channel) const {
  Range<std::int32_t> limits{.min = 0, .max = 0};
  if (auto got = range_for(channel, std::span(&limits.min, 1),
                           std::span(&limits.max, 1));
      !got.has_value()) {
    return std::unexpected(got.error());
  }
  return limits;
}

std::expected<void, Error> ChannelControl::set_range_for(
    std::int32_t from_channel, std::span<const std::int32_t> minima,
    std::span<const std::int32_t> maxima) {
  if (from_channel < 0 || from_channel >= count_channels()) {
    return failure(ErrorCode::out_of_range, "no such channel");
  }

  // at most what is left from the channel on, compared as sizes: neither
  // a sum nor a cast of a large span overflows
  const auto channel_count = static_cast<std::int32_t>(
      std::min({minima.size(), maxima.size(),
                static_cast<std::size_t>(count_channels() - from_channel)}));

  // NewGUI: all or nothing (ADR-138); Haiku changed the channels before
  // the first inverted pair
  for (std::int32_t i = 0; i < channel_count; i++) {
    const auto at = static_cast<std::size_t>(i);
    if (minima[at] > maxima[at]) {
      return failure(ErrorCode::invalid_argument,
                     "a minimum is above its maximum");
    }
  }

  for (std::int32_t i = 0; i < channel_count; i++) {
    const auto at = static_cast<std::size_t>(i);
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    const auto channel = static_cast<std::size_t>(from_channel + i);
    channel_min_[channel] = minima[at];
    channel_max_[channel] = maxima[at];
    if (channel_values_[channel] < minima[at]) {
      channel_values_[channel] = minima[at];
    } else if (channel_values_[channel] > maxima[at]) {
      channel_values_[channel] = maxima[at];
    }
  }

  limits_changed();
  return {};
}

std::expected<void, Error> ChannelControl::range_for(
    std::int32_t from_channel, std::span<std::int32_t> minima,
    std::span<std::int32_t> maxima) const {
  if (from_channel < 0 || from_channel >= count_channels()) {
    return failure(ErrorCode::out_of_range, "no such channel");
  }

  // at most what is left from the channel on, compared as sizes: neither
  // a sum nor a cast of a large span overflows
  const auto channel_count = static_cast<std::int32_t>(
      std::min({minima.size(), maxima.size(),
                static_cast<std::size_t>(count_channels() - from_channel)}));

  for (std::int32_t i = 0; i < channel_count; i++) {
    const auto at = static_cast<std::size_t>(i);
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    minima[at] = channel_min_[static_cast<std::size_t>(from_channel + i)];
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    maxima[at] = channel_max_[static_cast<std::size_t>(from_channel + i)];
  }

  return {};
}

std::expected<void, Error> ChannelControl::set_range(std::int32_t minimum,
                                                     std::int32_t maximum) {
  if (minimum > maximum) {
    return failure(ErrorCode::invalid_argument,
                   "the minimum is above the maximum");
  }

  for (std::size_t c = 0; c < channel_values_.size(); c++) {
    channel_min_[c] = minimum;
    channel_max_[c] = maximum;
    if (channel_values_[c] < minimum) {
      channel_values_[c] = minimum;
    } else if (channel_values_[c] > maximum) {
      channel_values_[c] = maximum;
    }
  }

  limits_changed();
  return {};
}

// NewGUI: the control's value follows a clamped current channel, and the
// limits are drawn anew (Haiku left both until the next value change)
void ChannelControl::limits_changed() {
  if (!channel_values_.empty()) {
    Control::set_value(
        channel_values_[static_cast<std::size_t>(current_channel_)]);
  }
  invalidate();
}

std::expected<Range<std::int32_t>, Error> ChannelControl::range() const {
  // NewGUI: channel 0's (Haiku wrote every channel's into the two
  // pointers)
  return range_for(0);
}

void ChannelControl::set_limit_labels(std::string_view min_label,
                                      std::string_view max_label) {
  // copies before either label changes: the views may point into the
  // control's own labels, crosswise
  std::string new_min_label(min_label);
  std::string new_max_label(max_label);
  min_label_ = std::move(new_min_label);
  max_label_ = std::move(new_max_label);

  invalidate();
}

const std::string& ChannelControl::min_limit_label() const {
  return min_label_;
}

const std::string& ChannelControl::max_limit_label() const {
  return max_label_;
}

void ChannelControl::set_limit_labels_for(std::int32_t channel,
                                          std::string_view min_label,
                                          std::string_view max_label) {
  // NewGUI: only a channel the control can have (ADR-138: an index out of
  // range is refused); Haiku stored labels for any number
  if (channel < 0 || channel >= max_channel_count()) {
    return;
  }
  // copies before either label changes, as in set_limit_labels()
  std::string new_min_label(min_label);
  std::string new_max_label(max_label);
  LimitLabel& labels = multi_labels_[channel];
  labels.min_label = std::move(new_min_label);
  labels.max_label = std::move(new_max_label);
  // NewGUI: drawn anew, as set_limit_labels() does
  invalidate();
}

void ChannelControl::set_limit_labels_for(std::int32_t from_channel,
                                          std::int32_t channel_count,
                                          std::string_view min_label,
                                          std::string_view max_label) {
  // NewGUI: the part of the range that lies in the channels the control can
  // have (ADR-138: a count is clamped), so that a large count neither loops
  // long nor stores labels for channels that never exist. In 64 bits: the
  // end may lie beyond int32.
  const std::int64_t end = std::min(std::int64_t{from_channel} + channel_count,
                                    std::int64_t{max_channel_count()});
  // copies: the views may point into a label that the first channel replaces
  const std::string new_min_label(min_label);
  const std::string new_max_label(max_label);
  for (std::int64_t i = std::max(std::int64_t{from_channel}, std::int64_t{0});
       i < end; i++) {
    set_limit_labels_for(static_cast<std::int32_t>(i), new_min_label,
                         new_max_label);
  }
}

std::string_view ChannelControl::min_limit_label_for(
    std::int32_t channel) const {
  const auto iter = multi_labels_.find(channel);
  return iter != multi_labels_.end() ? std::string_view(iter->second.min_label)
                                     : std::string_view();
}

std::string_view ChannelControl::max_limit_label_for(
    std::int32_t channel) const {
  const auto iter = multi_labels_.find(channel);
  return iter != multi_labels_.end() ? std::string_view(iter->second.max_label)
                                     : std::string_view();
}

std::span<const std::int32_t> ChannelControl::min_limit_list() const {
  return channel_min_;
}

std::span<const std::int32_t> ChannelControl::max_limit_list() const {
  return channel_max_;
}

std::span<const std::int32_t> ChannelControl::value_list() const {
  return channel_values_;
}

std::expected<void, Error> ChannelControl::stuff_values(
    std::int32_t from_channel, std::span<const std::int32_t> values) {
  // the values against what is left from the channel on, as sizes: neither
  // a sum nor a cast of a large span overflows
  if (from_channel < 0 || from_channel > count_channels() ||
      values.size() >
          static_cast<std::size_t>(count_channels() - from_channel)) {
    return failure(ErrorCode::out_of_range, "no such channel");
  }
  const auto channel_count = static_cast<std::int32_t>(values.size());

  for (std::int32_t i = 0; i < channel_count; i++) {
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    const auto channel = static_cast<std::size_t>(from_channel + i);
    // NewGUI: clamped as set_value(std::int32_t) and set_all_value()
    // (Haiku left the value out; ADR-138)
    channel_values_[channel] =
        std::clamp(values[static_cast<std::size_t>(i)], channel_min_[channel],
                   channel_max_[channel]);
  }

  // if the current channel was updated, update also the control value
  if (current_channel_ >= from_channel &&
      current_channel_ < from_channel + channel_count) {
    Control::set_value(
        channel_values_[static_cast<std::size_t>(current_channel_)]);
  }

  return {};
}

}  // namespace ngui::widgets
