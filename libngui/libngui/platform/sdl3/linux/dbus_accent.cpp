/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The accent color on Linux: the desktop's portal says it as three doubles
// in sRGB, each within 0 and 1, any outside meaning none (XDG Desktop Portal,
// org.freedesktop.portal.Settings, org.freedesktop.appearance accent-color),
// and signals its change (SettingChanged). A connection of its own to the
// session bus, with a thread that hears the signal.

#include <libngui/gfx/color.hpp>
#include <libngui/platform/sdl3/linux/private/dbus.hpp>
#include <libngui/platform/sdl3/private/system_accent.hpp>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>
#include <utility>

namespace ngui::platform::details {

namespace {

constexpr const char* portal = "org.freedesktop.portal.Desktop";
constexpr const char* portal_path = "/org/freedesktop/portal/desktop";
constexpr const char* settings_interface = "org.freedesktop.portal.Settings";
constexpr const char* appearance_namespace = "org.freedesktop.appearance";
constexpr const char* accent_key = "accent-color";
// how long the portal may take to answer; it may be started for the call
constexpr int read_timeout_ms = 1000;

// The color of a value (ddd), inside as many variants as it comes in (read()
// wraps it twice); std::nullopt for another value or a component outside 0
// to 1.
std::optional<gfx::Color> color_of(const dbus::Library& dbus,
                                   DBusMessageIter* value) {
  DBusMessageIter iter = *value;
  while (dbus.iter_arg_type(&iter) == DBUS_TYPE_VARIANT) {
    DBusMessageIter inner;
    dbus.iter_recurse(&iter, &inner);
    iter = inner;
  }
  if (dbus.iter_arg_type(&iter) != DBUS_TYPE_STRUCT) {
    return std::nullopt;
  }
  DBusMessageIter fields;
  dbus.iter_recurse(&iter, &fields);
  std::array<double, 3> rgb{};
  for (double& component : rgb) {
    if (dbus.iter_arg_type(&fields) != DBUS_TYPE_DOUBLE) {
      return std::nullopt;
    }
    dbus.iter_get_basic(&fields, &component);
    if (!(component >= 0.0 && component <= 1.0)) {
      return std::nullopt;
    }
    (void)dbus.iter_next(&fields);
  }
  const auto byte = [](double component) {
    return static_cast<std::uint8_t>(std::lround(component * 255.0));
  };
  return gfx::Color::from_rgba8(byte(rgb[0]), byte(rgb[1]), byte(rgb[2]), 255);
}

class DbusAccent final : public SystemAccent {
 public:
  DbusAccent(const dbus::Library& dbus, DBusConnection* connection,
             Changed changed)
      : dbus_(dbus), connection_(connection), changed_(std::move(changed)) {
    color_ = read();
    // The system may refuse a thread: the color stays the one read now, and
    // its changes are not heard. Nothing is thrown out of the constructor,
    // whose callers return no error (Platform::accent_color()).
    try {
      thread_ = std::thread([this] { run(); });
    } catch (const std::system_error&) {
      thread_ = std::thread();
    }
  }

  ~DbusAccent() override {
    stop_ = true;
    if (thread_.joinable()) {
      thread_.join();
    }
    dbus_.connection_close(connection_);
    dbus_.connection_unref(connection_);
  }
  DbusAccent(const DbusAccent&) = delete;
  DbusAccent& operator=(const DbusAccent&) = delete;
  DbusAccent(DbusAccent&&) = delete;
  DbusAccent& operator=(DbusAccent&&) = delete;

  [[nodiscard]] std::optional<gfx::Color> color() const override {
    const std::scoped_lock lock(lock_);
    return color_;
  }

 private:
  // Read(namespace, key) of the portal, answered while starting.
  std::optional<gfx::Color> read() {
    DBusMessage* call =
        dbus_.new_method_call(portal, portal_path, settings_interface, "Read");
    if (call == nullptr) {
      return std::nullopt;
    }
    DBusMessageIter args;
    dbus_.iter_init_append(call, &args);
    (void)dbus_.append_basic(&args, DBUS_TYPE_STRING,
                             static_cast<const void*>(&appearance_namespace));
    (void)dbus_.append_basic(&args, DBUS_TYPE_STRING,
                             static_cast<const void*>(&accent_key));
    DBusError error;
    dbus_.error_init(&error);
    DBusMessage* reply = dbus_.send_with_reply_and_block(
        connection_, call, read_timeout_ms, &error);
    dbus_.message_unref(call);
    dbus_.error_free(&error);
    if (reply == nullptr) {
      return std::nullopt;
    }
    std::optional<gfx::Color> color;
    DBusMessageIter value;
    if (dbus_.iter_init(reply, &value) != 0U) {
      color = color_of(dbus_, &value);
    }
    dbus_.message_unref(reply);
    return color;
  }

  void run() {
    while (!stop_) {
      if (dbus_.read_write(connection_, 50) == 0U) {
        break;
      }
      while (DBusMessage* message = dbus_.pop_message(connection_)) {
        received(message);
        dbus_.message_unref(message);
      }
    }
  }

  // SettingChanged(namespace, key, value) of the accent color.
  void received(DBusMessage* message) {
    if (dbus_.is_signal(message, settings_interface, "SettingChanged") == 0U) {
      return;
    }
    DBusMessageIter args;
    if (dbus_.iter_init(message, &args) == 0U) {
      return;
    }
    std::array<const char*, 2> strings{};
    for (const char*& text : strings) {
      if (dbus_.iter_arg_type(&args) != DBUS_TYPE_STRING) {
        return;
      }
      dbus_.iter_get_basic(&args, static_cast<void*>(&text));
      (void)dbus_.iter_next(&args);
    }
    if (std::strcmp(strings[0], appearance_namespace) != 0 ||
        std::strcmp(strings[1], accent_key) != 0) {
      return;
    }
    const std::optional<gfx::Color> color = color_of(dbus_, &args);
    {
      const std::scoped_lock lock(lock_);
      if (color_ == color) {
        return;
      }
      color_ = color;
    }
    changed_();
  }

  const dbus::Library& dbus_;
  DBusConnection* connection_;
  Changed changed_;
  mutable std::mutex lock_;
  std::optional<gfx::Color> color_;
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

}  // namespace

std::unique_ptr<SystemAccent> create_system_accent(
    SystemAccent::Changed changed) {
  const dbus::Library* dbus = dbus::load();
  if (dbus == nullptr) {
    return nullptr;
  }
  auto connected = dbus::connect_session(*dbus);
  if (!connected.has_value()) {
    return nullptr;
  }
  DBusError error;
  dbus->error_init(&error);
  dbus->bus_add_match(
      *connected,
      "type='signal',interface='org.freedesktop.portal.Settings',"
      "member='SettingChanged',"
      "arg0='org.freedesktop.appearance',arg1='accent-color'",
      &error);
  dbus->error_free(&error);
  return std::make_unique<DbusAccent>(*dbus, *connected, std::move(changed));
}

}  // namespace ngui::platform::details
