/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The accent color on Windows (module G6): the desktop window manager keeps
// it in the registry, HKEY_CURRENT_USER\Software\Microsoft\Windows\DWM,
// accent_color, a DWORD 0xAABBGGRR; a thread of its own hears the key change
// (RegNotifyChangeKeyValue).

#include <memory>
#include <string>

#include <libngui/platform/sdl3/private/system_accent.hpp>

namespace ngui::platform::details {

/*! The accent color in the DWORD \a value of the key \a key below
    HKEY_CURRENT_USER, \a changed called on the thread when it changes;
    nullptr without the key. create_system_accent() with the desktop window
    manager's; another for tests. */
std::unique_ptr<SystemAccent> create_win_accent(const std::wstring& key,
                                                const std::wstring& value,
                                                SystemAccent::Changed changed);

}  // namespace ngui::platform::details
