/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/clock.hpp>

#include <chrono>

namespace ngui::widgets::details {

// Haiku's default click speed (get_click_speed()): within it a second press
// counts as a double click.
inline constexpr Clock::Time click_speed = std::chrono::milliseconds(500);

}  // namespace ngui::widgets::details
