// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief set_diagnostic_handler(): where the library's messages about errors
/// go that no function can return.

#include <libngui/export.hpp>

#include <functional>
#include <string_view>

namespace ngui {

/// Hears one message of the library: a single line for a human, in English,
/// without a line break at its end.
using DiagnosticHandler = std::function<void(std::string_view message)>;

/// Sets who hears of errors that no function can return, because nobody
/// called one: a window that cannot be drawn, an environment variable with an
/// unknown value, a look plugin that does not load. Without a handler each
/// message is a line on stderr, after "ngui: "; a program without a console,
/// as most are on Windows, can write them to its log instead.
///
/// Set it before the Application is made: its constructor reads the
/// environment and may have something to say. From any thread, at any time; a
/// message on its way may still reach the handler before.
///
/// The handler is called on the thread where the error arose, on several at
/// once too, and maybe while a window draws. It takes the message and returns:
/// it does not change windows or views, and like every callback it does not
/// throw (ADR-151). The library holds none of its locks meanwhile.
///
/// It does not hear of an error that ends the program: that is for the
/// program's own std::terminate_handler, which current_activity() helps.
/// \param handler Who hears the messages; an empty one brings stderr back.
LIBNGUI_EXPORT void set_diagnostic_handler(DiagnosticHandler handler);

}  // namespace ngui
