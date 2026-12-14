/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// AccessKit's adapter on Linux (toolkit scope 11.3) with assistive
// technology listening: the test is the desktop's accessibility bus as far
// as AccessKit asks it (org.a11y.Bus with org.a11y.Status IsEnabled, the
// registry's org.a11y.atspi.Socket Embed), on a session bus of its own
// (dbus-run-session in the CI), which serves as the accessibility bus too.
// Skipped without one, when the desktop's accessibility bus runs, or when
// AccessKit started earlier in the process, before there was one (ctest runs
// each test in a process of its own).

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

#include <dbus/dbus.h>
#include <gtest/gtest.h>

#include <libngui/messenger.hpp>

#include <libngui/platform/sdl3/private/accesskit_bridge.hpp>

namespace {

using namespace ngui;
using namespace ngui::platform::details;
using namespace std::chrono_literals;

// The accessibility bus of the desktop, enabled (IsEnabled true), with its
// address the session bus's own; answers on a thread of its own.
class FakeAccessibilityBus {
 public:
  FakeAccessibilityBus() {
    DBusError error;
    dbus_error_init(&error);
    connection_ = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
    dbus_error_free(&error);
    if (connection_ == nullptr) {
      return;
    }
    dbus_connection_set_exit_on_disconnect(connection_, FALSE);
    owner_ = true;
    for (const char* name : {"org.a11y.Bus", "org.a11y.atspi.Registry"}) {
      owner_ = owner_ && dbus_bus_request_name(
                             connection_, name, DBUS_NAME_FLAG_DO_NOT_QUEUE,
                             &error) == DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER;
      dbus_error_free(&error);
    }
    if (owner_) {
      thread_ = std::thread([this] { serve(); });
    }
  }

  ~FakeAccessibilityBus() {
    stop_ = true;
    if (thread_.joinable()) {
      thread_.join();
    }
    if (connection_ != nullptr) {
      dbus_connection_close(connection_);
      dbus_connection_unref(connection_);
    }
  }

  FakeAccessibilityBus(const FakeAccessibilityBus&) = delete;
  FakeAccessibilityBus& operator=(const FakeAccessibilityBus&) = delete;
  FakeAccessibilityBus(FakeAccessibilityBus&&) = delete;
  FakeAccessibilityBus& operator=(FakeAccessibilityBus&&) = delete;

  // Whether the test's bus owns the names (the desktop's does not run).
  [[nodiscard]] bool is_owner() const { return owner_; }

 private:
  void serve() {
    while (!stop_) {
      (void)dbus_connection_read_write(connection_, 20);
      while (DBusMessage* message = dbus_connection_pop_message(connection_)) {
        if (dbus_message_get_type(message) == DBUS_MESSAGE_TYPE_METHOD_CALL) {
          answer(message);
        }
        dbus_message_unref(message);
      }
    }
  }

