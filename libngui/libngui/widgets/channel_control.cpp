/*
 * Copyright 2005-2015, Haiku Inc. All Rights Reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ChannelControl.cpp (commit
 * b1d497bb69), without archiving. NewGUI: vectors instead of arrays;
 * errors as std::expected; the listed scripting properties answered.
 *
 * Authors (Haiku):
 *      Stefano Ceccherini (stefano.ceccherini@gmail.com)
 */

#include <libngui/widgets/channel_control.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include <libngui/property_info.hpp>

#include <libngui/private/scripting_support.hpp>

namespace ngui {

namespace {

// Ported from Haiku's sPropertyInfo.
const std::vector<BPropertyInfoEntry> kChannelProperties = {
    {"ChannelCount",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "How many channels it has.",
     0,
     {BTypeCode::Int32}},
    {"CurrentChannel",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The channel its value is.",
     0,
     {BTypeCode::Int32}},
    {"MaxLimitLabel",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The label at the maximum.",
     0,
     {BTypeCode::String}},
    {"MinLimitLabel",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "The label at the minimum.",
     0,
     {BTypeCode::String}},
};

}  // namespace

BChannelControl::BChannelControl(gfx::Rect frame, std::string_view name,
                                 std::string_view label,
                                 std::unique_ptr<BMessage> model,
                                 int32 channelCount, BResizingMode resizingMode,
                                 BViewFlags flags)
    : BControl(frame, name, label, std::move(model), resizingMode, flags),
      fChannelMin(static_cast<std::size_t>(std::max(channelCount, 0)), 0),
      fChannelMax(static_cast<std::size_t>(std::max(channelCount, 0)), 100),
      fChannelValues(static_cast<std::size_t>(std::max(channelCount, 0)), 0) {}

BChannelControl::BChannelControl(std::string_view name, std::string_view label,
                                 std::unique_ptr<BMessage> model,
                                 int32 channelCount, BViewFlags flags)
    : BControl(name, label, std::move(model), flags),
      fChannelMin(static_cast<std::size_t>(std::max(channelCount, 0)), 0),
      fChannelMax(static_cast<std::size_t>(std::max(channelCount, 0)), 100),
      fChannelValues(static_cast<std::size_t>(std::max(channelCount, 0)), 0) {}

BChannelControl::~BChannelControl() = default;

void BChannelControl::MessageReceived(BMessage* message) {
  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value()) {
      const std::string_view property = specifier->property;
      const bool get = message->what == kGetProperty;
      BMessage reply(kReply);
      std::optional<std::expected<void, Error>> result;
      if (property == "ChannelCount" || property == "CurrentChannel") {
        const bool count = property == "ChannelCount";
        if (get) {
          result = reply.AddInt32("result",
                                  count ? CountChannels() : fCurrentChannel);
        } else if (const auto value = message->FindInt32("data")) {
          result = count ? SetChannelCount(*value) : SetCurrentChannel(*value);
        } else {
          result = Failure(ErrorCode::BadType, "the data is no int32");
        }
      } else if (property == "MaxLimitLabel" || property == "MinLimitLabel") {
        const bool max = property == "MaxLimitLabel";
        if (get) {
          result = reply.AddString("result", max ? fMaxLabel : fMinLabel);
        } else if (const auto label = message->FindString("data")) {
          SetLimitLabels(max ? std::string_view(fMinLabel) : *label,
                         max ? *label : std::string_view(fMaxLabel));
          result = std::expected<void, Error>();
        } else {
          result = Failure(ErrorCode::BadType, "the data is no string");
        }
      }
      if (result.has_value()) {
        detail::SendScriptingReply(*message, std::move(reply), *result);
        return;
      }
    }
  }
  BControl::MessageReceived(message);
}

BHandler* BChannelControl::ResolveSpecifier(BMessage* message,
                                            std::int32_t index,
                                            const BMessage& specifier,
                                            std::uint32_t form,
                                            std::string_view property) {
  if (BPropertyInfo(kChannelProperties)
          .FindMatch(*message, 0, form, property) >= 0) {
    return this;
  }
  return BControl::ResolveSpecifier(message, index, specifier, form, property);
}

