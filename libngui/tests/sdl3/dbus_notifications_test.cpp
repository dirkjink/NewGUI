/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The desktop's notifications on Linux (module P5): the test is the
// desktop's notification server, org.freedesktop.Notifications on a session
// bus of its own (dbus-run-session in the CI). Without one, or when a real
// server owns the name, the test is skipped.

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <dbus/dbus.h>
#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>

#include "running_app.hpp"
#include "support/recording_looper.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t kOpened = 0x6f70656e;  // 'open'

// One Notify call as the server got it.
struct Call {
  std::string application;
  std::uint32_t replaces = 0;
  std::string summary;
  std::string body;
  std::vector<std::string> actions;
  int urgency = -1;
  int value = -1;
  std::int32_t imageWidth = 0;
  std::int32_t imageHeight = 0;
  std::int32_t imageStride = 0;
  std::vector<std::uint8_t> imageBytes;
  std::int32_t timeout = 0;
  std::string desktopEntry;
};

std::string StringOf(DBusMessageIter* iter) {
  const char* value = nullptr;
  dbus_message_iter_get_basic(iter, &value);
  return value != nullptr ? value : "";
}

// The notification server: owns org.freedesktop.Notifications, answers
// Notify with ids from 1 and keeps the calls.
class Server {
 public:
  Server() {
    DBusError error;
    dbus_error_init(&error);
    fConnection = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
    dbus_error_free(&error);
    if (fConnection == nullptr) {
      return;
    }
    dbus_connection_set_exit_on_disconnect(fConnection, FALSE);
    fOwner = dbus_bus_request_name(fConnection, "org.freedesktop.Notifications",
                                   DBUS_NAME_FLAG_DO_NOT_QUEUE, &error) ==
             DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER;
    dbus_error_free(&error);
  }

  ~Server() {
    if (fConnection != nullptr) {
      dbus_connection_close(fConnection);
      dbus_connection_unref(fConnection);
    }
  }

  bool IsOwner() const { return fOwner; }

  // Answers the calls that came, for up to \a time, until there are
  // \a count of them.
  void Serve(std::size_t count, std::chrono::milliseconds time) {
    const auto end = std::chrono::steady_clock::now() + time;
    while (calls.size() < count && std::chrono::steady_clock::now() < end) {
      (void)dbus_connection_read_write(fConnection, 20);
      while (DBusMessage* message = dbus_connection_pop_message(fConnection)) {
        if (dbus_message_is_method_call(
                message, "org.freedesktop.Notifications", "Notify")) {
          calls.push_back(Parse(message));
          const dbus_uint32_t id =
              calls.back().replaces != 0 ? calls.back().replaces : ++fLastId;
          DBusMessage* reply = dbus_message_new_method_return(message);
          (void)dbus_message_append_args(reply, DBUS_TYPE_UINT32, &id,
                                         DBUS_TYPE_INVALID);
          (void)dbus_connection_send(fConnection, reply, nullptr);
          dbus_message_unref(reply);
          dbus_connection_flush(fConnection);
        }
        dbus_message_unref(message);
      }
    }
  }

  // The user clicks the notification \a id.
  void Click(dbus_uint32_t id) {
    DBusMessage* signal = dbus_message_new_signal(
        "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
        "ActionInvoked");
    const char* action = "default";
    (void)dbus_message_append_args(signal, DBUS_TYPE_UINT32, &id,
                                   DBUS_TYPE_STRING, &action,
                                   DBUS_TYPE_INVALID);
    (void)dbus_connection_send(fConnection, signal, nullptr);
    dbus_message_unref(signal);
    dbus_connection_flush(fConnection);
  }

  std::vector<Call> calls;

