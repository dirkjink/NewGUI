// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The fonts the desktop shows its interface in, which SDL does not know: under
// Linux GNOME's through the desktop's portal (dbus_system_fonts.cpp), on
// Windows those of the message boxes (win_system_fonts.cpp), elsewhere none
// (null_system_fonts.cpp): macOS keeps its interface font out of the list of
// the installed ones, in which the text system looks a name up.
// libngui/cmake/libngui-sdl3.cmake compiles one of them.

#include <libngui/platform/extension/platform.hpp>

namespace ngui::platform::details {

/// Asks the system, each time; empty names where it does not say. From any
/// thread.
[[nodiscard]] extension::SystemFontNames read_system_fonts();

}  // namespace ngui::platform::details
