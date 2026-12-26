// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The system's libdbus on Linux, loaded with dlopen() as SDL loads it;
// NewGUI builds against its headers only. For the desktop's notifications,
// its accent color and its setting for interface sounds.

#include <libngui/error.hpp>

#include <dbus/dbus.h>

#include <expected>

namespace ngui::platform::details::dbus {

/// The functions of libdbus NewGUI needs, from libdbus-1.so.3.
struct Library {
  void* library = nullptr;
  void (*error_init)(DBusError*) = nullptr;
  void (*error_free)(DBusError*) = nullptr;
  DBusConnection* (*bus_get_private)(DBusBusType, DBusError*) = nullptr;
  void (*bus_add_match)(DBusConnection*, const char*, DBusError*) = nullptr;
  void (*connection_close)(DBusConnection*) = nullptr;
  void (*connection_unref)(DBusConnection*) = nullptr;
  void (*set_exit_on_disconnect)(DBusConnection*, dbus_bool_t) = nullptr;
  dbus_bool_t (*read_write)(DBusConnection*, int) = nullptr;
  DBusMessage* (*pop_message)(DBusConnection*) = nullptr;
  dbus_bool_t (*send)(DBusConnection*, DBusMessage*, dbus_uint32_t*) = nullptr;
  void (*flush)(DBusConnection*) = nullptr;
  dbus_uint32_t (*get_reply_serial)(DBusMessage*) = nullptr;
  DBusMessage* (*send_with_reply_and_block)(DBusConnection*, DBusMessage*, int,
                                            DBusError*) = nullptr;
  DBusMessage* (*new_method_call)(const char*, const char*, const char*,
                                  const char*) = nullptr;
  void (*message_unref)(DBusMessage*) = nullptr;
  dbus_bool_t (*is_signal)(DBusMessage*, const char*, const char*) = nullptr;
  dbus_bool_t (*get_args)(DBusMessage*, DBusError*, int, ...) = nullptr;
  void (*iter_init_append)(DBusMessage*, DBusMessageIter*) = nullptr;
  dbus_bool_t (*append_basic)(DBusMessageIter*, int, const void*) = nullptr;
  dbus_bool_t (*append_fixed_array)(DBusMessageIter*, int, const void*,
                                    int) = nullptr;
  dbus_bool_t (*open_container)(DBusMessageIter*, int, const char*,
                                DBusMessageIter*) = nullptr;
  dbus_bool_t (*close_container)(DBusMessageIter*, DBusMessageIter*) = nullptr;
  dbus_bool_t (*iter_init)(DBusMessage*, DBusMessageIter*) = nullptr;
  int (*iter_arg_type)(DBusMessageIter*) = nullptr;
  void (*iter_recurse)(DBusMessageIter*, DBusMessageIter*) = nullptr;
  void (*iter_get_basic)(DBusMessageIter*, void*) = nullptr;
  dbus_bool_t (*iter_next)(DBusMessageIter*) = nullptr;
};

/// libdbus, loaded on first use; nullptr without it (or with one that lacks a
/// function).
const Library* load();

/// A private connection to the session bus that does not end the process when
/// it closes; not_supported without libdbus or without a session bus to connect
/// to (DBUS_SESSION_BUS_ADDRESS or $XDG_RUNTIME_DIR/bus; libdbus would
/// otherwise try to launch one through X11).
[[nodiscard]] std::expected<DBusConnection*, Error> connect_session(
    const Library& dbus);

/// Asks the desktop's portal for the setting \a key of \a name (Read of
/// org.freedesktop.portal.Settings) and waits at most \a timeout_ms for the
/// answer, whose value comes in two variants; the caller releases it
/// (message_unref()). nullptr if there is no portal, no such setting or no
/// answer.
[[nodiscard]] DBusMessage* read_portal_setting(const Library& dbus,
                                               DBusConnection* connection,
                                               const char* name,
                                               const char* key, int timeout_ms);

}  // namespace ngui::platform::details::dbus
