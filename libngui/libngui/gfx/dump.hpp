/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief A DisplayList as deterministic text or JSON, for snapshot tests and
/// debugging.

#include <string>

#include <libngui/export.hpp>
#include <libngui/gfx/display_list.hpp>

namespace ngui::gfx {

/// The DisplayList \a list as deterministic text (specification 15), for
/// snapshot tests and debugging: one line per operation with its name and
/// arguments, a `clip` line whenever the clip region changes (with all its
/// rectangles), nested lists indented below their DrawList. Numbers are
/// rounded to three decimals with trailing zeros removed, so the text is
/// the same on every platform. As in the backends, lists are written down
/// to 256 levels below \a list; a deeper one is the line
/// `nested too deeply, not written` below its DrawList.
///
/// \code
/// DisplayList bounds=[0 0 100 100] ops=2
/// clip [0 0 100 100]
/// FillRect rect=[0 0 50 50] color=(1 0 0 1) width=1 cap=Butt join=Miter aa=1
/// StrokeArc oval=[0 0 20 20] start=0 sweep=270 color=(0 0 0 1) width=1 …
/// \endcode
/// \param list The list to write, with its nested lists.
/// \return The text, one line per operation, each ending in a newline.
LIBNGUI_EXPORT
std::string dump_text(const DisplayList& list);

/// The DisplayList \a list as deterministic JSON (specification 15): an object
/// with `bounds` and `ops`; every operation is an object with `op` (its name),
/// `clip` (the resolved rectangles) and its arguments; a DrawList carries the
/// nested list as `list`, which is `null` for a list nested deeper than
/// dump_text() writes. Numbers are rounded like in dump_text(); text is valid
/// UTF-8 (invalid bytes become U+FFFD).
/// \param list The list to write, with its nested lists.
/// \return The JSON document.
LIBNGUI_EXPORT
std::string dump_json(const DisplayList& list);

}  // namespace ngui::gfx
