/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// AccessKit's adapter on Linux with assistive
// technology listening: the test is the desktop's accessibility bus as far
// as AccessKit asks it (org.a11y.Bus with org.a11y.Status IsEnabled, the
// registry's org.a11y.atspi.Socket Embed), on a session bus of its own
// (dbus-run-session in the CI), which serves as the accessibility bus too.
// Skipped without one, when the desktop's accessibility bus runs, or when
// AccessKit started earlier in the process, before there was one (ctest runs
// each test in a process of its own).

#include "support/recording_looper.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/sdl3/private/accesskit_bridge.hpp>

#include <dbus/dbus.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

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
      // AccessKit's events about its objects, to find them
      dbus_bus_add_match(
          connection_, "type='signal',interface='org.a11y.atspi.Event.Object'",
          &error);
      dbus_error_free(&error);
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

  // An AT-SPI event of AccessKit: who sent it, from which object, what.
  struct Event {
    std::string sender;
    std::string path;
    std::string member;
    std::string detail;
  };

  // The events so far.
  std::vector<Event> events() {
    const std::scoped_lock lock(lock_);
    return events_;
  }

  // Waits for an event whose member and detail are \a member and \a
  // detail; its sender and path, empty after 5 s.
  Event wait_for_event(const std::string& member, const std::string& detail) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
      for (const Event& event : events()) {
        if (event.member == member && event.detail == detail) {
          return event;
        }
      }
      std::this_thread::sleep_for(10ms);
    }
    return {};
  }

  // The user turns assistive technology off: org.a11y.Status's IsEnabled
  // becomes false (PropertiesChanged).
  void disable() {
    DBusMessage* signal = dbus_message_new_signal(
        "/org/a11y/bus", "org.freedesktop.DBus.Properties",
        "PropertiesChanged");
    DBusMessageIter args;
    DBusMessageIter dict;
    DBusMessageIter invalidated;
    const char* interface = "org.a11y.Status";
    dbus_message_iter_init_append(signal, &args);
    (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING,
                                         static_cast<const void*>(&interface));
    (void)dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}",
                                           &dict);
    append_entry(&dict, "IsEnabled", FALSE);
    (void)dbus_message_iter_close_container(&args, &dict);
    (void)dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "s",
                                           &invalidated);
    (void)dbus_message_iter_close_container(&args, &invalidated);
    (void)dbus_connection_send(connection_, signal, nullptr);
    dbus_message_unref(signal);
    dbus_connection_flush(connection_);
  }

  // Asks the object \a path of \a sender for its action \a index, as a
  // screen reader does (org.a11y.atspi.Action.DoAction).
  void do_action(const Event& object, std::int32_t index) {
    DBusMessage* call =
        dbus_message_new_method_call(object.sender.c_str(), object.path.c_str(),
                                     "org.a11y.atspi.Action", "DoAction");
    DBusMessageIter args;
    dbus_message_iter_init_append(call, &args);
    (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_INT32, &index);
    (void)dbus_connection_send(connection_, call, nullptr);
    dbus_message_unref(call);
    dbus_connection_flush(connection_);
  }

 private:
  void serve() {
    while (!stop_) {
      (void)dbus_connection_read_write(connection_, 20);
      while (DBusMessage* message = dbus_connection_pop_message(connection_)) {
        if (dbus_message_get_type(message) == DBUS_MESSAGE_TYPE_METHOD_CALL) {
          answer(message);
        } else if (dbus_message_get_type(message) == DBUS_MESSAGE_TYPE_SIGNAL) {
          record(message);
        }
        dbus_message_unref(message);
      }
    }
  }

  // Keeps an AT-SPI event: its first argument is its detail.
  void record(DBusMessage* signal) {
    const char* sender = dbus_message_get_sender(signal);
    const char* path = dbus_message_get_path(signal);
    const char* member = dbus_message_get_member(signal);
    const char* detail = nullptr;
    DBusMessageIter args;
    if (dbus_message_iter_init(signal, &args) != 0U &&
        dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING) {
      dbus_message_iter_get_basic(&args, static_cast<void*>(&detail));
    }
    const std::scoped_lock lock(lock_);
    events_.push_back({.sender = sender != nullptr ? sender : "",
                       .path = path != nullptr ? path : "",
                       .member = member != nullptr ? member : "",
                       .detail = detail != nullptr ? detail : ""});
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
      // the second argument: the name of the property
      const char* name = nullptr;
      if (dbus_message_iter_init(call, &args) != 0U &&
          dbus_message_iter_next(&args) != 0U &&
          dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING) {
        dbus_message_iter_get_basic(&args, static_cast<void*>(&name));
      }
      reply = dbus_message_new_method_return(call);
      const auto value = static_cast<dbus_bool_t>(
          name != nullptr && std::strcmp(name, "IsEnabled") == 0);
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
  std::mutex lock_;
  std::vector<Event> events_;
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

TEST(DbusAccessKitTest, AssistiveTechnologyReadsTreesAndActsOnThem) {
  // What is tested: A bridge to AccessKit active on the test's
  // accessibility bus, with a window "Form" whose button 8 "Send" takes a
  // click: the tree pushed (AccessKitBridge::set_tree() and push()), then
  // pushed again with the button renamed "Sent"; the button's DoAction
  // asked as a screen reader asks it; then the bridge given another target
  // (set_target()) and the DoAction asked again; then assistive technology
  // turned off (IsEnabled false).
  // Success criteria: AccessKit tells assistive technology the button's
  // new name (a PropertyChange of accessible-name from the button's
  // object), so it read the pushed tree; the DoAction reaches the bridge's
  // target as accessible_action for node 8, the second one the new target
  // and not the first again; after IsEnabled false the bridge is no longer
  // active.
  // Why it matters: Screen readers read the window as NewGUI describes it
  // and press its buttons, which must reach whoever takes the window's
  // events now (PlatformWindow::set_target()); when the user turns them
  // off, the toolkit stops building trees.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  FakeAccessibilityBus bus;
  if (!bus.is_owner()) {
    GTEST_SKIP() << "the desktop's accessibility bus runs";
  }
  auto record = std::make_shared<test::LooperRecord>();
  const auto started =
      Looper::run(std::make_unique<test::RecordingLooper>(record));
  ASSERT_TRUE(started.has_value());
  const Messenger& target = *started;
  const std::unique_ptr<platform::details::AccessKitBridge> bridge =
      platform::details::AccessKitBridge::create(nullptr, target, "Form");
  ASSERT_NE(bridge, nullptr);
  if (!wait_until_active(*bridge)) {
    GTEST_SKIP() << "AccessKit started earlier in this process, without an "
                    "accessibility bus";
  }
  accessibility::AccessibleTree tree;
  accessibility::AccessibleNode window;
  window.id = 7;
  window.info.role = accessibility::AccessibleRole::window;
  window.info.name = "Form";
  window.bounds = {0, 0, 200, 100};
  window.children = {8};
  accessibility::AccessibleNode button;
  button.id = 8;
  button.info.role = accessibility::AccessibleRole::button;
  button.info.name = "Send";
  button.info.actions = accessibility::AccessibleAction::click;
  button.bounds = {10, 10, 90, 30};
  tree.nodes = {window, button};
  tree.focus = 8;

  // When
  bridge->set_tree(tree, 1);
  bridge->push();
  tree.nodes[1].info.name = "Sent";
  bridge->set_tree(tree, 1);
  bridge->push();
  const FakeAccessibilityBus::Event renamed =
      bus.wait_for_event("PropertyChange", "accessible-name");
  if (!renamed.path.empty()) {
    bus.do_action(renamed, 0);
  }
  const std::string action_entry =
      "looper:" + std::to_string(accessibility::accessible_action);
  const bool acted = record->wait_for_entry(action_entry, 1);
  auto later_record = std::make_shared<test::LooperRecord>();
  const auto later_started =
      Looper::run(std::make_unique<test::RecordingLooper>(later_record));
  ASSERT_TRUE(later_started.has_value());
  const Messenger& later = *later_started;
  bridge->set_target(later);
  if (!renamed.path.empty()) {
    bus.do_action(renamed, 0);
  }
  const bool acted_later = later_record->wait_for_entry(action_entry, 1);
  const std::vector<std::string> first_received = record->all_received();
  bus.disable();
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (bridge->is_active() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(10ms);
  }
  const bool still_active = bridge->is_active();
  (void)target.send_message(msg_quit_requested);
  EXPECT_TRUE(target.wait_for_looper_quit(5s).has_value());
  (void)later.send_message(msg_quit_requested);
  EXPECT_TRUE(later.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_FALSE(renamed.path.empty());
  EXPECT_TRUE(acted);
  EXPECT_TRUE(acted_later);
  EXPECT_EQ(std::ranges::count(first_received, action_entry), 1);
  EXPECT_FALSE(still_active);
}

}  // namespace
