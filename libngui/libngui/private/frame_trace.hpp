/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <string_view>

#include <libngui/export.hpp>

namespace ngui::details {

/*! Whether NGUI_TRACE_FRAME=1 asks for a trace of the presses on the frames
    NewGUI draws (WindowFrames::look): what the window system makes of them
    and what the window does; read once. For finding out on a desktop why a
    frame does not move or resize a window. Exported, like frame_trace(), for
    the SDL3 platform. */
LIBNGUI_EXPORT
bool frame_trace_on();

/*! Writes \a line to stderr after "ngui frame: ", if the trace is on; from
    any thread. */
LIBNGUI_EXPORT
void frame_trace(std::string_view line);

}  // namespace ngui::details
