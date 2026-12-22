/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

namespace ngui::look::details {

// Who hears of a new look or new colors. The toolkit is above the look
// (ADR-152), so it registers its functions here: the windows draw anew, and
// the application's colors follow the look's. Called on the thread that made
// the change, without a lock held.
struct AppearanceListener {
  void (*look_changed)();
  void (*colors_changed)();
};

// The listener of the process; nullptr, as at first, for none. It has to live
// until the process ends.
void set_appearance_listener(const AppearanceListener* listener);

void tell_look_changed();
void tell_colors_changed();

}  // namespace ngui::look::details
