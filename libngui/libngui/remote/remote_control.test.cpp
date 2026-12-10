/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/remote_control.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/property_info.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/window.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <aclapi.h>
#include <process.h>
// windows.h makes SendMessage a macro; BMessenger has a method of that name
#undef SendMessage
#else
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#endif

#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/remote_server.hpp>
#include "support/fixed_text_system.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// Short, so that the socket paths stay within the limit of AF_UNIX.
constexpr const char* kSignature = "application/x-vnd.nr";

std::int64_t ThisProcess() {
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
      : fPath(std::filesystem::temp_directory_path() /
              ("nr" + std::to_string(ThisProcess()) + "-" +
               std::to_string(sCount++))) {
    std::error_code ignored;
    std::filesystem::remove_all(fPath, ignored);
    std::filesystem::create_directories(fPath);
#ifndef _WIN32
    std::filesystem::permissions(fPath, std::filesystem::perms::owner_all);
#endif
  }

  ~TemporaryDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(fPath, ignored);
  }

  const std::filesystem::path& Path() const { return fPath; }

 private:
  static inline int sCount = 0;
  std::filesystem::path fPath;
};

// The window "Settings" with a check box "check".
BMessenger OpenSettings() {
  auto window = std::make_unique<BWindow>(gfx::Rect{0, 0, 200, 100}, "Settings",
                                          BWindowLook::Titled);
  window->AddChild(std::make_unique<BCheckBox>(gfx::Rect{10, 10, 190, 30},
                                               "check", "Save", nullptr));
  window->Show();
  return *BLooper::Run(std::move(window));
}

// Sends kRemoteHello with the token in \a tokenFile on \a socket; whether
// the application answered kRemoteWelcome.
bool Hello(remote::detail::Socket& socket,
           const std::filesystem::path& tokenFile) {
  const auto token = remote::detail::ReadToken(tokenFile);
  if (!token.has_value()) {
    return false;
  }
  BMessage hello(remote::kRemoteHello);
  (void)hello.AddString("token", *token);
  if (!remote::detail::WriteFrame(socket, hello, 5s).has_value()) {
    return false;
  }
  const auto welcome = remote::detail::ReadFrame(socket, 5s);
  return welcome.has_value() && welcome->what == remote::kRemoteWelcome;
}

// Runs \a call on a thread; false if it took longer than \a limit, and then
// \a release, which must end what the call waits for, runs before the
// thread is joined (a hang becomes a failure, not a test that never ends).
template <typename Call, typename Release>
bool FinishesWithin(std::chrono::milliseconds limit, Call call,
                    Release release) {
  std::promise<void> finished;
  std::future<void> done = finished.get_future();
  std::thread thread([&call, &finished] {
    call();
    finished.set_value();
  });
  const bool inTime = done.wait_for(limit) == std::future_status::ready;
  if (!inTime) {
    release();
  }
  thread.join();
  return inTime;
}

TEST(RemoteControlTest, ItIsOffUntilAsked) {
  // What is tested: An application made without NGUI_REMOTE_CONTROL and
  // without EnableRemoteControl(); then enabled and disabled again.
  // Success criteria: Without being asked it has no socket and none is
  // listed; enabled, its socket is listed with its signature and process;
  // disabled, the socket and its token file are gone and connecting to it
  // is NotFound.
  // Why it matters: Rule T4: the transport is off unless the user or the
  // program turns it on, and leaves nothing behind when it is off again.
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory directory;
  BApplication app(kSignature);

  // When
  const std::filesystem::path before = app.RemoteControlPath();
  const std::vector<remote::Endpoint> none =
      remote::ListApplications(directory.Path());
  const auto path = app.EnableRemoteControl(directory.Path());
  const std::vector<remote::Endpoint> listed =
      remote::ListApplications(directory.Path());
  app.DisableRemoteControl();
  const bool removed = path.has_value() && !std::filesystem::exists(*path) &&
                       !std::filesystem::exists(remote::TokenPath(*path));
  const auto connected =
      path.has_value() ? remote::Client::Connect(*path)
                       : std::expected<remote::Client, Error>(
                             std::unexpected(Error{ErrorCode::NotFound, ""}));

  // Then
  EXPECT_TRUE(before.empty());
  EXPECT_TRUE(none.empty());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  EXPECT_EQ(*path,
            remote::EndpointPath(directory.Path(), kSignature, ThisProcess()));
  ASSERT_EQ(listed.size(), 1u);
  EXPECT_EQ(listed[0].signature, kSignature);
  EXPECT_EQ(listed[0].process, ThisProcess());
  EXPECT_TRUE(removed);
  EXPECT_TRUE(app.RemoteControlPath().empty());
  ASSERT_FALSE(connected.has_value());
  EXPECT_EQ(connected.error().code, ErrorCode::NotFound);
}

