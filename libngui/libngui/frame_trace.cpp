/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/frame_trace.hpp>

#include <cstdio>
#include <mutex>
#include <string_view>

#include <libngui/private/environment.hpp>

namespace ngui::details {

bool frame_trace_on() {
  static const bool on =
      environment_variable("NGUI_TRACE_FRAME").value_or("") == "1";
  return on;
}

void frame_trace(std::string_view line) {
  if (!frame_trace_on()) {
    return;
  }
  // whole lines from the window threads and the main thread
  static std::mutex lock;
  const std::scoped_lock locked(lock);
  std::fprintf(stderr, "ngui frame: %.*s\n", static_cast<int>(line.size()),
               line.data());
  std::fflush(stderr);
}

}  // namespace ngui::details
