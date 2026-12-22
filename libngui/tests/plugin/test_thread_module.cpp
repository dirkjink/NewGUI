/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A module that a program loads at run time, as it loads a look plugin, with a
// thread_local object of its own: for ThreadModuleTest.

#include <libngui/look/extension/look_plugin.hpp>

#include <atomic>
#include <chrono>
#include <thread>

namespace {

// Counts in the counter it was given, after a pause, when it is destroyed.
class LateFarewell {
 public:
  LateFarewell() = default;
  ~LateFarewell() {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    if (count != nullptr) {
      (*count)++;
    }
  }
  LateFarewell(const LateFarewell&) = delete;
  LateFarewell& operator=(const LateFarewell&) = delete;
  LateFarewell(LateFarewell&&) = delete;
  LateFarewell& operator=(LateFarewell&&) = delete;

  std::atomic<int>* count = nullptr;
};

}  // namespace

// Gives the calling thread the module's object, which counts in \a count when
// the thread ends.
LIBNGUI_LOOK_PLUGIN_EXPORT void ngui_test_say_late_farewell(
    std::atomic<int>* count) {
  static thread_local LateFarewell farewell;
  farewell.count = count;
}
