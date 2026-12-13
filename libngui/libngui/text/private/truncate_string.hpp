/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/InterfaceDefs.cpp (commit
 * b1d497bb69), truncate_string(): the truncation of Font::truncate_string()
 * (module X5). Internal; text systems use it with their own escapements.
 */
#pragma once

#include <span>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/text/text_system.hpp>

namespace ngui::text::details {

// \a string shortened with "…" so that it fits \a width. \a escapements has
// the advance of each code point of \a string, in units of \a font_size, as
// Haiku's BFont::GetEscapements(); \a ellipsis_width is the width of "…".
// Too few escapements leave \a string as it is.
LIBNGUI_EXPORT
std::string truncate_string(std::string_view text, TruncationMode mode,
                            float width,
                            std::span<const float> escapement_array,
                            float font_size, float ellipsis_width);

}  // namespace ngui::text::details
