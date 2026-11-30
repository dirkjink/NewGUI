/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <string>

#include <ngui/Message.h>


namespace ngui::detail {


/*!	The signature of the application of the process, empty without one;
	from any thread. */
std::string AppSignature();

/*!	Whether the application is active (kAppActivated), true until it is
	told otherwise; from any thread. Floating windows (BWindowFeel::
	FloatingApp) show only while it is. */
bool AppIsActive();

/*!	To a window: the application became active or inactive; it shows or
	hides its floating windows. */
inline constexpr std::uint32_t kAppActiveChanged = FourCharCode("_ACH");

/*!	Makes the colors of BApplication::ColorScheme() the current palette: with
	System, the light or dark colors of the platform's choice. From any
	thread. */
void ApplyColorScheme();


} // namespace ngui::detail
