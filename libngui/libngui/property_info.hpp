/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief PropertyInfo: the properties a handler understands in scripting
/// messages.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <vector>

namespace ngui {

/// A property a handler understands in scripting messages (Haiku's
/// property_info, specification 20.7).
struct PropertyInfoEntry {
  std::string_view name;  ///< The property, e.g. "Value".
  /// msg_get_property, msg_set_property …, taken only at the last specifier;
  /// empty: any command at any specifier, e.g. for a property that leads on to
  /// another handler ("View").
  std::vector<std::uint32_t> commands;
  /// The specifier forms it takes; empty: any.
  std::vector<std::uint32_t> specifiers;
  std::string_view usage;  ///< What it is, for humans (hey's help).
  /// A value of the handler's, e.g. for a switch.
  std::uint32_t extra_data = 0;
  std::vector<TypeCode> types;  ///< The types of its values.
};

/// What a PropertyValue names (Haiku's value_kind).
enum class PropertyValueKind : std::uint8_t {
  command,   ///< B_COMMAND_KIND: a command, e.g. msg_get_property.
  type_code  ///< B_TYPE_CODE_KIND: a type code.
};

/// A named value of a handler's scripting suite (Haiku's value_info): a command
/// or type it understands besides its properties, for humans (hey's help).
struct PropertyValue {
  std::string_view name;    ///< E.g. "Invoke".
  std::uint32_t value = 0;  ///< The command or type code.
  /// What #value is.
  PropertyValueKind kind = PropertyValueKind::command;
  std::string_view usage;  ///< What it does.
  /// A value of the handler's.
  std::uint32_t extra_data = 0;
};

/// A table of properties (Haiku's BPropertyInfo): what a handler understands,
/// for resolve_specifier() to match and get_supported_suites() to report.
class LIBNGUI_EXPORT PropertyInfo {
 public:
  /// Over \a properties and \a values, which must outlive it.
  /// \param properties The table of properties; not copied.
  /// \param values The named values; not copied, may be empty.
  explicit PropertyInfo(std::span<const PropertyInfoEntry> properties,
                        std::span<const PropertyValue> values = {});

  /// The first entry for \a property whose specifiers take \a form and whose
  /// commands take message's `what`: an entry without commands at any
  /// \a index, one with commands only at the last specifier (\a index 0). Its
  /// extra_data into \a extra_data; -1 if none matches.
  /// \param message The scripting message; its `what` is the command.
  /// \param index The index of the specifier being resolved; 0 is the last one,
  /// the one the command acts on.
  /// \param form The specifier's form, e.g. direct_specifier.
  /// \param property The property the specifier names.
  /// \param extra_data Receives the matching entry's extra_data; may be
  /// nullptr, left unchanged if nothing matches.
  /// \return The index of the matching entry in the table, from 0; -1 if none
  /// matches.
  std::int32_t find_match(const Message& message, std::int32_t index,
                          std::uint32_t form, std::string_view property,
                          std::uint32_t* extra_data = nullptr) const;
  /// The table.
  /// \return The entries given to the constructor.
  [[nodiscard]] std::span<const PropertyInfoEntry> properties() const;
  /// Its entries (Haiku's CountProperties()).
  /// \return The number of entries.
  [[nodiscard]] std::int32_t count_properties() const;
  /// The named values (Haiku's Values()).
  /// \return The named values given to the constructor; empty if none.
  [[nodiscard]] std::span<const PropertyValue> values() const;
  /// How many there are (Haiku's CountValues()).
  /// \return The number of named values.
  [[nodiscard]] std::int32_t count_values() const;
  /// The table as a message, one message "property" per entry with "name",
  /// "commands", "specifiers", "usage" and "types", and one message "value" per
  /// named value with "name", "value", "kind" (0 command, 1 type code), "usage"
  /// and "extra"; what msg_get_supported_suites replies in "messages" (Haiku
  /// flattens the PropertyInfo).
  /// \return The new message, as described above.
  [[nodiscard]] Message to_message() const;

 private:
  std::span<const PropertyInfoEntry> properties_;
  std::span<const PropertyValue> values_;
};

/// The int32 "error" of a scripting reply: 0 for success, otherwise the error's
/// code plus 1 (Haiku: a status_t).
/// \param result The outcome of the scripting command.
/// \return 0 for success, otherwise the ErrorCode's value plus 1.
LIBNGUI_EXPORT
std::int32_t scripting_status(const std::expected<void, Error>& result);

/// What a scripting reply says: success, or the error of its "error" and
/// "message" fields; a msg_message_not_understood without them is
/// bad_script_syntax.
/// \param reply The reply to a scripting message.
/// \return Nothing for success; the Error of the reply's "error" and "message"
/// fields, or ErrorCode::bad_script_syntax for a msg_message_not_understood
/// without a known code.
[[nodiscard]] LIBNGUI_EXPORT std::expected<void, Error> scripting_result(
    const Message& reply);

/// Answers the scripting message \a message with \a error: a
/// msg_message_not_understood with "error" and "message" (Haiku's
/// B_MESSAGE_NOT_UNDERSTOOD with B_BAD_SCRIPT_SYNTAX).
/// \param message The scripting message to answer; the reply goes to its
/// sender.
/// \param error The error to report; its code goes into "error" as
/// scripting_status() makes it, its message into "message".
LIBNGUI_EXPORT
void reply_scripting_error(Message& message, const Error& error);

}  // namespace ngui
