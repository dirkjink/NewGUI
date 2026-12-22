/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The desktop's notifications on Linux: the test is the
// desktop's notification server, org.freedesktop.Notifications on a session
// bus of its own (dbus-run-session in the CI). Without one, or when a real
// server owns the name, the test is skipped.

#include "running_app.hpp"
#include "support/recording_looper.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <dbus/dbus.h>
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <format>
#include <fstream>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <signal.h>  // NOLINT(modernize-deprecated-headers): kill()
#include <spawn.h>
#include <stdlib.h>  // NOLINT(modernize-deprecated-headers): mkdtemp()
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_opened = 0x6f70656e;  // 'open'

// One Notify call as the server got it.
struct Call {
  std::string application;
  std::uint32_t replaces = 0;
  std::string summary;
  std::string body;
  std::vector<std::string> actions;
  int urgency = -1;
  int value = -1;
  std::int32_t image_width = 0;
  std::int32_t image_height = 0;
  std::int32_t image_stride = 0;
  std::vector<std::uint8_t> image_bytes;
  std::int32_t timeout = 0;
  std::string desktop_entry;
};

std::string string_of(DBusMessageIter* iter) {
  const char* value = nullptr;
  dbus_message_iter_get_basic(iter, static_cast<void*>(&value));
  return value != nullptr ? value : "";
}

// The notification server: owns org.freedesktop.Notifications, answers
// Notify with ids from 1 and keeps the calls.
class Server {
 public:
  Server() {
    DBusError error;
    dbus_error_init(&error);
    connection_ = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
    dbus_error_free(&error);
    if (connection_ == nullptr) {
      return;
    }
    dbus_connection_set_exit_on_disconnect(connection_, FALSE);
    owner_ = dbus_bus_request_name(connection_, "org.freedesktop.Notifications",
                                   DBUS_NAME_FLAG_DO_NOT_QUEUE, &error) ==
             DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER;
    dbus_error_free(&error);
  }

  ~Server() {
    if (connection_ != nullptr) {
      dbus_connection_close(connection_);
      dbus_connection_unref(connection_);
    }
  }
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;
  Server(Server&&) = delete;
  Server& operator=(Server&&) = delete;

  [[nodiscard]] bool is_owner() const { return owner_; }

  // Answers the calls that came, for up to \a time, until there are
  // \a count of them.
  void serve(std::size_t count, std::chrono::milliseconds time) {
    const auto end = std::chrono::steady_clock::now() + time;
    while (calls.size() < count && std::chrono::steady_clock::now() < end) {
      (void)dbus_connection_read_write(connection_, 20);
      while (DBusMessage* message = dbus_connection_pop_message(connection_)) {
        if (dbus_message_is_method_call(
                message, "org.freedesktop.Notifications", "Notify") != 0U) {
          calls.push_back(parse(message));
          DBusMessage* reply = nullptr;
          if (refuse_next) {
            refuse_next = false;
            reply = dbus_message_new_error(message, DBUS_ERROR_LIMITS_EXCEEDED,
                                           "too many notifications");
          } else {
            const dbus_uint32_t id =
                calls.back().replaces != 0 ? calls.back().replaces : ++last_id_;
            reply = dbus_message_new_method_return(message);
            DBusMessageIter args;
            dbus_message_iter_init_append(reply, &args);
            (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &id);
          }
          (void)dbus_connection_send(connection_, reply, nullptr);
          dbus_message_unref(reply);
          dbus_connection_flush(connection_);
        }
        dbus_message_unref(message);
      }
    }
  }

  // The user clicks the notification \a id.
  void click(dbus_uint32_t id) {
    DBusMessage* signal = dbus_message_new_signal(
        "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
        "ActionInvoked");
    const char* action = "default";
    DBusMessageIter args;
    dbus_message_iter_init_append(signal, &args);
    (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &id);
    (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING,
                                         static_cast<const void*>(&action));
    (void)dbus_connection_send(connection_, signal, nullptr);
    dbus_message_unref(signal);
    dbus_connection_flush(connection_);
  }

