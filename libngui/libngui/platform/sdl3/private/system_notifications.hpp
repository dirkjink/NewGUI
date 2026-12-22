/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The system's notifications, which SDL does not show: on Linux
// the desktop's over D-Bus (dbus_notifications.cpp), on Windows a balloon of
// an icon in the notification area (win_notifications.cpp), on macOS
// UNUserNotificationCenter (cocoa_notifications.mm), elsewhere none
// (null_notifications.cpp). libngui/cmake/libngui-sdl3.cmake compiles one of
// them.

#include <libngui/error.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <expected>
#include <memory>
#include <string_view>

namespace ngui::platform::details {

/// The system's notifications; a click on one sends its on_click to its
/// target.
class SystemNotifications {
 public:
  SystemNotifications() = default;
  /// No more clicks.
  virtual ~SystemNotifications() = default;
  SystemNotifications(const SystemNotifications&) = delete;
  SystemNotifications& operator=(const SystemNotifications&) = delete;
  SystemNotifications(SystemNotifications&&) = delete;
  SystemNotifications& operator=(SystemNotifications&&) = delete;

  /// Shows \a spec, with the application's ID \a app_id where the system names
  /// the sender by it (none if empty); from any thread.
  [[nodiscard]] virtual std::expected<void, Error> notify(
      const extension::NotificationSpec& spec, std::string_view app_id) = 0;
  /// False once the system's service is lost; a new instance connects anew.
  [[nodiscard]] virtual bool is_connected() const { return true; }
};

/// The system's notifications; not_supported where there are none (no session
/// bus, no taskbar, no application bundle).
[[nodiscard]] std::expected<std::unique_ptr<SystemNotifications>, Error>
create_system_notifications();

}  // namespace ngui::platform::details
