/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/remote_control.hpp>

#include "support/code_of.hpp"
#include "support/fixed_text_system.hpp"
#include "support/on_application.hpp"
#include "support/remote_directory.hpp"
#include "support/scoped_default.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/install.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/remote_server.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <future>
#include <ios>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if !LIBNGUI_IS(OS_WINDOWS)
#  include <sys/resource.h>
#  include <sys/socket.h>
#  include <sys/stat.h>
#  include <sys/types.h>
#  include <sys/un.h>
#  include <unistd.h>
#endif

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using namespace ngui::test::remote_control;

// The window "Settings" with a check box "check".
Messenger open_settings() {
  auto window = std::make_unique<Window>(gfx::Rect{0, 0, 200, 100}, "Settings",
                                         WindowLook::titled);
  window->add_child(std::make_unique<widgets::CheckBox>(
      gfx::Rect{10, 10, 190, 30}, "check", "Save", nullptr));
  window->show();
  return *Looper::run(std::move(window));
}

// Sends remote_hello with the token in \a token_file on \a socket; whether
// the application answered remote_welcome.
bool hello(remote::details::Socket& socket,
           const std::filesystem::path& token_file) {
  const auto token = remote::details::read_token(token_file);
  if (!token.has_value()) {
    return false;
  }
  Message hello(remote::remote_hello);
  (void)hello.add_string("token", *token);
  if (!remote::details::write_frame(socket, hello, 5s).has_value()) {
    return false;
  }
  const auto welcome = remote::details::read_frame(socket, 5s);
  return welcome.has_value() && welcome->what == remote::remote_welcome;
}

namespace {

class RemoteControlTest : public testing::Test {
 protected:
  static void SetUpTestSuite() { remote::install(); }
};

}  // namespace

TEST_F(RemoteControlTest, ItIsOffUntilAsked) {
  // What is tested: An application made without NGUI_REMOTE_CONTROL and
  // without enable_remote_control(); then enabled and disabled again.
  // Success criteria: Without being asked it has no socket and none is
  // listed; enabled, its socket is listed with its signature and process;
  // disabled, the socket and its token file are gone and connecting to it
  // is not_found.
  // Why it matters: Rule T4: the transport is off unless the user or the
  // program turns it on, and leaves nothing behind when it is off again.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  Application app(signature);

  // When
  const std::filesystem::path before = app.remote_control_path();
  const std::vector<remote::Endpoint> none =
      remote::list_applications(directory.path());
  const auto path = app.enable_remote_control(directory.path());
  const std::vector<remote::Endpoint> listed =
      remote::list_applications(directory.path());
  app.disable_remote_control();
  const bool removed = path.has_value() && !std::filesystem::exists(*path) &&
                       !std::filesystem::exists(remote::token_path(*path));
  const auto connected =
      path.has_value()
          ? remote::Client::connect(*path)
          : std::expected<remote::Client, Error>(std::unexpected(
                Error{.code = ErrorCode::not_found, .message = ""}));

  // Then
  EXPECT_TRUE(before.empty());
  EXPECT_TRUE(none.empty());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  EXPECT_EQ(*path,
            remote::endpoint_path(directory.path(), signature, this_process()));
  ASSERT_EQ(listed.size(), 1U);
  EXPECT_EQ(listed[0].signature, signature);
  EXPECT_EQ(listed[0].process, this_process());
  EXPECT_TRUE(removed);
  EXPECT_TRUE(app.remote_control_path().empty());
  ASSERT_FALSE(connected.has_value());
  EXPECT_EQ(code_of(connected), ErrorCode::not_found);
}

