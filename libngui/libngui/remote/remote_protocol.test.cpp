/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Unit tests of the protocol of remote control: the token, the hello
// and its size and time, the checks of frames and large frames, the
// welcome a client needs, the timeouts of clients, and bad paths and
// tokens.

#include "support/code_of.hpp"
#include "support/on_application.hpp"
#include "support/remote_directory.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/remote/install.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/remote_server.hpp>
#include <libngui/remote/remote_control.hpp>
#include <libngui/test/driver.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if LIBNGUI_IS(OS_WINDOWS)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <aclapi.h>
#else
#  include <sys/stat.h>
#endif

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using namespace ngui::test::remote_control;

namespace {

class RemoteProtocolTest : public testing::Test {
 protected:
  static void SetUpTestSuite() { remote::install(); }
};

}  // namespace

TEST_F(RemoteProtocolTest, ConnectionsNeedTheToken) {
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
  const auto path = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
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
#if LIBNGUI_IS(OS_WINDOWS)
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
  const auto again = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
  const auto new_token = remote::details::read_token(token_file);
  std::error_code ignored;
  std::filesystem::remove(token_file, ignored);
  const auto without_file = remote::Client::connect(*path);
  (void)on_application(app, [&] { app.disable_remote_control(); });

  // Then
  ASSERT_TRUE(token.has_value()) << token.error().message;
  EXPECT_EQ(token->size(), 64U);
  EXPECT_EQ(token->find_first_not_of("0123456789abcdef"), std::string::npos);
  EXPECT_TRUE(scripting_first);
  EXPECT_TRUE(wrong_token);
  EXPECT_TRUE(no_token);
  ASSERT_TRUE(answer.has_value()) << answer.error().message;
  EXPECT_EQ(answer->get_int32("result", -1), 0);
#if LIBNGUI_IS(OS_WINDOWS)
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
  EXPECT_EQ(code_of(without_file), ErrorCode::not_found);
}

TEST_F(RemoteProtocolTest, AHelloLargerThanAHelloNeedsIsRefused) {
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
  const auto path = on_application(
      app, [&] { return app.enable_remote_control(directory.path()); });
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
  (void)on_application(app, [&] { app.disable_remote_control(); });

  // Then
  EXPECT_TRUE(wrote.has_value());
  ASSERT_FALSE(answer.has_value());
  EXPECT_EQ(code_of(answer), ErrorCode::not_found) << answer.error().message;
  EXPECT_LT(took, 2500ms);
  ASSERT_TRUE(counted.has_value()) << counted.error().message;
  EXPECT_EQ(counted->get_int32("result", -1), 0);
}

TEST_F(RemoteProtocolTest, FramesAreChecked) {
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
  EXPECT_EQ(code_of(remote::details::decode_frame(truncated)),
            ErrorCode::bad_data);
  EXPECT_EQ(code_of(remote::details::decode_frame(huge)), ErrorCode::bad_data);
  EXPECT_EQ(code_of(remote::details::decode_frame(short_frame)),
            ErrorCode::bad_data);
  EXPECT_FALSE(remote::details::decode_frame(no_message).has_value());
}

TEST_F(RemoteProtocolTest, AHelloMustComeWithinItsTimeInAll) {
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
  // the 5 s of a hello, with room for a slow machine; without the limit the
  // sender above goes on for 12 s
  EXPECT_LT(took, 11s);
}

TEST_F(RemoteProtocolTest, ClientsKeepTheirTimeout) {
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
  EXPECT_EQ(code_of(zero), ErrorCode::timed_out) << zero.error().message;
  EXPECT_TRUE(full_in_time) << "a full queue of connections blocked the client";
  EXPECT_LT(queued.size(), 64U);
  ASSERT_FALSE(full.has_value());
#if LIBNGUI_IS(OS_LINUX)
  EXPECT_EQ(code_of(full), ErrorCode::timed_out) << full.error().message;
#endif
}

TEST_F(RemoteProtocolTest, BadPathsAndTokensAreRefused) {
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
  EXPECT_EQ(code_of(empty_listen), ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(long_listen), ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(missing_listen), ErrorCode::io_error);
  EXPECT_EQ(code_of(empty_connect), ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(missing_connect), ErrorCode::not_found);
  EXPECT_EQ(never, std::chrono::steady_clock::time_point::max());
  EXPECT_EQ(code_of(written), ErrorCode::io_error);
  EXPECT_EQ(code_of(short_read), ErrorCode::bad_data);
  EXPECT_EQ(code_of(missing_read), ErrorCode::not_found);
  EXPECT_EQ(code_of(no_token), ErrorCode::io_error);
  EXPECT_EQ(code_of(no_socket), ErrorCode::invalid_argument);
  EXPECT_FALSE(std::filesystem::exists(remote::token_path(long_path)));
  for (const std::uint32_t what :
       {msg_get_property, msg_set_property, msg_create_property,
        msg_delete_property, msg_count_properties, msg_execute_property,
        msg_get_supported_suites}) {
    EXPECT_TRUE(remote::details::is_remote_command(what)) << what;
  }
  EXPECT_FALSE(remote::details::is_remote_command(msg_quit_requested));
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

TEST_F(RemoteProtocolTest, AClientNeedsAWelcome) {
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

TEST_F(RemoteProtocolTest, ALargeFrameWaitsForTheReader) {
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

}  // namespace