TEST(RemoteControlTest, AClientScriptsTheApplication) {
  // What is tested: A client connected to the socket of a running
  // application with a window: get the title of Window 0, set and get the
  // value of the check box, count the windows, all on one connection; a
  // message that is no scripting message (kQuitRequested); a frame that
  // is no message, on a connection of its own after the token.
  // Success criteria: "Settings"; the check box is 1 after setting it;
  // 1 window. kQuitRequested is refused (NotSupported) and the
  // application keeps running (the next request is answered); the bad
  // frame is answered BadData.
  // Why it matters: Remote control is scripting from another process
  // (specification 20.7); it must not be a way to send the application
  // anything else, nor crash on what arrives.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  TextSystem::SetDefault(&text);
  const TemporaryDirectory directory;
  BApplication app(kSignature);
  Driver driver(app);
  const BMessenger window = OpenSettings();
  (void)driver.WaitForIdle();
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::Connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  BMessage title(kGetProperty);
  (void)title.AddSpecifier("Title");
  (void)title.AddSpecifier("Window", 0);
  BMessage set(kSetProperty);
  (void)set.AddSpecifier("Value");
  (void)set.AddSpecifier("View", "check");
  (void)set.AddSpecifier("Window", "Settings");
  (void)set.AddInt32("data", 1);
  BMessage value(kGetProperty);
  (void)value.AddSpecifier("Value");
  (void)value.AddSpecifier("View", "check");
  (void)value.AddSpecifier("Window", "Settings");
  BMessage count(kCountProperties);
  (void)count.AddSpecifier("Window");

  // When
  const auto titleReply = client->Send(title);
  const auto setReply = client->Send(set);
  const auto valueReply = client->Send(value);
  const auto quitReply = client->Send(BMessage(kQuitRequested));
  const auto countReply = client->Send(count);
  // one connection at a time: the client's first
  client = std::unexpected(Error{ErrorCode::NotFound, ""});
  auto raw = remote::detail::Socket::Connect(*path, 5s);
  ASSERT_TRUE(raw.has_value());
  ASSERT_TRUE(Hello(*raw, remote::TokenPath(*path)));
  const std::vector<std::byte> garbage = {
      std::byte{3},   std::byte{0},   std::byte{0},  std::byte{0},
      std::byte{'b'}, std::byte{'a'}, std::byte{'d'}};
  const auto wrote = raw->WriteAll(garbage, 5s);
  const auto badReply = remote::detail::ReadFrame(*raw, 5s);
  app.DisableRemoteControl();
  (void)window.SendMessage(kQuitRequested);
  (void)window.WaitForLooperQuit(5s);
  TextSystem::SetDefault(nullptr);

  // Then
  ASSERT_TRUE(titleReply.has_value()) << titleReply.error().message;
  EXPECT_EQ(titleReply->GetString("result", ""), "Settings");
  ASSERT_TRUE(setReply.has_value());
  EXPECT_TRUE(ScriptingResult(*setReply).has_value());
  ASSERT_TRUE(valueReply.has_value());
  EXPECT_EQ(valueReply->GetInt32("result", -1), 1);
  ASSERT_TRUE(quitReply.has_value());
  EXPECT_EQ(ScriptingResult(*quitReply).error().code, ErrorCode::NotSupported);
  ASSERT_TRUE(countReply.has_value());
  EXPECT_EQ(countReply->GetInt32("result", 0), 1);
  EXPECT_TRUE(wrote.has_value());
  ASSERT_TRUE(badReply.has_value()) << badReply.error().message;
  EXPECT_EQ(ScriptingResult(*badReply).error().code, ErrorCode::BadData);
}

TEST(RemoteControlTest, TheEnvironmentTurnsItOn) {
  // What is tested: An application started with NGUI_REMOTE_CONTROL=1 and
  // the user's runtime directory (XDG_RUNTIME_DIR, on Windows LOCALAPPDATA)
  // in a temporary directory; on POSIX the modes of directory and socket;
  // on POSIX a runtime directory whose "ngui" others may enter.
  // Success criteria: It listens in the default directory under the
  // runtime directory; the directory has mode 0700, the socket 0600. A
  // directory with mode 0755 is refused: no socket, and
  // DefaultDirectory() is InvalidArgument.
  // Why it matters: Rule T4: switched on explicitly at start, and the
  // socket only for the user the application runs as.
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory runtime;
#ifdef _WIN32
  const ScopedEnvironment place("LOCALAPPDATA",
                                runtime.Path().string().c_str());
#else
  const ScopedEnvironment place("XDG_RUNTIME_DIR",
                                runtime.Path().string().c_str());
#endif
  const ScopedEnvironment on("NGUI_REMOTE_CONTROL", "1");

  // When
  std::filesystem::path path;
  {
    BApplication app(kSignature);
    path = app.RemoteControlPath();
  }
  const auto directory = remote::DefaultDirectory();

  // Then
  ASSERT_TRUE(directory.has_value()) << directory.error().message;
  EXPECT_EQ(path, remote::EndpointPath(*directory, kSignature, ThisProcess()));
  EXPECT_FALSE(std::filesystem::exists(path));
#ifndef _WIN32
  struct stat status{};
  ASSERT_EQ(stat(directory->c_str(), &status), 0);
  EXPECT_EQ(status.st_mode & 0777, 0700u);
  {
    BApplication app(kSignature);
    ASSERT_EQ(stat(app.RemoteControlPath().c_str(), &status), 0);
    EXPECT_EQ(status.st_mode & 0777, 0600u);
  }
  std::filesystem::permissions(*directory,
                               std::filesystem::perms::owner_all |
                                   std::filesystem::perms::group_read |
                                   std::filesystem::perms::group_exec |
                                   std::filesystem::perms::others_read |
                                   std::filesystem::perms::others_exec);
  {
    BApplication app(kSignature);
    EXPECT_TRUE(app.RemoteControlPath().empty());
  }
  EXPECT_EQ(remote::DefaultDirectory().error().code,
            ErrorCode::InvalidArgument);
#endif
}

