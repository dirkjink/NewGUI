/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <vector>

#include <libngui/Error.hpp>
#include <libngui/Export.hpp>
#include <libngui/Message.hpp>


namespace ngui {


/*!	A property a handler understands in scripting messages (Haiku's
	property_info, specification 20.7). */
struct BPropertyInfoEntry {
			std::string_view	name;		/*!< The property, e.g. "Value". */
			std::vector<std::uint32_t> commands;
									/*!< kGetProperty, kSetProperty …; empty: any command,
										but only for a specifier that is not the last one,
										which leads on to another handler (e.g. "View"). */
			std::vector<std::uint32_t> specifiers;
									/*!< The specifier forms it takes; empty: any. */
			std::string_view	usage;		/*!< What it is, for humans (hey's help). */
			std::uint32_t		extraData = 0;
									/*!< A value of the handler's, e.g. for a switch. */
			std::vector<BTypeCode> types;	/*!< The types of its values. */
};


/*!	What a BPropertyValue names (Haiku's value_kind). */
enum class BPropertyValueKind : std::uint8_t {
	Command,		/*!< B_COMMAND_KIND: a command, e.g. kGetProperty. */
	TypeCode		/*!< B_TYPE_CODE_KIND: a type code. */
};


/*!	A named value of a handler's scripting suite (Haiku's value_info): a
	command or type it understands besides its properties, for humans (hey's
	help). */
struct BPropertyValue {
			std::string_view	name;		/*!< E.g. "Invoke". */
			std::uint32_t		value = 0;	/*!< The command or type code. */
			BPropertyValueKind	kind = BPropertyValueKind::Command;
									/*!< What \a value is. */
			std::string_view	usage;		/*!< What it does. */
			std::uint32_t		extraData = 0;
									/*!< A value of the handler's. */
};


/*!	A table of properties (Haiku's BPropertyInfo): what a handler
	understands, for ResolveSpecifier() to match and GetSupportedSuites() to
	report. */
class NGUI_EXPORT BPropertyInfo {
public:
	explicit					BPropertyInfo(std::span<const BPropertyInfoEntry> properties,
									std::span<const BPropertyValue> values = {});
									/*!< Over \a properties and \a values, which must
										outlive it. */

			std::int32_t		FindMatch(const BMessage& message, std::int32_t index,
									std::uint32_t form, std::string_view property,
									std::uint32_t* extraData = nullptr) const;
									/*!< The first entry for \a property whose commands take
										message's `what` (or that has none, if \a index is not
										0, the last specifier) and whose specifiers take
										\a form; its extraData into \a extraData. -1 if none
										matches. */
			std::span<const BPropertyInfoEntry> Properties() const;
									/*!< The table. */
			std::int32_t		CountProperties() const;
									/*!< Its entries (Haiku's CountProperties()). */
			std::span<const BPropertyValue> Values() const;
									/*!< The named values (Haiku's Values()). */
			std::int32_t		CountValues() const;
									/*!< How many there are (Haiku's CountValues()). */
			BMessage			ToMessage() const;
									/*!< The table as a message, one message "property" per
										entry with "name", "commands", "specifiers", "usage"
										and "types", and one message "value" per named value
										with "name", "value", "kind" (0 command, 1 type
										code), "usage" and "extra"; what
										kGetSupportedSuites replies in "messages" (Haiku
										flattens the BPropertyInfo). */

private:
			std::span<const BPropertyInfoEntry> fProperties;
			std::span<const BPropertyValue> fValues;
};


/*!	The int32 "error" of a scripting reply: 0 for success, otherwise the
	error's code plus 1 (Haiku: a status_t). */
NGUI_EXPORT
std::int32_t					ScriptingStatus(const std::expected<void, Error>& result);

/*!	What a scripting reply says: success, or the error of its "error" and
	"message" fields; a kMessageNotUnderstood without them is
	BadScriptSyntax. */
NGUI_EXPORT
std::expected<void, Error>		ScriptingResult(const BMessage& reply);

/*!	Answers the scripting message \a message with \a error: a
	kMessageNotUnderstood with "error" and "message"
	(Haiku's B_MESSAGE_NOT_UNDERSTOOD with B_BAD_SCRIPT_SYNTAX). */
NGUI_EXPORT
void							ReplyScriptingError(BMessage& message, const Error& error);


} // namespace ngui