 private:
  static void ParseHint(DBusMessageIter* entry, Call& call) {
    const std::string name = StringOf(entry);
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
      call.desktopEntry = StringOf(&variant);
    } else if (name == "value" &&
               dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_INT32) {
      dbus_int32_t value = 0;
      dbus_message_iter_get_basic(&variant, &value);
      call.value = value;
    } else if (name == "image-data" &&
               dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_STRUCT) {
      DBusMessageIter image;
      dbus_message_iter_recurse(&variant, &image);
      dbus_int32_t ints[3] = {};
      for (dbus_int32_t& value : ints) {
        dbus_message_iter_get_basic(&image, &value);
        (void)dbus_message_iter_next(&image);
      }
      call.imageWidth = ints[0];
      call.imageHeight = ints[1];
      call.imageStride = ints[2];
      // has_alpha, bits_per_sample, channels
      for (int skip = 0; skip < 3; skip++) {
        (void)dbus_message_iter_next(&image);
      }
      DBusMessageIter bytes;
      dbus_message_iter_recurse(&image, &bytes);
      const unsigned char* data = nullptr;
      int length = 0;
      dbus_message_iter_get_fixed_array(&bytes, &data, &length);
      call.imageBytes.assign(data, data + length);
    }
  }

  static Call Parse(DBusMessage* message) {
    Call call;
    DBusMessageIter args;
    (void)dbus_message_iter_init(message, &args);
    call.application = StringOf(&args);
    (void)dbus_message_iter_next(&args);
    dbus_message_iter_get_basic(&args, &call.replaces);
    (void)dbus_message_iter_next(&args);
    (void)dbus_message_iter_next(&args);  // app_icon
    call.summary = StringOf(&args);
    (void)dbus_message_iter_next(&args);
    call.body = StringOf(&args);
    (void)dbus_message_iter_next(&args);
    DBusMessageIter actions;
    dbus_message_iter_recurse(&args, &actions);
    while (dbus_message_iter_get_arg_type(&actions) == DBUS_TYPE_STRING) {
      call.actions.push_back(StringOf(&actions));
      (void)dbus_message_iter_next(&actions);
    }
    (void)dbus_message_iter_next(&args);
    DBusMessageIter hints;
    dbus_message_iter_recurse(&args, &hints);
    while (dbus_message_iter_get_arg_type(&hints) == DBUS_TYPE_DICT_ENTRY) {
      DBusMessageIter entry;
      dbus_message_iter_recurse(&hints, &entry);
      ParseHint(&entry, call);
      (void)dbus_message_iter_next(&hints);
    }
    (void)dbus_message_iter_next(&args);
    dbus_message_iter_get_basic(&args, &call.timeout);
    return call;
  }

  DBusConnection* fConnection = nullptr;
  bool fOwner = false;
  dbus_uint32_t fLastId = 0;
};

