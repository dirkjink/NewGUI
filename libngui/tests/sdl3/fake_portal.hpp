// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The desktop's portal on Linux, as far as NewGUI and SDL ask it:
// org.freedesktop.portal.Settings on org.freedesktop.portal.Desktop,
// read() of org.freedesktop.appearance's color-scheme (1 dark, 2 light) and
// accent-color (three doubles), and SettingChanged when the user changes
// one; and read() of org.gnome.desktop.sound's event-sounds (a boolean). On
// a session bus of the test's own; answers on a thread of its own,
// since SDL and NewGUI ask while the application starts.

#include <dbus/dbus.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace ngui::test {

class FakePortal {
 public:
  using Rgb = std::array<double, 3>;

  explicit FakePortal(std::uint32_t scheme,
                      std::optional<Rgb> accent = std::nullopt)
      : scheme_(scheme), accent_(accent) {
    DBusError error;
    dbus_error_init(&error);
    connection_ = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
    dbus_error_free(&error);
    if (connection_ == nullptr) {
      return;
    }
    dbus_connection_set_exit_on_disconnect(connection_, FALSE);
    owner_ =
        dbus_bus_request_name(connection_, "org.freedesktop.portal.Desktop",
                              DBUS_NAME_FLAG_DO_NOT_QUEUE,
                              &error) == DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER;
    dbus_error_free(&error);
    if (owner_) {
      thread_ = std::thread([this] { serve(); });
    }
  }

  ~FakePortal() {
    stop_ = true;
    if (thread_.joinable()) {
      thread_.join();
    }
    if (connection_ != nullptr) {
      dbus_connection_close(connection_);
      dbus_connection_unref(connection_);
    }
  }

  FakePortal(const FakePortal&) = delete;
  FakePortal& operator=(const FakePortal&) = delete;
  FakePortal(FakePortal&&) = delete;
  FakePortal& operator=(FakePortal&&) = delete;

  // Whether the test's portal owns the name (no real one runs).
  [[nodiscard]] bool is_owner() const { return owner_; }

  // The user switches the system to \a scheme: SettingChanged.
  void switch_scheme(std::uint32_t scheme) {
    const std::scoped_lock lock(lock_);
    scheme_ = scheme;
    pending_.push_back(Change::scheme);
  }

  // The user chooses \a accent, or none (-1 for each component, outside 0
  // to 1 as the portal says it): SettingChanged.
  void set_accent(std::optional<Rgb> accent) {
    const std::scoped_lock lock(lock_);
    accent_ = accent;
    pending_.push_back(Change::accent);
  }

  // The portal sends an accent color that is no color: a string when
  // \a as_struct is false, else a struct of three strings
  // (SettingChanged).
  void send_malformed_accent(bool as_struct) {
    const std::scoped_lock lock(lock_);
    pending_.push_back(as_struct ? Change::struct_of_strings : Change::string);
  }

  // Leaves the next \a count Reads of the accent color unanswered, as a
  // portal that hangs would: the caller's call times out.
  void ignore_accent_reads(int count) {
    const std::scoped_lock lock(lock_);
    ignored_reads_ = count;
  }

  // GNOME's setting for interface sounds; not found until it is set.
  void set_event_sounds(bool on) {
    const std::scoped_lock lock(lock_);
    event_sounds_ = on;
  }

  // GNOME's interface and monospaced font, each with its size; not found until
  // they are set.
  void set_fonts(const std::string& plain, const std::string& fixed) {
    const std::scoped_lock lock(lock_);
    fonts_ = std::pair(plain, fixed);
  }

  // How many Reads of the accent color came, answered or not.
  [[nodiscard]] int accent_reads() const { return accent_reads_; }

 private:
  static constexpr const char* settings = "org.freedesktop.portal.Settings";

  enum class Change { scheme, accent, string, struct_of_strings, sounds };

  void serve() {
    while (!stop_) {
      (void)dbus_connection_read_write(connection_, 20);
      while (DBusMessage* message = dbus_connection_pop_message(connection_)) {
        if (dbus_message_is_method_call(message, settings, "Read") != 0U) {
          answer(message);
        }
        dbus_message_unref(message);
      }
      std::deque<Change> pending;
      {
        const std::scoped_lock lock(lock_);
        pending.swap(pending_);
      }
      for (const Change change : pending) {
        changed(change);
      }
    }
  }