TEST(RemoteControlTest, ConnectionsNeedTheToken) {
  // What is tested: An application listening in a temporary directory: a
  // connection whose first request is a scripting message, one whose
  // kRemoteHello has a wrong token of the right length, one without a
  // token; a Client (it reads the token file); the token file's contents
  // and who may read it; the token after enabling again; a Client when the
  // token file is gone.
  // Success criteria: The first three connections are closed without an
  // answer (NotFound when reading) and the application still answers the
  // Client. The token is 64 lowercase hexadecimal digits, a new one after
  // enabling again. On POSIX the file has mode 0600; on Windows its access
  // list is protected (inherits nothing) and has one entry, for the user.
  // Without the file the Client is NotFound.
  // Why it matters: Specification 24.14: besides rule T4 every connection
  // proves itself with a token that only the user can read, also where
  // the peer's user cannot be checked (Windows) or the directory is not
  // the default one.
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory directory;
  BApplication app(kSignature);
  Driver driver(app);
  (void)driver.WaitForIdle();
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  const std::filesystem::path tokenFile = remote::TokenPath(*path);
  BMessage count(kCountProperties);
  (void)count.AddSpecifier("Window");
  const auto refused = [&](const BMessage& first) {
    auto socket = remote::detail::Socket::Connect(*path, 5s);
    if (!socket.has_value() ||
        !remote::detail::WriteFrame(*socket, first, 5s).has_value()) {
      return false;
    }
    const auto answer = remote::detail::ReadFrame(*socket, 10s);
    return !answer.has_value() && answer.error().code == ErrorCode::NotFound;
  };
  BMessage wrong(remote::kRemoteHello);
  (void)wrong.AddString("token", std::string(64, '0'));

  // When
  const auto token = remote::detail::ReadToken(tokenFile);
  const bool scriptingFirst = refused(count);
  const bool wrongToken = refused(wrong);
  const bool noToken = refused(BMessage(remote::kRemoteHello));
  auto client = remote::Client::Connect(*path);
  const auto answer =
      client.has_value()
          ? client->Send(count)
          : std::expected<BMessage, Error>(std::unexpected(client.error()));
#ifdef _WIN32
  PACL list = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  const DWORD read = GetNamedSecurityInfoW(
      tokenFile.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
      nullptr, &list, nullptr, &descriptor);
  SECURITY_DESCRIPTOR_CONTROL control = 0;
  DWORD revision = 0;
  const bool protectedList =
      read == ERROR_SUCCESS &&
      GetSecurityDescriptorControl(descriptor, &control, &revision) &&
      (control & SE_DACL_PROTECTED) != 0;
  const DWORD entries =
      read == ERROR_SUCCESS && list != nullptr ? list->AceCount : 0;
  bool forTheUser = false;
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
        forTheUser =
            allowed->Header.AceType == ACCESS_ALLOWED_ACE_TYPE &&
            EqualSid(const_cast<DWORD*>(&allowed->SidStart),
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
  const int stated = stat(tokenFile.c_str(), &status);
#endif
  client = std::unexpected(Error{ErrorCode::NotFound, ""});
  const auto again = app.EnableRemoteControl(directory.Path());
  const auto newToken = remote::detail::ReadToken(tokenFile);
  std::error_code ignored;
  std::filesystem::remove(tokenFile, ignored);
  const auto withoutFile = remote::Client::Connect(*path);
  app.DisableRemoteControl();

  // Then
  ASSERT_TRUE(token.has_value()) << token.error().message;
  EXPECT_EQ(token->size(), 64u);
  EXPECT_EQ(token->find_first_not_of("0123456789abcdef"), std::string::npos);
  EXPECT_TRUE(scriptingFirst);
  EXPECT_TRUE(wrongToken);
  EXPECT_TRUE(noToken);
  ASSERT_TRUE(answer.has_value()) << answer.error().message;
  EXPECT_EQ(answer->GetInt32("result", -1), 0);
#ifdef _WIN32
  EXPECT_TRUE(protectedList);
  EXPECT_EQ(entries, 1u);
  EXPECT_TRUE(forTheUser);
#else
  ASSERT_EQ(stated, 0);
  EXPECT_EQ(status.st_mode & 0777, 0600u);
#endif
  ASSERT_TRUE(again.has_value()) << again.error().message;
  ASSERT_TRUE(newToken.has_value());
  EXPECT_NE(*newToken, *token);
  ASSERT_FALSE(withoutFile.has_value());
  EXPECT_EQ(withoutFile.error().code, ErrorCode::NotFound);
}

TEST(RemoteControlTest, AHelloLargerThanAHelloNeedsIsRefused) {
  // What is tested: An application listening in a temporary directory; a
  // connection that announces a first frame of 1 MiB (only the length is
  // sent, no payload); then a Client asking for the count of windows with
  // a request of more than 64 KiB.
  // Success criteria: The first connection is closed without an answer
  // (NotFound when reading) in less than half the time the application
  // waits for a hello (5 s), that is without waiting for the payload; the
  // Client is welcomed and its large request is answered.
  // Why it matters: Before a connection proves itself with the token, any
  // process of the same user may connect; it must not make the
  // application allocate up to the frame limit of 16 MiB (open question
  // Q21 of the defect analysis). After the hello, frames keep that limit.
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory directory;
  BApplication app(kSignature);
  Driver driver(app);
  (void)driver.WaitForIdle();
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  const std::uint32_t announced = 1024 * 1024;
  std::vector<std::byte> header;
  for (int shift = 0; shift < 32; shift += 8) {
    header.push_back(static_cast<std::byte>((announced >> shift) & 0xff));
  }
  BMessage count(kCountProperties);
  (void)count.AddSpecifier("Window");
  (void)count.AddString("padding",
                        std::string(static_cast<std::size_t>(100 * 1024), 'p'));

  // When
  auto raw = remote::detail::Socket::Connect(*path, 5s);
  ASSERT_TRUE(raw.has_value()) << raw.error().message;
  const auto wrote = raw->WriteAll(header, 5s);
  const auto start = std::chrono::steady_clock::now();
  const auto answer = remote::detail::ReadFrame(*raw, 10s);
  const auto took = std::chrono::steady_clock::now() - start;
  raw->Close();
  auto client = remote::Client::Connect(*path);
  const auto counted =
      client.has_value()
          ? client->Send(count)
          : std::expected<BMessage, Error>(std::unexpected(client.error()));
  client = std::unexpected(Error{ErrorCode::NotFound, ""});
  app.DisableRemoteControl();

  // Then
  EXPECT_TRUE(wrote.has_value());
  ASSERT_FALSE(answer.has_value());
  EXPECT_EQ(answer.error().code, ErrorCode::NotFound) << answer.error().message;
  EXPECT_LT(took, 2500ms);
  ASSERT_TRUE(counted.has_value()) << counted.error().message;
  EXPECT_EQ(counted->GetInt32("result", -1), 0);
}

TEST(RemoteControlTest, FramesAreChecked) {
  // What is tested: EncodeFrame() and DecodeFrame() of a scripting
  // message; frames whose length does not match, that are too large, too
  // short, or whose payload is no message.
  // Success criteria: The message comes back equal; every bad frame is
  // BadData.
  // Why it matters: The frames come from another process; a length must
  // not make the application read or allocate what the sender likes.
  //
  // Given
  BMessage message(kGetProperty);
  (void)message.AddSpecifier("Title");
  (void)message.AddSpecifier("Window", 0);
  const auto frame = remote::detail::EncodeFrame(message);
  ASSERT_TRUE(frame.has_value());
  std::vector<std::byte> truncated(frame->begin(), frame->end() - 1);
  std::vector<std::byte> huge = {std::byte{0xff}, std::byte{0xff},
                                 std::byte{0xff}, std::byte{0xff}};
  const std::vector<std::byte> shortFrame = {std::byte{1}};
  std::vector<std::byte> noMessage = {std::byte{2},   std::byte{0},
                                      std::byte{0},   std::byte{0},
                                      std::byte{'x'}, std::byte{'y'}};

  // When
  const auto decoded = remote::detail::DecodeFrame(*frame);

  // Then
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, message);
  EXPECT_EQ(remote::detail::DecodeFrame(truncated).error().code,
            ErrorCode::BadData);
  EXPECT_EQ(remote::detail::DecodeFrame(huge).error().code, ErrorCode::BadData);
  EXPECT_EQ(remote::detail::DecodeFrame(shortFrame).error().code,
            ErrorCode::BadData);
  EXPECT_FALSE(remote::detail::DecodeFrame(noMessage).has_value());
}

