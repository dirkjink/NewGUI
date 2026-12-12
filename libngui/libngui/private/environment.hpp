/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>

namespace ngui::details {

/*! The environment variable \a name, nullopt if it is not set. MSVC
    deprecates std::getenv() (C4996) in favor of _dupenv_s(), which copies
    the value; so does this. Exported for the SDL3 platform. */
LIBNGUI_EXPORT
std::optional<std::string> environment_variable(const char* name);

/*! The opaque color \a text names as "#rrggbb" (hex digits in either case),
    as in NGUI_ACCENT_COLOR; nullopt for anything else. */
std::optional<gfx::Color> parse_hex_color(std::string_view text);

}  // namespace ngui::details