  // A value of \a change in \a iter: u for the scheme, (ddd) for the accent.
  void append_value(DBusMessageIter* iter, Change change) {
    const std::scoped_lock lock(lock_);
    DBusMessageIter value;
    if (change == Change::scheme) {
      const dbus_uint32_t scheme = scheme_;
      (void)dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "u",
                                             &value);
      (void)dbus_message_iter_append_basic(&value, DBUS_TYPE_UINT32, &scheme);
    } else if (change == Change::sounds) {
      const dbus_bool_t on = event_sounds_.value_or(true) ? TRUE : FALSE;
      (void)dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "b",
                                             &value);
      (void)dbus_message_iter_append_basic(&value, DBUS_TYPE_BOOLEAN, &on);
    } else if (change == Change::string) {
      const char* text = "blue";
      (void)dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "s",
                                             &value);
      (void)dbus_message_iter_append_basic(&value, DBUS_TYPE_STRING,
                                           static_cast<const void*>(&text));
    } else if (change == Change::struct_of_strings) {
      const char* text = "0.5";
      DBusMessageIter fields;
      (void)dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "(sss)",
                                             &value);
      (void)dbus_message_iter_open_container(&value, DBUS_TYPE_STRUCT, nullptr,
                                             &fields);
      for (int i = 0; i < 3; i++) {
        (void)dbus_message_iter_append_basic(&fields, DBUS_TYPE_STRING,
                                             static_cast<const void*>(&text));
      }
      (void)dbus_message_iter_close_container(&value, &fields);
    } else {
      const Rgb rgb = accent_.value_or(Rgb{-1, -1, -1});
      DBusMessageIter fields;
      (void)dbus_message_iter_open_container(iter, DBUS_TYPE_VARIANT, "(ddd)",
                                             &value);
      (void)dbus_message_iter_open_container(&value, DBUS_TYPE_STRUCT, nullptr,
                                             &fields);
      for (const double component : rgb) {
        (void)dbus_message_iter_append_basic(&fields, DBUS_TYPE_DOUBLE,
                                             &component);
      }
      (void)dbus_message_iter_close_container(&value, &fields);
    }
    (void)dbus_message_iter_close_container(iter, &value);
  }

  // The setting \a key of \a name as one of the fonts; std::nullopt for
  // another one or before set_fonts().
  std::optional<std::string> font_setting(std::string_view name,
                                          std::string_view key) {
    const std::scoped_lock lock(lock_);
    if (!fonts_.has_value() || name != "org.gnome.desktop.interface") {
      return std::nullopt;
    }
    if (key == "font-name") {
      return fonts_->first;
    }
    return key == "monospace-font-name" ? std::optional(fonts_->second)
                                        : std::nullopt;
  }

  // Answers \a call with \a text in a variant in a variant.
  void answer_text(DBusMessage* call, const std::string& text) {
    DBusMessage* reply = dbus_message_new_method_return(call);
    const char* value = text.c_str();
    DBusMessageIter args;
    DBusMessageIter outer;
    DBusMessageIter inner;
    dbus_message_iter_init_append(reply, &args);
    (void)dbus_message_iter_open_container(&args, DBUS_TYPE_VARIANT, "v",
                                           &outer);
    (void)dbus_message_iter_open_container(&outer, DBUS_TYPE_VARIANT, "s",
                                           &inner);
    (void)dbus_message_iter_append_basic(&inner, DBUS_TYPE_STRING,
                                         static_cast<const void*>(&value));
    (void)dbus_message_iter_close_container(&outer, &inner);
    (void)dbus_message_iter_close_container(&args, &outer);
    (void)dbus_connection_send(connection_, reply, nullptr);
    dbus_message_unref(reply);
    dbus_connection_flush(connection_);
  }

  // Read(namespace, key) answers the value in a variant in a variant; an
  // accent color nobody chose is not found, as a desktop without one says.
  void answer(DBusMessage* call) {
    const char* name = nullptr;
    const char* key = nullptr;
    DBusError error;
    dbus_error_init(&error);
    // D-Bus reads the arguments into a list of type and pointer pairs
    const bool read =
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
        dbus_message_get_args(call, &error, DBUS_TYPE_STRING, &name,
                              DBUS_TYPE_STRING, &key, DBUS_TYPE_INVALID) != 0U;
    dbus_error_free(&error);
    if (read) {
      if (const auto font = font_setting(name, key); font.has_value()) {
        answer_text(call, *font);
        return;
      }
    }
    const bool scheme = read && std::strcmp(key, "color-scheme") == 0;
    const bool accent = read && std::strcmp(key, "accent-color") == 0;
    bool chosen = false;
    bool sounds = false;
    {
      const std::scoped_lock lock(lock_);
      chosen = accent_.has_value();
      sounds = read && event_sounds_.has_value() &&
               std::strcmp(name, "org.gnome.desktop.sound") == 0 &&
               std::strcmp(key, "event-sounds") == 0;
      if (accent) {
        ++accent_reads_;
        if (ignored_reads_ > 0) {
          ignored_reads_--;
          return;
        }
      }
    }
    DBusMessage* reply = nullptr;
    if (sounds ||
        (read && std::strcmp(name, "org.freedesktop.appearance") == 0 &&
         (scheme || (accent && chosen)))) {
      reply = dbus_message_new_method_return(call);
      DBusMessageIter args;
      DBusMessageIter outer;
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_open_container(&args, DBUS_TYPE_VARIANT, "v",
                                             &outer);
      Change value = scheme ? Change::scheme : Change::accent;
      if (sounds) {
        value = Change::sounds;
      }
      append_value(&outer, value);
      (void)dbus_message_iter_close_container(&args, &outer);
    } else {
      reply =
          dbus_message_new_error(call, "org.freedesktop.portal.Error.NotFound",
                                 "Requested setting not found");
    }
    (void)dbus_connection_send(connection_, reply, nullptr);
    dbus_message_unref(reply);
    dbus_connection_flush(connection_);
  }

  void changed(Change change) {
    DBusMessage* signal = dbus_message_new_signal(
        "/org/freedesktop/portal/desktop", settings, "SettingChanged");
    DBusMessageIter args;
    const char* name = "org.freedesktop.appearance";
    const char* key =
        change == Change::scheme ? "color-scheme" : "accent-color";
    dbus_message_iter_init_append(signal, &args);
    (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING,
                                         static_cast<const void*>(&name));
    (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING,
                                         static_cast<const void*>(&key));
    append_value(&args, change);
    (void)dbus_connection_send(connection_, signal, nullptr);
    dbus_message_unref(signal);
    dbus_connection_flush(connection_);
  }

  DBusConnection* connection_ = nullptr;
  bool owner_ = false;
  std::mutex lock_;
  std::uint32_t scheme_;
  std::optional<Rgb> accent_;
  std::optional<bool> event_sounds_;
  std::optional<std::pair<std::string, std::string>> fonts_;
  std::deque<Change> pending_;
  int ignored_reads_ = 0;
  std::atomic<int> accent_reads_ = 0;
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

}  // namespace ngui::test