// An application that notes whether the window counts it is asked for
// (kCountProperties) come from another process.
class SourceApp : public BApplication {
 public:
  SourceApp() : BApplication(kSignature) {}

  void MessageReceived(BMessage* message) override {
    if (message->what == kCountProperties) {
      std::scoped_lock lock(fLock);
      fRemote.push_back(message->IsSourceRemote());
    }
    BApplication::MessageReceived(message);
  }

  std::vector<bool> Remote() {
    std::scoped_lock lock(fLock);
    return fRemote;
  }

 private:
  std::mutex fLock;
  std::vector<bool> fRemote;
};

TEST(RemoteControlTest, MessagesFromAClientAreRemote) {
  // What is tested: The count of the windows asked for by a client over
  // remote control, then the same message sent in the process.
  // Success criteria: IsSourceRemote() is true for the client's message
  // and false for the local one; both are answered.
  // Why it matters: Haiku's handlers can treat messages from other
  // programs with more care (IsSourceRemote()); remote control is such a
  // way in.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  TextSystem::SetDefault(&text);
  const TemporaryDirectory directory;
  SourceApp app;
  Driver driver(app);
  (void)driver.WaitForIdle();
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::Connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  BMessage count(kCountProperties);
  (void)count.AddSpecifier("Window");

  // When
  const auto remoteReply = client->Send(count);
  BMessage localReply;
  const auto local = AppMessenger().SendMessage(count, &localReply, 5s);
  client = std::unexpected(Error{ErrorCode::NotFound, ""});
  app.DisableRemoteControl();
  TextSystem::SetDefault(nullptr);

  // Then
  ASSERT_TRUE(remoteReply.has_value()) << remoteReply.error().message;
  ASSERT_TRUE(local.has_value());
  EXPECT_EQ(app.Remote(), (std::vector<bool>{true, false}));
}