std::expected<void, Error> BChannelControl::GetSupportedSuites(BMessage* data) {
  if (data == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added = data->AddString("suites", "suite/vnd.Be-channel-control");
      !added) {
    return added;
  }
  if (auto added = data->AddMessage(
          "messages", BPropertyInfo(kChannelProperties).ToMessage());
      !added) {
    return added;
  }
  return BControl::GetSupportedSuites(data);
}

void BChannelControl::SetModificationMessage(
    std::unique_ptr<BMessage> message) {
  fModificationMsg = std::move(message);
}

BMessage* BChannelControl::ModificationMessage() const {
  return fModificationMsg.get();
}

std::expected<void, Error> BChannelControl::Invoke(const BMessage* message) {
  if (message == nullptr) {
    message = Message();
  }
  if (message == nullptr) {
    return BControl::Invoke(nullptr);
  }

  BMessage invokeMessage(*message);
  (void)invokeMessage.AddInt32("be:current_channel", fCurrentChannel);
  return BControl::Invoke(&invokeMessage);
}

std::expected<void, Error> BChannelControl::InvokeChannel(
    const BMessage* message, int32 fromChannel, int32 channelCount,
    std::span<const bool> mask) {
  if (message == nullptr) {
    message = Message();
  }
  if (message == nullptr) {
    return BControl::Invoke(nullptr);
  }
  if (fromChannel < 0 || fromChannel > CountChannels()) {
    return Failure(ErrorCode::OutOfRange, "no such channel");
  }

  BMessage invokeMessage(*message);
  (void)invokeMessage.AddInt32("be:current_channel", fCurrentChannel);

  if (channelCount < 0 || fromChannel + channelCount > CountChannels()) {
    channelCount = CountChannels() - fromChannel;
  }

  for (int32 i = 0; i < channelCount; i++) {
    (void)invokeMessage.AddInt32(
        "be:channel_value",
        // A valid index in int.
        // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
        fChannelValues[static_cast<std::size_t>(fromChannel + i)]);
    const auto index = static_cast<std::size_t>(i);
    (void)invokeMessage.AddBool(
        "be:channel_changed",
        mask.empty() || (index < mask.size() && mask[index]));
  }

  return BControl::Invoke(&invokeMessage);
}

void BChannelControl::SetValue(int32 value) {
  if (fChannelValues.empty()) {
    return;
  }
  const auto current = static_cast<std::size_t>(fCurrentChannel);
  value = std::clamp(value, fChannelMin[current],
                     std::max(fChannelMin[current], fChannelMax[current]));

  if (value != fChannelValues[current]) {
    const std::array<int32, 1> values = {value};
    (void)_StuffValues(fCurrentChannel, values);
    BControl::SetValue(value);
  }
}

std::expected<void, Error> BChannelControl::SetCurrentChannel(int32 channel) {
  if (channel < 0 || channel >= CountChannels()) {
    return Failure(ErrorCode::OutOfRange, "no such channel");
  }

  if (channel != fCurrentChannel) {
    fCurrentChannel = channel;
    BControl::SetValue(
        fChannelValues[static_cast<std::size_t>(fCurrentChannel)]);
  }

  return {};
}

int32 BChannelControl::CurrentChannel() const { return fCurrentChannel; }

int32 BChannelControl::CountChannels() const {
  return static_cast<int32>(fChannelValues.size());
}

std::expected<void, Error> BChannelControl::SetChannelCount(int32 count) {
  if (count < 0 || count >= MaxChannelCount()) {
    return Failure(ErrorCode::OutOfRange, "too many channels");
  }

  const auto size = static_cast<std::size_t>(count);
  fChannelMin.resize(size, 0);
  fChannelMax.resize(size, 100);
  fChannelValues.resize(size, 0);
  if (fCurrentChannel >= count) {
    fCurrentChannel = std::max(count - 1, 0);
  }

  return {};
}

