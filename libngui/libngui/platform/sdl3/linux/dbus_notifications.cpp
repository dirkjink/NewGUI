/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/linux/private/dbus_notifications.hpp>

#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/linux/private/dbus.hpp>
#include <libngui/platform/sdl3/private/system_notifications.hpp>
#include <libngui/private/foundation/utf8_text.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

namespace ngui::platform::details {

namespace {

constexpr const char* notifications_service = "org.freedesktop.Notifications";
constexpr const char* notifications_path = "/org/freedesktop/Notifications";
constexpr const char* notifications_interface = "org.freedesktop.Notifications";

// The urgency of the specification: 0 low, 1 normal, 2 critical.
std::uint8_t urgency_of(extension::NotificationSpec::Kind kind) {
  switch (kind) {
    case extension::NotificationSpec::Kind::important:
    case extension::NotificationSpec::Kind::error:
      return 2;
    case extension::NotificationSpec::Kind::information:
    case extension::NotificationSpec::Kind::progress:
      break;
  }
  return 1;
}

}  // namespace

struct DbusNotifications::Impl {
  const dbus::Library& dbus;
  DBusConnection* connection;
  std::thread thread;
  std::mutex lock;
  // the notifications to send, each with the application's ID
  std::deque<std::pair<extension::NotificationSpec, std::string>> queue;
  // the connection is lost (the session bus went away), the thread ended;
  // under lock
  bool lost = false;
  std::atomic<bool> stop = false;
  // once stop is set: until when the thread waits for answers; under lock
  std::chrono::steady_clock::time_point last_answers;
  // on the thread only: the server's ids of the notifications by their
  // ids, and what a click on one sends where
  std::map<std::string, dbus_uint32_t> ids;
  std::map<dbus_uint32_t, std::pair<Messenger, Message>> clicks;

  Impl(const dbus::Library& functions, DBusConnection* bus)
      : dbus(functions), connection(bus) {}

  // How long the server has to answer a call, and in all to answer the calls
  // that are left when the platform ends: a server that hangs must not hold
  // up the end of the program.
  static constexpr std::chrono::milliseconds answer_time{5000};
  static constexpr std::chrono::milliseconds last_answers_time{500};
  // How many notifications may wait to be sent.
  static constexpr std::size_t max_queued = 100;

  // Tells the thread to end; what show() queued before is still sent.
  void end() {
    {
      const std::scoped_lock guard(lock);
      last_answers = std::chrono::steady_clock::now() + last_answers_time;
      stop = true;
    }
    thread.join();
  }

  // Whether to wait no longer for an answer due by \a due.
  bool waited_enough(std::chrono::steady_clock::time_point due) {
    const std::chrono::steady_clock::time_point now =
        std::chrono::steady_clock::now();
    if (now >= due) {
      return true;
    }
    const std::scoped_lock guard(lock);
    return stop && now >= last_answers;
  }

  void run() {
    while (true) {
      // read before the queue: what was queued before the end is sent
      const bool ending = stop;
      std::deque<std::pair<extension::NotificationSpec, std::string>> sending;
      {
        const std::scoped_lock guard(lock);
        sending.swap(queue);
      }
      for (const auto& [spec, desktop_entry] : sending) {
        notify(spec, desktop_entry);
      }
      if (ending) {
        dbus.flush(connection);
        break;
      }
      // waits a little for the server's signals (and show() meanwhile)
      if (dbus.read_write(connection, 50) == 0U) {
        // disconnected: what show() queued meanwhile is not shown
        const std::scoped_lock guard(lock);
        lost = true;
        queue.clear();
        break;
      }
      while (DBusMessage* message = dbus.pop_message(connection)) {
        received(message);
        dbus.message_unref(message);
      }
    }
  }

  // Appends \a text as well-formed UTF-8: libdbus checks a string it is
  // given and ends the process over one that is not, and the texts are the
  // application's (a file name in a title).
  void append_string(DBusMessageIter* iter, const std::string& text) const {
    const std::string valid = ngui::details::well_formed_utf8(text);
    const char* value = valid.c_str();
    (void)dbus.append_basic(iter, DBUS_TYPE_STRING,
                            static_cast<const void*>(&value));
  }

