// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <libngui/export.hpp>

#include <string_view>

namespace ngui::details {

/// Hands \a message, one line without "ngui: " and without a line break, to
/// the handler of set_diagnostic_handler(), or writes it to stderr. For errors
/// that no function can return; the caller holds no lock, since the handler is
/// the application's. Exported for the SDL3 platform.
LIBNGUI_EXPORT void report_diagnostic(std::string_view message);

}  // namespace ngui::details
