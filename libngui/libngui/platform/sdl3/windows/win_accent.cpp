// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/windows/private/win_accent.hpp>

#include <libngui/private/foundation/start_thread.hpp>

#include <cstdint>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>
#include <utility>

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>

namespace ngui::platform::details {

namespace {

class WinAccent final : public SystemAccent {
 public:
  WinAccent(HKEY key, std::wstring value, Changed changed)
      : key_(key),
        value_(std::move(value)),
        changed_(std::move(changed)),
        key_changed_(CreateEventW(nullptr, FALSE, FALSE, nullptr)),
        stop_(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
    color_ = read();
    // armed before the thread runs, so no change after read() is missed
    arm();
    // The system may refuse a thread: the color stays the one read now, and
    // its changes are not heard. Nothing is thrown out of the constructor,
    // whose callers return no error (Platform::accent_color()).
    try {
      thread_ = ngui::details::start_thread([this] { run(); });
    } catch (const std::system_error&) {
      thread_ = std::thread();
    }
  }

  ~WinAccent() override {
    SetEvent(stop_);
    if (thread_.joinable()) {
      thread_.join();
    }
    RegCloseKey(key_);
    CloseHandle(key_changed_);
    CloseHandle(stop_);
  }

  [[nodiscard]] std::optional<gfx::Color> color() const override {
    const std::scoped_lock lock(lock_);
    return color_;
  }

 private:
  // 0xAABBGGRR, std::nullopt without the value
  std::optional<gfx::Color> read() const {
    DWORD abgr = 0;
    DWORD size = sizeof(abgr);
    if (RegGetValueW(key_, nullptr, value_.c_str(), RRF_RT_REG_DWORD, nullptr,
                     &abgr, &size) != ERROR_SUCCESS) {
      return std::nullopt;
    }
    const auto byte = [abgr](int shift) {
      return static_cast<std::uint8_t>((abgr >> shift) & 0xFF);
    };
    return gfx::Color::from_rgba8(byte(0), byte(8), byte(16), 255);
  }

  void arm() {
    // asynchronous: key_changed_ is signaled once; armed anew after each
    (void)RegNotifyChangeKeyValue(key_, FALSE, REG_NOTIFY_CHANGE_LAST_SET,
                                  key_changed_, TRUE);
  }

  void run() {
    const HANDLE events[] = {stop_, key_changed_};
    while (WaitForMultipleObjects(2, events, FALSE, INFINITE) ==
           WAIT_OBJECT_0 + 1) {
      arm();
      const std::optional<gfx::Color> color = read();
      {
        const std::scoped_lock lock(lock_);
        if (color_ == color) {
          continue;
        }
        color_ = color;
      }
      changed_();
    }
  }

  HKEY key_;
  std::wstring value_;
  Changed changed_;
  HANDLE key_changed_;
  HANDLE stop_;
  mutable std::mutex lock_;
  std::optional<gfx::Color> color_;
  std::thread thread_;
};

}  // namespace

std::unique_ptr<SystemAccent> create_win_accent(const std::wstring& key,
                                                const std::wstring& value,
                                                SystemAccent::Changed changed) {
  HKEY opened = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0,
                    KEY_QUERY_VALUE | KEY_NOTIFY, &opened) != ERROR_SUCCESS) {
    return nullptr;
  }
  return std::make_unique<WinAccent>(opened, value, std::move(changed));
}

std::unique_ptr<SystemAccent> create_system_accent(
    SystemAccent::Changed changed) {
  return create_win_accent(L"Software\\Microsoft\\Windows\\DWM", L"AccentColor",
                           std::move(changed));
}

}  // namespace ngui::platform::details
