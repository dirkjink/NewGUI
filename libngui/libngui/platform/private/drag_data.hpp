/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Files in drags between applications: paths as the file://
// URIs of a text/uri-list and back.

#include <libngui/details/platform_config.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace ngui::platform::details {

// Whether the paths of this system begin with a drive letter and separate
// their parts with "\\" as well as "/" (Windows). Elsewhere "a:" and "\\" are
// bytes of a file's name like any other.
#if LIBNGUI_IS(OS_WINDOWS)
inline constexpr bool paths_have_drives = true;
#else
inline constexpr bool paths_have_drives = false;
#endif

// \a path as a file:// URI, its bytes percent-encoded. With \a drives a
// path that begins with a drive letter ("C:\\x" or "C:/x") becomes
// file:///C:/x, and every "\\" a "/"; without, a ":" and a "\\" are encoded
// like any other byte.
std::string file_uri(std::string_view path, bool drives = paths_have_drives);

// The paths of the file:// URIs of a text/uri-list (lines ending in CR LF
// or LF), decoded; other URIs are left out. With \a drives the path of
// file:///C:/x is "C:/x"; without, it is "/C:/x", a directory "C:" in the
// root.
std::vector<std::string> paths_of(std::string_view list,
                                  bool drives = paths_have_drives);

}  // namespace ngui::platform::details
