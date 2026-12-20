/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/remote_control.hpp>

#include "support/fixed_text_system.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/remote_server.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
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
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#include <process.h>
#else
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// Short, so that the socket paths stay within the limit of AF_UNIX.
constexpr const char* signature = "application/x-vnd.nr";

std::int64_t this_process() {
#ifdef _WIN32
  return _getpid();
#else
  return getpid();
#endif
}

// A new empty directory under the temporary directory, removed at the end.
class TemporaryDirectory {
 public:
  TemporaryDirectory()
      : path_(std::filesystem::temp_directory_path() /
              ("nr" + std::to_string(this_process()) + "-" +
               std::to_string(count++))) {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
    std::filesystem::create_directories(path_);
#ifndef _WIN32
    std::filesystem::permissions(path_, std::filesystem::perms::owner_all);
#endif
  }

  ~TemporaryDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  TemporaryDirectory(const TemporaryDirectory&) = delete;
  TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;
  TemporaryDirectory(TemporaryDirectory&&) = delete;
  TemporaryDirectory& operator=(TemporaryDirectory&&) = delete;

  [[nodiscard]] const std::filesystem::path& path() const { return path_; }

 private:
  static inline int count = 0;
  std::filesystem::path path_;
};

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

// Runs \a call on a thread; false if it took longer than \a limit, and then
// \a release, which must end what the call waits for, runs before the
// thread is joined (a hang becomes a failure, not a test that never ends).
template <typename Call, typename Release>
bool finishes_within(std::chrono::milliseconds limit, Call call,
                     Release release) {
  std::promise<void> finished;
  const std::future<void> done = finished.get_future();
  std::thread thread([&call, &finished] {
    call();
    finished.set_value();
  });
  const bool in_time = done.wait_for(limit) == std::future_status::ready;
  if (!in_time) {
    release();
  }
  thread.join();
  return in_time;
}

TEST(RemoteControlTest, ItIsOffUntilAsked) {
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
  EXPECT_EQ(connected.error().code, ErrorCode::not_found);
}