  // One entry of the hints, a{sv}, with a value of \a signature.
  template <typename Fill>
  void append_hint(DBusMessageIter* hints, const char* name,
                   const char* signature, Fill fill) {
    DBusMessageIter entry;
    DBusMessageIter variant;
    (void)dbus.open_container(hints, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    (void)dbus.append_basic(&entry, DBUS_TYPE_STRING,
                            static_cast<const void*>(&name));
    (void)dbus.open_container(&entry, DBUS_TYPE_VARIANT, signature, &variant);
    fill(&variant);
    (void)dbus.close_container(&entry, &variant);
    (void)dbus.close_container(hints, &entry);
  }

  void notify(const extension::NotificationSpec& spec,
              const std::string& desktop_entry) {
    DBusMessage* call =
        dbus.new_method_call(notifications_service, notifications_path,
                             notifications_interface, "Notify");
    if (call == nullptr) {
      return;
    }
    DBusMessageIter args;
    dbus.iter_init_append(call, &args);
    // app_name, replaces_id, app_icon, summary, body
    append_string(&args, spec.group.empty() ? spec.application : spec.group);
    dbus_uint32_t replaces = 0;
    if (const auto found = ids.find(spec.id);
        !spec.id.empty() && found != ids.end()) {
      replaces = found->second;
    }
    (void)dbus.append_basic(&args, DBUS_TYPE_UINT32, &replaces);
    append_string(&args, "");
    append_string(&args, spec.title);
    append_string(&args, spec.content);
    // actions: the default one (a click on it) with a click message
    DBusMessageIter actions;
    (void)dbus.open_container(&args, DBUS_TYPE_ARRAY, "s", &actions);
    if (spec.on_click.has_value()) {
      append_string(&actions, "default");
      append_string(&actions, "Open");
    }
    (void)dbus.close_container(&args, &actions);
    // hints
    DBusMessageIter hints;
    (void)dbus.open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &hints);
    append_hint(&hints, "urgency", "y", [&](DBusMessageIter* value) {
      const unsigned char urgency = urgency_of(spec.kind);
      (void)dbus.append_basic(value, DBUS_TYPE_BYTE, &urgency);
    });
    // the application's desktop file, by which the desktop shows its name
    // and icon and keeps its settings for notifications
    if (!desktop_entry.empty()) {
      append_hint(&hints, "desktop-entry", "s", [&](DBusMessageIter* value) {
        append_string(value, desktop_entry);
      });
    }
    if (spec.kind == extension::NotificationSpec::Kind::progress) {
      append_hint(&hints, "value", "i", [&](DBusMessageIter* value) {
        const auto percent =
            static_cast<dbus_int32_t>(std::lround(spec.progress * 100));
        (void)dbus.append_basic(value, DBUS_TYPE_INT32, &percent);
      });
    }
    const auto pixels = static_cast<std::size_t>(spec.icon_width) *
                        static_cast<std::size_t>(spec.icon_height);
    // an icon longer than the longest array of a D-Bus message is left out:
    // libdbus ends the process over such an array
    if (spec.icon_width > 0 && spec.icon_height > 0 &&
        spec.icon.size() == pixels * 4 &&
        std::cmp_less_equal(spec.icon.size(), DBUS_MAXIMUM_ARRAY_LENGTH)) {
      // width, height, rowstride, has_alpha, bits_per_sample, channels,
      // data: RGBA, not premultiplied
      append_hint(
          &hints, "image-data", "(iiibiiay)", [&](DBusMessageIter* value) {
            DBusMessageIter image;
            (void)dbus.open_container(value, DBUS_TYPE_STRUCT, nullptr, &image);
            const dbus_int32_t width = spec.icon_width;
            const dbus_int32_t height = spec.icon_height;
            const dbus_int32_t stride = spec.icon_width * 4;
            const dbus_bool_t alpha = TRUE;
            const dbus_int32_t bits = 8;
            const dbus_int32_t channels = 4;
            (void)dbus.append_basic(&image, DBUS_TYPE_INT32, &width);
            (void)dbus.append_basic(&image, DBUS_TYPE_INT32, &height);
            (void)dbus.append_basic(&image, DBUS_TYPE_INT32, &stride);
            (void)dbus.append_basic(&image, DBUS_TYPE_BOOLEAN, &alpha);
            (void)dbus.append_basic(&image, DBUS_TYPE_INT32, &bits);
            (void)dbus.append_basic(&image, DBUS_TYPE_INT32, &channels);
            DBusMessageIter bytes;
            (void)dbus.open_container(&image, DBUS_TYPE_ARRAY, "y", &bytes);
            const unsigned char* data = spec.icon.data();
            (void)dbus.append_fixed_array(&bytes, DBUS_TYPE_BYTE,
                                          static_cast<const void*>(&data),
                                          static_cast<int>(spec.icon.size()));
            (void)dbus.close_container(&image, &bytes);
            (void)dbus.close_container(value, &image);
          });
    }
    (void)dbus.close_container(&args, &hints);
    // expire_timeout: -1 for the server's choice
    const auto timeout = static_cast<dbus_int32_t>(
        spec.timeout.count() < 0
            ? -1
            : std::min<std::int64_t>(spec.timeout.count(), INT32_MAX));
    (void)dbus.append_basic(&args, DBUS_TYPE_INT32, &timeout);

    dbus_uint32_t serial = 0;
    const dbus_bool_t sent = dbus.send(connection, call, &serial);
    dbus.message_unref(call);
    const dbus_uint32_t id = sent != 0U ? answer_to(serial) : 0;
    if (id == 0) {
      return;
    }
    if (!spec.id.empty()) {
      ids[spec.id] = id;
    }
    if (spec.on_click.has_value()) {
      clicks.insert_or_assign(id, std::make_pair(spec.target, *spec.on_click));
    } else {
      clicks.erase(id);
    }
  }

