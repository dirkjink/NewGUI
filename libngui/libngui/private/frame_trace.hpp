/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <string_view>

#include <libngui/export.hpp>

namespace ngui::detail {

/*! Whether NGUI_TRACE_FRAME=1 asks for a trace of the presses on the frames
    NewGUI draws (BWindowFrames::Look): what the window system makes of them
    and what the window does; read once. For finding out on a desktop why a
    frame does not move or resize a window. Exported, like FrameTrace(), for
    the SDL3 platform. */
NGUI_EXPORT
bool FrameTraceOn();

/*! Writes \a line to stderr after "ngui frame: ", if the trace is on; from
    any thread. */
NGUI_EXPORT
void FrameTrace(std::string_view line);

}  // namespace ngui::detail
