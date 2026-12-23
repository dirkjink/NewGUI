/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/foundation/frame_trace.hpp>

#include <libngui/private/foundation/environment.hpp>

#include <cstdio>
#include <format>
#include <mutex>
#include <string_view>

namespace ngui::details {

bool frame_trace_on() {
  static const bool on = environment_switch("NGUI_TRACE_FRAME");
  return on;
}

void frame_trace(std::string_view line) {
  if (!frame_trace_on()) {
    return;
  }
  // whole lines from the window threads and the main thread
  static std::mutex lock;
  const std::scoped_lock locked(lock);
  std::fputs(std::format("ngui frame: {}\n", line).c_str(), stderr);
  std::fflush(stderr);
}

}  // namespace ngui::details
