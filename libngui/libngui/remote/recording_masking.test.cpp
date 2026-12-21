/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Unit tests of the masking of recordings: typing is masked but not its
// keys, bullets and typing with Control or Option are masked like any
// character, and so is what a private view hears.

#include "support/fixed_text_system.hpp"
#include "support/recording_login.hpp"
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
#include <libngui/remote/recording.hpp>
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
using namespace ngui::test::recording;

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

TEST(RecordingMaskingTest, TypingIsMaskedButNotItsKeys) {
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
    (void)add_modifiers(key, modifiers);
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

TEST(RecordingMaskingTest, ATypedBulletIsMaskedLikeAnyCharacter) {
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

TEST(RecordingMaskingTest, TypingWithControlOrOptionIsMaskedToo) {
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

TEST(RecordingMaskingTest, TypingThatAPrivateViewHearsIsMaskedToo) {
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

}  // namespace