int32 BChannelControl::ValueFor(int32 channel) const {
  int32 value = 0;
  if (GetValue(std::span(&value, 1), channel) <= 0) {
    return -1;
  }

  return value;
}

int32 BChannelControl::GetValue(std::span<int32> values,
                                int32 fromChannel) const {
  int32 i = 0;
  for (; i < static_cast<int32>(values.size()); i++) {
    if (fromChannel < 0 || fromChannel + i >= CountChannels()) {
      break;
    }
    // NOLINTBEGIN(bugprone-misplaced-widening-cast): a valid index in int
    values[static_cast<std::size_t>(i)] =
        fChannelValues[static_cast<std::size_t>(fromChannel + i)];
    // NOLINTEND(bugprone-misplaced-widening-cast)
  }
  return i;
}

std::expected<void, Error> BChannelControl::SetValueFor(int32 channel,
                                                        int32 value) {
  const std::array<int32, 1> values = {value};
  return SetValue(channel, values);
}

std::expected<void, Error> BChannelControl::SetValue(
    int32 fromChannel, std::span<const int32> values) {
  return _StuffValues(fromChannel, values);
}

std::expected<void, Error> BChannelControl::SetAllValue(int32 value) {
  for (std::size_t i = 0; i < fChannelValues.size(); i++) {
    int32 limitedValue = std::max(value, fChannelMin[i]);
    limitedValue = std::min(limitedValue, fChannelMax[i]);
    fChannelValues[i] = limitedValue;
  }

  if (!fChannelValues.empty()) {
    BControl::SetValue(
        fChannelValues[static_cast<std::size_t>(fCurrentChannel)]);
  }

  return {};
}

std::expected<void, Error> BChannelControl::SetLimitsFor(int32 channel,
                                                         int32 minimum,
                                                         int32 maximum) {
  const std::array<int32, 1> minima = {minimum};
  const std::array<int32, 1> maxima = {maximum};
  return SetLimitsFor(channel, minima, maxima);
}

std::expected<void, Error> BChannelControl::GetLimitsFor(int32 channel,
                                                         int32* minimum,
                                                         int32* maximum) const {
  if (minimum == nullptr || maximum == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no place for the limits");
  }
  return GetLimitsFor(channel, std::span(minimum, 1), std::span(maximum, 1));
}

std::expected<void, Error> BChannelControl::SetLimitsFor(
    int32 fromChannel, std::span<const int32> minima,
    std::span<const int32> maxima) {
  if (fromChannel < 0 || fromChannel >= CountChannels()) {
    return Failure(ErrorCode::OutOfRange, "no such channel");
  }

  int32 channelCount =
      static_cast<int32>(std::min(minima.size(), maxima.size()));
  if (fromChannel + channelCount > CountChannels()) {
    channelCount = CountChannels() - fromChannel;
  }

  for (int32 i = 0; i < channelCount; i++) {
    const auto at = static_cast<std::size_t>(i);
    if (minima[at] > maxima[at]) {
      return Failure(ErrorCode::InvalidArgument,
                     "a minimum is above its maximum");
    }

    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    const auto channel = static_cast<std::size_t>(fromChannel + i);
    fChannelMin[channel] = minima[at];
    fChannelMax[channel] = maxima[at];
    if (fChannelValues[channel] < minima[at]) {
      fChannelValues[channel] = minima[at];
    } else if (fChannelValues[channel] > maxima[at]) {
      fChannelValues[channel] = maxima[at];
    }
  }

  return {};
}

std::expected<void, Error> BChannelControl::GetLimitsFor(
    int32 fromChannel, std::span<int32> minima, std::span<int32> maxima) const {
  if (fromChannel < 0 || fromChannel >= CountChannels()) {
    return Failure(ErrorCode::OutOfRange, "no such channel");
  }

  int32 channelCount =
      static_cast<int32>(std::min(minima.size(), maxima.size()));
  if (fromChannel + channelCount > CountChannels()) {
    channelCount = CountChannels() - fromChannel;
  }

  for (int32 i = 0; i < channelCount; i++) {
    const auto at = static_cast<std::size_t>(i);
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    minima[at] = fChannelMin[static_cast<std::size_t>(fromChannel + i)];
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    maxima[at] = fChannelMax[static_cast<std::size_t>(fromChannel + i)];
  }

  return {};
}

