/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the property handlers of the toolkit's classes share (scripting,
// specification 20.7).

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/property_info.hpp>

#include <cstdint>
#include <expected>
#include <span>

namespace ngui::details {

// Answers \a message with \a reply and its "error": success as it is, a
// failure as msg_message_not_understood with the error's "message" (the end of
// Haiku's BView::MessageReceived()).
inline void send_scripting_reply(Message& message, Message reply,
                                 const std::expected<void, Error>& result) {
  if (!result.has_value()) {
    reply.what = msg_message_not_understood;
    (void)reply.add_string("message", result.error().message);
  }
  (void)reply.add_int32("error", scripting_status(result));
  (void)message.send_reply(reply);
}

// The item an index or reverse index \a specifier names among \a count
// (Haiku: count - index from the end); -1 without an index.
inline std::int32_t specified_index(const Message& specifier,
                                    std::uint32_t form, std::int32_t count) {
  const std::int32_t index = specifier.get_int32("index", -1);
  if (index < 0) {
    return -1;
  }
  return form == reverse_index_specifier || form == reverse_range_specifier
             ? count - index
             : index;
}

// What the current \a specifier of \a message asks for among \a properties: the
// extra_data of the entry that matches; 0 if none does. Tables read with it
// number what they answer from 1 in extra_data, so that no code depends on the
// order of the entries.
inline std::uint32_t asked_property(
    std::span<const PropertyInfoEntry> properties, const Message& message,
    const Specifier& specifier) {
  std::uint32_t asked = 0;
  (void)PropertyInfo(properties)
      .find_match(message, specifier.index, specifier.form, specifier.property,
                  &asked);
  return asked;
}

}  // namespace ngui::details
