/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The services of the system that SdlPlatform asks for on first use, each
// with its lock: any thread may ask. Defined in sdl_platform_services.cpp.

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/system_accent.hpp>
#include <libngui/platform/sdl3/private/system_notifications.hpp>

#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace ngui::platform::details {

// The system's notifications, connected at the first one and again when the
// connection was lost.
class NotificationService {
 public:
  // The application's ID: the notifications' desktop entry.
  void set_app_id(const std::string& app_id);
  [[nodiscard]] std::expected<void, Error> notify(
      const extension::NotificationSpec& spec);

 private:
  std::mutex lock_;  // guards the two below
  std::string app_id_;
  std::unique_ptr<SystemNotifications> notifications_;
};

// The system's accent color.
class AccentService {
 public:
  // Asks the system unless that was done; on macOS on the main thread.
  void ask();
  // The color, std::nullopt before ask() and where there is none.
  [[nodiscard]] std::optional<gfx::Color> color();

 private:
  std::mutex lock_;  // guards the two below
  bool asked_ = false;
  std::unique_ptr<SystemAccent> accent_;  // nullptr where it cannot be asked
};

}  // namespace ngui::platform::details