std::expected<void, Error> BChannelControl::SetLimits(int32 minimum,
                                                      int32 maximum) {
  if (minimum > maximum) {
    return Failure(ErrorCode::InvalidArgument,
                   "the minimum is above the maximum");
  }

  for (std::size_t c = 0; c < fChannelValues.size(); c++) {
    fChannelMin[c] = minimum;
    fChannelMax[c] = maximum;
    if (fChannelValues[c] < minimum) {
      fChannelValues[c] = minimum;
    } else if (fChannelValues[c] > maximum) {
      fChannelValues[c] = maximum;
    }
  }

  return {};
}

std::expected<void, Error> BChannelControl::GetLimits(int32* minimum,
                                                      int32* maximum) const {
  // NewGUI: channel 0's (Haiku wrote every channel's into the two
  // pointers)
  return GetLimitsFor(0, minimum, maximum);
}

void BChannelControl::SetLimitLabels(std::string_view minLabel,
                                     std::string_view maxLabel) {
  fMinLabel = minLabel;
  fMaxLabel = maxLabel;

  Invalidate();
}

const std::string& BChannelControl::MinLimitLabel() const { return fMinLabel; }

const std::string& BChannelControl::MaxLimitLabel() const { return fMaxLabel; }

void BChannelControl::SetLimitLabelsFor(int32 channel,
                                        std::string_view minLabel,
                                        std::string_view maxLabel) {
  fMultiLabels[channel].maxLabel = maxLabel;
  fMultiLabels[channel].minLabel = minLabel;
}

void BChannelControl::SetLimitLabelsFor(int32 fromChannel, int32 channelCount,
                                        std::string_view minLabel,
                                        std::string_view maxLabel) {
  for (int32 i = fromChannel; i < fromChannel + channelCount; i++) {
    SetLimitLabelsFor(i, minLabel, maxLabel);
  }
}

std::string_view BChannelControl::MinLimitLabelFor(int32 channel) const {
  const auto iter = fMultiLabels.find(channel);
  return iter != fMultiLabels.end() ? std::string_view(iter->second.minLabel)
                                    : std::string_view();
}

std::string_view BChannelControl::MaxLimitLabelFor(int32 channel) const {
  const auto iter = fMultiLabels.find(channel);
  return iter != fMultiLabels.end() ? std::string_view(iter->second.maxLabel)
                                    : std::string_view();
}

std::span<const int32> BChannelControl::MinLimitList() const {
  return fChannelMin;
}

std::span<const int32> BChannelControl::MaxLimitList() const {
  return fChannelMax;
}

std::span<const int32> BChannelControl::ValueList() const {
  return fChannelValues;
}

std::expected<void, Error> BChannelControl::_StuffValues(
    int32 fromChannel, std::span<const int32> values) {
  const auto channelCount = static_cast<int32>(values.size());
  if (fromChannel < 0 || fromChannel > CountChannels() ||
      fromChannel + channelCount > CountChannels()) {
    return Failure(ErrorCode::OutOfRange, "no such channel");
  }

  for (int32 i = 0; i < channelCount; i++) {
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    const auto channel = static_cast<std::size_t>(fromChannel + i);
    const int32 value = values[static_cast<std::size_t>(i)];
    if (value <= fChannelMax[channel] && value >= fChannelMin[channel]) {
      fChannelValues[channel] = value;
    }
  }

  // if the current channel was updated, update also the control value
  if (fCurrentChannel >= fromChannel &&
      fCurrentChannel < fromChannel + channelCount) {
    BControl::SetValue(
        fChannelValues[static_cast<std::size_t>(fCurrentChannel)]);
  }

  return {};
}

}  // namespace ngui