TEST(RemoteControlTest, AClientThatReadsNothingDoesNotHoldUpDisabling) {
  // What is tested: A client that sends requests (kQuitRequested, which
  // remote control answers itself) without reading the answers, until the
  // connection takes no more; then DisableRemoteControl(), on a thread.
  // Success criteria: Disabling returns within 5 s although the
  // application's answers are stuck in the full connection.
  // Why it matters: Remote control's thread must not block for ever
  // writing to a client that reads nothing (a script with a bug, a
  // suspended ngui-hey): DisableRemoteControl() and BApplication's
  // destructor wait for that thread, so quitting would hang.
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory directory;
  BApplication app(kSignature);
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::detail::Socket::Connect(*path, 5s);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  ASSERT_TRUE(Hello(*client, remote::TokenPath(*path)));
  const BMessage request(kQuitRequested);
  int sent = 0;
  while (sent < 100000 &&
         remote::detail::WriteFrame(*client, request, 1s).has_value()) {
    sent++;
  }

  // When
  const bool inTime = FinishesWithin(
      5s, [&app] { app.DisableRemoteControl(); },
      [&client] { client->Close(); });

  // Then
  EXPECT_GT(sent, 0);
  EXPECT_LT(sent, 100000) << "the connection never filled up";
  EXPECT_TRUE(inTime) << "DisableRemoteControl() waited for the client to read";
}

// Asks the application to disable remote control in its own handler.
constexpr std::uint32_t kDisableInHandler = FourCharCode("tDIH");

// An application that disables remote control in its handler of
// kDisableInHandler as soon as another message waits behind it (the
// client's request in flight), and tells how long that took.
class DisablingApp : public BApplication {
 public:
  DisablingApp() : BApplication(kSignature) {}

  void MessageReceived(BMessage* message) override {
    if (message->what != kDisableInHandler) {
      BApplication::MessageReceived(message);
      return;
    }
    fEntered.set_value();
    const auto limit = std::chrono::steady_clock::now() + 5s;
    while (!IsMessageWaiting() && std::chrono::steady_clock::now() < limit) {
      std::this_thread::sleep_for(10ms);
    }
    fRequestWaited = IsMessageWaiting();
    const auto start = std::chrono::steady_clock::now();
    DisableRemoteControl();
    fTook.set_value(std::chrono::steady_clock::now() - start);
  }

  std::promise<void> fEntered;
  std::promise<std::chrono::steady_clock::duration> fTook;
  std::atomic<bool> fRequestWaited = false;
};