  // The notification \a id goes away (NotificationClosed), dismissed by
  // the user.
  void close(dbus_uint32_t id) {
    DBusMessage* signal = dbus_message_new_signal(
        "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
        "NotificationClosed");
    const dbus_uint32_t dismissed = 2;
    DBusMessageIter args;
    dbus_message_iter_init_append(signal, &args);
    (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &id);
    (void)dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &dismissed);
    (void)dbus_connection_send(connection_, signal, nullptr);
    dbus_message_unref(signal);
    dbus_connection_flush(connection_);
  }

  std::vector<Call> calls;
  // The next Notify call is answered with an error instead of an id.
  bool refuse_next = false;

 private:
  static void parse_hint(DBusMessageIter* entry, Call& call) {
    const std::string name = string_of(entry);
    (void)dbus_message_iter_next(entry);
    DBusMessageIter variant;
    dbus_message_iter_recurse(entry, &variant);
    if (name == "urgency" &&
        dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_BYTE) {
      unsigned char urgency = 0;
      dbus_message_iter_get_basic(&variant, &urgency);
      call.urgency = urgency;
    } else if (name == "desktop-entry" &&
               dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_STRING) {
      call.desktop_entry = string_of(&variant);
    } else if (name == "value" &&
               dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_INT32) {
      dbus_int32_t value = 0;
      dbus_message_iter_get_basic(&variant, &value);
      call.value = value;
    } else if (name == "image-data" &&
               dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_STRUCT) {
      DBusMessageIter image;
      dbus_message_iter_recurse(&variant, &image);
      std::array<dbus_int32_t, 3> ints{};
      for (dbus_int32_t& value : ints) {
        dbus_message_iter_get_basic(&image, &value);
        (void)dbus_message_iter_next(&image);
      }
      call.image_width = ints[0];
      call.image_height = ints[1];
      call.image_stride = ints[2];
      // has_alpha, bits_per_sample, channels
      for (int skip = 0; skip < 3; skip++) {
        (void)dbus_message_iter_next(&image);
      }
      DBusMessageIter bytes;
      dbus_message_iter_recurse(&image, &bytes);
      const unsigned char* data = nullptr;
      int length = 0;
      dbus_message_iter_get_fixed_array(&bytes, static_cast<void*>(&data),
                                        &length);
      const std::span<const unsigned char> image_bytes(
          data, static_cast<std::size_t>(length));
      call.image_bytes.assign(image_bytes.begin(), image_bytes.end());
    }
  }

  static Call parse(DBusMessage* message) {
    Call call;
    DBusMessageIter args;
    (void)dbus_message_iter_init(message, &args);
    call.application = string_of(&args);
    (void)dbus_message_iter_next(&args);
    dbus_message_iter_get_basic(&args, &call.replaces);
    (void)dbus_message_iter_next(&args);
    (void)dbus_message_iter_next(&args);  // app_icon
    call.summary = string_of(&args);
    (void)dbus_message_iter_next(&args);
    call.body = string_of(&args);
    (void)dbus_message_iter_next(&args);
    DBusMessageIter actions;
    dbus_message_iter_recurse(&args, &actions);
    while (dbus_message_iter_get_arg_type(&actions) == DBUS_TYPE_STRING) {
      call.actions.push_back(string_of(&actions));
      (void)dbus_message_iter_next(&actions);
    }
    (void)dbus_message_iter_next(&args);
    DBusMessageIter hints;
    dbus_message_iter_recurse(&args, &hints);
    while (dbus_message_iter_get_arg_type(&hints) == DBUS_TYPE_DICT_ENTRY) {
      DBusMessageIter entry;
      dbus_message_iter_recurse(&hints, &entry);
      parse_hint(&entry, call);
      (void)dbus_message_iter_next(&hints);
    }
    (void)dbus_message_iter_next(&args);
    dbus_message_iter_get_basic(&args, &call.timeout);
    return call;
  }

  DBusConnection* connection_ = nullptr;
  bool owner_ = false;
  dbus_uint32_t last_id_ = 0;
};

