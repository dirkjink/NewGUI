/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/color.hpp>

#include <optional>
#include <string_view>

namespace ngui::gfx::details {

/// The opaque color \a text names as "#rrggbb" (hex digits in either case), as
/// in NGUI_ACCENT_COLOR; nullopt for anything else.
[[nodiscard]] std::optional<Color> parse_hex_color(std::string_view text);

}  // namespace ngui::gfx::details