TEST(RemoteControlTest, DisablingInAHandlerDoesNotWaitForARequest) {
  // What is tested: An application whose handler calls
  // DisableRemoteControl() on the application's thread while a client's
  // request waits in the application's queue behind that handler.
  // Success criteria: DisableRemoteControl() returns within 2 s (remote
  // control waits up to 10 s for the application's answer); the client's
  // request ends with an error.
  // Why it matters: The application's thread cannot answer the request
  // while it waits for remote control's thread to end; if that thread
  // waits for the answer, the user interface freezes (finding 11 of the
  // defect analysis of 2026-12-06).
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory directory;
  DisablingApp app;
  Driver driver(app);
  (void)driver.WaitForIdle();
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::Connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  std::future<void> entered = app.fEntered.get_future();
  std::future<std::chrono::steady_clock::duration> took =
      app.fTook.get_future();
  BMessage count(kCountProperties);
  (void)count.AddSpecifier("Window");
  ASSERT_TRUE(
      AppMessenger().SendMessage(BMessage(kDisableInHandler)).has_value());
  ASSERT_EQ(entered.wait_for(5s), std::future_status::ready);

  // When
  const auto answer = client->Send(count, 20s);
  const bool disabled = took.wait_for(20s) == std::future_status::ready;

  // Then
  EXPECT_TRUE(app.fRequestWaited.load())
      << "the request never reached the application";
  ASSERT_TRUE(disabled) << "DisableRemoteControl() did not return";
  EXPECT_LT(took.get(), 2s)
      << "DisableRemoteControl() waited for the request in flight";
  EXPECT_FALSE(answer.has_value());
}

// An application that takes 600 ms to count its windows for a request with
// the field "slow".
class SlowApp : public BApplication {
 public:
  SlowApp() : BApplication(kSignature) {}

  void MessageReceived(BMessage* message) override {
    if (message->what == kCountProperties && message->GetBool("slow", false)) {
      std::this_thread::sleep_for(600ms);
    }
    BApplication::MessageReceived(message);
  }
};

TEST(RemoteControlTest, AClientIsClosedAfterAnError) {
  // What is tested: A client's request that the application answers only
  // after 600 ms, sent with a timeout of 100 ms; then a second request on
  // the same client; then a new client's request.
  // Success criteria: The first is TimedOut; the second is NotFound (the
  // connection is closed), not the late answer to the first; the new
  // client is answered.
  // Why it matters: The protocol has no request ids: a connection kept
  // after a timeout gives the next request the answer to the one before
  // (finding 21 of the defect analysis of 2026-12-06), wrong results
  // without any error in a test that scripts the application.
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory directory;
  SlowApp app;
  Driver driver(app);
  (void)driver.WaitForIdle();
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::Connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  BMessage slow(kCountProperties);
  (void)slow.AddSpecifier("Window");
  (void)slow.AddBool("slow", true);
  BMessage suites(kGetSupportedSuites);

  // When
  const auto late = client->Send(slow, 100ms);
  const auto next = client->Send(suites, 5s);
  auto again = remote::Client::Connect(*path);
  const auto fresh =
      again.has_value()
          ? again->Send(suites, 5s)
          : std::expected<BMessage, Error>(std::unexpected(again.error()));
  client = std::unexpected(Error{ErrorCode::NotFound, ""});
  again = std::unexpected(Error{ErrorCode::NotFound, ""});
  app.DisableRemoteControl();

  // Then
  ASSERT_FALSE(late.has_value());
  EXPECT_EQ(late.error().code, ErrorCode::TimedOut) << late.error().message;
  ASSERT_FALSE(next.has_value())
      << "the second request got an answer, what " << std::hex << next->what;
  EXPECT_EQ(next.error().code, ErrorCode::NotFound) << next.error().message;
  ASSERT_TRUE(fresh.has_value()) << fresh.error().message;
  EXPECT_TRUE(fresh->HasString("suites"));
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
  TestEnvironment environment;
  const TemporaryDirectory directory;
  BApplication app(kSignature);
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto raw = remote::detail::Socket::Connect(*path, 5s);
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
    closed = !raw->WriteAll(std::span(frame).subspan(i, 1), 1s).has_value();
    std::array<std::byte, 1> answer{};
    const auto read = raw->ReadExact(answer, 0ms);
    closed = closed ||
             (!read.has_value() && read.error().code == ErrorCode::NotFound);
    if (!closed) {
      std::this_thread::sleep_for(400ms);
    }
  }
  const auto took = std::chrono::steady_clock::now() - start;
  raw->Close();
  app.DisableRemoteControl();

  // Then
  EXPECT_TRUE(closed) << "a hello sent slowly held the connection";
  EXPECT_LT(took, 7s);
}