  // Appends {name: variant of the boolean value} to \a dict.
  static void append_entry(DBusMessageIter* dict, const char* name,
                           dbus_bool_t value) {
    DBusMessageIter entry;
    DBusMessageIter variant;
    (void)dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr,
                                           &entry);
    (void)dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING,
                                         static_cast<const void*>(&name));
    (void)dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "b",
                                           &variant);
    (void)dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN, &value);
    (void)dbus_message_iter_close_container(&entry, &variant);
    (void)dbus_message_iter_close_container(dict, &entry);
  }

  void answer(DBusMessage* call) {
    DBusMessage* reply = nullptr;
    DBusMessageIter args;
    if (dbus_message_is_method_call(call, "org.freedesktop.DBus.Properties",
                                    "GetAll") != 0U) {
      // org.a11y.Status: enabled, without a screen reader
      reply = dbus_message_new_method_return(call);
      DBusMessageIter dict;
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}",
                                             &dict);
      append_entry(&dict, "IsEnabled", TRUE);
      append_entry(&dict, "ScreenReaderEnabled", FALSE);
      (void)dbus_message_iter_close_container(&args, &dict);
    } else if (dbus_message_is_method_call(
                   call, "org.freedesktop.DBus.Properties", "Get") != 0U) {
      const char* interface = nullptr;
      const char* name = nullptr;
      DBusError error;
      dbus_error_init(&error);
      const bool read = dbus_message_get_args(call, &error, DBUS_TYPE_STRING,
                                              &interface, DBUS_TYPE_STRING,
                                              &name, DBUS_TYPE_INVALID) != 0U;
      dbus_error_free(&error);
      reply = dbus_message_new_method_return(call);
      const auto value =
          static_cast<dbus_bool_t>(read && std::strcmp(name, "IsEnabled") == 0);
      DBusMessageIter variant;
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_open_container(&args, DBUS_TYPE_VARIANT, "b",
                                             &variant);
      (void)dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN, &value);
      (void)dbus_message_iter_close_container(&args, &variant);
    } else if (dbus_message_is_method_call(call, "org.a11y.Bus",
                                           "GetAddress") != 0U) {
      const char* address = std::getenv("DBUS_SESSION_BUS_ADDRESS");
      reply = dbus_message_new_method_return(call);
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING,
                                           static_cast<const void*>(&address));
    } else if (dbus_message_is_method_call(call, "org.a11y.atspi.Socket",
                                           "Embed") != 0U) {
      // the desktop's root, as the registry answers
      const char* name = dbus_bus_get_unique_name(connection_);
      const char* path = "/org/a11y/atspi/accessible/root";
      reply = dbus_message_new_method_return(call);
      DBusMessageIter fields;
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_open_container(&args, DBUS_TYPE_STRUCT, nullptr,
                                             &fields);
      (void)dbus_message_iter_append_basic(&fields, DBUS_TYPE_STRING,
                                           static_cast<const void*>(&name));
      (void)dbus_message_iter_append_basic(&fields, DBUS_TYPE_OBJECT_PATH,
                                           static_cast<const void*>(&path));
      (void)dbus_message_iter_close_container(&args, &fields);
    } else {
      reply =
          dbus_message_new_error(call, DBUS_ERROR_UNKNOWN_METHOD, "not served");
    }
    (void)dbus_connection_send(connection_, reply, nullptr);
    dbus_message_unref(reply);
    dbus_connection_flush(connection_);
  }

  DBusConnection* connection_ = nullptr;
  bool owner_ = false;
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

// Waits until \a bridge's adapter was activated; false after 5 s.
bool wait_until_active(const platform::details::AccessKitBridge& bridge) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!bridge.is_active() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(10ms);
  }
  return bridge.is_active();
}

TEST(DbusAccessKitTest, AnAdapterFreedBeforeAccessKitTookItCallsNoHandler) {
  // What is tested: The desktop's accessibility bus is enabled; a window's
  // bridge to AccessKit becomes active (AccessKit asked it for its tree on
  // AccessKit's thread). Then a second bridge is made and destroyed at
  // once, before AccessKit took its adapter; then a third bridge is made.
  // Success criteria: The third bridge becomes active, so AccessKit took
  // and removed the second adapter in between; nothing touched the second
  // bridge after it was destroyed (shown by valgrind or AddressSanitizer:
  // without the fix AccessKit's thread called the activation handler with
  // the destroyed bridge).
  // Why it matters: Freeing a Linux adapter only queues its removal for
  // AccessKit's thread, which may still call the adapter's handlers; they
  // reached the bridge itself, and a window closed while assistive
  // technology listened used freed memory (open question Q3 of the defect
  // analysis of 2026-12-06).
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  const FakeAccessibilityBus bus;
  if (!bus.is_owner()) {
    GTEST_SKIP() << "the desktop's accessibility bus runs";
  }
  const std::unique_ptr<platform::details::AccessKitBridge> listening =
      platform::details::AccessKitBridge::create(nullptr, Messenger(),
                                                 "Listening");
  ASSERT_NE(listening, nullptr);
  if (!wait_until_active(*listening)) {
    GTEST_SKIP() << "AccessKit started earlier in this process, without an "
                    "accessibility bus";
  }

  // When
  platform::details::AccessKitBridge::create(nullptr, Messenger(),
                                             "Closed at once")
      .reset();
  const std::unique_ptr<platform::details::AccessKitBridge> after =
      platform::details::AccessKitBridge::create(nullptr, Messenger(), "After");
  ASSERT_NE(after, nullptr);
  const bool after_active = wait_until_active(*after);

  // Then
  EXPECT_TRUE(after_active);
}

}  // namespace
