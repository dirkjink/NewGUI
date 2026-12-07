/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// The desktop's notifications on Linux (module P5): the Desktop
// Notifications Specification of freedesktop.org, org.freedesktop.Notifications
// on the session bus, through the system's libdbus (Dbus.h).


#include <expected>
#include <memory>
#include <string_view>

#include <libngui/Error.hpp>
#include <libngui/platform/Platform.hpp>


namespace ngui::platform::sdl3 {


/*!	A connection of its own to the session bus, with a thread that sends
	the notifications and hears the clicks: a click ("default" action)
	sends the notification's onClick to its target. */
class DbusNotifications {
public:
	static	std::expected<std::unique_ptr<DbusNotifications>, Error> Create();
									/*!< Connects; NotSupported without libdbus or a
										session bus (DBUS_SESSION_BUS_ADDRESS or
										$XDG_RUNTIME_DIR/bus). */
								~DbusNotifications();
									/*!< Ends the thread and the connection. */

			std::expected<void, Error> Show(const NotificationSpec& spec,
									std::string_view desktopEntry = {});
									/*!< Sends \a spec on the thread, at once, with the
										application's ID \a desktopEntry as the hint
										desktop-entry (none if empty); from any thread.
										IoError once the connection is lost (the session bus
										went away). */
			bool				IsConnected() const;
									/*!< False once the connection is lost; a new
										instance connects anew. */

private:
			struct Impl;

	explicit					DbusNotifications(std::unique_ptr<Impl> impl);

			std::unique_ptr<Impl> fImpl;
};


} // namespace ngui::platform::sdl3