// A session bus of the test's own: dbus-daemon listening on \a path, until
// it is destroyed; it starts no services of the desktop.
class Daemon {
 public:
  explicit Daemon(const std::string& path) : fAddress("unix:path=" + path) {
    // a socket left by an earlier one
    (void)unlink(path.c_str());
    const std::string config = path + ".conf";
    {
      std::ofstream file(config);
      file << "<busconfig><type>session</type><listen>" << fAddress
           << "</listen><auth>EXTERNAL</auth><policy context=\"default\">"
              "<allow send_destination=\"*\" eavesdrop=\"true\"/>"
              "<allow eavesdrop=\"true\"/><allow "
              "own=\"*\"/></policy></busconfig>\n";
    }
    std::vector<std::string> arguments = {
        "dbus-daemon", "--config-file=" + config, "--nofork", "--nopidfile"};
    std::vector<char*> argv;
    for (std::string& argument : arguments) {
      argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
    if (posix_spawnp(&fProcess, "dbus-daemon", nullptr, nullptr, argv.data(),
                     environ) != 0) {
      fProcess = 0;
    }
  }

  ~Daemon() {
    if (fProcess > 0) {
      (void)kill(fProcess, SIGTERM);
      (void)waitpid(fProcess, nullptr, 0);
    }
  }

  // Whether it takes connections; false after 5 s.
  bool WaitUntilReady() const {
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (fProcess > 0 && std::chrono::steady_clock::now() < end) {
      DBusError error;
      dbus_error_init(&error);
      DBusConnection* connection =
          dbus_connection_open_private(fAddress.c_str(), &error);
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

  const std::string& Address() const { return fAddress; }

  // Whether \a name is a program in PATH.
  static bool Available(std::string_view name = "dbus-daemon") {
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
  std::string fAddress;
  pid_t fProcess = 0;
};

// What went wrong, on stderr, and \a code.
int Failed(int code, const std::string& what) {
  (void)std::fprintf(stderr, "%s\n", what.c_str());
  return code;
}

// The bus of NotificationsGoOnAfterTheBusRestarted(): a notification
// before, one while the bus is gone, one after it came back; 0 if all went
// as they should, else what went wrong on stderr. In a process of its own,
// since libdbus reads the address of the session bus once a process.
int RestartedBus() {
  char directory[] = "/tmp/ngui-dbus-XXXXXX";
  if (mkdtemp(directory) == nullptr) {
    return Failed(1, "no temporary directory");
  }
  const std::string path = std::string(directory) + "/bus";
  auto daemon = std::make_unique<Daemon>(path);
  if (!daemon->WaitUntilReady()) {
    return Failed(2, "dbus-daemon did not start");
  }
  (void)setenv("DBUS_SESSION_BUS_ADDRESS", daemon->Address().c_str(), 1);
  auto server = std::make_unique<Server>();
  if (!server->IsOwner()) {
    return Failed(3, "the test's server does not own the name");
  }
  RunningApp app;
  if (app.Platform() == nullptr) {
    return Failed(4, "no SDL platform");
  }
  extension::NotificationSpec before;
  before.application = "example";
  before.title = "Before";
  if (!app.Platform()->show_notification(before).has_value()) {
    return Failed(5, "the first notification failed");
  }
  server->Serve(1, 5s);
  if (server->calls.size() != 1) {
    return Failed(6, "the server did not get the first notification");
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
    refused = !app.Platform()->show_notification(lost).has_value();
    if (!refused) {
      std::this_thread::sleep_for(20ms);
    }
  }
  if (!refused) {
    return Failed(7,
                  "ShowNotification() still succeeds 5 s after the session bus "
                  "went away");
  }

  // ... and comes back at the same address
  daemon = std::make_unique<Daemon>(path);
  if (!daemon->WaitUntilReady()) {
    return Failed(8, "dbus-daemon did not start again");
  }
  server = std::make_unique<Server>();
  if (!server->IsOwner()) {
    return Failed(9, "the test's second server does not own the name");
  }
  extension::NotificationSpec after;
  after.application = "example";
  after.title = "After";
  const auto shown = app.Platform()->show_notification(after);
  if (!shown.has_value()) {
    return Failed(10, "the notification after the restart failed: " +
                          shown.error().message);
  }
  server->Serve(1, 5s);
  if (server->calls.size() != 1 || server->calls[0].summary != "After") {
    return Failed(11,
                  "the server after the restart did not get the notification");
  }
  server.reset();
  daemon.reset();
  (void)unlink((path + ".conf").c_str());
  (void)rmdir(directory);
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
  // looper gets kOpened. Skipped without a session bus or when another
  // server owns the name.
  // Why it matters: On Linux the desktop shows notifications only through
  // this specification (module P5); a progress must replace itself, and a
  // click must reach the application.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  Server server;
  if (!server.IsOwner()) {
    GTEST_SKIP() << "another notification server runs";
  }
  RunningApp app;
  ASSERT_NE(app.Platform(), nullptr);
  auto record = std::make_shared<LooperRecord>();
  const auto started = Looper::run(std::make_unique<RecordingLooper>(record));
  ASSERT_TRUE(started.has_value());
  const Messenger looper = *started;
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
  mail.on_click = Message(kOpened);
  extension::NotificationSpec progress;
  progress.kind = extension::NotificationSpec::Kind::progress;
  progress.application = "example-mail";
  progress.title = "Fetching";
  progress.id = "fetch";
  progress.progress = 0.25f;

  // When
  ASSERT_TRUE(app.Platform()->show_notification(mail).has_value());
  ASSERT_TRUE(app.Platform()->show_notification(progress).has_value());
  server.Serve(2, 5s);
  progress.progress = 0.75f;
  ASSERT_TRUE(app.Platform()->show_notification(progress).has_value());
  server.Serve(3, 5s);
  server.Click(1);
  const bool clicked = record->WaitFor(1);

  // Then
  ASSERT_EQ(server.calls.size(), 3u);
  const Call& first = server.calls[0];
  EXPECT_EQ(first.application, "Mail");
  EXPECT_EQ(first.replaces, 0u);
  EXPECT_EQ(first.summary, "New mail");
  EXPECT_EQ(first.body, "From Ada");
  EXPECT_EQ(first.actions, (std::vector<std::string>{"default", "Open"}));
  EXPECT_EQ(first.urgency, 2);
  EXPECT_EQ(first.imageWidth, 1);
  EXPECT_EQ(first.imageHeight, 1);
  EXPECT_EQ(first.imageStride, 4);
  EXPECT_EQ(first.imageBytes, (std::vector<std::uint8_t>{255, 0, 0, 128}));
  EXPECT_EQ(first.timeout, 5000);
  const Call& second = server.calls[1];
  EXPECT_EQ(second.application, "example-mail");
  EXPECT_EQ(second.urgency, 1);
  EXPECT_EQ(second.value, 25);
  EXPECT_TRUE(second.actions.empty());
  EXPECT_EQ(second.timeout, -1);
  const Call& third = server.calls[2];
  EXPECT_EQ(third.replaces, 2u);
  EXPECT_EQ(third.value, 75);
  ASSERT_TRUE(clicked);
  std::scoped_lock guard(record->lock);
  ASSERT_FALSE(record->received.empty());
  EXPECT_EQ(record->received.front(), "looper:" + std::to_string(kOpened));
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
  if (!server.IsOwner()) {
    GTEST_SKIP() << "another notification server runs";
  }
  RunningApp app;
  ASSERT_NE(app.Platform(), nullptr);
  extension::NotificationSpec mail;
  mail.application = "example-mail";
  mail.title = "New mail";

  // When
  app.Platform()->set_app_metadata({"Mail", "1.0", "org.example.Mail"});
  ASSERT_TRUE(app.Platform()->show_notification(mail).has_value());
  server.Serve(1, 5s);
  app.Platform()->set_app_metadata({});
  ASSERT_TRUE(app.Platform()->show_notification(mail).has_value());
  server.Serve(2, 5s);

  // Then
  ASSERT_EQ(server.calls.size(), 2u);
  EXPECT_EQ(server.calls[0].desktopEntry, "org.example.Mail");
  EXPECT_EQ(server.calls[1].desktopEntry, "");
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
  if (!Daemon::Available()) {
    GTEST_SKIP() << "no dbus-daemon";
  }
  GTEST_FLAG_SET(death_test_style, "threadsafe");

  // When / Then
  EXPECT_EXIT(std::_Exit(RestartedBus()), testing::ExitedWithCode(0), "");
}

}  // namespace
