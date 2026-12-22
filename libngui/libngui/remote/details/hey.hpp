/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The language of Haiku's hey (src/bin/hey.cpp, commit b1d497bb69), for the
// tool ngui-hey (specification 20.7): a command as words, made into a
// scripting message, and a reply as text.
//
//   <verb> <specifier> [of <specifier>]* [to <value>] [with name=<value>
//     [and name=<value>]*]
//   <verb>      do | get | set | count | create | delete | getsuites
//   <specifier> [the] <property> [ <index> | -<index> | [<index>] | [-<index>]
//                 | [<index> to <end>] | <name> | "<name>" ]
//   <value>     "string" | integer | float | true | false | int8(v)
//                 | int16(v) | int32(v) | int64(v) | bool(v) | float(v)
//                 | double(v) | BPoint(x,y) | BRect(x0,y0,x1,y1)
//                 | rgb_color(r,g,b,a)
//
// Differences to hey: only scripting verbs (remote control takes nothing
// else); no "let … do" (it needs a handler's messenger) and no file();
// BRect is the half-open rectangle of NewGUI, rgb_color becomes a color
// field; an "of" at the end is an error.

#include <libngui/error.hpp>
#include <libngui/export_remote.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace ngui::remote::details {

// The scripting message of the command \a words (after the application);
// bad_script_syntax with what is wrong, also for a value its message cannot
// take (a field named twice with two types).
[[nodiscard]] LIBNGUI_REMOTE_EXPORT std::expected<Message, Error>
parse_hey_command(std::span<const std::string> words);

// A value as hey's add_data() adds it, to \a message under "data" or the
// name before "=".
[[nodiscard]] LIBNGUI_REMOTE_EXPORT std::expected<void, Error> add_hey_value(
    Message& message, const std::string& value);

// \a reply as hey prints it: "Reply BMessage(B_REPLY):" and a line per item;
// property tables of msg_get_supported_suites as a table.
LIBNGUI_REMOTE_EXPORT
std::string describe_reply(const Message& reply);

// The items of "result", one per line (hey -o).
LIBNGUI_REMOTE_EXPORT
std::string result_text(const Message& reply);

// The name of \a what as hey prints it ("B_KEY_DOWN", or 'abcd').
LIBNGUI_REMOTE_EXPORT
std::string message_name(std::uint32_t what);

// A line per item of \a reply, each after \a indent, as describe_reply()
// prints them.
LIBNGUI_REMOTE_EXPORT
std::string describe_fields(const Message& reply, std::string_view indent);

}  // namespace ngui::remote::details
