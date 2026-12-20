/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/recording.hpp>

#include "support/fixed_text_system.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <string_view>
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
#include <signal.h>  // NOLINT(modernize-deprecated-headers): SIGXFSZ
#include <stdio.h>   // NOLINT(modernize-deprecated-headers): popen()
#include <stdlib.h>  // NOLINT(modernize-deprecated-headers): WIFEXITED()
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A login form: a name, a password, a card number marked private, a check
// box and a menu field of sizes.
class LoginWindow : public Window {
 public:
  LoginWindow() : Window({100, 100, 400, 300}, "Login", WindowLook::titled) {
    add_child(std::make_unique<widgets::TextField>(
        gfx::Rect{10, 10, 290, 30}, "name", "Name:", "", nullptr));
    auto password = std::make_unique<widgets::TextField>(
        gfx::Rect{10, 40, 290, 60}, "password", "Password:", "", nullptr);
    password->text_view()->hide_typing(true);
    add_child(std::move(password));
    auto card = std::make_unique<widgets::TextField>(
        gfx::Rect{10, 70, 290, 90}, "card", "Card:", "", nullptr);
    card->set_input_private(true);
    add_child(std::move(card));
    add_child(std::make_unique<widgets::CheckBox>(
        gfx::Rect{10, 100, 200, 120}, "remember", "Remember me", nullptr));
    auto sizes = std::make_unique<widgets::PopUpMenu>("size");
    for (const char* size : {"Small", "Medium", "Large"}) {
      sizes->add_item(std::make_unique<widgets::MenuItem>(size, nullptr));
    }
    sizes->item_at(0)->set_marked(true);
    add_child(std::make_unique<widgets::MenuField>(
        gfx::Rect{10, 130, 210, 154}, "size", "Size:", std::move(sizes), true));
  }
};

// A view marked private that hears every key of its window
// (EventMask::keyboard) and keeps what it heard.
class PrivateListener : public View {
 public:
  PrivateListener() : View(gfx::Rect{10, 160, 290, 180}, "listener") {
    set_input_private(true);
    set_event_mask(EventMask::keyboard);
  }

  void key_down(std::string_view bytes) override { heard_ += bytes; }

  [[nodiscard]] std::string heard() const { return heard_; }

 private:
  std::string heard_;
};

Messenger open_login() {
  auto window = std::make_unique<LoginWindow>();
  window->show();
  return *Looper::run(std::move(window));
}

void close(const Messenger& window) {
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
}

// What the login form shows.
struct Form {
  std::string name;
  std::string password;
  std::string card;
  std::int32_t remember = -1;
  std::string size;
};

Form read(Driver& driver) {
  const WindowRef window = driver.window("Login");
  Form form;
  form.name = window.find("name").text();
  form.password = window.find("password").text();
  form.card = window.find("card").text();
  form.remember = window.find("remember").value().value_or(-1);
  form.size = window.find("size")
                  .with<widgets::MenuField>([](widgets::MenuField& field) {
                    const widgets::MenuItem* marked =
                        field.menu()->find_marked();
                    return marked != nullptr ? marked->label() : std::string();
                  })
                  .value_or("");
  return form;
}

