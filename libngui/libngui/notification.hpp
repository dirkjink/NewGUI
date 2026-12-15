/*
 * Copyright 2010-2017, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Notification: a message shown by the desktop's notification service.

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/message.hpp>

namespace ngui {

/// How a notification matters (Haiku's notification_type).
enum class NotificationType : std::uint8_t {
  information,  ///< B_INFORMATION_NOTIFICATION: something to know.
  important,    ///< B_IMPORTANT_NOTIFICATION: something to see soon.
  error,        ///< B_ERROR_NOTIFICATION: something that went wrong.
  progress      ///< B_PROGRESS_NOTIFICATION: how far a task has come.
};

/// A notification of the system (module P5, Haiku's BNotification): a headline,
/// a text and an icon that the system shows outside the application's windows
/// for a while, in a group; one of type Progress with how far a task has come.
/// send() hands it to the platform's notifications: those of the desktop over
/// D-Bus on Linux.
///
/// Differences to Haiku: no archiving; instead of starting an application or
/// opening files (OnClickApp(), OnClickFile(), OnClickRef(), OnClickArg()), a
/// click sends a message to the application (set_on_click_message()), as the
/// user may have clicked long after; send() takes the time it shows as a
/// Clock::Time and returns an Error instead of a status_t. source_name() is the
/// end of the application's signature. Without an icon of its own a
/// notification shows Haiku's notification icon of its type (Notify_Notice for
/// information and progress, Notify_Achtung for important ones, Notify_Danger
/// for errors; 64 × 64, with a vector icon renderer) where Haiku shows the
/// application's icon. Strings are UTF-8.
class LIBNGUI_EXPORT Notification {
 public:
  /// An empty notification of \a type, from the running application.
  explicit Notification(NotificationType type);
  /// A copy, with a copy of the icon.
  Notification(const Notification& other);
  /// Becomes a copy of \a other.
  Notification& operator=(const Notification& other);
  /// Takes over \a other.
  Notification(Notification&& other) noexcept;
  /// Takes over \a other.
  Notification& operator=(Notification&& other) noexcept;
  /// Default.
  ~Notification();

  /// The signature of the application that made it, empty without one.
  [[nodiscard]] const std::string& source_signature() const;
  /// The application's name: the end of its signature
  /// ("application/x-vnd.example-mail" gives "example-mail").
  [[nodiscard]] const std::string& source_name() const;
  /// How it matters.
  [[nodiscard]] NotificationType type() const;

  /// The group it shows in, empty for the application's.
  [[nodiscard]] const std::string& group() const;
  /// Sets the group.
  void set_group(std::string_view group);
  /// The headline.
  [[nodiscard]] const std::string& title() const;
  /// Sets the headline.
  void set_title(std::string_view title);
  /// The text.
  [[nodiscard]] const std::string& content() const;
  /// Sets the text.
  void set_content(std::string_view content);
  /// Its id: sent again with the same id, it takes the place of the one shown
  /// before (a progress, say).
  [[nodiscard]] const std::string& message_id() const;
  /// Sets the id; empty for a new notification each time.
  void set_message_id(std::string_view id);
  /// How far the task has come, from 0 to 1 (type Progress).
  [[nodiscard]] float progress() const;
  /// Sets the progress, limited to 0 to 1.
  void set_progress(float progress);

  /// What a click sends to the application, nullptr for none.
  [[nodiscard]] const Message* on_click_message() const;
  /// NewGUI: a click on it sends \a message to the application
  /// (app_messenger()).
  void set_on_click_message(const Message& message);
  /// NewGUI: no message for a click.
  void clear_on_click_message();

  /// The icon, nullptr for none (send() then shows Haiku's notification icon of
  /// the type).
  [[nodiscard]] const gfx::Bitmap* icon() const;
  /// Takes a copy of \a icon; nullptr for none. invalid_argument for an invalid
  /// bitmap.
  std::expected<void, Error> set_icon(const gfx::Bitmap* icon);

  /// Hands it to the system's notifications, to show for \a timeout (negative:
  /// as long as the system likes). not_supported without a platform that has
  /// them, or without a running application. From any thread, at any time: once
  /// the application's run() is ending, not_supported as well.
  [[nodiscard]] std::expected<void, Error> send(
      Clock::Time timeout = Clock::Time(-1)) const;

 private:
  NotificationType type_;
  std::string source_signature_;
  std::string source_name_;
  std::string group_;
  std::string title_;
  std::string content_;
  std::string id_;
  float progress_ = 0;
  std::optional<Message> on_click_;
  std::unique_ptr<gfx::Bitmap> icon_;
};

}  // namespace ngui
