// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// GNOME's "Interface Text" and "Monospace Text" (org.gnome.desktop.interface
// font-name and monospace-font-name), which the desktop's portal passes on
// (org.freedesktop.portal.Settings). A desktop that does not know the keys
// answers with an error: no names.

#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/linux/private/dbus.hpp>
#include <libngui/platform/sdl3/linux/private/font_description.hpp>
#include <libngui/platform/sdl3/private/system_fonts.hpp>

#include <chrono>
#include <string>

namespace ngui::platform::details {

namespace {

using SteadyClock = std::chrono::steady_clock;

// how long the portal may take to answer; it may be started for the call
constexpr int read_timeout_ms = 1000;

// The string in \a reply inside as many variants as it comes in; empty for
// another value.
std::string string_of(const dbus::Library& dbus, DBusMessage* reply) {
  DBusMessageIter iter;
  if (dbus.iter_init(reply, &iter) == 0U) {
    return {};
  }
  while (dbus.iter_arg_type(&iter) == DBUS_TYPE_VARIANT) {
    DBusMessageIter inner;
    dbus.iter_recurse(&iter, &inner);
    iter = inner;
  }
  if (dbus.iter_arg_type(&iter) != DBUS_TYPE_STRING) {
    return {};
  }
  const char* text = nullptr;
  dbus.iter_get_basic(&iter, static_cast<void*>(&text));
  return text != nullptr ? text : "";
}

std::string read_font(const dbus::Library& dbus, DBusConnection* connection,
                      const char* key) {
  DBusMessage* reply = dbus::read_portal_setting(
      dbus, connection, "org.gnome.desktop.interface", key, read_timeout_ms);
  if (reply == nullptr) {
    return {};
  }
  const std::string description = string_of(dbus, reply);
  dbus.message_unref(reply);
  return name_of_font_description(description);
}

}  // namespace

extension::SystemFontNames read_system_fonts() {
  const dbus::Library* dbus = dbus::load();
  if (dbus == nullptr) {
    return {};
  }
  const auto connected = dbus::connect_session(*dbus);
  if (!connected.has_value()) {
    return {};
  }
  extension::SystemFontNames names;
  const SteadyClock::time_point begin = SteadyClock::now();
  names.plain = read_font(*dbus, *connected, "font-name");
  // a portal that hangs is not waited for twice
  if (SteadyClock::now() - begin < std::chrono::milliseconds(read_timeout_ms)) {
    names.fixed = read_font(*dbus, *connected, "monospace-font-name");
  }
  dbus->connection_close(*connected);
  dbus->connection_unref(*connected);
  return names;
}

}  // namespace ngui::platform::details
