// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The sound scheme of Windows, in a key of the test's own below
// HKEY_CURRENT_USER, not the system's, which it removes.

#include <libngui/platform/sdl3/windows/private/win_sound_setting.hpp>

#include <gtest/gtest.h>

#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>

namespace {

using ngui::platform::details::has_sound_scheme;

TEST(WinSoundSettingTest, NoSoundsIsOff) {
  // What is tested: A missing key, then one that names the schemes ".Default"
  //   and ".None" (Windows' "No Sounds").
  // Success criteria: Only ".None" is off.
  // Why it matters: Who chose "No Sounds" in Windows hears none from NewGUI
  //   (ADR-163).
  //
  // Given
  const std::wstring key = L"Software\\NewGUI-Tests\\Sounds-" +
                           std::to_wstring(GetCurrentProcessId());
  const auto choose = [&key](const std::wstring& scheme) {
    return RegSetKeyValueW(
               HKEY_CURRENT_USER, key.c_str(), nullptr, REG_SZ, scheme.c_str(),
               static_cast<DWORD>((scheme.size() + 1) * sizeof(wchar_t))) ==
           ERROR_SUCCESS;
  };

  // When
  const bool without = has_sound_scheme(key);
  const bool chose_default = choose(L".Default");
  const bool with_default = has_sound_scheme(key);
  const bool chose_none = choose(L".None");
  const bool with_none = has_sound_scheme(key);
  (void)RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());

  // Then
  EXPECT_TRUE(chose_default);
  EXPECT_TRUE(chose_none);
  EXPECT_TRUE(without);
  EXPECT_TRUE(with_default);
  EXPECT_FALSE(with_none);
}

}  // namespace