  // The id in the server's answer to the call \a serial; 0 for an error, for
  // none in time and for a lost connection. The server's signals that come
  // first are taken as they are.
  dbus_uint32_t answer_to(dbus_uint32_t serial) {
    const std::chrono::steady_clock::time_point due =
        std::chrono::steady_clock::now() + answer_time;
    while (true) {
      while (DBusMessage* message = dbus.pop_message(connection)) {
        const bool answer = dbus.get_reply_serial(message) == serial;
        dbus_uint32_t id = 0;
        if (answer) {
          DBusError error;
          dbus.error_init(&error);
          // an error has no such argument
          if (dbus.get_args(message, &error, DBUS_TYPE_UINT32, &id,
                            DBUS_TYPE_INVALID) == 0U) {
            id = 0;
          }
          dbus.error_free(&error);
        } else {
          received(message);
        }
        dbus.message_unref(message);
        if (answer) {
          return id;
        }
      }
      if (waited_enough(due) || dbus.read_write(connection, 50) == 0U) {
        return 0;
      }
    }
  }

  void received(DBusMessage* message) {
    DBusError error;
    dbus.error_init(&error);
    dbus_uint32_t id = 0;
    if (dbus.is_signal(message, notifications_interface, "ActionInvoked") !=
        0U) {
      const char* action = nullptr;
      if ((dbus.get_args(message, &error, DBUS_TYPE_UINT32, &id,
                         DBUS_TYPE_STRING, &action, DBUS_TYPE_INVALID) != 0U) &&
          action != nullptr && std::string_view(action) == "default") {
        if (const auto found = clicks.find(id); found != clicks.end()) {
          (void)found->second.first.send_message(found->second.second);
        }
      }
    } else if (dbus.is_signal(message, notifications_interface,
                              "NotificationClosed") != 0U) {
      dbus_uint32_t reason = 0;
      if (dbus.get_args(message, &error, DBUS_TYPE_UINT32, &id,
                        DBUS_TYPE_UINT32, &reason, DBUS_TYPE_INVALID) != 0U) {
        clicks.erase(id);
        std::erase_if(ids,
                      [id](const auto& entry) { return entry.second == id; });
      }
    }
    dbus.error_free(&error);
  }
};

DbusNotifications::DbusNotifications(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

std::expected<std::unique_ptr<DbusNotifications>, Error>
DbusNotifications::create() {
  const dbus::Library* dbus = dbus::load();
  if (dbus == nullptr) {
    return failure(ErrorCode::not_supported, "no libdbus");
  }
  auto connected = dbus::connect_session(*dbus);
  if (!connected.has_value()) {
    return std::unexpected(connected.error());
  }
  DBusConnection* connection = *connected;
  DBusError error;
  dbus->error_init(&error);
  // the server's signals of clicks and closing
  dbus->bus_add_match(connection,
                      "type='signal',interface='org.freedesktop.Notifications'",
                      &error);
  dbus->error_free(&error);
  auto impl = std::make_unique<Impl>(*dbus, connection);
  Impl* running = impl.get();
  // The system may refuse a thread: an error like the looper's
  // (Looper::run()), and the connection, which nothing uses, is closed.
  try {
    impl->thread = std::thread([running] { running->run(); });
  } catch (const std::system_error& error) {
    dbus->connection_close(connection);
    dbus->connection_unref(connection);
    return failure(
        ErrorCode::out_of_memory,
        std::string("no thread for the notifications: ") + error.what());
  }
  return std::unique_ptr<DbusNotifications>(
      new DbusNotifications(std::move(impl)));
}

DbusNotifications::~DbusNotifications() {
  impl_->end();
  impl_->dbus.connection_close(impl_->connection);
  impl_->dbus.connection_unref(impl_->connection);
}

std::expected<void, Error> DbusNotifications::show(
    const extension::NotificationSpec& spec, std::string_view desktop_entry) {
  const std::scoped_lock guard(impl_->lock);
  if (impl_->lost) {
    return failure(ErrorCode::io_error, "the session bus went away");
  }
  if (impl_->queue.size() >= Impl::max_queued) {
    return failure(ErrorCode::timed_out,
                   "the notification server does not answer");
  }
  impl_->queue.emplace_back(spec, std::string(desktop_entry));
  return {};
}

bool DbusNotifications::is_connected() const {
  const std::scoped_lock guard(impl_->lock);
  return !impl_->lost;
}

std::expected<void, Error> DbusNotifications::notify(
    const extension::NotificationSpec& spec, std::string_view app_id) {
  return show(spec, app_id);
}

std::expected<std::unique_ptr<SystemNotifications>, Error>
create_system_notifications() {
  return DbusNotifications::create();
}

}  // namespace ngui::platform::details
