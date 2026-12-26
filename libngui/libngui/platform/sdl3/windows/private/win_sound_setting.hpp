// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The sound scheme of Windows: HKEY_CURRENT_USER\AppEvents\Schemes names it in
// its default value, ".None" for "No Sounds".

#include <string>

namespace ngui::platform::details {

/// Whether the scheme in the key \a key below HKEY_CURRENT_USER is another than
/// "No Sounds"; true without the key. create_system_sound_setting() with the
/// system's; another for tests.
[[nodiscard]] bool has_sound_scheme(const std::wstring& key);

}  // namespace ngui::platform::details
