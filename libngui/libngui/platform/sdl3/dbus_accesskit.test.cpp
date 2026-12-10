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
using namespace ngui::platform::sdl3;
using namespace std::chrono_literals;

// The accessibility bus of the desktop, enabled (IsEnabled true), with its
// address the session bus's own; answers on a thread of its own.
class FakeAccessibilityBus {
 public:
  FakeAccessibilityBus() {
    DBusError error;
    dbus_error_init(&error);
    fConnection = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
    dbus_error_free(&error);
    if (fConnection == nullptr) {
      return;
    }
    dbus_connection_set_exit_on_disconnect(fConnection, FALSE);
    fOwner = true;
    for (const char* name : {"org.a11y.Bus", "org.a11y.atspi.Registry"}) {
      fOwner = fOwner && dbus_bus_request_name(
                             fConnection, name, DBUS_NAME_FLAG_DO_NOT_QUEUE,
                             &error) == DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER;
      dbus_error_free(&error);
    }
    if (fOwner) {
      fThread = std::thread([this] { _Serve(); });
    }
  }

  ~FakeAccessibilityBus() {
    fStop = true;
    if (fThread.joinable()) {
      fThread.join();
    }
    if (fConnection != nullptr) {
      dbus_connection_close(fConnection);
      dbus_connection_unref(fConnection);
    }
  }

  FakeAccessibilityBus(const FakeAccessibilityBus&) = delete;
  FakeAccessibilityBus& operator=(const FakeAccessibilityBus&) = delete;

  // Whether the test's bus owns the names (the desktop's does not run).
  bool IsOwner() const { return fOwner; }

 private:
  void _Serve() {
    while (!fStop) {
      (void)dbus_connection_read_write(fConnection, 20);
      while (DBusMessage* message = dbus_connection_pop_message(fConnection)) {
        if (dbus_message_get_type(message) == DBUS_MESSAGE_TYPE_METHOD_CALL) {
          _Answer(message);
        }
        dbus_message_unref(message);
      }
    }
  }

  // Appends {name: variant of the boolean value} to \a dict.
  static void _AppendEntry(DBusMessageIter* dict, const char* name,
                           dbus_bool_t value) {
    DBusMessageIter entry;
    DBusMessageIter variant;
    (void)dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr,
                                           &entry);
    (void)dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &name);
    (void)dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "b",
                                           &variant);
    (void)dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN, &value);
    (void)dbus_message_iter_close_container(&entry, &variant);
    (void)dbus_message_iter_close_container(dict, &entry);
  }

  void _Answer(DBusMessage* call) {
    DBusMessage* reply = nullptr;
    DBusMessageIter args;
    if (dbus_message_is_method_call(call, "org.freedesktop.DBus.Properties",
                                    "GetAll")) {
      // org.a11y.Status: enabled, without a screen reader
      reply = dbus_message_new_method_return(call);
      DBusMessageIter dict;
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}",
                                             &dict);
      _AppendEntry(&dict, "IsEnabled", TRUE);
      _AppendEntry(&dict, "ScreenReaderEnabled", FALSE);
      (void)dbus_message_iter_close_container(&args, &dict);
    } else if (dbus_message_is_method_call(
                   call, "org.freedesktop.DBus.Properties", "Get")) {
      const char* interface = nullptr;
      const char* name = nullptr;
      DBusError error;
      dbus_error_init(&error);
      const bool read =
          dbus_message_get_args(call, &error, DBUS_TYPE_STRING, &interface,
                                DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
      dbus_error_free(&error);
      reply = dbus_message_new_method_return(call);
      const dbus_bool_t value = read && std::strcmp(name, "IsEnabled") == 0;
      DBusMessageIter variant;
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_open_container(&args, DBUS_TYPE_VARIANT, "b",
                                             &variant);
      (void)dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN, &value);
      (void)dbus_message_iter_close_container(&args, &variant);
    } else if (dbus_message_is_method_call(call, "org.a11y.Bus",
                                           "GetAddress")) {
      const char* address = std::getenv("DBUS_SESSION_BUS_ADDRESS");
      reply = dbus_message_new_method_return(call);
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &address);
    } else if (dbus_message_is_method_call(call, "org.a11y.atspi.Socket",
                                           "Embed")) {
      // the desktop's root, as the registry answers
      const char* name = dbus_bus_get_unique_name(fConnection);
      const char* path = "/org/a11y/atspi/accessible/root";
      reply = dbus_message_new_method_return(call);
      DBusMessageIter fields;
      dbus_message_iter_init_append(reply, &args);
      (void)dbus_message_iter_open_container(&args, DBUS_TYPE_STRUCT, nullptr,
                                             &fields);
      (void)dbus_message_iter_append_basic(&fields, DBUS_TYPE_STRING, &name);
      (void)dbus_message_iter_append_basic(&fields, DBUS_TYPE_OBJECT_PATH,
                                           &path);
      (void)dbus_message_iter_close_container(&args, &fields);
    } else {
      reply =
          dbus_message_new_error(call, DBUS_ERROR_UNKNOWN_METHOD, "not served");
    }
    (void)dbus_connection_send(fConnection, reply, nullptr);
    dbus_message_unref(reply);
    dbus_connection_flush(fConnection);
  }

  DBusConnection* fConnection = nullptr;
  bool fOwner = false;
  std::atomic<bool> fStop = false;
  std::thread fThread;
};

// Waits until \a bridge's adapter was activated; false after 5 s.
bool WaitUntilActive(const AccessKitBridge& bridge) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!bridge.IsActive() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(10ms);
  }
  return bridge.IsActive();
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
  if (!bus.IsOwner()) {
    GTEST_SKIP() << "the desktop's accessibility bus runs";
  }
  const std::unique_ptr<AccessKitBridge> listening =
      AccessKitBridge::Create(nullptr, BMessenger(), "Listening");
  ASSERT_NE(listening, nullptr);
  if (!WaitUntilActive(*listening)) {
    GTEST_SKIP() << "AccessKit started earlier in this process, without an "
                    "accessibility bus";
  }

  // When
  AccessKitBridge::Create(nullptr, BMessenger(), "Closed at once").reset();
  const std::unique_ptr<AccessKitBridge> after =
      AccessKitBridge::Create(nullptr, BMessenger(), "After");
  ASSERT_NE(after, nullptr);
  const bool afterActive = WaitUntilActive(*after);

  // Then
  EXPECT_TRUE(afterActive);
}

}  // namespace
