// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// No interface fonts of the system: macOS, and Linux without D-Bus's headers at
// build time.

#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/system_fonts.hpp>

namespace ngui::platform::details {

extension::SystemFontNames read_system_fonts() { return {}; }

}  // namespace ngui::platform::details
