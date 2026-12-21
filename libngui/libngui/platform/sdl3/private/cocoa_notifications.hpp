/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The system's notifications on macOS: UNUserNotificationCenter,
// which only an application bundle may use (it throws for a program
// without one). Objective-C++ inside (cocoa_notifications.mm), plain C++
// outside; from any thread.

#include <libngui/error.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/system_notifications.hpp>

#include <expected>
#include <memory>
#include <string>
#include <string_view>

namespace ngui::platform::details {

/// What a notification becomes for UNUserNotificationCenter: the request's
/// identifier (the notification's id, so a new one with it takes the place of
/// the one delivered; else a new UUID), title, body (a progress ends it with
/// "75 %"), the thread it is grouped in (the group or the application) and
/// whether it is time sensitive (Important, Error).
struct CocoaNotificationContent {
  std::string identifier;
  std::string title;
  std::string body;
  std::string thread;
  bool time_sensitive = false;
};

/// \a spec as content of a request.
CocoaNotificationContent content_of(const extension::NotificationSpec& spec);

/// The application's notifications: asks for permission once, then adds a
/// request per notification; a click on one (its default action) sends its
/// on_click to its target. macOS keeps a notification until the user removes
/// it, so the timeout is not used.
class CocoaNotifications final : public SystemNotifications {
 public:
  /// not_supported outside an application bundle (no bundle identifier).
  [[nodiscard]] static std::expected<std::unique_ptr<CocoaNotifications>, Error>
  create();
  /// No more clicks.
  ~CocoaNotifications() override;
  CocoaNotifications(const CocoaNotifications&) = delete;
  CocoaNotifications& operator=(const CocoaNotifications&) = delete;
  CocoaNotifications(CocoaNotifications&&) = delete;
  CocoaNotifications& operator=(CocoaNotifications&&) = delete;

  /// Hands \a spec to the notification center; from any thread.
  void show(const extension::NotificationSpec& spec);
  /// show(); macOS names the sender by the bundle, so \a app_id is not used.
  [[nodiscard]] std::expected<void, Error> notify(
      const extension::NotificationSpec& spec,
      std::string_view app_id) override;

  // For tests
  /// Acts as the user clicking the notification \a identifier: its on_click
  /// goes to its target.
  static void clicked(const std::string& identifier);
  /// Keeps what a click on \a identifier sends, as show() does.
  static void remember(const std::string& identifier,
                       const extension::NotificationSpec& spec);

 private:
  CocoaNotifications() = default;
};

}  // namespace ngui::platform::details
