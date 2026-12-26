// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/remote/recording.hpp>

#include "support/code_of.hpp"
#include "support/fixed_text_system.hpp"
#include "support/on_application.hpp"
#include "support/recording_login.hpp"
#include "support/scoped_default.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/remote/install.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#if LIBNGUI_IS(OS_WINDOWS)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <aclapi.h>
#else
#  include <signal.h>  // NOLINT(modernize-deprecated-headers): SIGXFSZ
#  include <stdio.h>   // NOLINT(modernize-deprecated-headers): popen()
#  include <stdlib.h>  // NOLINT(modernize-deprecated-headers): WIFEXITED()
#  include <sys/resource.h>
#endif

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using namespace ngui::test::recording;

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

#if LIBNGUI_IS(OS_WINDOWS)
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

#if !LIBNGUI_IS(OS_WINDOWS)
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

namespace {

class RecordingTest : public testing::Test {
 protected:
  static void SetUpTestSuite() { remote::install(); }
};

}  // namespace

TEST_F(RecordingTest, AFormFilledInIsReplayedHeadless) {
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-recording-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const std::filesystem::path file = temporary_file("ngui-recording");
  Messenger login = open_login();
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(on_application(app, [&] {
                return app.start_recording(file);
              }).has_value());
  const bool recording = app.is_recording();
  const auto again =
      on_application(app, [&] { return app.start_recording(file); });
  fill_in(driver);
  const Form filled = read(driver);
  const auto stopped =
      on_application(app, [&] { return app.stop_recording(); });
  const std::vector<std::byte> bytes = read_bytes(file);
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
#if LIBNGUI_IS(OS_WINDOWS)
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

  // Then
  EXPECT_TRUE(recording);
  EXPECT_TRUE(stopped.has_value());
  EXPECT_FALSE(app.is_recording());
  EXPECT_EQ(code_of(again), ErrorCode::invalid_argument);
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
                       key->contains("\xC3\xAB");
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
#if LIBNGUI_IS(OS_WINDOWS)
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

#if !LIBNGUI_IS(OS_WINDOWS)
TEST_F(RecordingTest, WriteErrorsAreReported) {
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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
  ASSERT_TRUE(on_application(app, [&] {
                return app.start_recording(file);
              }).has_value());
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
  const auto stopped =
      on_application(app, [&] { return app.stop_recording(); });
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

  // Then
  ASSERT_FALSE(stopped.has_value());
  EXPECT_EQ(code_of(stopped), ErrorCode::io_error);
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_FALSE(std::ranges::any_of(loaded->events,
                                   [](const remote::RecordedEvent& event) {
                                     return event.message.what == msg_key_down;
                                   }));
  ASSERT_FALSE(save.has_value());
  EXPECT_EQ(code_of(save), ErrorCode::io_error);
  EXPECT_TRUE(contains(after, "an old file"));
  EXPECT_EQ(after.size(), 11U);
  EXPECT_FALSE(partial_left);
}
#endif

TEST_F(RecordingTest, ReplayNamesWhatIsMissing) {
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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
  later.events.push_back({.time = 1s,
                          .window = 1,
                          .popup = -1,
                          .masked = false,
                          .message = Message(msg_mouse_moved)});
  remote::Recording popup;
  popup.start.windows = {{"Login"}};
  popup.events.push_back({.time = 0s,
                          .window = 0,
                          .popup = 0,
                          .masked = false,
                          .message = Message(msg_mouse_moved)});

  // When
  const auto start_missing = driver.replay(two);
  const auto window_missing = driver.replay(later);
  const auto popup_missing = driver.replay(popup);
  close(login);

  // Then
  EXPECT_EQ(code_of(without_clock), ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(start_missing), ErrorCode::not_found);
  EXPECT_EQ(code_of(window_missing), ErrorCode::not_found);
  EXPECT_NE(window_missing.error().message.find("event 0"), std::string::npos);
  EXPECT_EQ(code_of(popup_missing), ErrorCode::not_found);
}

TEST_F(RecordingTest, TheFileIsFramesThatMayBeCutOff) {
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
  recording.events.push_back({.time = 250ms,
                              .window = 0,
                              .popup = -1,
                              .masked = true,
                              .message = key});
  recording.events.push_back({.time = 1s,
                              .window = 0,
                              .popup = 0,
                              .masked = false,
                              .message = Message(msg_mouse_down)});
  recording.events.push_back({.time = 2s,
                              .window = -1,
                              .popup = -1,
                              .masked = false,
                              .message = Message(msg_quit_requested)});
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
  EXPECT_EQ(code_of(broken), ErrorCode::bad_data);
  EXPECT_EQ(code_of(without_start), ErrorCode::bad_data);
  EXPECT_EQ(code_of(empty), ErrorCode::bad_data);
  EXPECT_EQ(code_of(missing), ErrorCode::io_error);
  ASSERT_FALSE(directory.has_value());
  EXPECT_EQ(code_of(directory), ErrorCode::io_error);
}

TEST_F(RecordingTest, OtherFramesAndEventsAreToldApart) {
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
    (void)add_modifiers(event, ModifierFlags(modifier));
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
  const auto large_later = remote::Recording::read(joined(start, too_large));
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
  EXPECT_EQ(code_of(large), ErrorCode::bad_data);
  EXPECT_EQ(code_of(large_later), ErrorCode::bad_data);
  EXPECT_EQ(code_of(broken), ErrorCode::bad_data);
  EXPECT_EQ(code_of(format), ErrorCode::bad_data);
  EXPECT_EQ(code_of(no_event), ErrorCode::bad_data);
  EXPECT_EQ(code_of(empty_event), ErrorCode::bad_data);
  EXPECT_EQ(code_of(saved), ErrorCode::io_error);
  EXPECT_TRUE(stopped.has_value());
  EXPECT_FALSE(recording);
  EXPECT_EQ(erase.get_string("bytes", ""), "\x7f");
  EXPECT_FALSE(erase.has_int32("key"));
  EXPECT_FALSE(input.has_string("be:string"));
  EXPECT_EQ(input.get_int32("be:opcode", 0), input_method_stopped);
  EXPECT_EQ(masked_mouse.get_point("where", {0, 0}), (gfx::Point{1, 2}));
}

TEST_F(RecordingTest, TheEnvironmentIsTheUsersConsent) {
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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

  // Then
  EXPECT_TRUE(recording);
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_EQ(loaded->start.signature, "application/x-vnd.ngui-environment-test");
  EXPECT_TRUE(loaded->start.windows.empty());
  EXPECT_FALSE(without);
}

TEST_F(RecordingTest, AnEventTooLargeToRecordIsReported) {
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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

  // Then
  ASSERT_FALSE(stopped.has_value())
      << "the recording went on without the event";
  EXPECT_EQ(code_of(stopped), ErrorCode::io_error);
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_TRUE(loaded->events.empty());
}

TEST_F(RecordingTest, AWindowsFirstEventsAreItsFrameAndScale) {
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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

TEST_F(RecordingTest, TheTimesOfARecordingNeverGoBack) {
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  ManualClock clock;
  const ScopedDefault<Clock> scoped_clock(&clock);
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

#if LIBNGUI_IS(OS_WINDOWS)
TEST_F(RecordingTest, ARecordingHasTheUsersAccessListOnly) {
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
  const auto started =
      on_application(app, [&] { return app.start_recording(recorded); });
  const auto stopped =
      on_application(app, [&] { return app.stop_recording(); });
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
#  if LIBNGUI_IS(OS_WINDOWS)
  // cmd /c drops the first and the last quote of a command with more than
  // two: quoted once more, the tool's and the file's quotes stay
  FILE* pipe = _popen(("\"" + command + "\"").c_str(), "r");
#  else
  // The command is the test's own.
  // NOLINTNEXTLINE(bugprone-command-processor)
  FILE* pipe = popen(command.c_str(), "r");
#  endif
  ToolRun run{.output = {}, .status = -1};
  if (pipe == nullptr) {
    return run;
  }
  std::array<char, 256> buffer{};
  while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) !=
         nullptr) {
    run.output += buffer.data();
  }
#  if LIBNGUI_IS(OS_WINDOWS)
  run.status = _pclose(pipe);
#  else
  const int status = pclose(pipe);
  run.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#  endif
  return run;
}

TEST_F(RecordingTest, TheToolShowsWhatWasRecorded) {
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
  recording.events.push_back({.time = 1500ms,
                              .window = 0,
                              .popup = -1,
                              .masked = true,
                              .message = key});
  recording.events.push_back({.time = 2s,
                              .window = 0,
                              .popup = 0,
                              .masked = false,
                              .message = Message(msg_mouse_down)});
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

TEST_F(RecordingTest, TheToolCountsAndNamesEveryKindOfStart) {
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
  windows.events.push_back({.time = 0s,
                            .window = -1,
                            .popup = -1,
                            .masked = false,
                            .message = Message(msg_quit_requested)});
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
