// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>

namespace ngui::platform::details {

// What the platforms need of the application: where its events go and three of
// its settings. The application is above the platforms (ADR-152), so it keeps
// them here. All from any thread; exported for the SDL3 platform.

// The application of the process, invalid without one (app_messenger()).
[[nodiscard]] LIBNGUI_EXPORT Messenger application_messenger();
void set_application_messenger(const Messenger& messenger);

// Which key of a PC keyboard is Command (Application::command_key()).
[[nodiscard]] LIBNGUI_EXPORT CommandKey command_key();
// Returns the key before.
CommandKey exchange_command_key(CommandKey key);

// How the windows blend (Application::blending()).
[[nodiscard]] LIBNGUI_EXPORT gfx::extension::Blending blending();
// Returns the way before.
gfx::extension::Blending exchange_blending(gfx::extension::Blending blending);

// The user's scale (Application::ui_scale()).
[[nodiscard]] LIBNGUI_EXPORT float ui_scale();
// Returns the scale before.
float exchange_ui_scale(float scale);

}  // namespace ngui::platform::details
