/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/remote_services.hpp>

#include <atomic>

namespace ngui::details {

namespace {

std::atomic<RemoteServices*>& installed_services() {
  static std::atomic<RemoteServices*> services = nullptr;
  return services;
}

}  // namespace

RemoteServices* remote_services() {
  return installed_services().load(std::memory_order_acquire);
}

void set_remote_services(RemoteServices* services) {
  installed_services().store(services, std::memory_order_release);
}

}  // namespace ngui::details
