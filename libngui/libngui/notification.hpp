/*
 * Copyright 2010-2017, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Notification: a message shown by the desktop's notification service.

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ngui {

/// How a notification matters (Haiku's notification_type).
enum class NotificationType : std::uint8_t {
  information,  ///< B_INFORMATION_NOTIFICATION: something to know.
  important,    ///< B_IMPORTANT_NOTIFICATION: something to see soon.
  error,        ///< B_ERROR_NOTIFICATION: something that went wrong.
  progress      ///< B_PROGRESS_NOTIFICATION: how far a task has come.
};

/// A notification of the system (Haiku's BNotification): a headline,
/// a text and an icon that the system shows outside the application's windows
/// for a while, in a group; one of type Progress with how far a task has come.
/// send() hands it to the platform's notifications, the desktop's own. On
/// macOS only a program in an application bundle has them; without one send()
/// fails with not_supported.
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
/// application's icon. Strings are UTF-8; send() replaces bytes that are no
/// UTF-8 with U+FFFD (the replacement character).
class LIBNGUI_EXPORT Notification {
 public:
  /// An empty notification of \a type, from the running application.
  /// \param type How the notification matters; also picks its default icon.
  explicit Notification(NotificationType type);
  /// A copy, with a copy of the icon.
  /// \param other The notification to copy.
  Notification(const Notification& other);
  /// Becomes a copy of \a other.
  /// \param other The notification to copy, with its icon.
  /// \return This notification.
  Notification& operator=(const Notification& other);
  /// Takes over \a other.
  /// \param other The notification to take over.
  Notification(Notification&& other) noexcept;
  /// Takes over \a other.
  /// \param other The notification to take over.
  /// \return This notification.
  Notification& operator=(Notification&& other) noexcept;
  /// Default.
  ~Notification();

  /// The signature of the application that made it, empty without one.
  /// \return The application's MIME signature; empty without one.
  [[nodiscard]] const std::string& source_signature() const;
  /// The application's name: the end of its signature
  /// ("application/x-vnd.example-mail" gives "example-mail").
  /// \return The name; empty without a signature.
  [[nodiscard]] const std::string& source_name() const;
  /// How it matters.
  /// \return The type given to the constructor.
  [[nodiscard]] NotificationType type() const;

  /// The group it shows in, empty for the application's.
  /// \return The group, UTF-8; empty for the application's.
  [[nodiscard]] const std::string& group() const;
  /// Sets the group.
  /// \param group The group, UTF-8; empty for the application's.
  void set_group(std::string_view group);
  /// The headline.
  /// \return The headline, UTF-8; empty if none was set.
  [[nodiscard]] const std::string& title() const;
  /// Sets the headline.
  /// \param title The headline, UTF-8.
  void set_title(std::string_view title);
  /// The text.
  /// \return The text, UTF-8; empty if none was set.
  [[nodiscard]] const std::string& content() const;
  /// Sets the text.
  /// \param content The text, UTF-8.
  void set_content(std::string_view content);
  /// Its id: sent again with the same id, it takes the place of the one shown
  /// before (a progress, say).
  /// \return The id; empty if none was set.
  [[nodiscard]] const std::string& message_id() const;
  /// Sets the id; empty for a new notification each time.
  /// \param id The id; empty for a new notification each time.
  void set_message_id(std::string_view id);
  /// How far the task has come, from 0 to 1 (type Progress).
  /// \return The progress in `[0, 1]`; 0 if none was set.
  [[nodiscard]] float progress() const;
  /// Sets the progress, limited to 0 to 1.
  /// \param progress The progress; values outside `[0, 1]` are clamped,
  /// NaN becomes 0.
  void set_progress(float progress);

  /// What a click sends to the application, nullptr for none.
  /// \return The message, owned by this notification; nullptr for none.
  [[nodiscard]] const Message* on_click_message() const;
  /// NewGUI: a click on it sends a copy of \a message to the application
  /// (app_messenger()); nullptr for none, as set_icon() takes its icon
  /// (clear_on_click_message() did that before; API consistency finding 62).
  /// \param message The message to send on a click; copied, not taken over;
  /// nullptr for none.
  void set_on_click_message(const Message* message);

  /// The icon, nullptr for none (send() then shows Haiku's notification icon of
  /// the type).
  /// \return The icon, owned by this notification; nullptr for none.
  [[nodiscard]] const gfx::Bitmap* icon() const;
  /// Takes a copy of \a icon; nullptr for none. invalid_argument for an invalid
  /// bitmap and for one of more than 4096 × 4096 pixels (16,777,216), on every
  /// platform: the most that reaches the desktop's notification service on
  /// Linux, kept everywhere so that a program behaves alike.
  /// \param icon The icon to copy; not taken over; nullptr removes the icon.
  /// \return Nothing on success; ErrorCode::invalid_argument for an invalid
  /// bitmap or one with too many pixels, which leaves the icon unchanged.
  [[nodiscard]] std::expected<void, Error> set_icon(const gfx::Bitmap* icon);

  /// Hands it to the system's notifications, to show for \a timeout
  /// (std::nullopt: as long as the system likes). not_supported without a
  /// platform that has them, or without a running application. From any
  /// thread, at any time: once the application's run() is ending,
  /// not_supported as well.
  /// \param timeout How long to show it (shown to the system in
  /// milliseconds); std::nullopt, the default, for as long as the system likes
  /// (NewGUI: a negative one meant that before; now it is a programming error,
  /// asserted and taken as 0, API consistency finding 61).
  /// \return Nothing on success; ErrorCode::not_supported without a running
  /// application or a platform with notifications, else the platform's
  /// error.
  [[nodiscard]] std::expected<void, Error> send(
      std::optional<Clock::Time> timeout = std::nullopt) const;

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
