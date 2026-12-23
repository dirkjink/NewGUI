/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The accent color on Windows, from the registry as the desktop
// window manager keeps it (accent_color, 0xAABBGGRR). The test writes a key of
// its own below HKEY_CURRENT_USER, not the system's, and removes it.

#include <libngui/platform/sdl3/windows/private/win_accent.hpp>

#include <libngui/gfx/color.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// A key of the test's own, removed with everything in it at the end.
class TestKey {
 public:
  TestKey()
      : path_(L"Software\\NewGUI-Tests\\Accent-" +
              std::to_wstring(GetCurrentProcessId())) {
    (void)RegCreateKeyExW(HKEY_CURRENT_USER, path_.c_str(), 0, nullptr, 0,
                          KEY_SET_VALUE, nullptr, &key_, nullptr);
  }

  ~TestKey() {
    if (key_ != nullptr) {
      RegCloseKey(key_);
    }
    (void)RegDeleteTreeW(HKEY_CURRENT_USER, path_.c_str());
  }

  TestKey(const TestKey&) = delete;
  TestKey& operator=(const TestKey&) = delete;

  const std::wstring& path() const { return path_; }

  void set(DWORD abgr) {
    (void)RegSetValueExW(
        key_, L"AccentColor", 0, REG_DWORD,
        // the registry takes the value as bytes
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        reinterpret_cast<const BYTE*>(&abgr), sizeof(abgr));
  }

  void remove() { (void)RegDeleteValueW(key_, L"AccentColor"); }

 private:
  std::wstring path_;
  HKEY key_ = nullptr;
};

// Waits until \a changes reaches \a count; false after 5 s.
bool wait_for_changes(const std::atomic<int>& changes, int count) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (changes < count && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  return changes >= count;
}

TEST(WinAccentTest, TheRegistrysAccentColorIsHeard) {
  // What is tested: A key with accent_color 0xFFE48435 (blue, 53, 132, 228,
  // as 0xAABBGGRR); NewGUI reads it (create_win_accent()); the user picks
  // 0xFF7EC22E (green, 46, 194, 126), then the value is removed.
  // Success criteria: The color is the blue one at once; after each change
  // the callback ran once more and the color is the green one, then none.
  // Why it matters: SDL does not report the accent color; this is how
  // NewGUI learns it on Windows and hears the user change it, in the byte
  // order the desktop window manager writes.
  //
  // Given
  TestKey key;
  key.set(0xFFE48435);
  std::atomic<int> changes = 0;

  // When
  const std::unique_ptr<platform::details::SystemAccent> accent =
      platform::details::create_win_accent(key.path(), L"AccentColor",
                                           [&changes] { ++changes; });
  ASSERT_NE(accent, nullptr);
  const std::optional<gfx::Color> blue = accent->color();
  key.set(0xFF7EC22E);
  const bool heard_green = wait_for_changes(changes, 1);
  const std::optional<gfx::Color> green = accent->color();
  key.remove();
  const bool heard_none = wait_for_changes(changes, 2);
  const std::optional<gfx::Color> none = accent->color();

  // Then
  EXPECT_EQ(blue, gfx::Color::from_rgba8(53, 132, 228, 255));
  EXPECT_TRUE(heard_green);
  EXPECT_EQ(green, gfx::Color::from_rgba8(46, 194, 126, 255));
  EXPECT_TRUE(heard_none);
  EXPECT_EQ(none, std::nullopt);
}

TEST(WinAccentTest, WithoutTheKeyThereIsNoAccent) {
  // What is tested: A key that does not exist.
  // Success criteria: create_win_accent() returns nullptr.
  // Why it matters: Without the desktop window manager's key NewGUI keeps
  // Haiku's own colors instead of failing.
  //
  // When
  const std::unique_ptr<platform::details::SystemAccent> accent =
      platform::details::create_win_accent(L"Software\\NewGUI-Tests\\NoSuchKey",
                                           L"AccentColor", [] {});

  // Then
  EXPECT_EQ(accent, nullptr);
}

}  // namespace