// Fills in the form with the mouse and the keyboard, choosing "Large" in the
// size menu, with a second of the clock after the name and after the
// password.
void fill_in(Driver& driver) {
  const WindowRef window = driver.window("Login");
  ASSERT_TRUE(driver.type(window.find("name"), "Ada").has_value());
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(
      driver.type(window.find("password"), "s3cr\xC3\xABt").has_value());
  ASSERT_TRUE(driver.key(keys::backspace).has_value());
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(driver.type(window.find("card"), "4242").has_value());
  ASSERT_TRUE(driver.click(window.find("remember")).has_value());
  const std::vector<ViewRef> bars = window.find_all<widgets::MenuBar>();
  ASSERT_EQ(bars.size(), 1U);
  ASSERT_TRUE(driver.click(bars.front()).has_value());
  WindowRef popup;
  for (WindowRef const& candidate : driver.windows()) {
    if (candidate.platform_window() != nullptr &&
        candidate.platform_window()->is_popup()) {
      popup = candidate;
    }
  }
  ASSERT_TRUE(popup.is_valid());
  const gfx::Rect large =
      window.find("size")
          .with<widgets::MenuField>([](widgets::MenuField& field) {
            return field.menu()->item_at(2)->frame();
          })
          .value_or(gfx::Rect{});
  ASSERT_TRUE(driver.click_at(popup, {large.x0 + 5, (large.y0 + large.y1) / 2})
                  .has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
}

std::vector<std::byte> read_bytes(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  std::vector<char> chars((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
  const std::span<const std::byte> bytes = std::as_bytes(std::span(chars));
  return {bytes.begin(), bytes.end()};
}

bool contains(const std::vector<std::byte>& bytes, std::string_view text) {
  const auto* data = ngui::details::byte_pointer<char>(bytes.data());
  return std::string_view(data, bytes.size()).find(text) !=
         std::string_view::npos;
}

std::filesystem::path temporary_file(const char* name) {
#ifdef _WIN32
  const auto process = _getpid();
#else
  const auto process = getpid();
#endif
  return std::filesystem::temp_directory_path() /
         (std::string(name) + "-" + std::to_string(process) + ".ngrec");
}

#ifdef _WIN32
// The access list of a file: whether it takes nothing from its directory,
// how many entries it has, and whether its first entry allows the user of
// this process.
struct AccessList {
  bool is_protected = false;
  DWORD entries = 0;
  bool for_the_user = false;
};

AccessList access_list_of(const std::filesystem::path& file) {
  AccessList result;
  PACL list = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  const DWORD read = GetNamedSecurityInfoW(
      file.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr,
      &list, nullptr, &descriptor);
  SECURITY_DESCRIPTOR_CONTROL control = 0;
  DWORD revision = 0;
  result.is_protected =
      read == ERROR_SUCCESS &&
      GetSecurityDescriptorControl(descriptor, &control, &revision) &&
      (control & SE_DACL_PROTECTED) != 0;
  result.entries =
      read == ERROR_SUCCESS && list != nullptr ? list->AceCount : 0;
  void* entry = nullptr;
  if (result.entries == 1 && GetAce(list, 0, &entry)) {
    HANDLE process = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process)) {
      DWORD size = 0;
      (void)GetTokenInformation(process, TokenUser, nullptr, 0, &size);
      std::vector<std::byte> user(size);
      if (size > 0 &&
          GetTokenInformation(process, TokenUser, user.data(), size, &size)) {
        const auto* allowed = static_cast<ACCESS_ALLOWED_ACE*>(entry);
        result.for_the_user =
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
  return result;
}
#endif

#ifndef _WIN32
// Files of the process may hold at most \a size bytes while it lives
// (RLIMIT_FSIZE, with SIGXFSZ ignored: writing beyond fails with EFBIG).
class FileSizeLimit {
 public:
  explicit FileSizeLimit(rlim_t size)
      : previous_handler_(std::signal(SIGXFSZ, SIG_IGN)) {
    if (getrlimit(RLIMIT_FSIZE, &previous_) != 0) {
      return;
    }
    rlimit limit = previous_;
    limit.rlim_cur = size;
    set_ = setrlimit(RLIMIT_FSIZE, &limit) == 0;
  }

  ~FileSizeLimit() {
    if (set_) {
      (void)setrlimit(RLIMIT_FSIZE, &previous_);
    }
    (void)std::signal(SIGXFSZ, previous_handler_);
  }
  FileSizeLimit(const FileSizeLimit&) = delete;
  FileSizeLimit& operator=(const FileSizeLimit&) = delete;
  FileSizeLimit(FileSizeLimit&&) = delete;
  FileSizeLimit& operator=(FileSizeLimit&&) = delete;

  [[nodiscard]] bool is_set() const { return set_; }

 private:
  rlimit previous_{};
  void (*previous_handler_)(int) = nullptr;
  bool set_ = false;
};
#endif

TEST(RecordingTest, AFormFilledInIsReplayedHeadless) {
  // What is tested: An application with the login form records into a
  // file (start_recording()) while the driver types "Ada" as the name, a
  // password with "ë" and Backspace, "4242" as the card number (a view
  // marked private), clicks the check box and chooses "Large" in the
  // size menu (a popup), with a second of the clock after the name and
  // after the password. Then
  // the form is opened anew and the recording loaded and replayed.
  // Success criteria: The file begins with one window "Login" and the look
  // "be"; its first events are the window's frame and scale (1); no key
  // of the password or of the card number, down or up, has one of their
  // characters, and their keys are masked; the
  // name's keys are in it; the events carry the clock's seconds; a popup
  // event goes to popup 0; only the user may read the file (mode 0600, on
  // Windows an access list with the user alone that inherits nothing).
  // Replayed, the new form has "Ada", a password and a card number of
  // bullets (as many characters as typed), the check box on and "Large";
  // the replay took the recorded time on the virtual clock.
  // Why it matters: A bug met in use becomes a regression test
  // (specification 20.8), and no password or private number is in the
  // recording (rule T5).
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-recording-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const std::filesystem::path file = temporary_file("ngui-recording");
  Messenger login = open_login();
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(app.start_recording(file).has_value());
  const bool recording = app.is_recording();
  const auto again = app.start_recording(file);
  fill_in(driver);
  const Form filled = read(driver);
  const auto stopped = app.stop_recording();
  const std::vector<std::byte> bytes = read_bytes(file);
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
#ifdef _WIN32
  const AccessList access = access_list_of(file);
#else
  const auto permissions = std::filesystem::status(file).permissions();
#endif
  std::filesystem::remove(file, ignored);
  close(login);
  login = open_login();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const Clock::Time before = environment.clock().now();
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  const auto replayed = driver.replay(*loaded);
  const Clock::Time took = environment.clock().now() - before;
  const Form form = read(driver);
  close(login);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(recording);
  EXPECT_TRUE(stopped.has_value());
  EXPECT_FALSE(app.is_recording());
  EXPECT_EQ(again.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(filled.size, "Large");
  ASSERT_EQ(loaded->start.windows.size(), 1U);
  EXPECT_EQ(loaded->start.windows[0].title, "Login");
  EXPECT_EQ(loaded->start.look, "be");
  EXPECT_EQ(loaded->start.signature, "application/x-vnd.ngui-recording-test");
  ASSERT_GE(loaded->events.size(), 2U);
  EXPECT_EQ(loaded->events[0].message.what, msg_window_moved);
  EXPECT_EQ(loaded->events[0].window, 0);
  EXPECT_EQ(loaded->events[1].message.what, msg_window_resized);
  EXPECT_EQ(loaded->events[1].message.get_float("width", 0), 300.0F);
  EXPECT_EQ(loaded->events[1].message.get_float("be:scale", 0), 1.0F);
  // per event, down and up: the driver types one key per character, so the
  // whole text never stands in the file even unmasked
  bool typed_in_plain = false;
  for (const remote::RecordedEvent& event : loaded->events) {
    for (std::int32_t i = 0;
         const auto key = event.message.find_string("bytes", i); i++) {
      typed_in_plain = typed_in_plain ||
                       key->find_first_of("s3crt42") != std::string::npos ||
                       key->find("\xC3\xAB") != std::string::npos;
    }
  }
  EXPECT_FALSE(typed_in_plain);
  EXPECT_FALSE(contains(bytes, "s3cr"));
  EXPECT_FALSE(contains(bytes, "\xC3\xAB"));
  EXPECT_FALSE(contains(bytes, "4242"));
  EXPECT_TRUE(contains(bytes, "•"));
  const auto masked = std::ranges::count_if(
      loaded->events,
      [](const remote::RecordedEvent& event) { return event.masked; });
  EXPECT_EQ(masked, 2 * (6 + 1 + 4));
  const auto popup_events = std::ranges::count_if(
      loaded->events,
      [](const remote::RecordedEvent& event) { return event.popup == 0; });
  EXPECT_GE(popup_events, 1);
  EXPECT_EQ(loaded->events.back().time, Clock::Time(2s));
#ifdef _WIN32
  EXPECT_TRUE(access.is_protected);
  EXPECT_EQ(access.entries, 1U);
  EXPECT_TRUE(access.for_the_user);
#else
  EXPECT_EQ(
      permissions & std::filesystem::perms::all,
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
#endif
  ASSERT_TRUE(replayed.has_value()) << replayed.error().message;
  EXPECT_EQ(took, Clock::Time(2s));
  EXPECT_EQ(form.name, "Ada");
  EXPECT_EQ(form.password, "•••••");
  EXPECT_EQ(form.card, "••••");
  EXPECT_EQ(form.remember, 1);
  EXPECT_EQ(form.size, "Large");
}

#ifndef _WIN32
TEST(RecordingTest, WriteErrorsAreReported) {
  // What is tested: A recording of the login form whose file may grow no
  // more (RLIMIT_FSIZE at its size after the start) while the driver
  // types "Ada"; then Recording::save() of that recording over an
  // existing file while files may hold 8 bytes.
  // Success criteria: stop_recording() is io_error, and the file holds
  // whole frames only: it loads, the typing is not in it. save() is
  // io_error, the old file is as it was, and no ".part" file is left.
  // Why it matters: A full disk must not give a cut recording reported as
  // fine, nor may a failed save destroy the file it was to replace.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-recording-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const std::filesystem::path file = temporary_file("ngui-recording-full");
  const std::filesystem::path saved = temporary_file("ngui-recording-saved");
  std::filesystem::path partial = saved;
  partial += ".part";
  {
    std::ofstream old(saved, std::ios::binary);
    old << "an old file";
  }
  const Messenger login = open_login();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(app.start_recording(file).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  {
    const FileSizeLimit full(
        static_cast<rlim_t>(std::filesystem::file_size(file)));
    ASSERT_TRUE(full.is_set());
    ASSERT_TRUE(
        driver.type(driver.window("Login").find("name"), "Ada").has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
  }
  const auto stopped = app.stop_recording();
  const auto loaded = remote::Recording::load(file);
  std::expected<void, Error> save = {};
  if (loaded.has_value()) {
    const FileSizeLimit tiny(8);
    ASSERT_TRUE(tiny.is_set());
    save = loaded->save(saved);
  }
  const std::vector<std::byte> after = read_bytes(saved);
  const bool partial_left = std::filesystem::exists(partial);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  std::filesystem::remove(saved, ignored);
  std::filesystem::remove(partial, ignored);
  close(login);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_FALSE(stopped.has_value());
  EXPECT_EQ(stopped.error().code, ErrorCode::io_error);
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_FALSE(std::ranges::any_of(loaded->events,
                                   [](const remote::RecordedEvent& event) {
                                     return event.message.what == msg_key_down;
                                   }));
  ASSERT_FALSE(save.has_value());
  EXPECT_EQ(save.error().code, ErrorCode::io_error);
  EXPECT_TRUE(contains(after, "an old file"));
  EXPECT_EQ(after.size(), 11U);
  EXPECT_FALSE(partial_left);
}
#endif

TEST(RecordingTest, ReplayNamesWhatIsMissing) {
  // What is tested: Replaying a recording that began with two windows into
  // one, one whose event goes to a window that is never made, and one
  // whose event goes to a popup that is not open; and replaying without
  // a ManualClock.
  // Success criteria: not_found for the windows of the start, for event 0
  // of the missing window and for the popup; invalid_argument without the
  // virtual clock.
  // Why it matters: When the application goes another way than when it
  // was recorded, the replay says where instead of sending events
  // anywhere.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  std::expected<void, Error> without_clock;
  {
    Application app("application/x-vnd.ngui-replay-test");
    Driver driver(app);
    without_clock = driver.replay(remote::Recording{});
  }
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-replay-test");
  Driver driver(app);
  const Messenger login = open_login();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  remote::Recording two;
  two.start.windows = {{"Login"}, {"Other"}};
  remote::Recording later;
  later.start.windows = {{"Login"}};
  later.events.push_back({1s, 1, -1, false, Message(msg_mouse_moved)});
  remote::Recording popup;
  popup.start.windows = {{"Login"}};
  popup.events.push_back({0s, 0, 0, false, Message(msg_mouse_moved)});

  // When
  const auto start_missing = driver.replay(two);
  const auto window_missing = driver.replay(later);
  const auto popup_missing = driver.replay(popup);
  close(login);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(without_clock.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(start_missing.error().code, ErrorCode::not_found);
  EXPECT_EQ(window_missing.error().code, ErrorCode::not_found);
  EXPECT_NE(window_missing.error().message.find("event 0"), std::string::npos);
  EXPECT_EQ(popup_missing.error().code, ErrorCode::not_found);
}

TEST(RecordingTest, TheFileIsFramesThatMayBeCutOff) {
  // What is tested: A recording with a start and three events (one
  // masked, one of a popup, one of the application) written and read
  // back; saved and loaded; read with its last frame cut off, with the
  // first byte of an event's message damaged, without its start, empty,
  // from a file that is not there and from a directory.
  // Success criteria: Read back, start and events are as written (time,
  // window, popup, mask, message); cut off, the last event is missing and
  // the rest is there; damaged or without a start it is bad_data; a file
  // that cannot be read is io_error, and so is a directory.
  // Why it matters: A recording of a crash ends in the middle of a frame;
  // a damaged file must not replay something else. Finding 8 of the
  // defect analysis 2026-12-19T12-40-14: a directory opens for reading on
  // Linux, and the read error left load() as an exception of the file buffer
  // ("ngui-replay --dump ." ended in std::terminate).
  //
  // Given
  remote::Recording recording;
  recording.start = {.signature = "application/x-vnd.test",
                     .look = "haiku",
                     .languages = {"de", "en"},
                     .windows = {{"Main"}}};
  Message key(msg_key_down);
  (void)key.add_string("bytes", "•");
  recording.events.push_back({250ms, 0, -1, true, key});
  recording.events.push_back({1s, 0, 0, false, Message(msg_mouse_down)});
  recording.events.push_back({2s, -1, -1, false, Message(msg_quit_requested)});
  const std::filesystem::path file = temporary_file("ngui-frames");

  // When
  const auto bytes = recording.write();
  ASSERT_TRUE(bytes.has_value());
  const auto read = remote::Recording::read(*bytes);
  const auto saved = recording.save(file);
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  const auto cut =
      remote::Recording::read(std::span(*bytes).first(bytes->size() - 3));
  // the first byte of the first event's message (its format)
  const std::size_t start_size =
      remote::Recording{.start = recording.start, .events = {}}.write()->size();
  std::vector<std::byte> damaged = *bytes;
  damaged[start_size + 4] = std::byte{0xff};
  const auto broken = remote::Recording::read(damaged);
  const auto without_start =
      remote::Recording::read(std::span(*bytes).subspan(start_size));
  const auto empty = remote::Recording::read({});
  const auto missing = remote::Recording::load(file);
  const auto directory =
      remote::Recording::load(std::filesystem::temp_directory_path());

  // Then
  ASSERT_TRUE(read.has_value()) << read.error().message;
  EXPECT_EQ(read->start.signature, "application/x-vnd.test");
  EXPECT_EQ(read->start.look, "haiku");
  EXPECT_EQ(read->start.languages, (std::vector<std::string>{"de", "en"}));
  ASSERT_EQ(read->start.windows.size(), 1U);
  EXPECT_EQ(read->start.windows[0].title, "Main");
  ASSERT_EQ(read->events.size(), 3U);
  EXPECT_EQ(read->events[0].time, Clock::Time(250ms));
  EXPECT_TRUE(read->events[0].masked);
  EXPECT_EQ(read->events[0].message.get_string("bytes", ""), "•");
  EXPECT_EQ(read->events[1].popup, 0);
  EXPECT_EQ(read->events[1].message.what, msg_mouse_down);
  EXPECT_EQ(read->events[2].window, -1);
  EXPECT_TRUE(saved.has_value());
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->events.size(), 3U);
  ASSERT_TRUE(cut.has_value());
  EXPECT_EQ(cut->events.size(), 2U);
  EXPECT_EQ(broken.error().code, ErrorCode::bad_data);
  EXPECT_EQ(without_start.error().code, ErrorCode::bad_data);
  EXPECT_EQ(empty.error().code, ErrorCode::bad_data);
  EXPECT_EQ(missing.error().code, ErrorCode::io_error);
  ASSERT_FALSE(directory.has_value());
  EXPECT_EQ(directory.error().code, ErrorCode::io_error);
}

TEST(RecordingTest, ASaveWritesAFileOfItsOwn) {
  // What is tested: Recording::save() over an old file while its ".part"
  // name exists already as another name of the old file (a hard link).
  // Success criteria: The save succeeds and the file loads as the
  // recording; the old file's content, kept under a further hard link, is
  // as it was; no ".part" name is left.
  // Why it matters: Finding 6 of the defect analysis 2026-12-19T12-40-14:
  // save() opened "<file>.part" as it was and cut it off, so that a name left
  // there wrote through to the file it named: the old recording was gone before
  // the save had succeeded, against save()'s promise.
  //
  // Given
  const remote::Recording recording{
      .start = {.signature = "application/x-vnd.test",
                .look = "haiku",
                .languages = {},
                .windows = {}},
      .events = {}};
  const std::filesystem::path file = temporary_file("ngui-save-own");
  std::filesystem::path partial = file;
  partial += ".part";
  std::filesystem::path backup = file;
  backup += ".backup";
  {
    std::ofstream old(file, std::ios::binary);
    old << "an old file";
  }
  std::error_code linked;
  std::filesystem::create_hard_link(file, backup, linked);
  ASSERT_FALSE(linked) << linked.message();
  std::filesystem::create_hard_link(file, partial, linked);
  ASSERT_FALSE(linked) << linked.message();

  // When
  const auto saved = recording.save(file);
  const std::vector<std::byte> old_content = read_bytes(backup);
  const bool link_left = std::filesystem::exists(partial);
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  for (const auto& path : {file, partial, backup}) {
    std::filesystem::remove(path, ignored);
  }

  // Then
  EXPECT_TRUE(saved.has_value());
  EXPECT_TRUE(contains(old_content, "an old file"));
  EXPECT_EQ(old_content.size(), 11U);
  EXPECT_FALSE(link_left);
  EXPECT_TRUE(loaded.has_value());
}

#ifndef _WIN32
TEST(RecordingTest, ASaveReplacesASymbolicLinkAtItsPartName) {
  // What is tested: Recording::save() over an old file while its ".part"
  // name is a symbolic link to another file.
  // Success criteria: The save succeeds and the file loads as the
  // recording; the other file is as it was; no ".part" name is left, and
  // the file is no symbolic link.
  // Why it matters: Finding 6 of the defect analysis 2026-12-19T12-40-14:
  // save() followed a link left at "<file>.part", wrote the recording into the
  // file it named and then renamed the link over the file: a file the save was
  // never given was overwritten, and the recording's name pointed at it.
  // Symbolic links need a privilege on Windows, hence POSIX only.
  //
  // Given
  const remote::Recording recording{
      .start = {.signature = "application/x-vnd.test",
                .look = "haiku",
                .languages = {},
                .windows = {}},
      .events = {}};
  const std::filesystem::path file = temporary_file("ngui-save-link");
  std::filesystem::path partial = file;
  partial += ".part";
  std::filesystem::path other = file;
  other += ".other";
  {
    std::ofstream old(file, std::ios::binary);
    old << "an old file";
    std::ofstream third(other, std::ios::binary);
    third << "another file";
  }
  std::error_code linked;
  std::filesystem::create_symlink(other, partial, linked);
  ASSERT_FALSE(linked) << linked.message();

  // When
  const auto saved = recording.save(file);
  const std::vector<std::byte> other_content = read_bytes(other);
  const bool symlink_left =
      std::filesystem::exists(std::filesystem::symlink_status(partial));
  const bool became_symlink = std::filesystem::is_symlink(file);
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  for (const auto& path : {file, partial, other}) {
    std::filesystem::remove(path, ignored);
  }

  // Then
  EXPECT_TRUE(saved.has_value());
  EXPECT_TRUE(contains(other_content, "another file"));
  EXPECT_EQ(other_content.size(), 12U);
  EXPECT_FALSE(symlink_left);
  EXPECT_FALSE(became_symlink);
  EXPECT_TRUE(loaded.has_value());
}
#endif

TEST(RecordingTest, TypingIsMaskedButNotItsKeys) {
  // What is tested: mask_typing() of keys with the key code 38: one typing
  // "a", one typing "\xC3\xA9" (two bytes), a space, "@" with Option, "c" with
  // Control (down and up), Backspace, Shift+F10, Command+A (down and up); of
  // a key up without bytes, of the Menu key, and of an input method
  // composing "a\xC3\xA9" with "\xC3\xA9" selected (bytes 1 to 3).
  // Success criteria: Every character becomes one bullet and its key's
  // code 0, with Control or Option as without; the key up without bytes
  // loses its code too. Backspace, Shift+F10, the Menu key and the key
  // down of Command+A stay as they are, key code included; the key up of
  // Command+A is masked. The composition becomes two bullets with the
  // selection on the second (bytes 3 to 6).
  // Why it matters: What a view can take for typed text must not be in a
  // recording, by its character or by its key (rule T5); the keys that
  // type nothing must stay whole, or the replay could not perform the
  // editing, the shortcuts and the context menu (ADR-084).
  //
  // Given
  constexpr std::int32_t code = 38;
  const auto key_of = [](std::string_view bytes, ModifierFlags modifiers = {},
                         std::uint32_t what = msg_key_down) {
    Message key(what);
    (void)key.add_int32("key", code);
    (void)key.add_int32("modifiers",
                        static_cast<std::int32_t>(modifiers.raw()));
    (void)key.add_string("bytes", bytes);
    return key;
  };
  const std::string function_key(1, keys::function_key);
  Message release(msg_key_up);
  (void)release.add_int32("key", code);
  (void)release.add_string("bytes", "");
  Message menu_key(msg_key_down);
  (void)menu_key.add_int32("key", keys::menu_key_code);
  (void)menu_key.add_string("bytes", "");
  Message compose(msg_input_method_event);
  (void)compose.add_int32("be:opcode", input_method_changed);
  (void)compose.add_string("be:string", "a\xC3\xA9");
  (void)compose.add_int32("be:selection", 1);
  (void)compose.add_int32("be:selection", 3);

  // When
  const Message a = remote::details::mask_typing(key_of("a"));
  const Message accented = remote::details::mask_typing(key_of("\xC3\xA9"));
  const Message space = remote::details::mask_typing(key_of(" "));
  const Message at =
      remote::details::mask_typing(key_of("@", Modifier::option));
  const Message control_down =
      remote::details::mask_typing(key_of("c", Modifier::control));
  const Message control_up =
      remote::details::mask_typing(key_of("c", Modifier::control, msg_key_up));
  const Message backspace = remote::details::mask_typing(key_of("\x08"));
  const Message shift_f10 =
      remote::details::mask_typing(key_of(function_key, Modifier::shift));
  const Message select_all =
      remote::details::mask_typing(key_of("a", Modifier::command));
  const Message select_all_up =
      remote::details::mask_typing(key_of("a", Modifier::command, msg_key_up));
  const Message released = remote::details::mask_typing(release);
  const Message menu = remote::details::mask_typing(menu_key);
  const Message composed = remote::details::mask_typing(compose);

  // Then
  const std::string bullet = "\xE2\x80\xA2";
  for (const Message* typed : {&a, &accented, &space, &at, &control_down,
                               &control_up, &select_all_up}) {
    EXPECT_EQ(typed->get_string("bytes", ""), bullet);
    EXPECT_EQ(typed->get_int32("key", -1), 0);
  }
  EXPECT_EQ(released.get_string("bytes", "?"), "");
  EXPECT_EQ(released.get_int32("key", -1), 0);
  EXPECT_EQ(backspace.get_string("bytes", ""), "\x08");
  EXPECT_EQ(backspace.get_int32("key", -1), code);
  EXPECT_EQ(shift_f10.get_string("bytes", ""), function_key);
  EXPECT_EQ(shift_f10.get_int32("key", -1), code);
  EXPECT_EQ(select_all.get_string("bytes", ""), "a");
  EXPECT_EQ(select_all.get_int32("key", -1), code);
  EXPECT_EQ(menu.get_int32("key", -1), keys::menu_key_code);
  EXPECT_EQ(composed.get_string("be:string", ""), bullet + bullet);
  EXPECT_EQ(composed.find_int32("be:selection", 0).value_or(-1), 3);
  EXPECT_EQ(composed.find_int32("be:selection", 1).value_or(-1), 6);
  EXPECT_TRUE(remote::details::is_typing(msg_key_up));
  EXPECT_FALSE(remote::details::is_typing(msg_mouse_down));
}

#ifndef _WIN32
TEST(RecordingTest, WhatIsNoRegularFileIsNoRecording) {
  // What is tested: Recording::load() of the device /dev/zero and of a
  // FIFO nobody writes to.
  // Success criteria: io_error for both, and both calls return: the device
  // is not read without end and the FIFO is not waited for.
  // Why it matters: The path of a recording comes from the user (the
  // replay tool's argument, NGUI_RECORD). A device opens like a file and
  // never ends, so reading it whole takes all memory; a FIFO blocks the
  // thread until someone writes to it.
  //
  // Given
  const std::filesystem::path fifo = temporary_file("ngui-recording-fifo");
  std::error_code ignored;
  std::filesystem::remove(fifo, ignored);
  ASSERT_EQ(::mkfifo(fifo.c_str(), 0600), 0);

  // When
  const auto endless = remote::Recording::load("/dev/zero");
  const auto unwritten = remote::Recording::load(fifo);
  std::filesystem::remove(fifo, ignored);

  // Then
  ASSERT_FALSE(endless.has_value());
  EXPECT_EQ(endless.error().code, ErrorCode::io_error);
  ASSERT_FALSE(unwritten.has_value());
  EXPECT_EQ(unwritten.error().code, ErrorCode::io_error);
}
#endif

TEST(RecordingTest, ATypedBulletIsMaskedLikeAnyCharacter) {
  // What is tested: mask_typing() of keys with the key code 38 whose bytes
  // are the bullet the mask itself writes ("\xE2\x80\xA2"), two bullets,
  // and a bullet after a Backspace; and of a key down and up of Backspace
  // alone.
  // Success criteria: Each key with a bullet keeps one bullet per character
  // and gets the key code 0; the Backspace alone keeps its bytes and its
  // code.
  // Why it matters: A masked key that still has its code names the
  // character the user typed (rule T5, ADR-084). Whether a key typed
  // something follows from its bytes; a text that happens to equal its
  // mask was typed all the same.
  //
  // Given
  constexpr std::int32_t code = 38;
  const auto key_of = [](std::string_view bytes,
                         std::uint32_t what = msg_key_down) {
    Message key(what);
    (void)key.add_int32("key", code);
    (void)key.add_int32("modifiers", 0);
    (void)key.add_string("bytes", bytes);
    return key;
  };
  const std::string bullet = "\xE2\x80\xA2";

  // When
  const Message one = remote::details::mask_typing(key_of(bullet));
  const Message one_up =
      remote::details::mask_typing(key_of(bullet, msg_key_up));
  const Message two = remote::details::mask_typing(key_of(bullet + bullet));
  const Message mixed = remote::details::mask_typing(key_of("\x08" + bullet));
  const Message backspace = remote::details::mask_typing(key_of("\x08"));
  const Message backspace_up =
      remote::details::mask_typing(key_of("\x08", msg_key_up));

  // Then
  EXPECT_EQ(one.get_string("bytes", ""), bullet);
  EXPECT_EQ(one.get_int32("key", -1), 0);
  EXPECT_EQ(one_up.get_string("bytes", ""), bullet);
  EXPECT_EQ(one_up.get_int32("key", -1), 0);
  EXPECT_EQ(two.get_string("bytes", ""), bullet + bullet);
  EXPECT_EQ(two.get_int32("key", -1), 0);
  EXPECT_EQ(mixed.get_string("bytes", ""), "\x08" + bullet);
  EXPECT_EQ(mixed.get_int32("key", -1), 0);
  EXPECT_EQ(backspace.get_string("bytes", ""), "\x08");
  EXPECT_EQ(backspace.get_int32("key", -1), code);
  EXPECT_EQ(backspace_up.get_string("bytes", ""), "\x08");
  EXPECT_EQ(backspace_up.get_int32("key", -1), code);
}

TEST(RecordingTest, TypingWithControlOrOptionIsMaskedToo) {
  // What is tested: An application with the login form records while the
  // driver types into the password field: "p", then "@" with Option held
  // (how a Mac keyboard types it), "q" with Control held, "x" with Command
  // held and Backspace.
  // Success criteria: The field took "p", "@" and "q" and lost "q" to
  // Backspace, so it holds "p@"; Command+X typed nothing. In the file every
  // key down and key up is masked. The keys down are three bullets, then
  // "x" and Backspace as they were; the keys up are four bullets, the
  // release of "x" included, and Backspace. So none of "p", "@" and "q" is
  // the bytes of a key, down or up.
  // Why it matters: A window gives its views every key but those with
  // Command, so a character typed with Control or Option is typed text. A
  // password must not be in a recording whatever keys typed it (rule T5),
  // while the shortcuts and the editing still replay.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-recording-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const std::filesystem::path file = temporary_file("ngui-recording-modifiers");
  const Messenger login = open_login();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Login");

  // When
  ASSERT_TRUE(app.start_recording(file).has_value());
  ASSERT_TRUE(driver.type(window.find("password"), "p").has_value());
  ASSERT_TRUE(driver.key('@', Modifier::option).has_value());
  ASSERT_TRUE(driver.key('q', Modifier::control).has_value());
  ASSERT_TRUE(driver.key('x', Modifier::command).has_value());
  ASSERT_TRUE(driver.key(keys::backspace).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const Form form = read(driver);
  const auto stopped = app.stop_recording();
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  close(login);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(stopped.has_value());
  EXPECT_EQ(form.password, "p@");
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  std::vector<std::string> keys_down;
  std::vector<std::string> keys_up;
  for (const remote::RecordedEvent& event : loaded->events) {
    if (event.message.what == msg_key_down) {
      EXPECT_TRUE(event.masked);
      keys_down.emplace_back(event.message.get_string("bytes", ""));
    }
    if (event.message.what == msg_key_up) {
      EXPECT_TRUE(event.masked);
      keys_up.emplace_back(event.message.get_string("bytes", ""));
    }
  }
  const std::string bullet = "\xE2\x80\xA2";
  EXPECT_EQ(keys_down,
            (std::vector<std::string>{bullet, bullet, bullet, "x", "\x08"}));
  // a key up is masked even with Command: it may release a character typed
  // before Command went down
  EXPECT_EQ(keys_up,
            (std::vector<std::string>{bullet, bullet, bullet, bullet, "\x08"}));
}

TEST(RecordingTest, TypingThatAPrivateViewHearsIsMaskedToo) {
  // What is tested: An application with the login form and, in its window,
  // a view marked private that hears every key (EventMask::keyboard)
  // records while the driver types "ab" into the name field, which is not
  // private.
  // Success criteria: The private view heard "ab"; both keys are recorded
  // as masked, down and up, their characters as bullets.
  // Why it matters: Masking went by the focus view alone, while the window
  // hands every key to the views that listen as well: what a private view
  // takes for typed text was in the recording in plain text (rule T5).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-recording-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const std::filesystem::path file = temporary_file("ngui-recording-listener");
  auto owned = std::make_unique<LoginWindow>();
  owned->add_child(std::make_unique<PrivateListener>());
  owned->show();
  const Messenger login = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Login");

  // When
  ASSERT_TRUE(app.start_recording(file).has_value());
  ASSERT_TRUE(driver.type(window.find("name"), "ab").has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string heard =
      window.find("listener")
          .with<PrivateListener>(
              [](PrivateListener& listener) { return listener.heard(); })
          .value_or("");
  const auto stopped = app.stop_recording();
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  close(login);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(stopped.has_value());
  EXPECT_EQ(heard, "ab");
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  std::vector<std::string> keys_down;
  std::vector<std::string> keys_up;
  for (const remote::RecordedEvent& event : loaded->events) {
    if (event.message.what == msg_key_down) {
      EXPECT_TRUE(event.masked);
      keys_down.emplace_back(event.message.get_string("bytes", ""));
    }
    if (event.message.what == msg_key_up) {
      EXPECT_TRUE(event.masked);
      keys_up.emplace_back(event.message.get_string("bytes", ""));
    }
  }
  const std::string bullet = "\xE2\x80\xA2";
  EXPECT_EQ(keys_down, (std::vector<std::string>{bullet, bullet}));
  EXPECT_EQ(keys_up, (std::vector<std::string>{bullet, bullet}));
}

TEST(RecordingTest, OtherFramesAndEventsAreToldApart) {
  // What is tested: Recordings that begin with a frame too large, a
  // damaged frame, a start of another format, and ones whose second frame
  // is another message or a recorded event without its event; a save into
  // a missing directory; stopping when nothing records; mask_typing() of
  // Delete without a key code, an input method event without text and a
  // mouse event.
  // Success criteria: Every broken recording is bad_data, the save is
  // io_error, the stop succeeds and nothing is recording. Delete stays as
  // it is and without a key code; the other events are not changed.
  // Why it matters: A replay must not take any file for a recording, and
  // masking must keep events that type nothing as they are.
  //
  // Given
  const auto frame_of = [](const Message& message) {
    return *remote::details::encode_frame(message);
  };
  const auto joined = [](std::vector<std::byte> first,
                         const std::vector<std::byte>& second) {
    first.insert(first.end(), second.begin(), second.end());
    return first;
  };
  const std::vector<std::byte> start =
      frame_of(remote::details::start_message({}));
  Message other_format(remote::details::recording_start);
  (void)other_format.add_int32("format", remote::details::recording_format + 1);
  const std::vector<std::byte> too_large(8, std::byte{0xff});
  const std::vector<std::byte> damaged = {std::byte{2},    std::byte{0},
                                          std::byte{0},    std::byte{0},
                                          std::byte{0xff}, std::byte{0xff}};
  const auto key = [](std::uint32_t what, Modifier modifier,
                      std::string_view bytes) {
    Message event(what);
    (void)event.add_int32(
        "modifiers", static_cast<std::int32_t>(ModifierFlags(modifier).raw()));
    (void)event.add_string("bytes", bytes);
    return event;
  };
  Message quiet_input(msg_input_method_event);
  (void)quiet_input.add_int32("be:opcode", input_method_stopped);
  Message mouse(msg_mouse_down);
  (void)mouse.add_point("where", {1, 2});
  const remote::Recording nothing;

  // When
  const auto large = remote::Recording::read(too_large);
  const auto broken = remote::Recording::read(damaged);
  const auto format = remote::Recording::read(frame_of(other_format));
  const auto no_event = remote::Recording::read(
      joined(start, frame_of(Message(four_char_code("none")))));
  const auto empty_event = remote::Recording::read(
      joined(start, frame_of(Message(remote::details::recorded_event))));
  const auto saved = nothing.save(std::filesystem::temp_directory_path() /
                                  "ngui-missing-directory" / "recording");
  const auto stopped = remote::details::stop_recorder();
  const bool recording = remote::details::is_recording();
  const Message erase =
      remote::details::mask_typing(key(msg_key_down, Modifier::shift, "\x7f"));
  const Message input = remote::details::mask_typing(quiet_input);
  const Message masked_mouse = remote::details::mask_typing(mouse);

  // Then
  EXPECT_EQ(large.error().code, ErrorCode::bad_data);
  EXPECT_EQ(broken.error().code, ErrorCode::bad_data);
  EXPECT_EQ(format.error().code, ErrorCode::bad_data);
  EXPECT_EQ(no_event.error().code, ErrorCode::bad_data);
  EXPECT_EQ(empty_event.error().code, ErrorCode::bad_data);
  EXPECT_EQ(saved.error().code, ErrorCode::io_error);
  EXPECT_TRUE(stopped.has_value());
  EXPECT_FALSE(recording);
  EXPECT_EQ(erase.get_string("bytes", ""), "\x7f");
  EXPECT_FALSE(erase.has_int32("key"));
  EXPECT_FALSE(input.has_string("be:string"));
  EXPECT_EQ(input.get_int32("be:opcode", 0), input_method_stopped);
  EXPECT_EQ(masked_mouse.get_point("where", {0, 0}), (gfx::Point{1, 2}));
}

TEST(RecordingTest, TheEnvironmentIsTheUsersConsent) {
  // What is tested: An application started with NGUI_RECORD naming a file,
  // and one started without it.
  // Success criteria: The first records from its start: the file is a
  // recording of its signature without windows; the second does not
  // record.
  // Why it matters: Recording begins only when asked (rule T5): by the
  // application after the user agreed, or by whoever starts it so.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const TestEnvironment environment;
  const std::filesystem::path file = temporary_file("ngui-environment");
  bool recording = false;
  bool without = true;

  // When
  {
    const ScopedEnvironment record("NGUI_RECORD", file.string().c_str());
    const Application app("application/x-vnd.ngui-environment-test");
    recording = app.is_recording();
  }
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  {
    const Application app("application/x-vnd.ngui-environment-test");
    without = app.is_recording();
  }
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(recording);
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_EQ(loaded->start.signature, "application/x-vnd.ngui-environment-test");
  EXPECT_TRUE(loaded->start.windows.empty());
  EXPECT_FALSE(without);
}

TEST(RecordingTest, AnEventTooLargeToRecordIsReported) {
  // What is tested: A recording during which the application gets a
  // platform event of 17 MiB (as a large drop would be), then a mouse
  // click; then stop_recording().
  // Success criteria: stop_recording() is io_error; the file loads and
  // holds neither event: nothing is written after the one that could not
  // be.
  // Why it matters: A recording holds the events in the order they were
  // dispatched; one left out silently would make the replay diverge
  // without a word (finding 36 of the defect analysis of 2026-12-06).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const TestEnvironment environment;
  const std::filesystem::path file = temporary_file("ngui-recording-large");
  Application app("application/x-vnd.ngui-recording-large");
  Message large(four_char_code("tBIG"));
  (void)large.add_string(
      "data", std::string(static_cast<std::size_t>(17 * 1024 * 1024), 'd'));
  ASSERT_TRUE(app.start_recording(file).has_value());

  // When
  remote::details::record_platform_event(app, nullptr, large);
  remote::details::record_platform_event(app, nullptr, Message(msg_mouse_down));
  const auto stopped = app.stop_recording();
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_FALSE(stopped.has_value())
      << "the recording went on without the event";
  EXPECT_EQ(stopped.error().code, ErrorCode::io_error);
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_TRUE(loaded->events.empty());
}

TEST(RecordingTest, AWindowsFirstEventsAreItsFrameAndScale) {
  // What is tested: A recording begun while a window of the start has not
  // yet handled the recorder's request for its state (the window does not
  // run): the window records a mouse press, as it does for an event that
  // was waiting in its queue before the request, and then its state, as it
  // does for the request.
  // Success criteria: The recording holds three events of window 0, in this
  // order: msg_window_moved with the window's position, msg_window_resized
  // with its size and scale, then the press. The state is there once.
  // Why it matters: A replay places and sizes a window by its first events
  // and gives it the input after them (remote::Recording). The state was
  // recorded when the window got to the request, behind the input that was
  // queued already, so a replay gave that input to a window of another
  // frame.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const TestEnvironment environment;
  const std::filesystem::path file = temporary_file("ngui-recording-first");
  Application app("application/x-vnd.ngui-recording-first");
  Window window({40, 60, 240, 160}, "First", WindowLook::titled);
  ASSERT_TRUE(app.start_recording(file).has_value());

  // When
  remote::details::record_platform_event(window, nullptr,
                                         Message(msg_mouse_down));
  remote::details::record_window_state(window, window.frame(), 1);
  const auto stopped = app.stop_recording();
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(stopped.has_value());
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  ASSERT_EQ(loaded->events.size(), 3U);
  EXPECT_EQ(loaded->events[0].window, 0);
  EXPECT_EQ(loaded->events[0].message.what, msg_window_moved);
  EXPECT_EQ(loaded->events[0].message.get_point("where", {0, 0}),
            (gfx::Point{40, 60}));
  EXPECT_EQ(loaded->events[1].window, 0);
  EXPECT_EQ(loaded->events[1].message.what, msg_window_resized);
  EXPECT_EQ(loaded->events[1].message.get_float("width", 0), 200);
  EXPECT_EQ(loaded->events[1].message.get_float("height", 0), 100);
  // the window's own scale, which the recorder reads (1 for a window
  // without a platform window), not one the call gave
  EXPECT_EQ(loaded->events[1].message.get_float("be:scale", 0), 1.0F);
  EXPECT_EQ(loaded->events[2].window, 0);
  EXPECT_EQ(loaded->events[2].message.what, msg_mouse_down);
}

TEST(RecordingTest, TheTimesOfARecordingNeverGoBack) {
  // What is tested: A recording on a manual clock into which one thread
  // records an event of 8 MiB while another one records small events, each
  // after advancing the clock by 1 ms, until the large one is written and
  // 100 more times.
  // Success criteria: All events are in the recording, and no event has an
  // earlier time than the one before it.
  // Why it matters: The windows record on their own threads. An event took
  // its time first and its place in the file later, after it was encoded,
  // so an event that took long to encode stood behind later ones with an
  // earlier time. A replay advances its clock from event to event, and
  // the time of such an event was past already.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  ManualClock clock;
  Clock::set_default(&clock);
  const std::filesystem::path file = temporary_file("ngui-recording-times");
  Application app("application/x-vnd.ngui-recording-times");
  Message large(four_char_code("tBIG"));
  (void)large.add_string(
      "data", std::string(static_cast<std::size_t>(8 * 1024 * 1024), 'd'));
  ASSERT_TRUE(app.start_recording(file).has_value());
  std::atomic<bool> started = false;
  std::atomic<bool> written = false;

  // When
  std::thread slow([&app, &large, &started, &written] {
    started = true;
    remote::details::record_platform_event(app, nullptr, large);
    written = true;
  });
  while (!started) {
    std::this_thread::yield();
  }
  std::size_t small_events = 0;
  int after = 0;
  while (after < 100) {
    after += written ? 1 : 0;
    clock.advance(1ms);
    remote::details::record_platform_event(app, nullptr,
                                           Message(msg_mouse_moved));
    small_events++;
  }
  slow.join();
  const auto stopped = app.stop_recording();
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  Clock::set_default(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(stopped.has_value());
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_EQ(loaded->events.size(), small_events + 1);
  std::size_t steps_back = 0;
  for (std::size_t i = 1; i < loaded->events.size(); i++) {
    steps_back += loaded->events[i].time < loaded->events[i - 1].time ? 1 : 0;
  }
  EXPECT_EQ(steps_back, 0U);
}

TEST(RecordingTest, ARecordingMayHaveAnyName) {
  // What is tested: start_recording() into a file named with CJK
  // characters ("記録.ngrec"), then stop_recording() and load(); save()
  // and load() of the recording under another such name; start_recording()
  // into a directory "無い" that does not exist.
  // Success criteria: It records, saves and loads; the last is io_error
  // and its message names the directory in UTF-8.
  // Why it matters: Paths are UTF-8 and may hold any character. MSVC's
  // path::string() throws for characters outside the process's code page,
  // so start_recording() would throw instead of returning an error
  // (finding 22 of the defect analysis of 2026-12-06).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const TestEnvironment environment;
  const std::filesystem::path directory = temporary_file("ngui-names");
  std::error_code ignored;
  std::filesystem::remove_all(directory, ignored);
  std::filesystem::create_directories(directory);
  const std::filesystem::path named =
      directory / std::filesystem::path(u8"記録.ngrec");
  const std::filesystem::path copy =
      directory / std::filesystem::path(u8"保存.ngrec");
  const std::filesystem::path missing =
      directory / std::filesystem::path(u8"無い") / "x.ngrec";
  Application app("application/x-vnd.ngui-recording-names");

  // When
  const auto started = app.start_recording(named);
  const auto stopped = app.stop_recording();
  const auto loaded = remote::Recording::load(named);
  const auto saved =
      loaded.has_value()
          ? loaded->save(copy)
          : std::expected<void, Error>(std::unexpected(loaded.error()));
  const auto reloaded = remote::Recording::load(copy);
  const auto refused = app.start_recording(missing);
  std::filesystem::remove_all(directory, ignored);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(started.has_value()) << started.error().message;
  EXPECT_TRUE(stopped.has_value());
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_EQ(loaded->start.signature, "application/x-vnd.ngui-recording-names");
  EXPECT_TRUE(saved.has_value());
  ASSERT_TRUE(reloaded.has_value()) << reloaded.error().message;
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::io_error);
  EXPECT_NE(refused.error().message.find("\xE7\x84\xA1\xE3\x81\x84"),
            std::string::npos)
      << refused.error().message;
}

TEST(RecordingTest, ARecordingIsANewFileWhereAnotherNameLeadsElsewhere) {
  // What is tested: start_recording() into a path that is the second name
  // of a file of 11 bytes (a hard link), and on POSIX into a path that is a
  // symbolic link to another such file; both files of mode 0644 on POSIX;
  // then stop_recording().
  // Success criteria: Both recordings start and stop. Each path is then a
  // file of its own that load() reads as a recording, mode 0600 on POSIX;
  // the files the names led to keep their 11 bytes and, on POSIX, their
  // mode 0644.
  // Why it matters: A recording holds what the user typed and is the
  // user's alone (rule T5). The recorder wrote into an existing file in
  // place, so a file that another user owns and the user may write kept its
  // owner and its mode, and others could read the recording.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-recording-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::filesystem::path shared = temporary_file("ngui-new-shared");
  const std::filesystem::path linked = temporary_file("ngui-new-linked");
  std::error_code ignored;
  std::filesystem::remove(linked, ignored);
  {
    std::ofstream file(shared, std::ios::binary);
    file << "an old file";
  }
  std::filesystem::create_hard_link(shared, linked);
#ifndef _WIN32
  const std::filesystem::path target = temporary_file("ngui-new-target");
  const std::filesystem::path symbolic = temporary_file("ngui-new-symbolic");
  std::filesystem::remove(symbolic, ignored);
  {
    std::ofstream file(target, std::ios::binary);
    file << "an old file";
  }
  std::filesystem::create_symlink(target, symbolic);
  const mode_t previous = umask(022);
  std::filesystem::permissions(shared, std::filesystem::perms(0644));
  std::filesystem::permissions(target, std::filesystem::perms(0644));
#endif

  // When
  const auto started_linked = app.start_recording(linked);
  const auto stopped_linked = app.stop_recording();
  const auto read_linked = remote::Recording::load(linked);
  const std::uintmax_t shared_size = std::filesystem::file_size(shared);
#ifndef _WIN32
  const auto started_symbolic = app.start_recording(symbolic);
  const auto stopped_symbolic = app.stop_recording();
  const auto read_symbolic = remote::Recording::load(symbolic);
  const bool still_a_link = std::filesystem::is_symlink(symbolic);
  const std::uintmax_t target_size = std::filesystem::file_size(target);
  struct stat linked_status{};
  struct stat shared_status{};
  struct stat symbolic_status{};
  struct stat target_status{};
  const bool stated = stat(linked.c_str(), &linked_status) == 0 &&
                      stat(shared.c_str(), &shared_status) == 0 &&
                      lstat(symbolic.c_str(), &symbolic_status) == 0 &&
                      stat(target.c_str(), &target_status) == 0;
  (void)umask(previous);
  std::filesystem::remove(target, ignored);
  std::filesystem::remove(symbolic, ignored);
#endif
  std::filesystem::remove(shared, ignored);
  std::filesystem::remove(linked, ignored);

  // Then
  ASSERT_TRUE(started_linked.has_value()) << started_linked.error().message;
  EXPECT_TRUE(stopped_linked.has_value());
  EXPECT_TRUE(read_linked.has_value());
  EXPECT_EQ(shared_size, 11U);
#ifndef _WIN32
  ASSERT_TRUE(started_symbolic.has_value()) << started_symbolic.error().message;
  EXPECT_TRUE(stopped_symbolic.has_value());
  EXPECT_TRUE(read_symbolic.has_value());
  EXPECT_FALSE(still_a_link);
  EXPECT_EQ(target_size, 11U);
  ASSERT_TRUE(stated);
  EXPECT_EQ(linked_status.st_mode & 0777, 0600U)
      << std::oct << (linked_status.st_mode & 0777);
  EXPECT_EQ(symbolic_status.st_mode & 0777, 0600U)
      << std::oct << (symbolic_status.st_mode & 0777);
  EXPECT_EQ(shared_status.st_mode & 0777, 0644U)
      << std::oct << (shared_status.st_mode & 0777);
  EXPECT_EQ(target_status.st_mode & 0777, 0644U)
      << std::oct << (target_status.st_mode & 0777);
#endif
}

#ifndef _WIN32
TEST(RecordingTest, ASavedRecordingIsPrivate) {
  // What is tested: Recording::save() of a recording with typed text over
  // a file of mode 0600, and into a new file, while the process's file
  // mode mask is 022.
  // Success criteria: Both files have mode 0600.
  // Why it matters: A recording holds what the user typed;
  // start_recording() writes it for the user only. Saving it must not make
  // it readable for others, least of all by replacing a private file
  // (open question Q15 of the defect analysis of 2026-12-06).
  //
  // Given
  remote::Recording recording;
  recording.start = {.signature = "application/x-vnd.test",
                     .look = "haiku",
                     .languages = {"en"},
                     .windows = {{"Main"}}};
  Message key(msg_key_down);
  (void)key.add_string("bytes", "s");
  recording.events.push_back({250ms, 0, -1, false, key});
  const std::filesystem::path old = temporary_file("ngui-private-old");
  const std::filesystem::path fresh = temporary_file("ngui-private-new");
  std::error_code ignored;
  std::filesystem::remove(fresh, ignored);
  {
    std::ofstream file(old, std::ios::binary);
    file << "an old recording";
  }
  std::filesystem::permissions(old, std::filesystem::perms::owner_read |
                                        std::filesystem::perms::owner_write);
  const mode_t previous = umask(022);

  // When
  const auto over = recording.save(old);
  const auto made = recording.save(fresh);
  struct stat over_status{};
  struct stat made_status{};
  const int over_stated = stat(old.c_str(), &over_status);
  const int made_stated = stat(fresh.c_str(), &made_status);
  (void)umask(previous);
  std::filesystem::remove(old, ignored);
  std::filesystem::remove(fresh, ignored);

  // Then
  EXPECT_TRUE(over.has_value());
  EXPECT_TRUE(made.has_value());
  ASSERT_EQ(over_stated, 0);
  ASSERT_EQ(made_stated, 0);
  EXPECT_EQ(over_status.st_mode & 0777, 0600U)
      << std::oct << (over_status.st_mode & 0777);
  EXPECT_EQ(made_status.st_mode & 0777, 0600U)
      << std::oct << (made_status.st_mode & 0777);
}
#endif

#ifdef _WIN32
TEST(RecordingTest, ARecordingHasTheUsersAccessListOnly) {
  // What is tested: On Windows, files made the usual way, which take the
  // access list of their directory: start_recording() into one of them,
  // Recording::save() over another, and save() into a new file.
  // Success criteria: Each of the three files has an access list that
  // takes nothing from its directory and has one entry, which allows the
  // user of the process.
  // Why it matters: A recording holds what the user typed and is theirs
  // alone (rule T5) wherever it lies, as the token file of remote control
  // is: the directory a caller chose may let others read.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-recording-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  remote::Recording recording;
  recording.start = {.signature = "application/x-vnd.test",
                     .look = "haiku",
                     .languages = {"en"},
                     .windows = {{"Main"}}};
  const std::filesystem::path recorded = temporary_file("ngui-list-recorded");
  const std::filesystem::path old = temporary_file("ngui-list-old");
  const std::filesystem::path fresh = temporary_file("ngui-list-new");
  std::error_code ignored;
  std::filesystem::remove(fresh, ignored);
  for (const std::filesystem::path& file : {recorded, old}) {
    std::ofstream stream(file, std::ios::binary);
    stream << "an old file";
  }

  // When
  const auto started = app.start_recording(recorded);
  const auto stopped = app.stop_recording();
  const auto over = recording.save(old);
  const auto made = recording.save(fresh);
  const AccessList recorded_list = access_list_of(recorded);
  const AccessList over_list = access_list_of(old);
  const AccessList made_list = access_list_of(fresh);
  std::filesystem::remove(recorded, ignored);
  std::filesystem::remove(old, ignored);
  std::filesystem::remove(fresh, ignored);

  // Then
  ASSERT_TRUE(started.has_value()) << started.error().message;
  EXPECT_TRUE(stopped.has_value());
  EXPECT_TRUE(over.has_value());
  EXPECT_TRUE(made.has_value());
  for (const AccessList& list : {recorded_list, over_list, made_list}) {
    EXPECT_TRUE(list.is_protected);
    EXPECT_EQ(list.entries, 1U);
    EXPECT_TRUE(list.for_the_user);
  }
}
#endif

#ifdef LIBNGUI_TEST_REPLAY
// What ngui-replay prints for \a arguments, and its exit status.
struct ToolRun {
  std::string output;
  int status;
};

ToolRun run_replay(const std::string& arguments) {
  const std::string command =
      std::string("\"") + LIBNGUI_TEST_REPLAY + "\" " + arguments;
#ifdef _WIN32
  // cmd /c drops the first and the last quote of a command with more than
  // two: quoted once more, the tool's and the file's quotes stay
  FILE* pipe = _popen(("\"" + command + "\"").c_str(), "r");
#else
  FILE* pipe = popen(command.c_str(), "r");
#endif
  ToolRun run{.output = {}, .status = -1};
  if (pipe == nullptr) {
    return run;
  }
  std::array<char, 256> buffer{};
  while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) !=
         nullptr) {
    run.output += buffer.data();
  }
#ifdef _WIN32
  run.status = _pclose(pipe);
#else
  const int status = pclose(pipe);
  run.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
  return run;
}

TEST(RecordingTest, TheToolShowsWhatWasRecorded) {
  // What is tested: The built ngui-replay with --dump of a saved
  // recording (one window, a masked key of the window, a click into its
  // popup), of a file that is not there, and without arguments.
  // Success criteria: It prints the signature, the look, the languages,
  // the window, each event with its time, place and name, the masked one
  // marked, and the items of each; status 0. A missing file is status
  // 1, no arguments status 2.
  // Why it matters: One can see what a recording holds before passing it
  // on (rule T5).
  //
  // Given
  remote::Recording recording;
  recording.start = {.signature = "application/x-vnd.test",
                     .look = "be",
                     .languages = {"de"},
                     .windows = {{"Main"}}};
  Message key(msg_key_down);
  (void)key.add_string("bytes", "\u2022");
  recording.events.push_back({1500ms, 0, -1, true, key});
  recording.events.push_back({2s, 0, 0, false, Message(msg_mouse_down)});
  const std::filesystem::path file = temporary_file("ngui-dump");
  ASSERT_TRUE(recording.save(file).has_value());

  // When
  const ToolRun dump = run_replay("--dump \"" + file.string() + "\"");
  std::error_code ignored;
  std::filesystem::remove(file, ignored);
  const ToolRun missing = run_replay("--dump \"" + file.string() + "\" 2>&1");
  const ToolRun usage = run_replay("2>&1");

  // Then
  EXPECT_EQ(dump.status, 0);
  EXPECT_NE(
      dump.output.find("Recording of application/x-vnd.test, look \"be\", "
                       "languages de"),
      std::string::npos)
      << dump.output;
  EXPECT_NE(dump.output.find("window 0: \"Main\""), std::string::npos);
  EXPECT_NE(dump.output.find("1.500 s  window 0"), std::string::npos);
  EXPECT_NE(dump.output.find("B_KEY_DOWN  (masked)"), std::string::npos);
  EXPECT_NE(dump.output.find("\"bytes\" (B_STRING_TYPE) : \"\u2022\""),
            std::string::npos);
  EXPECT_NE(dump.output.find("window 0, popup 0"), std::string::npos);
  EXPECT_NE(dump.output.find("B_MOUSE_DOWN"), std::string::npos);
  EXPECT_EQ(missing.status, 1);
  EXPECT_EQ(usage.status, 2);
  EXPECT_NE(usage.output.find("usage: ngui-replay"), std::string::npos);
}

TEST(RecordingTest, TheToolCountsAndNamesEveryKindOfStart) {
  // What is tested: The built ngui-replay with --dump of a recording
  // without languages, with two windows and one event of the
  // application; of one with two languages and no window; with -h, with
  // --help and with another option.
  // Success criteria: Without languages it prints "-", "2 windows" and
  // "1 event", the event at "application"; two languages are separated
  // by a comma, with "0 windows" and "0 events". -h and --help print the
  // usage with status 0; another option is status 2.
  // Why it matters: The dump is read by people deciding whether to pass a
  // recording on; it must describe any recording correctly.
  //
  // Given
  remote::Recording windows;
  windows.start = {.signature = "application/x-vnd.windows",
                   .look = "flat",
                   .languages = {},
                   .windows = {{"One"}, {"Two"}}};
  windows.events.push_back({0s, -1, -1, false, Message(msg_quit_requested)});
  remote::Recording languages;
  languages.start = {.signature = "application/x-vnd.languages",
                     .look = "be",
                     .languages = {"de", "fr"},
                     .windows = {}};
  const std::filesystem::path windows_file = temporary_file("ngui-windows");
  const std::filesystem::path languages_file = temporary_file("ngui-langs");
  ASSERT_TRUE(windows.save(windows_file).has_value());
  ASSERT_TRUE(languages.save(languages_file).has_value());

  // When
  const ToolRun windows_dump =
      run_replay("--dump \"" + windows_file.string() + "\"");
  const ToolRun languages_dump =
      run_replay("--dump \"" + languages_file.string() + "\"");
  const ToolRun short_help = run_replay("-h");
  const ToolRun long_help = run_replay("--help");
  const ToolRun other = run_replay("--other x 2>&1");
  std::error_code ignored;
  std::filesystem::remove(windows_file, ignored);
  std::filesystem::remove(languages_file, ignored);

  // Then
  EXPECT_EQ(windows_dump.status, 0);
  EXPECT_NE(windows_dump.output.find("look \"flat\", languages -\n"),
            std::string::npos)
      << windows_dump.output;
  EXPECT_NE(windows_dump.output.find("2 windows at the start, 1 event:"),
            std::string::npos);
  EXPECT_NE(windows_dump.output.find("window 1: \"Two\""), std::string::npos);
  EXPECT_NE(windows_dump.output.find("application"), std::string::npos);
  EXPECT_NE(languages_dump.output.find("languages de, fr\n"), std::string::npos)
      << languages_dump.output;
  EXPECT_NE(languages_dump.output.find("0 windows at the start, 0 events:"),
            std::string::npos);
  EXPECT_EQ(short_help.status, 0);
  EXPECT_NE(short_help.output.find("usage: ngui-replay"), std::string::npos);
  EXPECT_EQ(long_help.status, 0);
  EXPECT_EQ(other.status, 2);
}
#endif

}  // namespace