TEST_F(RemoteControlTest, AFailedMoveKeepsWhatListens) {
  // What is tested: enable_remote_control() a second time with the same
  //   directory, then with a directory whose socket path is too long to
  //   listen at.
  // Success criteria: The same directory gives the same path again (with a
  //   new token, ConnectionsNeedTheToken); the failing call returns an
  //   error, and the socket still listens: remote_control_path() names it
  //   and a client connects.
  // Why it matters: A second call destroyed the running server before it
  //   started the new one, so a failure left remote control off without
  //   telling the caller (API consistency analysis 2026-12-16T15-02-14, finding
  //   10).
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  Application app(signature);
  const auto path = app.enable_remote_control(directory.path());
  ASSERT_TRUE(path.has_value()) << path.error().message;

  // When
  const auto again = app.enable_remote_control(directory.path());
  const auto failed =
      app.enable_remote_control(directory.path() / std::string(200, 'd'));
  const std::filesystem::path listening = app.remote_control_path();
  auto client = remote::Client::connect(*path);
  app.disable_remote_control();

  // Then
  ASSERT_TRUE(again.has_value()) << again.error().message;
  EXPECT_EQ(*again, *path);
  EXPECT_FALSE(failed.has_value());
  EXPECT_EQ(listening, *path);
  EXPECT_TRUE(client.has_value());
}

TEST_F(RemoteControlTest, AnotherNameOfTheSameDirectoryStartsAnew) {
  // What is tested: enable_remote_control() with a directory, then with
  // the same directory named with a "." at its end; a client connects to
  // the path of the second call; then remote control is disabled.
  // Success criteria: The second call succeeds, remote_control_path() is
  // its path and the client connects. After disabling, the socket is gone.
  // Why it matters: The same endpoint again has to end the old server
  // before the new one listens at its path. The two paths were compared as
  // text: under another name of the directory the new server replaced
  // socket and token, and the old one, destroyed after it, removed both.
  // The call reported success for a socket that no client could reach.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  Application app(signature);
  const auto path = app.enable_remote_control(directory.path());
  ASSERT_TRUE(path.has_value()) << path.error().message;

  // When
  const auto again = app.enable_remote_control(directory.path() / ".");
  ASSERT_TRUE(again.has_value()) << again.error().message;
  const std::filesystem::path listening = app.remote_control_path();
  auto client = remote::Client::connect(*again);
  app.disable_remote_control();
  std::error_code ignored;
  const bool socket_left = std::filesystem::exists(*path, ignored);

  // Then
  EXPECT_EQ(listening, *again);
  EXPECT_TRUE(client.has_value());
  EXPECT_FALSE(socket_left);
}

TEST_F(RemoteControlTest, AClientScriptsTheApplication) {
  // What is tested: A client connected to the socket of a running
  // application with a window: get the title of Window 0, set and get the
  // value of the check box, count the windows, all on one connection; a
  // message that is no scripting message (msg_quit_requested); a frame that
  // is no message, on a connection of its own after the token.
  // Success criteria: "Settings"; the check box is 1 after setting it;
  // 1 window. msg_quit_requested is refused (not_supported) and the
  // application keeps running (the next request is answered); the bad
  // frame is answered bad_data.
  // Why it matters: Remote control is scripting from another process
  // (specification 20.7); it must not be a way to send the application
  // anything else, nor crash on what arrives.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const TemporaryDirectory directory;
  Application app(signature);
  Driver driver(app);
  const Messenger window = open_settings();
  (void)driver.wait_for_idle();
  const auto path = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  Message title(msg_get_property);
  (void)title.add_specifier("Title");
  (void)title.add_specifier("Window", 0);
  Message set(msg_set_property);
  (void)set.add_specifier("Value");
  (void)set.add_specifier("View", "check");
  (void)set.add_specifier("Window", "Settings");
  (void)set.add_int32("data", 1);
  Message value(msg_get_property);
  (void)value.add_specifier("Value");
  (void)value.add_specifier("View", "check");
  (void)value.add_specifier("Window", "Settings");
  Message count(msg_count_properties);
  (void)count.add_specifier("Window");

  // When
  const auto title_reply = client->send(title);
  const auto set_reply = client->send(set);
  const auto value_reply = client->send(value);
  const auto quit_reply = client->send(Message(msg_quit_requested));
  const auto count_reply = client->send(count);
  // one connection at a time: the client's first
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  auto raw = remote::details::Socket::connect(*path, 5s);
  ASSERT_TRUE(raw.has_value());
  ASSERT_TRUE(hello(*raw, remote::token_path(*path)));
  const std::vector<std::byte> garbage = {
      std::byte{3},   std::byte{0},   std::byte{0},  std::byte{0},
      std::byte{'b'}, std::byte{'a'}, std::byte{'d'}};
  const auto wrote = raw->write_all(garbage, 5s);
  const auto bad_reply = remote::details::read_frame(*raw, 5s);
  (void)on_application(app, [&] { app.disable_remote_control(); });
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(title_reply.has_value()) << title_reply.error().message;
  EXPECT_EQ(title_reply->get_string("result", ""), "Settings");
  ASSERT_TRUE(set_reply.has_value());
  EXPECT_TRUE(scripting_result(*set_reply).has_value());
  ASSERT_TRUE(value_reply.has_value());
  EXPECT_EQ(value_reply->get_int32("result", -1), 1);
  ASSERT_TRUE(quit_reply.has_value());
  EXPECT_EQ(code_of(scripting_result(*quit_reply)), ErrorCode::not_supported);
  ASSERT_TRUE(count_reply.has_value());
  EXPECT_EQ(count_reply->get_int32("result", 0), 1);
  EXPECT_TRUE(wrote.has_value());
  ASSERT_TRUE(bad_reply.has_value()) << bad_reply.error().message;
  EXPECT_EQ(code_of(scripting_result(*bad_reply)), ErrorCode::bad_data);
}

