/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/platform_event.hpp>

#include <atomic>

namespace ngui::details {

namespace {

std::atomic<PlatformEventObserver*>& observer_of_the_process() {
  static std::atomic<PlatformEventObserver*> value = nullptr;
  return value;
}

}  // namespace

PlatformEventObserver* platform_event_observer() {
  return observer_of_the_process().load(std::memory_order_acquire);
}

void set_platform_event_observer(PlatformEventObserver* observer) {
  observer_of_the_process().store(observer, std::memory_order_release);
}

}  // namespace ngui::details
