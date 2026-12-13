/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Ported from Haiku: src/kits/app/PropertyInfo.cpp (commit b1d497bb69):
// FindMatch(), FindCommand() and FindSpecifier(); the flattened form is a
// Message instead of Haiku's own format.

#include <libngui/property_info.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>

namespace ngui {

namespace {

// Haiku's BPropertyInfo::FindCommand(): without commands the entry leads on
// and takes any command, otherwise only the last specifier (index 0) can
// carry one of them.
bool find_command(std::uint32_t what, std::int32_t index,
                  const PropertyInfoEntry& entry) {
  if (entry.commands.empty()) {
    return true;
  }
  if (index != 0) {
    return false;
  }
  return std::ranges::find(entry.commands, what) != entry.commands.end();
}

bool find_specifier(std::uint32_t form, const PropertyInfoEntry& entry) {
  return entry.specifiers.empty() ||
         std::ranges::find(entry.specifiers, form) != entry.specifiers.end();
}

}  // namespace

PropertyInfo::PropertyInfo(std::span<const PropertyInfoEntry> properties,
                           std::span<const PropertyValue> values)
    : properties_(properties), values_(values) {}

std::int32_t PropertyInfo::find_match(const Message& message,
                                      std::int32_t index, std::uint32_t form,
                                      std::string_view property,
                                      std::uint32_t* extra_data) const {
  for (std::size_t i = 0; i < properties_.size(); i++) {
    const PropertyInfoEntry& entry = properties_[i];
    if (entry.name == property && find_command(message.what, index, entry) &&
        find_specifier(form, entry)) {
      if (extra_data != nullptr) {
        *extra_data = entry.extra_data;
      }
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

std::span<const PropertyInfoEntry> PropertyInfo::properties() const {
  return properties_;
}

std::int32_t PropertyInfo::count_properties() const {
  return static_cast<std::int32_t>(properties_.size());
}

std::span<const PropertyValue> PropertyInfo::values() const { return values_; }

std::int32_t PropertyInfo::count_values() const {
  return static_cast<std::int32_t>(values_.size());
}

Message PropertyInfo::to_message() const {
  Message table;
  for (const PropertyInfoEntry& entry : properties_) {
    Message property;
    (void)property.add_string("name", entry.name);
    for (const std::uint32_t command : entry.commands) {
      (void)property.add_uint32("commands", command);
    }
    for (const std::uint32_t form : entry.specifiers) {
      (void)property.add_uint32("specifiers", form);
    }
    (void)property.add_string("usage", entry.usage);
    for (const TypeCode type : entry.types) {
      (void)property.add_uint32("types", static_cast<std::uint32_t>(type));
    }
    (void)table.add_message("property", property);
  }
  for (const PropertyValue& entry : values_) {
    Message value;
    (void)value.add_string("name", entry.name);
    (void)value.add_uint32("value", entry.value);
    (void)value.add_int32("kind", static_cast<std::int32_t>(entry.kind));
    (void)value.add_string("usage", entry.usage);
    (void)value.add_uint32("extra", entry.extra_data);
    (void)table.add_message("value", value);
  }
  return table;
}

std::int32_t scripting_status(const std::expected<void, Error>& result) {
  return result.has_value()
             ? 0
             : static_cast<std::int32_t>(result.error().code) + 1;
}

std::expected<void, Error> scripting_result(const Message& reply) {
  const std::int32_t status = reply.get_int32("error", 0);
  if (status > 0 &&
      status <= static_cast<std::int32_t>(ErrorCode::bad_script_syntax) + 1) {
    return failure(static_cast<ErrorCode>(status - 1),
                   std::string(reply.get_string("message", "")));
  }
  if (reply.what == msg_message_not_understood) {
    return failure(ErrorCode::bad_script_syntax,
                   std::string(reply.get_string("message", "")));
  }
  return {};
}

void reply_scripting_error(Message& message, const Error& error) {
  Message reply(msg_message_not_understood);
  (void)reply.add_int32("error", scripting_status(std::unexpected(error)));
  (void)reply.add_string("message", error.message);
  (void)message.send_reply(reply);
}

}  // namespace ngui