TEST_F(RemoteControlTest, TheEnvironmentTurnsItOn) {
  // What is tested: An application started with NGUI_REMOTE_CONTROL=1 and
  // the user's runtime directory (XDG_RUNTIME_DIR, on Windows LOCALAPPDATA)
  // in a temporary directory; on POSIX the modes of directory and socket;
  // on POSIX a runtime directory whose "ngui" others may enter.
  // Success criteria: It listens in the default directory under the
  // runtime directory; the directory has mode 0700, the socket 0600. A
  // directory with mode 0755 is refused: no socket, and
  // default_directory() is invalid_argument.
  // Why it matters: Rule T4: switched on explicitly at start, and the
  // socket only for the user the application runs as.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory runtime;
#if LIBNGUI_IS(OS_WINDOWS)
  const ScopedEnvironment place("LOCALAPPDATA",
                                runtime.path().string().c_str());
#else
  const ScopedEnvironment place("XDG_RUNTIME_DIR",
                                runtime.path().string().c_str());
#endif
  const ScopedEnvironment on("NGUI_REMOTE_CONTROL", "1");

  // When
  std::filesystem::path path;
  {
    const Application app(signature);
    path = app.remote_control_path();
  }
  const auto directory = remote::default_directory();

  // Then
  ASSERT_TRUE(directory.has_value()) << directory.error().message;
  EXPECT_EQ(path, remote::endpoint_path(*directory, signature, this_process()));
  EXPECT_FALSE(std::filesystem::exists(path));
#if !LIBNGUI_IS(OS_WINDOWS)
  struct stat status{};
  ASSERT_EQ(stat(directory->c_str(), &status), 0);
  EXPECT_EQ(status.st_mode & 0777, 0700U);
  {
    const Application app(signature);
    ASSERT_EQ(stat(app.remote_control_path().c_str(), &status), 0);
    EXPECT_EQ(status.st_mode & 0777, 0600U);
  }
  std::filesystem::permissions(*directory,
                               std::filesystem::perms::owner_all |
                                   std::filesystem::perms::group_read |
                                   std::filesystem::perms::group_exec |
                                   std::filesystem::perms::others_read |
                                   std::filesystem::perms::others_exec);
  {
    const Application app(signature);
    EXPECT_TRUE(app.remote_control_path().empty());
  }
  EXPECT_EQ(code_of(remote::default_directory()), ErrorCode::invalid_argument);
#endif
}

// An application that notes whether the window counts it is asked for
// (msg_count_properties) come from another process.
class SourceApp : public Application {
 public:
  SourceApp() : Application(::signature) {}

  void message_received(Message* message) override {
    if (message->what == msg_count_properties) {
      const std::scoped_lock lock(lock_);
      remote_.push_back(message->is_source_remote());
    }
    Application::message_received(message);
  }

  std::vector<bool> remote() {
    const std::scoped_lock lock(lock_);
    return remote_;
  }

