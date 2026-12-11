/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The application's menu bar on macOS (module P3): NewGUI's application
// menu, then the menus of the window in front. Objective-C++ inside
// (cocoa_menu_bar.mm), plain C++ outside; main thread only, Apple only.

#include <vector>

#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

namespace ngui::platform::details {

// Makes NSApp's main menu the application menu followed by \a menus. Choosing
// an entry sends system_menu_invoked with its id to \a window, opening and
// closing one of \a menus system_menus_beginning and system_menus_ended.
void install_menu_bar(const std::vector<extension::SystemMenuItem>& menus,
                      BMessenger window);

}  // namespace ngui::platform::details
