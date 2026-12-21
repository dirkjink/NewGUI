/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The desktop's notifications on Linux: the Desktop
// Notifications Specification of freedesktop.org, org.freedesktop.Notifications
// on the session bus, through the system's libdbus (dbus.hpp).

#include <libngui/error.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/system_notifications.hpp>

#include <expected>
#include <memory>
#include <string_view>

namespace ngui::platform::details {

/// A connection of its own to the session bus, with a thread that sends the
/// notifications and hears the clicks: a click ("default" action) sends the
/// notification's on_click to its target.
class DbusNotifications final : public SystemNotifications {
 public:
  /// Connects; not_supported without libdbus or a session bus
  /// (DBUS_SESSION_BUS_ADDRESS or $XDG_RUNTIME_DIR/bus).
  [[nodiscard]] static std::expected<std::unique_ptr<DbusNotifications>, Error>
  create();
  /// Ends the thread and the connection.
  ~DbusNotifications() override;
  DbusNotifications(const DbusNotifications&) = delete;
  DbusNotifications& operator=(const DbusNotifications&) = delete;
  DbusNotifications(DbusNotifications&&) = delete;
  DbusNotifications& operator=(DbusNotifications&&) = delete;

  /// Sends \a spec on the thread, at once, with the application's ID
  /// \a desktop_entry as the hint desktop-entry (none if empty); from any
  /// thread. io_error once the connection is lost (the session bus went away).
  [[nodiscard]] std::expected<void, Error> show(
      const extension::NotificationSpec& spec,
      std::string_view desktop_entry = {});
  /// False once the connection is lost; a new instance connects anew.
  [[nodiscard]] bool is_connected() const override;

  /// show() with \a app_id as the hint desktop-entry.
  [[nodiscard]] std::expected<void, Error> notify(
      const extension::NotificationSpec& spec,
      std::string_view app_id) override;

 private:
  struct Impl;

  explicit DbusNotifications(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace ngui::platform::details