TEST(RemoteControlTest, ItListensInADirectoryWithAnyName) {
  // What is tested: An application listening in a directory named with
  // CJK characters ("日本"); ListApplications() of that directory, then a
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
  TestEnvironment environment;
  const TemporaryDirectory directory;
  const std::filesystem::path named =
      directory.Path() / std::filesystem::path(u8"日本");
  std::filesystem::create_directories(named);
  BApplication app(kSignature);
  Driver driver(app);
  (void)driver.WaitForIdle();
  BMessage count(kCountProperties);
  (void)count.AddSpecifier("Window");

  // When
  const auto path = app.EnableRemoteControl(named);
  const std::vector<remote::Endpoint> listed = remote::ListApplications(named);
  auto client =
      path.has_value()
          ? remote::Client::Connect(*path)
          : std::expected<remote::Client, Error>(std::unexpected(path.error()));
  const auto answer =
      client.has_value()
          ? client->Send(count)
          : std::expected<BMessage, Error>(std::unexpected(client.error()));
  client = std::unexpected(Error{ErrorCode::NotFound, ""});
  app.DisableRemoteControl();

  // Then
  ASSERT_TRUE(path.has_value()) << path.error().message;
  ASSERT_EQ(listed.size(), 1u);
  EXPECT_EQ(listed[0].path, *path);
  ASSERT_TRUE(answer.has_value()) << answer.error().message;
  EXPECT_EQ(answer->GetInt32("result", -1), 0);
}

TEST(RemoteControlTest, ClientsKeepTheirTimeout) {
  // What is tested: Client::Connect() to a socket at which nothing
  // accepts connections: with a timeout of -1 ms; then, after its queue
  // of connections is full (raw connections of 100 ms until one fails),
  // with 300 ms. Each on a thread.
  // Success criteria: Both fail within 5 s, the first TimedOut; on Linux
  // the second TimedOut as well (other systems refuse a full queue at
  // once: NotFound).
  // Why it matters: Remote control's client promises TimedOut after its
  // timeout: a negative one must not become poll()'s "for ever", and a
  // full queue (many ngui-hey at once) must not block connect() for ever.
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory directory;
  const std::filesystem::path path = directory.Path() / "ngui-busy.sock";
  auto listener = remote::detail::Socket::Listen(path);
  ASSERT_TRUE(listener.has_value()) << listener.error().message;
  ASSERT_TRUE(
      remote::detail::WriteToken(remote::TokenPath(path), std::string(64, 'a'))
          .has_value());
  const auto release = [&listener] { listener->Close(); };
  std::expected<remote::Client, Error> negative =
      std::unexpected(Error{ErrorCode::NotFound, ""});
  std::expected<remote::Client, Error> full =
      std::unexpected(Error{ErrorCode::NotFound, ""});
  std::vector<remote::detail::Socket> queued;

  // When
  const bool negativeInTime = FinishesWithin(
      5s, [&] { negative = remote::Client::Connect(path, -1ms); }, release);
  const bool fullInTime = FinishesWithin(
      5s,
      [&] {
        while (queued.size() < 64) {
          auto raw = remote::detail::Socket::Connect(path, 100ms);
          if (!raw.has_value()) {
            break;
          }
          queued.push_back(std::move(*raw));
        }
        full = remote::Client::Connect(path, 300ms);
      },
      release);

  // Then
  EXPECT_TRUE(negativeInTime) << "a negative timeout waited for ever";
  ASSERT_FALSE(negative.has_value());
  EXPECT_EQ(negative.error().code, ErrorCode::TimedOut)
      << negative.error().message;
  EXPECT_TRUE(fullInTime) << "a full queue of connections blocked the client";
  EXPECT_LT(queued.size(), 64u);
  ASSERT_FALSE(full.has_value());
#ifdef __linux__
  EXPECT_EQ(full.error().code, ErrorCode::TimedOut) << full.error().message;
#endif
}

