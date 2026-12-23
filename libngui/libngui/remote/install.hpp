/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Makes remote control and recording available to the application.

#include <libngui/export_remote.hpp>

namespace ngui::remote {

/// Makes remote control and recording available: until then
/// Application::enable_remote_control() and Application::start_recording()
/// are ErrorCode::not_supported, and the environment variables
/// NGUI_REMOTE_CONTROL and NGUI_RECORD only give a message on stderr. Call it
/// before the Application is made, which reads the variables. It turns
/// neither of the two on (rules T4 and T5). From any thread; a second call
/// changes nothing, and it lasts until the process ends.
LIBNGUI_REMOTE_EXPORT
void install();

}  // namespace ngui::remote