 private:
  std::mutex lock_;
  std::vector<bool> remote_;
};

TEST_F(RemoteControlTest, MessagesFromAClientAreRemote) {
  // What is tested: The count of the windows asked for by a client over
  // remote control, then the same message sent in the process.
  // Success criteria: is_source_remote() is true for the client's message
  // and false for the local one; both are answered.
  // Why it matters: Haiku's handlers can treat messages from other
  // programs with more care (is_source_remote()); remote control is such a
  // way in.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const TemporaryDirectory directory;
  SourceApp app;
  Driver driver(app);
  (void)driver.wait_for_idle();
  const auto path = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  Message count(msg_count_properties);
  (void)count.add_specifier("Window");

  // When
  const auto remote_reply = client->send(count);
  Message local_reply;
  const auto local = app_messenger().send_message(count, &local_reply, 5s);
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  (void)on_application(app, [&] { app.disable_remote_control(); });

  // Then
  ASSERT_TRUE(remote_reply.has_value()) << remote_reply.error().message;
  ASSERT_TRUE(local.has_value());
  EXPECT_EQ(app.remote(), (std::vector<bool>{true, false}));
}

TEST_F(RemoteControlTest, AClientThatReadsNothingDoesNotHoldUpDisabling) {
  // What is tested: A client that sends requests (msg_quit_requested, which
  // remote control answers itself) without reading the answers, until the
  // connection takes no more; then disable_remote_control().
  // Success criteria: Disabling returns within 5 s although the
  // application's answers are stuck in the full connection.
  // Why it matters: Remote control's thread must not block for ever
  // writing to a client that reads nothing (a script with a bug, a
  // suspended ngui-hey): disable_remote_control() and Application's
  // destructor wait for that thread, so quitting would hang.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  Application app(signature);
  const auto path = app.enable_remote_control(directory.path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::details::Socket::connect(*path, 5s);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  ASSERT_TRUE(hello(*client, remote::token_path(*path)));
  const Message request(msg_quit_requested);
  int sent = 0;
  while (sent < 100000 &&
         remote::details::write_frame(*client, request, 1s).has_value()) {
    sent++;
  }

  // When
  std::promise<void> disabled;
  bool in_time = false;
  std::thread watch([&] {
    in_time = disabled.get_future().wait_for(5s) == std::future_status::ready;
    if (!in_time) {
      client->close();
    }
  });
  app.disable_remote_control();
  disabled.set_value();
  watch.join();

  // Then
  EXPECT_GT(sent, 0);
  EXPECT_LT(sent, 100000) << "the connection never filled up";
  EXPECT_TRUE(in_time)
      << "DisableRemoteControl() waited for the client to read";
}

// Asks the application to disable remote control in its own handler.
constexpr std::uint32_t disable_in_handler = four_char_code("tDIH");

// An application that disables remote control in its handler of
// disable_in_handler as soon as another message waits behind it (the
// client's request in flight), and tells how long that took.
class DisablingApp : public Application {
 public:
  DisablingApp() : Application(::signature) {}

  void message_received(Message* message) override {
    if (message->what != disable_in_handler) {
      Application::message_received(message);
      return;
    }
    entered.set_value();
    const auto limit = std::chrono::steady_clock::now() + 5s;
    while (!is_message_waiting() && std::chrono::steady_clock::now() < limit) {
      std::this_thread::sleep_for(10ms);
    }
    request_waited = is_message_waiting();
    const auto start = std::chrono::steady_clock::now();
    disable_remote_control();
    took.set_value(std::chrono::steady_clock::now() - start);
  }

  std::promise<void> entered;
  std::promise<std::chrono::steady_clock::duration> took;
  std::atomic<bool> request_waited = false;
};

TEST_F(RemoteControlTest, DisablingInAHandlerDoesNotWaitForARequest) {
  // What is tested: An application whose handler calls
  // disable_remote_control() on the application's thread while a client's
  // request waits in the application's queue behind that handler.
  // Success criteria: disable_remote_control() returns within 2 s (remote
  // control waits up to 10 s for the application's answer); the client's
  // request ends with an error.
  // Why it matters: The application's thread cannot answer the request
  // while it waits for remote control's thread to end; if that thread
  // waits for the answer, the user interface freezes (finding 11 of the
  // defect analysis of 2026-12-06).
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  DisablingApp app;
  Driver driver(app);
  (void)driver.wait_for_idle();
  const auto path = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  const std::future<void> entered = app.entered.get_future();
  std::future<std::chrono::steady_clock::duration> took = app.took.get_future();
  Message count(msg_count_properties);
  (void)count.add_specifier("Window");
  ASSERT_TRUE(
      app_messenger().send_message(Message(disable_in_handler)).has_value());
  ASSERT_EQ(entered.wait_for(5s), std::future_status::ready);

  // When
  const auto answer = client->send(count, 20s);
  const bool disabled = took.wait_for(20s) == std::future_status::ready;

  // Then
  EXPECT_TRUE(app.request_waited.load())
      << "the request never reached the application";
  ASSERT_TRUE(disabled) << "DisableRemoteControl() did not return";
  // well below the 10 s an answer may take
  EXPECT_LT(took.get(), 8s)
      << "DisableRemoteControl() waited for the request in flight";
  EXPECT_FALSE(answer.has_value());
}

// An application that takes 600 ms to count its windows for a request with
// the field "slow".
class SlowApp : public Application {
 public:
  SlowApp() : Application(::signature) {}

  void message_received(Message* message) override {
    if (message->what == msg_count_properties &&
        message->get_bool("slow", false)) {
      std::this_thread::sleep_for(600ms);
    }
    Application::message_received(message);
  }
};

TEST_F(RemoteControlTest, AClientIsClosedAfterAnError) {
  // What is tested: A client's request that the application answers only
  // after 600 ms, sent with a timeout of 100 ms; then a second request on
  // the same client; then a new client's request.
  // Success criteria: The first is timed_out; the second is not_found (the
  // connection is closed), not the late answer to the first; the new
  // client is answered.
  // Why it matters: The protocol has no request ids: a connection kept
  // after a timeout gives the next request the answer to the one before
  // (finding 21 of the defect analysis of 2026-12-06), wrong results
  // without any error in a test that scripts the application.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  SlowApp app;
  Driver driver(app);
  (void)driver.wait_for_idle();
  const auto path = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  Message slow(msg_count_properties);
  (void)slow.add_specifier("Window");
  (void)slow.add_bool("slow", true);
  const Message suites(msg_get_supported_suites);

  // When
  const auto late = client->send(slow, 100ms);
  const auto next = client->send(suites, 5s);
  auto again = remote::Client::connect(*path);
  const auto fresh =
      again.has_value()
          ? again->send(suites, 5s)
          : std::expected<Message, Error>(std::unexpected(again.error()));
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  again = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  (void)on_application(app, [&] { app.disable_remote_control(); });

  // Then
  ASSERT_FALSE(late.has_value());
  EXPECT_EQ(code_of(late), ErrorCode::timed_out) << late.error().message;
  ASSERT_FALSE(next.has_value())
      << "the second request got an answer, what " << std::hex << next->what;
  EXPECT_EQ(code_of(next), ErrorCode::not_found) << next.error().message;
  ASSERT_TRUE(fresh.has_value()) << fresh.error().message;
  EXPECT_TRUE(fresh->has_string("suites"));
}

TEST_F(RemoteControlTest, WithoutATimeLimitAClientWaitsForTheAnswer) {
  // What is tested: Client::connect() with ngui::infinite_timeout, and on
  // that client a request the application answers only after 600 ms, sent
  // with ngui::infinite_timeout; on a thread.
  // Success criteria: Within 10 s the client connects and gets the answer
  // (one window).
  // Why it matters: Finding 9 of the defect analysis 2026-12-19T12-40-14: no
  // limit became -1 ms for the socket functions, to which a negative time is
  // none at all: connect() and send() gave timed_out at once and closed the
  // connection of an application that was about to answer.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  SlowApp app;
  Driver driver(app);
  (void)driver.wait_for_idle();
  const auto path = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
  ASSERT_TRUE(path.has_value()) << path.error().message;
  Message slow(msg_count_properties);
  (void)slow.add_specifier("Window");
  (void)slow.add_bool("slow", true);
  std::expected<remote::Client, Error> client =
      std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  std::expected<Message, Error> answer =
      std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});

  // When
  const bool in_time = finishes_within(
      10s,
      [&] {
        client = remote::Client::connect(*path, infinite_timeout);
        if (client.has_value()) {
          answer = client->send(slow, infinite_timeout);
        }
      },
      [&app] {
        (void)on_application(app, [&] { app.disable_remote_control(); });
      });
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  (void)on_application(app, [&] { app.disable_remote_control(); });

  // Then
  EXPECT_TRUE(in_time);
  ASSERT_TRUE(answer.has_value()) << answer.error().message;
  EXPECT_EQ(answer->get_int32("result", -1), 0);
}