TEST(RemoteControlTest, AFailedMoveKeepsWhatListens) {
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

TEST(RemoteControlTest, AnotherNameOfTheSameDirectoryStartsAnew) {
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

TEST(RemoteControlTest, AClientScriptsTheApplication) {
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
  text::TextSystem::set_default(&text);
  const TemporaryDirectory directory;
  Application app(signature);
  Driver driver(app);
  const Messenger window = open_settings();
  (void)driver.wait_for_idle();
  const auto path = app.enable_remote_control(directory.path());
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
  app.disable_remote_control();
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(title_reply.has_value()) << title_reply.error().message;
  EXPECT_EQ(title_reply->get_string("result", ""), "Settings");
  ASSERT_TRUE(set_reply.has_value());
  EXPECT_TRUE(scripting_result(*set_reply).has_value());
  ASSERT_TRUE(value_reply.has_value());
  EXPECT_EQ(value_reply->get_int32("result", -1), 1);
  ASSERT_TRUE(quit_reply.has_value());
  EXPECT_EQ(scripting_result(*quit_reply).error().code,
            ErrorCode::not_supported);
  ASSERT_TRUE(count_reply.has_value());
  EXPECT_EQ(count_reply->get_int32("result", 0), 1);
  EXPECT_TRUE(wrote.has_value());
  ASSERT_TRUE(bad_reply.has_value()) << bad_reply.error().message;
  EXPECT_EQ(scripting_result(*bad_reply).error().code, ErrorCode::bad_data);
}

TEST(RemoteControlTest, TheEnvironmentTurnsItOn) {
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
#ifdef _WIN32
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
#ifndef _WIN32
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
  EXPECT_EQ(remote::default_directory().error().code,
            ErrorCode::invalid_argument);
#endif
}

TEST(RemoteControlTest, ConnectionsNeedTheToken) {
  // What is tested: An application listening in a temporary directory: a
  // connection whose first request is a scripting message, one whose
  // remote_hello has a wrong token of the right length, one without a
  // token; a Client (it reads the token file); the token file's contents
  // and who may read it; the token after enabling again; a Client when the
  // token file is gone.
  // Success criteria: The first three connections are closed without an
  // answer (not_found when reading) and the application still answers the
  // Client. The token is 64 lowercase hexadecimal digits, a new one after
  // enabling again. On POSIX the file has mode 0600; on Windows its access
  // list is protected (inherits nothing) and has one entry, for the user.
  // Without the file the Client is not_found.
  // Why it matters: Specification 24.14: besides rule T4 every connection
  // proves itself with a token that only the user can read, also where
  // the peer's user cannot be checked (Windows) or the directory is not
  // the default one.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  Application app(signature);
  Driver driver(app);
  (void)driver.wait_for_idle();
  const auto path = app.enable_remote_control(directory.path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  const std::filesystem::path token_file = remote::token_path(*path);
  Message count(msg_count_properties);
  (void)count.add_specifier("Window");
  const auto refused = [&](const Message& first) {
    auto socket = remote::details::Socket::connect(*path, 5s);
    if (!socket.has_value() ||
        !remote::details::write_frame(*socket, first, 5s).has_value()) {
      return false;
    }
    const auto answer = remote::details::read_frame(*socket, 10s);
    return !answer.has_value() && answer.error().code == ErrorCode::not_found;
  };
  Message wrong(remote::remote_hello);
  (void)wrong.add_string("token", std::string(64, '0'));

  // When
  const auto token = remote::details::read_token(token_file);
  const bool scripting_first = refused(count);
  const bool wrong_token = refused(wrong);
  const bool no_token = refused(Message(remote::remote_hello));
  auto client = remote::Client::connect(*path);
  const auto answer =
      client.has_value()
          ? client->send(count)
          : std::expected<Message, Error>(std::unexpected(client.error()));
#ifdef _WIN32
  PACL list = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  const DWORD read = GetNamedSecurityInfoW(
      token_file.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
      nullptr, &list, nullptr, &descriptor);
  SECURITY_DESCRIPTOR_CONTROL control = 0;
  DWORD revision = 0;
  const bool protected_list =
      read == ERROR_SUCCESS &&
      GetSecurityDescriptorControl(descriptor, &control, &revision) &&
      (control & SE_DACL_PROTECTED) != 0;
  const DWORD entries =
      read == ERROR_SUCCESS && list != nullptr ? list->AceCount : 0;
  bool for_the_user = false;
  void* entry = nullptr;
  if (entries == 1 && GetAce(list, 0, &entry)) {
    HANDLE process = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process)) {
      DWORD size = 0;
      (void)GetTokenInformation(process, TokenUser, nullptr, 0, &size);
      std::vector<std::byte> user(size);
      if (size > 0 &&
          GetTokenInformation(process, TokenUser, user.data(), size, &size)) {
        const auto* allowed = static_cast<ACCESS_ALLOWED_ACE*>(entry);
        for_the_user =
            allowed->Header.AceType == ACCESS_ALLOWED_ACE_TYPE &&
            EqualSid(
                const_cast<DWORD*>(&allowed->SidStart),
                // GetTokenInformation() fills a TOKEN_USER into the byte buffer
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
                reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid);
      }
      CloseHandle(process);
    }
  }
  if (descriptor != nullptr) {
    LocalFree(descriptor);
  }
#else
  struct stat status{};
  const int stated = stat(token_file.c_str(), &status);
#endif
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  const auto again = app.enable_remote_control(directory.path());
  const auto new_token = remote::details::read_token(token_file);
  std::error_code ignored;
  std::filesystem::remove(token_file, ignored);
  const auto without_file = remote::Client::connect(*path);
  app.disable_remote_control();

  // Then
  ASSERT_TRUE(token.has_value()) << token.error().message;
  EXPECT_EQ(token->size(), 64U);
  EXPECT_EQ(token->find_first_not_of("0123456789abcdef"), std::string::npos);
  EXPECT_TRUE(scripting_first);
  EXPECT_TRUE(wrong_token);
  EXPECT_TRUE(no_token);
  ASSERT_TRUE(answer.has_value()) << answer.error().message;
  EXPECT_EQ(answer->get_int32("result", -1), 0);
#ifdef _WIN32
  EXPECT_TRUE(protected_list);
  EXPECT_EQ(entries, 1u);
  EXPECT_TRUE(for_the_user);
#else
  ASSERT_EQ(stated, 0);
  EXPECT_EQ(status.st_mode & 0777, 0600U);
#endif
  ASSERT_TRUE(again.has_value()) << again.error().message;
  ASSERT_TRUE(new_token.has_value());
  EXPECT_NE(*new_token, *token);
  ASSERT_FALSE(without_file.has_value());
  EXPECT_EQ(without_file.error().code, ErrorCode::not_found);
}

TEST(RemoteControlTest, AHelloLargerThanAHelloNeedsIsRefused) {
  // What is tested: An application listening in a temporary directory; a
  // connection that announces a first frame of 1 MiB (only the length is
  // sent, no payload); then a Client asking for the count of windows with
  // a request of more than 64 KiB.
  // Success criteria: The first connection is closed without an answer
  // (not_found when reading) in less than half the time the application
  // waits for a hello (5 s), that is without waiting for the payload; the
  // Client is welcomed and its large request is answered.
  // Why it matters: Before a connection proves itself with the token, any
  // process of the same user may connect; it must not make the
  // application allocate up to the frame limit of 16 MiB (ADR-008). After
  // the hello, frames keep that limit.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  Application app(signature);
  Driver driver(app);
  (void)driver.wait_for_idle();
  const auto path = app.enable_remote_control(directory.path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  const std::uint32_t announced = 1024 * 1024;
  std::vector<std::byte> header;
  for (int shift = 0; shift < 32; shift += 8) {
    header.push_back(static_cast<std::byte>((announced >> shift) & 0xff));
  }
  Message count(msg_count_properties);
  (void)count.add_specifier("Window");
  (void)count.add_string(
      "padding", std::string(static_cast<std::size_t>(100 * 1024), 'p'));

  // When
  auto raw = remote::details::Socket::connect(*path, 5s);
  ASSERT_TRUE(raw.has_value()) << raw.error().message;
  const auto wrote = raw->write_all(header, 5s);
  const auto start = std::chrono::steady_clock::now();
  const auto answer = remote::details::read_frame(*raw, 10s);
  const auto took = std::chrono::steady_clock::now() - start;
  raw->close();
  auto client = remote::Client::connect(*path);
  const auto counted =
      client.has_value()
          ? client->send(count)
          : std::expected<Message, Error>(std::unexpected(client.error()));
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  app.disable_remote_control();

  // Then
  EXPECT_TRUE(wrote.has_value());
  ASSERT_FALSE(answer.has_value());
  EXPECT_EQ(answer.error().code, ErrorCode::not_found)
      << answer.error().message;
  EXPECT_LT(took, 2500ms);
  ASSERT_TRUE(counted.has_value()) << counted.error().message;
  EXPECT_EQ(counted->get_int32("result", -1), 0);
}

TEST(RemoteControlTest, FramesAreChecked) {
  // What is tested: encode_frame() and decode_frame() of a scripting
  // message; frames whose length does not match, that are too large, too
  // short, or whose payload is no message.
  // Success criteria: The message comes back equal; every bad frame is
  // bad_data.
  // Why it matters: The frames come from another process; a length must
  // not make the application read or allocate what the sender likes.
  //
  // Given
  Message message(msg_get_property);
  (void)message.add_specifier("Title");
  (void)message.add_specifier("Window", 0);
  const auto frame = remote::details::encode_frame(message);
  ASSERT_TRUE(frame.has_value());
  std::vector<std::byte> truncated(frame->begin(), frame->end() - 1);
  std::vector<std::byte> huge = {std::byte{0xff}, std::byte{0xff},
                                 std::byte{0xff}, std::byte{0xff}};
  const std::vector<std::byte> short_frame = {std::byte{1}};
  std::vector<std::byte> no_message = {std::byte{2},   std::byte{0},
                                       std::byte{0},   std::byte{0},
                                       std::byte{'x'}, std::byte{'y'}};

  // When
  const auto decoded = remote::details::decode_frame(*frame);

  // Then
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, message);
  EXPECT_EQ(remote::details::decode_frame(truncated).error().code,
            ErrorCode::bad_data);
  EXPECT_EQ(remote::details::decode_frame(huge).error().code,
            ErrorCode::bad_data);
  EXPECT_EQ(remote::details::decode_frame(short_frame).error().code,
            ErrorCode::bad_data);
  EXPECT_FALSE(remote::details::decode_frame(no_message).has_value());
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

TEST(RemoteControlTest, MessagesFromAClientAreRemote) {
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
  text::TextSystem::set_default(&text);
  const TemporaryDirectory directory;
  SourceApp app;
  Driver driver(app);
  (void)driver.wait_for_idle();
  const auto path = app.enable_remote_control(directory.path());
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
  app.disable_remote_control();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(remote_reply.has_value()) << remote_reply.error().message;
  ASSERT_TRUE(local.has_value());
  EXPECT_EQ(app.remote(), (std::vector<bool>{true, false}));
}

TEST(RemoteControlTest, AClientThatReadsNothingDoesNotHoldUpDisabling) {
  // What is tested: A client that sends requests (msg_quit_requested, which
  // remote control answers itself) without reading the answers, until the
  // connection takes no more; then disable_remote_control(), on a thread.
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
  const bool in_time = finishes_within(
      5s, [&app] { app.disable_remote_control(); },
      [&client] { client->close(); });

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

TEST(RemoteControlTest, DisablingInAHandlerDoesNotWaitForARequest) {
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
  const auto path = app.enable_remote_control(directory.path());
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
  EXPECT_LT(took.get(), 2s)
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

TEST(RemoteControlTest, AClientIsClosedAfterAnError) {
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
  const auto path = app.enable_remote_control(directory.path());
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
  app.disable_remote_control();

  // Then
  ASSERT_FALSE(late.has_value());
  EXPECT_EQ(late.error().code, ErrorCode::timed_out) << late.error().message;
  ASSERT_FALSE(next.has_value())
      << "the second request got an answer, what " << std::hex << next->what;
  EXPECT_EQ(next.error().code, ErrorCode::not_found) << next.error().message;
  ASSERT_TRUE(fresh.has_value()) << fresh.error().message;
  EXPECT_TRUE(fresh->has_string("suites"));
}

TEST(RemoteControlTest, WithoutATimeLimitAClientWaitsForTheAnswer) {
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
  const auto path = app.enable_remote_control(directory.path());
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
      [&app] { app.disable_remote_control(); });
  client = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  app.disable_remote_control();

  // Then
  EXPECT_TRUE(in_time);
  ASSERT_TRUE(answer.has_value()) << answer.error().message;
  EXPECT_EQ(answer->get_int32("result", -1), 0);
}

TEST(RemoteControlTest, AHelloMustComeWithinItsTimeInAll) {
  // What is tested: A connection that sends a hello frame of 1000 bytes
  // one byte every 400 ms, and looks after each byte whether the
  // application closed it, for at most 12 s.
  // Success criteria: The application closes the connection within 7 s
  // (it gives a hello 5 s).
  // Why it matters: Before it proves itself with the token, any process
  // of the user may connect; the single connection remote control serves
  // must not be held for as long as a slow sender likes, only for the
  // time a hello has in all (finding 35 of the defect analysis of
  // 2026-12-06).
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  Application app(signature);
  const auto path = app.enable_remote_control(directory.path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto raw = remote::details::Socket::connect(*path, 5s);
  ASSERT_TRUE(raw.has_value()) << raw.error().message;
  const std::uint32_t announced = 1000;
  std::vector<std::byte> frame;
  for (int shift = 0; shift < 32; shift += 8) {
    frame.push_back(static_cast<std::byte>((announced >> shift) & 0xff));
  }
  frame.resize(4 + announced, std::byte{'h'});

  // When
  const auto start = std::chrono::steady_clock::now();
  bool closed = false;
  for (std::size_t i = 0; i < frame.size() && !closed &&
                          std::chrono::steady_clock::now() - start < 12s;
       i++) {
    closed = !raw->write_all(std::span(frame).subspan(i, 1), 1s).has_value();
    std::array<std::byte, 1> answer{};
    const auto read = raw->read_exact(answer, 0ms);
    closed = closed ||
             (!read.has_value() && read.error().code == ErrorCode::not_found);
    if (!closed) {
      std::this_thread::sleep_for(400ms);
    }
  }
  const auto took = std::chrono::steady_clock::now() - start;
  raw->close();
  app.disable_remote_control();

  // Then
  EXPECT_TRUE(closed) << "a hello sent slowly held the connection";
  EXPECT_LT(took, 7s);
}

TEST(RemoteControlTest, ItListensInADirectoryWithAnyName) {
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
  const auto path = app.enable_remote_control(named);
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
  app.disable_remote_control();

  // Then
  ASSERT_TRUE(path.has_value()) << path.error().message;
  ASSERT_EQ(listed.size(), 1U);
  EXPECT_EQ(listed[0].path, *path);
  ASSERT_TRUE(answer.has_value()) << answer.error().message;
  EXPECT_EQ(answer->get_int32("result", -1), 0);
}

TEST(RemoteControlTest, ClientsKeepTheirTimeout) {
  // What is tested: Client::connect() to a socket at which nothing
  // accepts connections: with a timeout of 0; then, after its queue
  // of connections is full (raw connections of 100 ms until one fails),
  // with 300 ms. Each on a thread.
  // Success criteria: Both fail within 5 s, the first timed_out; on Linux
  // the second timed_out as well (other systems refuse a full queue at
  // once: not_found).
  // Why it matters: Remote control's client promises timed_out after its
  // timeout: 0 must not become poll()'s "for ever" (a negative one is a
  // programming error now; API consistency analysis 2026-12-16T15-02-14,
  // finding 61), and a full queue (many ngui-hey at once) must not block
  // connect() for ever.
  //
  // Given
  const TestEnvironment environment;
  const TemporaryDirectory directory;
  const std::filesystem::path path = directory.path() / "ngui-busy.sock";
  auto listener = remote::details::Socket::listen(path);
  ASSERT_TRUE(listener.has_value()) << listener.error().message;
  ASSERT_TRUE(remote::details::write_token(remote::token_path(path),
                                           std::string(64, 'a'))
                  .has_value());
  const auto release = [&listener] { listener->close(); };
  std::expected<remote::Client, Error> zero =
      std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  std::expected<remote::Client, Error> full =
      std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  std::vector<remote::details::Socket> queued;

  // When
  const bool zero_in_time = finishes_within(
      5s, [&] { zero = remote::Client::connect(path, 0ms); }, release);
  const bool full_in_time = finishes_within(
      5s,
      [&] {
        while (queued.size() < 64) {
          auto raw = remote::details::Socket::connect(path, 100ms);
          if (!raw.has_value()) {
            break;
          }
          queued.push_back(std::move(*raw));
        }
        full = remote::Client::connect(path, 300ms);
      },
      release);

  // Then
  EXPECT_TRUE(zero_in_time) << "a timeout of 0 waited for ever";
  ASSERT_FALSE(zero.has_value());
  EXPECT_EQ(zero.error().code, ErrorCode::timed_out) << zero.error().message;
  EXPECT_TRUE(full_in_time) << "a full queue of connections blocked the client";
  EXPECT_LT(queued.size(), 64U);
  ASSERT_FALSE(full.has_value());
#ifdef __linux__
  EXPECT_EQ(full.error().code, ErrorCode::timed_out) << full.error().message;
#endif
}

#ifndef _WIN32
TEST(RemoteControlTest, ItListensOnAfterAConnectionFailed) {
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

#ifdef __linux__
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

TEST(RemoteControlTest, ListeningLeavesTheUmaskAlone) {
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

TEST(RemoteControlTest, FiltersTellRemoteFromLocalMessages) {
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
  text::TextSystem::set_default(&text);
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
  const auto path = app.enable_remote_control(directory.path());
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
  app.disable_remote_control();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(remote_reply.has_value()) << remote_reply.error().message;
  ASSERT_TRUE(local.has_value());
  EXPECT_EQ(remote_after_remote, 1);
  EXPECT_EQ(local_after_remote, 0);
  EXPECT_EQ(remote_seen.load(), 1);
  EXPECT_EQ(local_seen.load(), 1);
  EXPECT_EQ(app.remote(), (std::vector<bool>{true, false}));
}

TEST(RemoteControlTest, BadPathsAndTokensAreRefused) {
  // What is tested: Sockets at an empty path, at one too long for a socket
  // address and in a missing directory; a connection to a path without
  // socket; a deadline after the longest timeout; tokens in a missing
  // directory, in a short file and in no file; a server whose token or
  // socket cannot be made; which messages are remote commands.
  // Success criteria: Empty and too long paths are invalid_argument, the
  // missing directory io_error, no socket not_found; the longest timeout
  // never ends. A token cannot be written into a missing directory
  // (io_error); a short one is bad_data, a missing one not_found. The
  // server fails in both cases and leaves no token file behind. The seven
  // scripting messages are remote commands, others are not.
  // Why it matters: Remote control is set up from paths of the user's
  // environment; whatever is wrong there must come back as an error.
  //
  // Given
  const TemporaryDirectory directory;
  const std::filesystem::path missing = directory.path() / "missing";
  const std::filesystem::path long_path =
      directory.path() / (std::string(120, 'n') + ".sock");
  const std::filesystem::path short_token = directory.path() / "short.token";
  {
    std::ofstream file(short_token, std::ios::binary);
    file << "0123";
  }

  // When
  const auto empty_listen = remote::details::Socket::listen({});
  const auto long_listen = remote::details::Socket::listen(long_path);
  const auto missing_listen =
      remote::details::Socket::listen(missing / "ngui.sock");
  const auto empty_connect = remote::details::Socket::connect({}, 1s);
  const auto missing_connect =
      remote::details::Socket::connect(directory.path() / "none.sock", 1s);
  const auto never =
      remote::details::deadline_after(std::chrono::milliseconds::max());
  const auto written =
      remote::details::write_token(missing / "ngui.token", "0123");
  const auto short_read = remote::details::read_token(short_token);
  const auto missing_read =
      remote::details::read_token(directory.path() / "none.token");
  const auto no_token =
      remote::details::RemoteServer::start(missing / "ngui.sock", Messenger());
  const auto no_socket =
      remote::details::RemoteServer::start(long_path, Messenger());

  // Then
  EXPECT_EQ(empty_listen.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(long_listen.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(missing_listen.error().code, ErrorCode::io_error);
  EXPECT_EQ(empty_connect.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(missing_connect.error().code, ErrorCode::not_found);
  EXPECT_EQ(never, std::chrono::steady_clock::time_point::max());
  EXPECT_EQ(written.error().code, ErrorCode::io_error);
  EXPECT_EQ(short_read.error().code, ErrorCode::bad_data);
  EXPECT_EQ(missing_read.error().code, ErrorCode::not_found);
  EXPECT_EQ(no_token.error().code, ErrorCode::io_error);
  EXPECT_EQ(no_socket.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(std::filesystem::exists(remote::token_path(long_path)));
  for (const std::uint32_t what :
       {msg_get_property, msg_set_property, msg_create_property,
        msg_delete_property, msg_count_properties, msg_execute_property,
        msg_get_supported_suites}) {
    EXPECT_TRUE(remote::details::is_remote_command(what)) << what;
  }
  EXPECT_FALSE(remote::details::is_remote_command(msg_quit_requested));
}

TEST(RemoteControlTest, OnlyNamesOfRunningApplicationsAreListed) {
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
#ifdef _WIN32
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

// A server that welcomes no one: it answers the first hello with \a answer,
// or closes the connection without an answer if it is nullopt.
class FalseServer {
 public:
  FalseServer(const std::filesystem::path& path, std::optional<Message> answer)
      : listener_(*remote::details::Socket::listen(path)),
        thread_([this, answer = std::move(answer)] {
          for (int i = 0; i < 50; i++) {
            auto accepted = listener_.accept(100ms);
            if (accepted.has_value() && accepted->has_value()) {
              remote::details::Socket connection = std::move(**accepted);
              (void)remote::details::read_frame(connection, 5s);
              if (answer.has_value()) {
                (void)remote::details::write_frame(connection, *answer, 5s);
              }
              return;
            }
          }
        }) {
    (void)remote::details::write_token(remote::token_path(path),
                                       std::string(64, 'a'));
  }

  ~FalseServer() { thread_.join(); }
  FalseServer(const FalseServer&) = delete;
  FalseServer& operator=(const FalseServer&) = delete;
  FalseServer(FalseServer&&) = delete;
  FalseServer& operator=(FalseServer&&) = delete;

 private:
  remote::details::Socket listener_;
  std::thread thread_;
};

TEST(RemoteControlTest, AClientNeedsAWelcome) {
  // What is tested: Client::connect() to a server that answers the hello
  // with another message, and to one that closes the connection without
  // an answer; a server whose application messenger leads nowhere asked
  // for its suites by a client moved onto the client of another server.
  // Success criteria: Another answer is bad_data, no answer
  // invalid_argument (the token was refused). The server without
  // application answers msg_message_not_understood with an error, on the
  // connection the moved client brought along.
  // Why it matters: A client must not take whatever listens at a path for
  // an application, and a server must answer even when the application
  // cannot be asked.
  //
  // Given
  const TemporaryDirectory directory;
  const std::filesystem::path wrong_path = directory.path() / "wrong.sock";
  const std::filesystem::path silent_path = directory.path() / "silent.sock";
  const std::filesystem::path server_path = directory.path() / "server.sock";
  const std::filesystem::path other_path = directory.path() / "other.sock";
  std::optional<Error> wrong_error;
  std::optional<Error> silent_error;

  // When
  {
    const FalseServer wrong(wrong_path, Message(four_char_code("nope")));
    if (auto client = remote::Client::connect(wrong_path, 5s); !client) {
      wrong_error = client.error();
    }
  }
  {
    const FalseServer silent(silent_path, std::nullopt);
    if (auto client = remote::Client::connect(silent_path, 5s); !client) {
      silent_error = client.error();
    }
  }
  auto server = remote::details::RemoteServer::start(server_path, Messenger());
  ASSERT_TRUE(server.has_value()) << server.error().message;
  auto other = remote::details::RemoteServer::start(other_path, Messenger());
  ASSERT_TRUE(other.has_value()) << other.error().message;
  auto first = remote::Client::connect(server_path, 5s);
  ASSERT_TRUE(first.has_value()) << first.error().message;
  auto second = remote::Client::connect(other_path, 5s);
  ASSERT_TRUE(second.has_value()) << second.error().message;
  *second = std::move(*first);
  const auto reply = second->send(Message(msg_get_supported_suites), 5s);
  second = std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  server->reset();
  other->reset();

  // Then
  ASSERT_TRUE(wrong_error.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(wrong_error->code, ErrorCode::bad_data);
  ASSERT_TRUE(silent_error.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(silent_error->code, ErrorCode::invalid_argument);
  ASSERT_TRUE(reply.has_value()) << reply.error().message;
  EXPECT_EQ(reply->what, msg_message_not_understood);
  EXPECT_TRUE(reply->has_int32("error"));
}

TEST(RemoteControlTest, ALargeFrameWaitsForTheReader) {
  // What is tested: A frame of 8 MiB written over a connection whose
  // other end reads it on another thread meanwhile.
  // Success criteria: The writer waits whenever the socket's buffer is
  // full and is done when the reader has all of it; the reader gets the
  // message with all its bytes.
  // Why it matters: Replies can be larger than a socket's buffer; the
  // writer must wait for room instead of failing.
  //
  // Given
  const TemporaryDirectory directory;
  const std::filesystem::path path = directory.path() / "large.sock";
  auto listener = remote::details::Socket::listen(path);
  ASSERT_TRUE(listener.has_value()) << listener.error().message;
  auto writer = remote::details::Socket::connect(path, 5s);
  ASSERT_TRUE(writer.has_value()) << writer.error().message;
  auto accepted = listener->accept(5s);
  ASSERT_TRUE(accepted.has_value());
  ASSERT_TRUE(accepted->has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  remote::details::Socket reader = std::move(**accepted);
  constexpr std::size_t large_size = std::size_t{8} * 1024 * 1024;
  Message large(four_char_code("BIG "));
  (void)large.add_string("text", std::string(large_size, 'x'));

  // When
  std::expected<Message, Error> read =
      std::unexpected(Error{.code = ErrorCode::not_found, .message = ""});
  std::thread thread(
      [&reader, &read] { read = remote::details::read_frame(reader, 10s); });
  const auto written = remote::details::write_frame(*writer, large, 10s);
  thread.join();

  // Then
  EXPECT_TRUE(written.has_value()) << written.error().message;
  ASSERT_TRUE(read.has_value()) << read.error().message;
  EXPECT_EQ(read->get_string("text", "").size(), large_size);
}

#ifndef _WIN32
TEST(RemoteControlTest, AMissingRuntimeDirectoryAndAnUnreadableTokenFail) {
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
  EXPECT_EQ(made.error().code, ErrorCode::io_error);
  if (geteuid() != 0) {
    ASSERT_FALSE(read.has_value());
    EXPECT_EQ(read.error().code, ErrorCode::io_error);
  }
}
#endif

}  // namespace