// A session bus of the test's own: dbus-daemon listening on \a path, until
// it is destroyed; it starts no services of the desktop.
class Daemon {
 public:
  explicit Daemon(const std::string& path) : address_("unix:path=" + path) {
    // a socket left by an earlier one
    (void)unlink(path.c_str());
    const std::string config = path + ".conf";
    {
      std::ofstream file(config);
      file << "<busconfig><type>session</type><listen>" << address_
           << "</listen><auth>EXTERNAL</auth><policy context=\"default\">"
              "<allow send_destination=\"*\" eavesdrop=\"true\"/>"
              "<allow eavesdrop=\"true\"/><allow "
              "own=\"*\"/></policy></busconfig>\n";
    }
    std::vector<std::string> arguments = {
        "dbus-daemon", "--config-file=" + config, "--nofork", "--nopidfile"};
    std::vector<char*> argv;
    argv.reserve(arguments.size() + 1);
    for (std::string& argument : arguments) {
      argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
    if (posix_spawnp(&process_, "dbus-daemon", nullptr, nullptr, argv.data(),
                     environ) != 0) {
      process_ = 0;
    }
  }

  ~Daemon() {
    if (process_ > 0) {
      (void)kill(process_, SIGTERM);
      (void)waitpid(process_, nullptr, 0);
    }
  }
  Daemon(const Daemon&) = delete;
  Daemon& operator=(const Daemon&) = delete;
  Daemon(Daemon&&) = delete;
  Daemon& operator=(Daemon&&) = delete;

  // Whether it takes connections; false after 5 s.
  [[nodiscard]] bool wait_until_ready() const {
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (process_ > 0 && std::chrono::steady_clock::now() < end) {
      DBusError error;
      dbus_error_init(&error);
      DBusConnection* connection =
          dbus_connection_open_private(address_.c_str(), &error);
      dbus_error_free(&error);
      if (connection != nullptr) {
        dbus_connection_close(connection);
        dbus_connection_unref(connection);
        return true;
      }
      std::this_thread::sleep_for(20ms);
    }
    return false;
  }

  [[nodiscard]] const std::string& address() const { return address_; }

  // Whether \a name is a program in PATH.
  static bool available(std::string_view name = "dbus-daemon") {
    const char* path = std::getenv("PATH");
    std::string_view rest = path != nullptr ? path : "";
    while (!rest.empty()) {
      const std::size_t end = rest.find(':');
      const std::string file =
          std::string(rest.substr(0, end)) + "/" + std::string(name);
      if (access(file.c_str(), X_OK) == 0) {
        return true;
      }
      rest = end == std::string_view::npos ? std::string_view()
                                           : rest.substr(end + 1);
    }
    return false;
  }

 private:
  std::string address_;
  pid_t process_ = 0;
};

// What went wrong, on stderr, and \a code.
int failed(int code, const std::string& what) {
  (void)std::fputs(std::format("{}\n", what).c_str(), stderr);
  return code;
}

// The bus of NotificationsGoOnAfterTheBusRestarted(): a notification
// before, one while the bus is gone, one after it came back; 0 if all went
// as they should, else what went wrong on stderr. In a process of its own,
// since libdbus reads the address of the session bus once a process.
int restarted_bus() {
  std::string directory = "/tmp/ngui-dbus-XXXXXX";
  if (mkdtemp(directory.data()) == nullptr) {
    return failed(1, "no temporary directory");
  }
  const std::string path = directory + "/bus";
  auto daemon = std::make_unique<Daemon>(path);
  if (!daemon->wait_until_ready()) {
    return failed(2, "dbus-daemon did not start");
  }
  (void)setenv("DBUS_SESSION_BUS_ADDRESS", daemon->address().c_str(), 1);
  auto server = std::make_unique<Server>();
  if (!server->is_owner()) {
    return failed(3, "the test's server does not own the name");
  }
  const RunningApp app;
  if (app.platform() == nullptr) {
    return failed(4, "no SDL platform");
  }
  extension::NotificationSpec before;
  before.application = "example";
  before.title = "Before";
  if (!app.platform()->show_notification(before).has_value()) {
    return failed(5, "the first notification failed");
  }
  server->serve(1, 5s);
  if (server->calls.size() != 1) {
    return failed(6, "the server did not get the first notification");
  }

  // the bus goes away
  server.reset();
  daemon.reset();
  bool refused = false;
  const auto end = std::chrono::steady_clock::now() + 5s;
  while (!refused && std::chrono::steady_clock::now() < end) {
    extension::NotificationSpec lost;
    lost.application = "example";
    lost.title = "Lost";
    refused = !app.platform()->show_notification(lost).has_value();
    if (!refused) {
      std::this_thread::sleep_for(20ms);
    }
  }
  if (!refused) {
    return failed(7,
                  "ShowNotification() still succeeds 5 s after the session bus "
                  "went away");
  }

  // ... and comes back at the same address
  daemon = std::make_unique<Daemon>(path);
  if (!daemon->wait_until_ready()) {
    return failed(8, "dbus-daemon did not start again");
  }
  server = std::make_unique<Server>();
  if (!server->is_owner()) {
    return failed(9, "the test's second server does not own the name");
  }
  extension::NotificationSpec after;
  after.application = "example";
  after.title = "After";
  const auto shown = app.platform()->show_notification(after);
  if (!shown.has_value()) {
    return failed(10, "the notification after the restart failed: " +
                          shown.error().message);
  }
  server->serve(1, 5s);
  if (server->calls.size() != 1 || server->calls[0].summary != "After") {
    return failed(11,
                  "the server after the restart did not get the notification");
  }
  server.reset();
  daemon.reset();
  (void)unlink((path + ".conf").c_str());
  (void)rmdir(directory.c_str());
  return 0;
}

TEST(DbusNotificationsTest, NotificationsGoToTheDesktop) {
  // What is tested: The SDL platform under Linux and the test as the
  // desktop's notification server on a session bus. Three notifications
  // are shown (Platform::show_notification()): an Important one from
  // "example-mail" in the group "Mail" with a click message to a looper of
  // the test and a 1 × 1 icon, 5 s; a Progress one with the id "fetch" at
  // 0.25, then again at 0.75. The server answers with ids 1 and 2; then
  // the user clicks notification 1.
  // Success criteria: The server gets three Notify calls: the first with
  // the app name "Mail", the texts, the actions "default" "Open",
  // urgency 2, the icon as image-data (1 × 1, stride 4, the RGBA bytes)
  // and 5000 ms; the second with urgency 1, value 25, no actions and
  // timeout -1; the third replaces id 2 with value 75. After the click the
  // looper gets msg_opened. Skipped without a session bus or when another
  // server owns the name.
  // Why it matters: On Linux the desktop shows notifications only through
  // this specification; a progress must replace itself, and a
  // click must reach the application.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  Server server;
  if (!server.is_owner()) {
    GTEST_SKIP() << "another notification server runs";
  }
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  auto record = std::make_shared<LooperRecord>();
  const auto started = Looper::run(std::make_unique<RecordingLooper>(record));
  ASSERT_TRUE(started.has_value());
  const Messenger& looper = *started;
  extension::NotificationSpec mail;
  mail.kind = extension::NotificationSpec::Kind::important;
  mail.application = "example-mail";
  mail.group = "Mail";
  mail.title = "New mail";
  mail.content = "From Ada";
  mail.icon_width = 1;
  mail.icon_height = 1;
  mail.icon = {255, 0, 0, 128};
  mail.timeout = 5000ms;
  mail.target = looper;
  mail.on_click = Message(msg_opened);
  extension::NotificationSpec progress;
  progress.kind = extension::NotificationSpec::Kind::progress;
  progress.application = "example-mail";
  progress.title = "Fetching";
  progress.id = "fetch";
  progress.progress = 0.25F;

  // When
  ASSERT_TRUE(app.platform()->show_notification(mail).has_value());
  ASSERT_TRUE(app.platform()->show_notification(progress).has_value());
  server.serve(2, 5s);
  progress.progress = 0.75F;
  ASSERT_TRUE(app.platform()->show_notification(progress).has_value());
  server.serve(3, 5s);
  server.click(1);
  const bool clicked = record->wait_for(1);

  // Then
  ASSERT_EQ(server.calls.size(), 3U);
  const Call& first = server.calls[0];
  EXPECT_EQ(first.application, "Mail");
  EXPECT_EQ(first.replaces, 0U);
  EXPECT_EQ(first.summary, "New mail");
  EXPECT_EQ(first.body, "From Ada");
  EXPECT_EQ(first.actions, (std::vector<std::string>{"default", "Open"}));
  EXPECT_EQ(first.urgency, 2);
  EXPECT_EQ(first.image_width, 1);
  EXPECT_EQ(first.image_height, 1);
  EXPECT_EQ(first.image_stride, 4);
  EXPECT_EQ(first.image_bytes, (std::vector<std::uint8_t>{255, 0, 0, 128}));
  EXPECT_EQ(first.timeout, 5000);
  const Call& second = server.calls[1];
  EXPECT_EQ(second.application, "example-mail");
  EXPECT_EQ(second.urgency, 1);
  EXPECT_EQ(second.value, 25);
  EXPECT_TRUE(second.actions.empty());
  EXPECT_EQ(second.timeout, -1);
  const Call& third = server.calls[2];
  EXPECT_EQ(third.replaces, 2U);
  EXPECT_EQ(third.value, 75);
  ASSERT_TRUE(clicked);
  const std::scoped_lock guard(record->lock);
  ASSERT_FALSE(record->received.empty());
  EXPECT_EQ(record->received.front(), "looper:" + std::to_string(msg_opened));
  (void)looper.send_message(msg_quit_requested);
}

TEST(DbusNotificationsTest, NotificationsNameTheDesktopFile) {
  // What is tested: The SDL platform under Linux and the test as the
  // desktop's notification server on a session bus; the application's
  // metadata set with the ID "org.example.Mail" (set_app_metadata()), a
  // notification shown; then the metadata set without an ID and another
  // notification shown.
  // Success criteria: The first Notify call has the hint desktop-entry
  // "org.example.Mail", the second none. Skipped without a session bus or
  // when another server owns the name.
  // Why it matters: The desktop shows a notification with the name and
  // icon of the application's desktop file, and keeps the user's settings
  // for its notifications by it; without the hint it knows only the name
  // passed along.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  Server server;
  if (!server.is_owner()) {
    GTEST_SKIP() << "another notification server runs";
  }
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::NotificationSpec mail;
  mail.application = "example-mail";
  mail.title = "New mail";

  // When
  app.platform()->set_app_metadata(
      {.name = "Mail", .version = "1.0", .id = "org.example.Mail"});
  ASSERT_TRUE(app.platform()->show_notification(mail).has_value());
  server.serve(1, 5s);
  app.platform()->set_app_metadata({});
  ASSERT_TRUE(app.platform()->show_notification(mail).has_value());
  server.serve(2, 5s);

  // Then
  ASSERT_EQ(server.calls.size(), 2U);
  EXPECT_EQ(server.calls[0].desktop_entry, "org.example.Mail");
  EXPECT_EQ(server.calls[1].desktop_entry, "");
}

TEST(DbusNotificationsTest, WhatDBusCannotCarryEndsNoProcess) {
  // What is tested: The SDL platform under Linux and the test as the
  // desktop's notification server on a session bus; the application's ID
  // set to "org.example" and the byte FF; a notification shown through the
  // platform (Platform::show_notification()) whose application is "a", the
  // byte FF and "b", whose title is "März" in Latin-1 (the byte E4), whose
  // content is a stray continuation byte and whose icon has 4097 × 4096
  // pixels, more bytes than an array of a D-Bus message holds; then a
  // well-formed one titled "After".
  // Success criteria: The server gets two Notify calls: the first with
  // U+FFFD in place of each byte that is no UTF-8 (app name, summary, body
  // and desktop-entry) and without image-data, the second "After". Skipped
  // without a session bus or when another server owns the name.
  // Why it matters: libdbus checks what it is told to append and ends the
  // process when a string is no UTF-8 or an array is too long. The
  // message is built on the notifications' thread, after
  // show_notification() has returned success, so a file name in a title
  // could take the whole application down.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  Server server;
  if (!server.is_owner()) {
    GTEST_SKIP() << "another notification server runs";
  }
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  const std::string replacement = "\xef\xbf\xbd";
  extension::NotificationSpec broken;
  broken.application =
      "a\xff"
      "b";
  broken.title = "M\xe4rz";
  broken.content = "\x80";
  broken.icon_width = 4097;
  broken.icon_height = 4096;
  broken.icon.resize(std::size_t{4097} * 4096 * 4);
  extension::NotificationSpec after;
  after.application = "example";
  after.title = "After";

  // When
  app.platform()->set_app_metadata(
      {.name = "Mail", .version = "1.0", .id = "org.example\xff"});
  ASSERT_TRUE(app.platform()->show_notification(broken).has_value());
  ASSERT_TRUE(app.platform()->show_notification(after).has_value());
  server.serve(2, 10s);

  // Then
  ASSERT_EQ(server.calls.size(), 2U);
  EXPECT_EQ(server.calls[0].application, "a" + replacement + "b");
  EXPECT_EQ(server.calls[0].summary, "M" + replacement + "rz");
  EXPECT_EQ(server.calls[0].body, replacement);
  EXPECT_EQ(server.calls[0].desktop_entry, "org.example" + replacement);
  EXPECT_EQ(server.calls[0].image_width, 0);
  EXPECT_TRUE(server.calls[0].image_bytes.empty());
  EXPECT_EQ(server.calls[1].summary, "After");
}

TEST(DbusNotificationsTest, NotificationsGoOnAfterTheBusRestarted) {
  // What is tested: The SDL platform under Linux on a session bus of the
  // test's own (dbus-daemon at a socket in a temporary directory, in a
  // process of its own) with the test as the notification server: a
  // notification shown, then the bus stopped and notifications shown
  // every 20 ms, then the bus started again at the same address with a
  // new server and a notification shown.
  // Success criteria: The first notification reaches the server; within
  // 5 s of the bus going away Platform::show_notification() fails; after
  // the restart it succeeds again and the new server gets the
  // notification "After". Skipped without dbus-daemon.
  // Why it matters: The connection's thread ended with the bus, but
  // notifications were still queued for it without end and reported as
  // shown; a restarted D-Bus (an update, a new login) silenced an
  // application's notifications for good.
  //
  // Given
  if (!Daemon::available()) {
    GTEST_SKIP() << "no dbus-daemon";
  }
  GTEST_FLAG_SET(death_test_style, "threadsafe");

  // When / Then
  EXPECT_EXIT(std::_Exit(restarted_bus()), testing::ExitedWithCode(0), "");
}

TEST(DbusNotificationsTest, AServerThatDoesNotAnswerHoldsUpNothing) {
  // What is tested: The SDL platform under Linux and the test as the
  // desktop's notification server, which answers nothing: notifications are
  // shown until one is refused, then the application ends. Then the server
  // reads its calls.
  // Success criteria: A notification is refused with timed_out after some 100;
  // the application ends within 3 s (one call alone has 5 s to be answered);
  // the server finds every notification that was taken. Skipped without a
  // session bus or when another server owns the name.
  // Why it matters: A notification server that hangs must neither fill the
  // memory nor keep a program from ending, and a notification shown right
  // before the end must still appear.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  Server server;
  if (!server.is_owner()) {
    GTEST_SKIP() << "another notification server runs";
  }
  auto app = std::make_unique<RunningApp>();
  ASSERT_NE(app->platform(), nullptr);
  extension::NotificationSpec spec;
  spec.application = "example";
  spec.title = "Title";

  // When
  std::size_t taken = 0;
  std::expected<void, Error> shown;
  while (shown.has_value() && taken < 1000) {
    shown = app->platform()->show_notification(spec);
    taken += shown.has_value() ? 1U : 0U;
  }
  const auto begin = std::chrono::steady_clock::now();
  app.reset();
  const auto took = std::chrono::steady_clock::now() - begin;
  server.serve(taken, 5s);

  // Then
  ASSERT_FALSE(shown.has_value());
  EXPECT_EQ(shown.error().code, ErrorCode::timed_out);
  EXPECT_GE(taken, 100U);
  EXPECT_LE(taken, 201U);
  EXPECT_LT(took, 3s);
  EXPECT_EQ(server.calls.size(), taken);
}

TEST(DbusNotificationsTest, ClosedOrRefusedNotificationsAreForgotten) {
  // What is tested: The SDL platform under Linux and the test as the
  // desktop's notification server on a session bus. A notification with
  // the click message "probe" is shown (server id 1), then one with the id
  // "mail" and the click message "first" (server id 2); the user closes 2
  // (NotificationClosed) and clicks 1. Then "mail" is shown again with the
  // click message "second" (server id 3); the user clicks 2, then 3.
  // Then a notification with the id "fetch" is refused by the server (an
  // error instead of an id) and shown again.
  // Success criteria: The probe's click arrives, so the close came before
  // it; "mail" shown after the close is a new notification (replaces 0),
  // and only the click of 3 reaches the looper ("second", never
  // "first"); "fetch" shown after the refusal is a new one too. Skipped
  // without a session bus or when another server owns the name.
  // Why it matters: A notification the user closed is gone; showing it
  // again must not replace a notification the desktop no longer has, and
  // a click on its old id must not reach the application.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  Server server;
  if (!server.is_owner()) {
    GTEST_SKIP() << "another notification server runs";
  }
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  auto record = std::make_shared<LooperRecord>();
  const auto started = Looper::run(std::make_unique<RecordingLooper>(record));
  ASSERT_TRUE(started.has_value());
  const Messenger& looper = *started;
  constexpr std::uint32_t msg_probe = 0x70726f62;   // 'prob'
  constexpr std::uint32_t msg_first = 0x66697273;   // 'firs'
  constexpr std::uint32_t msg_second = 0x7365636f;  // 'seco'
  extension::NotificationSpec probe;
  probe.application = "example-mail";
  probe.title = "Probe";
  probe.target = looper;
  probe.on_click = Message(msg_probe);
  extension::NotificationSpec mail;
  mail.application = "example-mail";
  mail.title = "New mail";
  mail.id = "mail";
  mail.target = looper;
  mail.on_click = Message(msg_first);
  extension::NotificationSpec fetch;
  fetch.application = "example-mail";
  fetch.title = "Fetching";
  fetch.id = "fetch";

  // When
  ASSERT_TRUE(app.platform()->show_notification(probe).has_value());
  server.serve(1, 5s);
  ASSERT_TRUE(app.platform()->show_notification(mail).has_value());
  server.serve(2, 5s);
  server.close(2);
  server.click(1);
  const bool probed =
      record->wait_for_entry("looper:" + std::to_string(msg_probe), 1);
  mail.on_click = Message(msg_second);
  ASSERT_TRUE(app.platform()->show_notification(mail).has_value());
  server.serve(3, 5s);
  server.click(2);
  server.click(3);
  const bool clicked =
      record->wait_for_entry("looper:" + std::to_string(msg_second), 1);
  server.refuse_next = true;
  ASSERT_TRUE(app.platform()->show_notification(fetch).has_value());
  server.serve(4, 5s);
  ASSERT_TRUE(app.platform()->show_notification(fetch).has_value());
  server.serve(5, 5s);
  const std::vector<std::string> received = record->all_received();
  (void)looper.send_message(msg_quit_requested);

  // Then
  EXPECT_TRUE(probed);
  ASSERT_EQ(server.calls.size(), 5U);
  EXPECT_EQ(server.calls[2].replaces, 0U);
  EXPECT_EQ(server.calls[4].replaces, 0U);
  EXPECT_TRUE(clicked);
  for (const std::string& entry : received) {
    EXPECT_NE(entry, "looper:" + std::to_string(msg_first));
  }
}

}  // namespace