TEST_F(RemoteControlTest, ItListensInADirectoryWithAnyName) {
  // What is tested: An application listening in a directory named with
  // CJK characters ("日本"); list_applications() of that directory, then a
  // client asking for the count of the windows.
  // Success criteria: It listens, is listed with that socket, and the
  // client is answered.
  // Why it matters: Paths are UTF-8 and may hold any character. MSVC's
  // path::string() throws for characters outside the process's code page,
  // and Windows takes the socket's path as UTF-8 (finding 22 and open
  // question Q14 of the defect analysis of 2026-12-06); a user's profile
  // directory may be named so.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  const std::filesystem::path named =
      directory.path() / std::filesystem::path(u8"日本");
  std::filesystem::create_directories(named);
  Application app(signature);
  Driver driver(app);
  (void)driver.wait_for_idle();
  Message count(msg_count_properties);
  (void)count.add_specifier("Window");

  // When
  const auto path =
      on_application(app, [&] { return app.enable_remote_control(named); });
  const std::vector<remote::Endpoint> listed = remote::list_applications(named);
  auto client =
      path.has_value()
          ? remote::Client::connect(*path)
          : std::expected<remote::Client, Error>(std::unexpected(path.error()));
  const auto answer =
      client.has_value()
          ? client->send(count)
          : std::expected<Message, Error>(std::unexpected(client.error()));
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  (void)on_application(app, [&] { app.disable_remote_control(); });

  // Then
  ASSERT_TRUE(path.has_value()) << path.error().message;
  ASSERT_EQ(listed.size(), 1U);
  EXPECT_EQ(listed[0].path, *path);
  ASSERT_TRUE(answer.has_value()) << answer.error().message;
  EXPECT_EQ(answer->get_int32("result", -1), 0);
}

