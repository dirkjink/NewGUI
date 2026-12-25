// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <libngui/export.hpp>

#include <cstdint>
#include <filesystem>

namespace ngui::details {

/// The running executable, empty if unknown.
std::filesystem::path executable_path();

/// The id of this process.
LIBNGUI_EXPORT
std::int64_t process_id();

}  // namespace ngui::details
