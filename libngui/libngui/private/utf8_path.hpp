/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace ngui::details {

// \a text, UTF-8, as a path on every system; nullopt where the system
// cannot take it. Windows converts it to UTF-16, and MSVC's
// std::filesystem::path throws std::system_error for bytes that are no
// UTF-8 (open question Q1 of the defect analysis); elsewhere the bytes are
// the path as they are, so a file name that is no UTF-8 still works there.
inline std::optional<std::filesystem::path> path_from_utf8(
    std::string_view text) {
  try {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
  } catch (const std::system_error&) {
    return std::nullopt;
  }
}

// \a path as UTF-8 text, for messages and for what takes UTF-8; empty where
// it is none (on Windows a name with a lone UTF-16 surrogate). Not
// path.string(): MSVC converts that to the process's code page and throws
// std::system_error for characters the code page lacks (CJK on a Western
// system, an emoji). Elsewhere the bytes are the path's as they are.
inline std::string utf8_from_path(const std::filesystem::path& path) {
  try {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
  } catch (const std::system_error&) {
    return {};
  }
}

}  // namespace ngui::details
