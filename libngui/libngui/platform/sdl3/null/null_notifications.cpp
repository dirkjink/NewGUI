// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// No notifications of the system: Linux without D-Bus's headers at build time.

#include <libngui/error.hpp>
#include <libngui/platform/sdl3/private/system_notifications.hpp>

#include <expected>
#include <memory>

namespace ngui::platform::details {

std::expected<std::unique_ptr<SystemNotifications>, Error>
create_system_notifications() {
  return failure(ErrorCode::not_supported, "no notifications");
}

}  // namespace ngui::platform::details
