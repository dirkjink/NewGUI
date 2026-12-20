/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ngui::details {

/// The environment variable \a name, nullopt if it is not set. MSVC deprecates
/// std::getenv() (C4996) in favor of _dupenv_s(), which copies the value; so
/// does this. Exported for the SDL3 platform.
LIBNGUI_EXPORT
std::optional<std::string> environment_variable(const char* name);

/// One rule for the values of NewGUI's variables (API consistency analysis
/// 2026-12-16T15-02-14, finding 76): an enumerated value is compared without
/// regard to case; a switch is on for 1, true, yes and on, off for 0, false,
/// no, off and the empty value; anything else is unknown and warned about once
/// per variable on stderr, as `ngui: NGUI_X = "value": unknown, not a, b or c;
/// ignored`.

/// Whether \a a and \b b are the same but for the case of ASCII letters.
LIBNGUI_EXPORT
bool equals_ignoring_case(std::string_view a, std::string_view b);

/// Warns once per \a name, on stderr, that \a value is not one of
/// \a expected (a description such as "light, dark or system").
LIBNGUI_EXPORT
void warn_unknown_value(const char* name, std::string_view value,
                        std::string_view expected);

/// \a value of the variable \a name as one of \a choices, without regard to
/// case.
/// \return The index in \a choices; nullopt if \a value is unset or empty,
/// or unknown (then with a warning).
LIBNGUI_EXPORT
std::optional<std::size_t> choice_value(
    const char* name, const std::optional<std::string>& value,
    std::span<const std::string_view> choices);

/// choice_value() of the environment variable \a name.
LIBNGUI_EXPORT
std::optional<std::size_t> environment_choice(
    const char* name, std::span<const std::string_view> choices);

/// \a value of the variable \a name as a switch.
/// \return Whether it is on; false if unset, empty or unknown (then with a
/// warning).
LIBNGUI_EXPORT
bool switch_value(const char* name, const std::optional<std::string>& value);

/// switch_value() of the environment variable \a name.
LIBNGUI_EXPORT
bool environment_switch(const char* name);

/// The opaque color \a text names as "#rrggbb" (hex digits in either case), as
/// in NGUI_ACCENT_COLOR; nullopt for anything else.
std::optional<gfx::Color> parse_hex_color(std::string_view text);

}  // namespace ngui::details
