// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/linux/private/dbus.hpp>

#include <libngui/error.hpp>
#include <libngui/private/foundation/environment.hpp>
#include <libngui/private/foundation/library_symbols.hpp>

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include <dlfcn.h>

namespace ngui::platform::details::dbus {

namespace {

bool bind(Library& dbus) {
  dbus.library = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
  if (dbus.library == nullptr) {
    return false;
  }
  ngui::details::SymbolBinder bind(dbus.library);
  bind(dbus.error_init, "dbus_error_init");
  bind(dbus.error_free, "dbus_error_free");
  bind(dbus.bus_get_private, "dbus_bus_get_private");
  bind(dbus.bus_add_match, "dbus_bus_add_match");
  bind(dbus.connection_close, "dbus_connection_close");
  bind(dbus.connection_unref, "dbus_connection_unref");
  bind(dbus.set_exit_on_disconnect, "dbus_connection_set_exit_on_disconnect");
  bind(dbus.read_write, "dbus_connection_read_write");
  bind(dbus.pop_message, "dbus_connection_pop_message");
  bind(dbus.send, "dbus_connection_send");
  bind(dbus.flush, "dbus_connection_flush");
  bind(dbus.get_reply_serial, "dbus_message_get_reply_serial");
  bind(dbus.send_with_reply_and_block,
       "dbus_connection_send_with_reply_and_block");
  bind(dbus.new_method_call, "dbus_message_new_method_call");
  bind(dbus.message_unref, "dbus_message_unref");
  bind(dbus.is_signal, "dbus_message_is_signal");
  bind(dbus.get_args, "dbus_message_get_args");
  bind(dbus.iter_init_append, "dbus_message_iter_init_append");
  bind(dbus.append_basic, "dbus_message_iter_append_basic");
  bind(dbus.append_fixed_array, "dbus_message_iter_append_fixed_array");
  bind(dbus.open_container, "dbus_message_iter_open_container");
  bind(dbus.close_container, "dbus_message_iter_close_container");
  bind(dbus.iter_init, "dbus_message_iter_init");
  bind(dbus.iter_arg_type, "dbus_message_iter_get_arg_type");
  bind(dbus.iter_recurse, "dbus_message_iter_recurse");
  bind(dbus.iter_get_basic, "dbus_message_iter_get_basic");
  bind(dbus.iter_next, "dbus_message_iter_next");
  return bind.complete();
}

bool has_session_bus() {
  if (ngui::details::environment_variable("DBUS_SESSION_BUS_ADDRESS")
          .has_value()) {
    return true;
  }
  const std::optional<std::string> runtime =
      ngui::details::environment_variable("XDG_RUNTIME_DIR");
  std::error_code error;
  return runtime.has_value() &&
         std::filesystem::exists(*runtime + "/bus", error);
}

}  // namespace

const Library* load() {
  static const Library* const library = [] -> const Library* {
    static Library functions;
    return bind(functions) ? &functions : nullptr;
  }();
  return library;
}

std::expected<DBusConnection*, Error> connect_session(const Library& dbus) {
  if (!has_session_bus()) {
    return failure(ErrorCode::not_supported, "no session bus");
  }
  DBusError error;
  dbus.error_init(&error);
  DBusConnection* connection = dbus.bus_get_private(DBUS_BUS_SESSION, &error);
  if (connection == nullptr) {
    const std::string message =
        error.message != nullptr ? error.message : "no session bus";
    dbus.error_free(&error);
    return failure(ErrorCode::not_supported, message);
  }
  dbus.error_free(&error);
  dbus.set_exit_on_disconnect(connection, FALSE);
  return connection;
}

DBusMessage* read_portal_setting(const Library& dbus,
                                 DBusConnection* connection, const char* name,
                                 const char* key, int timeout_ms) {
  DBusMessage* call = dbus.new_method_call(
      "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
      "org.freedesktop.portal.Settings", "Read");
  if (call == nullptr) {
    return nullptr;
  }
  DBusMessageIter args;
  dbus.iter_init_append(call, &args);
  (void)dbus.append_basic(&args, DBUS_TYPE_STRING,
                          static_cast<const void*>(&name));
  (void)dbus.append_basic(&args, DBUS_TYPE_STRING,
                          static_cast<const void*>(&key));
  DBusError error;
  dbus.error_init(&error);
  DBusMessage* reply =
      dbus.send_with_reply_and_block(connection, call, timeout_ms, &error);
  dbus.message_unref(call);
  dbus.error_free(&error);
  return reply;
}

}  // namespace ngui::platform::details::dbus
