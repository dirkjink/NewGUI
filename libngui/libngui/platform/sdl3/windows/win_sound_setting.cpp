// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/windows/private/win_sound_setting.hpp>

#include <libngui/platform/sdl3/private/system_sound_setting.hpp>

#include <array>
#include <memory>
#include <string>
#include <string_view>

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>

namespace ngui::platform::details {

namespace {

class WinSoundSetting final : public SystemSoundSetting {
 public:
  bool is_on() override { return has_sound_scheme(L"AppEvents\\Schemes"); }
};

}  // namespace

bool has_sound_scheme(const std::wstring& key) {
  std::array<wchar_t, 64> scheme{};
  auto size = static_cast<DWORD>(sizeof(scheme));
  // a longer name does not fit and is none of Windows' own
  if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), nullptr, RRF_RT_REG_SZ,
                   nullptr, scheme.data(), &size) != ERROR_SUCCESS) {
    return true;
  }
  return std::wstring_view(scheme.data()) != L".None";
}

std::unique_ptr<SystemSoundSetting> create_system_sound_setting() {
  return std::make_unique<WinSoundSetting>();
}

}  // namespace ngui::platform::details