#ifndef _WIN32
TEST(RemoteControlTest, ItListensOnAfterAConnectionFailed) {
  // What is tested: An application listening when a client connects
  // while the process may open no file (RLIMIT_NOFILE 0), so that
  // accepting fails; the limit back after 0.6 s, then the client's
  // kRemoteHello, on a new connection if the first one was dropped.
  // Success criteria: The client is welcomed.
  // Why it matters: A connection that cannot be taken for a moment (no
  // file descriptor left, a client that gave up) must not end remote
  // control silently while its socket is still listed. Linux keeps the
  // connection waiting; macOS drops it when accept() finds no file
  // descriptor, so there the client connects again.
  //
  // Given
  TestEnvironment environment;
  const TemporaryDirectory directory;
  BApplication app(kSignature);
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  // made before the limit: connecting needs no new file descriptor
  const int native = socket(AF_UNIX, SOCK_STREAM, 0);
  remote::detail::Socket client(native);
  ASSERT_TRUE(client.IsValid());
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  const std::string name = path->string();
  ASSERT_LT(name.size(), sizeof(address.sun_path));
  std::memcpy(address.sun_path, name.c_str(), name.size() + 1);
  rlimit files{};
  ASSERT_EQ(getrlimit(RLIMIT_NOFILE, &files), 0);
  rlimit none = files;
  none.rlim_cur = 0;

  // When
  ASSERT_EQ(setrlimit(RLIMIT_NOFILE, &none), 0);
  const int connected = connect(
      native, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
  std::this_thread::sleep_for(600ms);
  (void)setrlimit(RLIMIT_NOFILE, &files);
  bool welcomed = connected == 0 && Hello(client, remote::TokenPath(*path));
  if (!welcomed && connected == 0) {
    auto again = remote::detail::Socket::Connect(*path, 5s);
    welcomed = again.has_value() && Hello(*again, remote::TokenPath(*path));
  }
  app.DisableRemoteControl();

  // Then
  EXPECT_EQ(connected, 0);
  EXPECT_TRUE(welcomed) << "remote control ended after a failed accept";
}
#endif

#ifdef __linux__
// The process's file mode mask, from /proc/self/status ("Umask: 0022");
// -1 if it cannot be read.
int CurrentUmask() {
  std::ifstream status("/proc/self/status");
  for (std::string line; std::getline(status, line);) {
    if (line.starts_with("Umask:")) {
      return static_cast<int>(std::strtol(line.c_str() + 6, nullptr, 8));
    }
  }
  return -1;
}

TEST(RemoteControlTest, ListeningLeavesTheUmaskAlone) {
  // What is tested: Socket::Listen() 300 times while another thread reads
  // the process's file mode mask (/proc/self/status) over and over.
  // Success criteria: The mask read is always the one set before (022);
  // the socket has mode 0600.
  // Why it matters: The mask is the whole process's: changing it around
  // bind() gives the files other threads make meanwhile the wrong mode.
  //
  // Given
  const TemporaryDirectory directory;
  const std::filesystem::path path = directory.Path() / "ngui-mask.sock";
  const mode_t previous = umask(022);
  std::atomic<bool> done = false;
  std::atomic<int> otherMask = -1;
  std::thread reader([&] {
    while (!done.load()) {
      if (const int mask = CurrentUmask(); mask != 022) {
        otherMask = mask;
      }
    }
  });

  // When
  bool listened = true;
  for (int i = 0; i < 300 && listened; i++) {
    listened = remote::detail::Socket::Listen(path).has_value();
  }
  done = true;
  reader.join();
  struct stat status{};
  const int stated = stat(path.c_str(), &status);
  (void)umask(previous);

  // Then
  EXPECT_TRUE(listened);
  EXPECT_EQ(otherMask.load(), -1)
      << "the mask was " << std::oct << otherMask.load();
  ASSERT_EQ(stated, 0);
  EXPECT_EQ(status.st_mode & 0777, 0600u);
}
#endif

TEST(RemoteControlTest, FiltersTellRemoteFromLocalMessages) {
  // What is tested: Two common filters of the application for
  // kCountProperties, one for remote and one for local sources; the count
  // of the windows asked for by a client over remote control, then the
  // same message sent in the process.
  // Success criteria: The remote filter sees the client's message only,
  // the local filter the one sent in the process only; both messages are
  // still answered.
  // Why it matters: A filter for BMessageSource::Remote is how an
  // application vets what comes from other processes; if it never
  // applies, every remote message passes unchecked.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  TextSystem::SetDefault(&text);
  const TemporaryDirectory directory;
  SourceApp app;
  std::atomic<int> remoteSeen = 0;
  std::atomic<int> localSeen = 0;
  const auto counter = [](std::atomic<int>& seen) {
    return [&seen](BMessage*, BHandler**, BMessageFilter*) {
      seen++;
      return BFilterResult::Dispatch;
    };
  };
  app.AddCommonFilter(std::make_unique<BMessageFilter>(
      BMessageDelivery::Any, BMessageSource::Remote, kCountProperties,
      counter(remoteSeen)));
  app.AddCommonFilter(std::make_unique<BMessageFilter>(
      BMessageDelivery::Programmed, BMessageSource::Local, kCountProperties,
      counter(localSeen)));
  Driver driver(app);
  (void)driver.WaitForIdle();
  const auto path = app.EnableRemoteControl(directory.Path());
  ASSERT_TRUE(path.has_value()) << path.error().message;
  auto client = remote::Client::Connect(*path);
  ASSERT_TRUE(client.has_value()) << client.error().message;
  BMessage count(kCountProperties);
  (void)count.AddSpecifier("Window");

  // When
  const auto remoteReply = client->Send(count);
  const int remoteAfterRemote = remoteSeen;
  const int localAfterRemote = localSeen;
  BMessage localReply;
  const auto local = AppMessenger().SendMessage(count, &localReply, 5s);
  client = std::unexpected(Error{ErrorCode::NotFound, ""});
  app.DisableRemoteControl();
  TextSystem::SetDefault(nullptr);

  // Then
  ASSERT_TRUE(remoteReply.has_value()) << remoteReply.error().message;
  ASSERT_TRUE(local.has_value());
  EXPECT_EQ(remoteAfterRemote, 1);
  EXPECT_EQ(localAfterRemote, 0);
  EXPECT_EQ(remoteSeen.load(), 1);
  EXPECT_EQ(localSeen.load(), 1);
  EXPECT_EQ(app.Remote(), (std::vector<bool>{true, false}));
}

}  // namespace