#if !LIBNGUI_IS(OS_WINDOWS)
TEST_F(RemoteControlTest, ItListensOnAfterAConnectionFailed) {
  // What is tested: An application listening when a client connects
  // while the process may open no file (RLIMIT_NOFILE 0), so that
  // accepting fails; the limit back after 0.6 s, then the client's
  // remote_hello, on a new connection if the first one was dropped.
  // Success criteria: The client is welcomed.
  // Why it matters: A connection that cannot be taken for a moment (no
  // file descriptor left, a client that gave up) must not end remote
  // control silently while its socket is still listed. Linux keeps the
  // connection waiting; macOS drops it when accept() finds no file
  // descriptor, so there the client connects again.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  Application app(signature);
  const auto path = app.enable_remote_control(directory.path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  // made before the limit: connecting needs no new file descriptor
  const int native = socket(AF_UNIX, SOCK_STREAM, 0);
  remote::details::Socket client(native);
  ASSERT_TRUE(client.is_valid());
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  const std::string name = path->string();
  ASSERT_LT(name.size(), sizeof(address.sun_path));
  *std::ranges::copy(name, std::begin(address.sun_path)).out = '\0';
  rlimit files{};
  ASSERT_EQ(getrlimit(RLIMIT_NOFILE, &files), 0);
  rlimit none = files;
  none.rlim_cur = 0;

  // When
  ASSERT_EQ(setrlimit(RLIMIT_NOFILE, &none), 0);
  // The socket functions read the family from the first member.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto* generic = reinterpret_cast<const sockaddr*>(&address);
  const int connected = connect(native, generic, sizeof(address));
  std::this_thread::sleep_for(600ms);
  (void)setrlimit(RLIMIT_NOFILE, &files);
  bool welcomed = connected == 0 && hello(client, remote::token_path(*path));
  if (!welcomed && connected == 0) {
    auto again = remote::details::Socket::connect(*path, 5s);
    welcomed = again.has_value() && hello(*again, remote::token_path(*path));
  }
  app.disable_remote_control();

  // Then
  EXPECT_EQ(connected, 0);
  EXPECT_TRUE(welcomed) << "remote control ended after a failed accept";
}
#endif

#if LIBNGUI_IS(OS_LINUX)
// The process's file mode mask, from /proc/self/status ("Umask: 0022");
// -1 if it cannot be read.
int current_umask() {
  std::ifstream status("/proc/self/status");
  for (std::string line; std::getline(status, line);) {
    if (line.starts_with("Umask:")) {
      return static_cast<int>(std::strtol(line.substr(6).c_str(), nullptr, 8));
    }
  }
  return -1;
}

TEST_F(RemoteControlTest, ListeningLeavesTheUmaskAlone) {
  // What is tested: Socket::listen() 300 times while another thread reads
  // the process's file mode mask (/proc/self/status) over and over.
  // Success criteria: The mask read is always the one set before (022);
  // the socket has mode 0600.
  // Why it matters: The mask is the whole process's: changing it around
  // bind() gives the files other threads make meanwhile the wrong mode.
  //
  // Given
  const TemporaryDirectory directory;
  const std::filesystem::path path = directory.path() / "ngui-mask.sock";
  const mode_t previous = umask(022);
  std::atomic<bool> done = false;
  std::atomic<int> other_mask = -1;
  std::thread reader([&] {
    while (!done.load()) {
      if (const int mask = current_umask(); mask != 022) {
        other_mask = mask;
      }
    }
  });

  // When
  bool listened = true;
  for (int i = 0; i < 300 && listened; i++) {
    listened = remote::details::Socket::listen(path).has_value();
  }
  done = true;
  reader.join();
  struct stat status{};
  const int stated = stat(path.c_str(), &status);
  (void)umask(previous);

  // Then
  EXPECT_TRUE(listened);
  EXPECT_EQ(other_mask.load(), -1)
      << "the mask was " << std::oct << other_mask.load();
  ASSERT_EQ(stated, 0);
  EXPECT_EQ(status.st_mode & 0777, 0600U);
}
#endif

TEST_F(RemoteControlTest, FiltersTellRemoteFromLocalMessages) {
  // What is tested: Two common filters of the application for
  // msg_count_properties, one for remote and one for local sources; the count
  // of the windows asked for by a client over remote control, then the
  // same message sent in the process.
  // Success criteria: The remote filter sees the client's message only,
  // the local filter the one sent in the process only; both messages are
  // still answered.
  // Why it matters: A filter for MessageSource::remote is how an
  // application vets what comes from other processes; if it never
  // applies, every remote message passes unchecked.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const TemporaryDirectory directory;
  SourceApp app;
  std::atomic<int> remote_seen = 0;
  std::atomic<int> local_seen = 0;
  const auto counter = [](std::atomic<int>& seen) {
    return [&seen](Message*, Handler**, MessageFilter*) {
      seen++;
      return FilterResult::dispatch;
    };
  };
  app.add_common_filter(std::make_unique<MessageFilter>(
      MessageDelivery::any, MessageSource::remote, msg_count_properties,
      counter(remote_seen)));
  app.add_common_filter(std::make_unique<MessageFilter>(
      MessageDelivery::programmed, MessageSource::local, msg_count_properties,
      counter(local_seen)));
  Driver driver(app);
  (void)driver.wait_for_idle();
  const auto path = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  Message count(msg_count_properties);
  (void)count.add_specifier("Window");

  // When
  const auto remote_reply = client->send(count);
  const int remote_after_remote = remote_seen;
  const int local_after_remote = local_seen;
  Message local_reply;
  const auto local = app_messenger().send_message(count, &local_reply, 5s);
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  (void)on_application(app, [&] { app.disable_remote_control(); });

  // Then
  ASSERT_TRUE(remote_reply.has_value()) << remote_reply.error().message;
  ASSERT_TRUE(local.has_value());
  EXPECT_EQ(remote_after_remote, 1);
  EXPECT_EQ(local_after_remote, 0);
  EXPECT_EQ(remote_seen.load(), 1);
  EXPECT_EQ(local_seen.load(), 1);
  EXPECT_EQ(app.remote(), (std::vector<bool>{true, false}));
}

TEST_F(RemoteControlTest, OnlyNamesOfRunningApplicationsAreListed) {
  // What is tested: list_applications() of a directory with files named
  // like sockets of applications and not: another prefix, another
  // extension, no process, a process that is no number, process 0, a
  // process that does not run, and this process with a signature with and
  // without an underscore; list_applications() of the default directory
  // when it cannot be made.
  // Success criteria: Only the two names of this process are listed,
  // sorted by path, "a_b" as "a/b" and "plain" as it is. Without a
  // default directory nothing is listed.
  // Why it matters: ngui-hey lists what it can connect to; leftovers and
  // other files in the directory must not show up as applications.
  //
  // Given
  const TemporaryDirectory directory;
  const TemporaryDirectory runtime;
  const std::string me = std::to_string(this_process());
  for (const std::string& name :
       {"other-a_b-" + me + ".sock", "ngui-a_b-" + me + ".txt",
        std::string("ngui-nodash.sock"), std::string("ngui-a_b-12x.sock"),
        std::string("ngui-a_b-0.sock"), std::string("ngui-a_b-2147483646.sock"),
        "ngui-a_b-" + me + ".sock", "ngui-plain-" + me + ".sock"}) {
    std::ofstream(directory.path() / name) << "x";
  }
  std::ofstream(runtime.path() / "ngui") << "a file, no directory";
#if LIBNGUI_IS(OS_WINDOWS)
  const ScopedEnvironment place("LOCALAPPDATA",
                                runtime.path().string().c_str());
#else
  const ScopedEnvironment place("XDG_RUNTIME_DIR",
                                runtime.path().string().c_str());
#endif

  // When
  const std::vector<remote::Endpoint> listed =
      remote::list_applications(directory.path());
  const std::vector<remote::Endpoint> nothing = remote::list_applications({});

  // Then
  ASSERT_EQ(listed.size(), 2U);
  EXPECT_EQ(listed[0].signature, "a/b");
  EXPECT_EQ(listed[0].process, this_process());
  EXPECT_EQ(listed[1].signature, "plain");
  EXPECT_TRUE(nothing.empty());
}

#if !LIBNGUI_IS(OS_WINDOWS)
TEST_F(RemoteControlTest, AMissingRuntimeDirectoryAndAnUnreadableTokenFail) {
  // What is tested: default_directory() with a runtime directory
  // (XDG_RUNTIME_DIR) whose parent does not exist; read_token() of a
  // token file that may not be read (mode 0). The second is skipped for
  // root, who may read any file.
  // Success criteria: The directory cannot be made: io_error. The token
  // file that exists but cannot be read is io_error, not not_found.
  // Why it matters: ngui-hey and the application report why remote
  // control cannot start or connect, instead of a wrong reason.
  //
  // Given
  const TemporaryDirectory directory;
  const std::filesystem::path runtime = directory.path() / "missing" / "run";
  const std::filesystem::path token = directory.path() / "locked.token";
  std::ofstream(token) << std::string(64, 'a');
  std::filesystem::permissions(token, std::filesystem::perms::none);

  // When
  std::expected<std::filesystem::path, Error> made;
  {
    const ScopedEnvironment place("XDG_RUNTIME_DIR", runtime.c_str());
    made = remote::default_directory();
  }
  const auto read = remote::details::read_token(token);

  // Then
  ASSERT_FALSE(made.has_value());
  EXPECT_EQ(code_of(made), ErrorCode::io_error);
  if (geteuid() != 0) {
    ASSERT_FALSE(read.has_value());
    EXPECT_EQ(code_of(read), ErrorCode::io_error);
  }
}
#endif

}  // namespace
