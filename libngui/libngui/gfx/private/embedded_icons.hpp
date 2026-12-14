/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <span>

// The system icons NewGUI shows itself, Haiku's SVG files, embedded by
// cmake/NguiEmbedFile.cmake (the list in CMakeLists.txt): each function returns
// a file's bytes.
namespace ngui::gfx::embedded {

std::span<const unsigned char> alert_info();
std::span<const unsigned char> alert_idea();
std::span<const unsigned char> alert_warning();
std::span<const unsigned char> alert_stop();
std::span<const unsigned char> notify_notice();
std::span<const unsigned char> notify_achtung();
std::span<const unsigned char> notify_danger();

}  // namespace ngui::gfx::embedded
