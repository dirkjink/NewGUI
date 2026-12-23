/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/windows/private/win_notifications.hpp>

#include <libngui/error.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/system_notifications.hpp>
#include <libngui/private/foundation/wide_text.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <expected>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifndef NOMINMAX
#  define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

namespace ngui::platform::details {

namespace {

using ngui::details::to_wide;

constexpr UINT show_message = WM_APP + 2;
constexpr UINT icon_id = 1;
constexpr const wchar_t* class_name = L"NGUINotifications";

// \a text within \a limit characters, without cutting a surrogate pair.
std::wstring limited(std::wstring text, std::size_t limit) {
  if (text.size() <= limit) {
    return text;
  }
  text.resize(limit);
  if (!text.empty() && text.back() >= 0xD800 && text.back() <= 0xDBFF) {
    text.pop_back();
  }
  return text;
}

template <std::size_t Size>
void copy_to(wchar_t (&field)[Size], const std::wstring& text) {
  const std::size_t count = std::min(text.size(), Size - 1);
  std::copy_n(text.data(), count, field);
  field[count] = L'\0';
}

// An icon of RGBA pixels, not premultiplied, as Windows takes them (BGRA).
HICON
icon_of(const extension::NotificationSpec& spec) {
  const auto pixels = static_cast<std::size_t>(spec.icon_width) *
                      static_cast<std::size_t>(spec.icon_height);
  if (spec.icon_width <= 0 || spec.icon_height <= 0 ||
      spec.icon.size() != pixels * 4) {
    return nullptr;
  }
  BITMAPV5HEADER header{};
  header.bV5Size = sizeof(header);
  header.bV5Width = spec.icon_width;
  header.bV5Height = -spec.icon_height;  // top-down
  header.bV5Planes = 1;
  header.bV5BitCount = 32;
  header.bV5Compression = BI_BITFIELDS;
  header.bV5RedMask = 0x00FF0000;
  header.bV5GreenMask = 0x0000FF00;
  header.bV5BlueMask = 0x000000FF;
  header.bV5AlphaMask = 0xFF000000;
  void* bits = nullptr;
  HDC screen = GetDC(nullptr);
  HBITMAP color =
      // a BITMAPV5HEADER begins a BITMAPINFO
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
      CreateDIBSection(screen, reinterpret_cast<const BITMAPINFO*>(&header),
                       DIB_RGB_COLORS, &bits, nullptr, 0);
  ReleaseDC(nullptr, screen);
  if (color == nullptr) {
    return nullptr;
  }
  auto* out = static_cast<std::uint8_t*>(bits);
  for (std::size_t i = 0; i < pixels; i++) {
    out[i * 4 + 0] = spec.icon[i * 4 + 2];
    out[i * 4 + 1] = spec.icon[i * 4 + 1];
    out[i * 4 + 2] = spec.icon[i * 4 + 0];
    out[i * 4 + 3] = spec.icon[i * 4 + 3];
  }
  // the alpha of the colors decides; the mask only has to be there
  HBITMAP mask = CreateBitmap(spec.icon_width, spec.icon_height, 1, 1, nullptr);
  ICONINFO info{};
  info.fIcon = TRUE;
  info.hbmColor = color;
  info.hbmMask = mask;
  HICON icon = CreateIconIndirect(&info);
  DeleteObject(color);
  if (mask != nullptr) {
    DeleteObject(mask);
  }
  return icon;
}

}  // namespace

Balloon balloon_of(const extension::NotificationSpec& spec) {
  Balloon balloon;
  balloon.tip =
      limited(to_wide(spec.group.empty() ? spec.application : spec.group), 127);
  balloon.title = limited(to_wide(spec.title), 63);
  std::string text = spec.content;
  if (spec.kind == extension::NotificationSpec::Kind::progress) {
    const long percent =
        std::lround(std::clamp(spec.progress, 0.0f, 1.0f) * 100);
    text += (text.empty() ? "" : "\n") + std::to_string(percent) + " %";
  }
  // the shell shows no balloon without text
  balloon.text =
      limited(text.empty() ? std::wstring(L" ") : to_wide(text), 255);
  switch (spec.kind) {
    case extension::NotificationSpec::Kind::important:
      balloon.flags = NIIF_WARNING;
      break;
    case extension::NotificationSpec::Kind::error:
      balloon.flags = NIIF_ERROR;
      break;
    case extension::NotificationSpec::Kind::information:
    case extension::NotificationSpec::Kind::progress:
      balloon.flags = NIIF_INFO;
      break;
  }
  if (!spec.icon.empty() && spec.icon_width > 0 && spec.icon_height > 0) {
    balloon.flags = NIIF_USER;
    if (spec.icon_width >= 32 && spec.icon_height >= 32) {
      balloon.flags |= NIIF_LARGE_ICON;
    }
  }
  return balloon;
}

struct WinNotifications::Impl {
  std::thread thread;
  HWND window = nullptr;
  UINT taskbar_created = 0;
  HICON app_icon = nullptr;
  bool own_app_icon = false;
  std::mutex lock;
  std::deque<extension::NotificationSpec> queue;
  std::atomic<std::size_t> shown = 0;
  // the window is gone: nothing is shown any more
  std::atomic<bool> ended = false;
  // on the thread only: the balloon shown and what a click on it sends
  HICON balloon_icon = nullptr;
  std::optional<std::pair<Messenger, Message>> click;

  NOTIFYICONDATAW icon_data() const {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = window;
    data.uID = icon_id;
    return data;
  }

  bool add_icon() {
    NOTIFYICONDATAW data = icon_data();
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = notification_icon_message;
    data.hIcon = app_icon;
    if (!Shell_NotifyIconW(NIM_ADD, &data)) {
      return false;
    }
    data.uVersion = NOTIFYICON_VERSION_4;
    return Shell_NotifyIconW(NIM_SETVERSION, &data) != FALSE;
  }

  void show_next() {
    std::deque<extension::NotificationSpec> showing;
    {
      const std::scoped_lock guard(lock);
      showing.swap(queue);
    }
    for (const extension::NotificationSpec& spec : showing) {
      const Balloon balloon = balloon_of(spec);
      NOTIFYICONDATAW data = icon_data();
      data.uFlags = NIF_INFO | NIF_TIP | NIF_SHOWTIP;
      copy_to(data.szTip, balloon.tip);
      copy_to(data.szInfoTitle, balloon.title);
      copy_to(data.szInfo, balloon.text);
      data.dwInfoFlags = balloon.flags;
      HICON icon = (balloon.flags & NIIF_USER) != 0 ? icon_of(spec) : nullptr;
      if ((balloon.flags & NIIF_USER) != 0 && icon == nullptr) {
        data.dwInfoFlags = NIIF_INFO;
      }
      data.hBalloonIcon = icon;
      // the balloon before is gone with its click
      click.reset();
      if (Shell_NotifyIconW(NIM_MODIFY, &data) && spec.on_click.has_value()) {
        click.emplace(spec.target, *spec.on_click);
      }
      if (balloon_icon != nullptr) {
        DestroyIcon(balloon_icon);
      }
      balloon_icon = icon;
      shown++;
    }
  }

  LRESULT handle(UINT message, WPARAM w_param, LPARAM l_param) {
    if (message == show_message) {
      show_next();
      return 0;
    }
    if (message == notification_icon_message) {
      switch (LOWORD(l_param)) {
        case NIN_BALLOONUSERCLICK:
          if (click.has_value()) {
            (void)click->first.send_message(click->second);
          }
          click.reset();
          break;
        case NIN_BALLOONTIMEOUT:
        case NIN_BALLOONHIDE:
          click.reset();
          break;
        default:
          break;
      }
      return 0;
    }
    if (taskbar_created != 0 && message == taskbar_created) {
      // Explorer started again: the icon is to be added anew
      (void)add_icon();
      return 0;
    }
    if (message == WM_CLOSE) {
      NOTIFYICONDATAW data = icon_data();
      (void)Shell_NotifyIconW(NIM_DELETE, &data);
      DestroyWindow(window);
      return 0;
    }
    if (message == WM_DESTROY) {
      ended = true;
      PostQuitMessage(0);
      return 0;
    }
    return DefWindowProcW(window, message, w_param, l_param);
  }

  // noexcept: an exception ends the program instead of running through
  // Windows (ADR-151)
  static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w_param,
                                    LPARAM l_param) noexcept {
    auto* impl =
        // Win32 keeps the pointer in the window's user data
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        reinterpret_cast<Impl*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (impl == nullptr) {
      return DefWindowProcW(window, message, w_param, l_param);
    }
    return impl->handle(message, w_param, l_param);
  }

  // The thread: the window, the icon, then the window's messages.
  void run(std::promise<bool>& started) {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = &procedure;
    window_class.hInstance = instance;
    window_class.lpszClassName = class_name;
    // a second instance finds the class registered
    (void)RegisterClassExW(&window_class);
    // a hidden top-level window (a message-only one would not hear that
    // the taskbar was made anew)
    window = CreateWindowExW(WS_EX_TOOLWINDOW, class_name, L"", WS_POPUP, 0, 0,
                             0, 0, nullptr, nullptr, instance, nullptr);
    if (window == nullptr) {
      started.set_value(false);
      return;
    }
    // Win32 keeps the pointer in the window's user data
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    // the program's own icon, else Windows' one for applications
    wchar_t path[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, path, MAX_PATH) != 0 &&
        ExtractIconExW(path, 0, nullptr, &app_icon, 1) == 1 &&
        app_icon != nullptr) {
      own_app_icon = true;
    } else {
      // IDI_APPLICATION, whose macro is narrow without UNICODE
      app_icon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    }
    if (!add_icon()) {
      DestroyWindow(window);
      window = nullptr;
      started.set_value(false);
      return;
    }
    started.set_value(true);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    if (balloon_icon != nullptr) {
      DestroyIcon(balloon_icon);
    }
    if (own_app_icon) {
      DestroyIcon(app_icon);
    }
  }
};

WinNotifications::WinNotifications(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

std::expected<std::unique_ptr<WinNotifications>, Error>
WinNotifications::create() {
  auto impl = std::make_unique<Impl>();
  std::promise<bool> started;
  std::future<bool> result = started.get_future();
  Impl* running = impl.get();
  // The system may refuse a thread: an error like the looper's
  // (Looper::run()).
  try {
    impl->thread = std::thread([running, &started] { running->run(started); });
  } catch (const std::system_error& error) {
    return failure(
        ErrorCode::out_of_memory,
        std::string("no thread for the notifications: ") + error.what());
  }
  if (!result.get()) {
    impl->thread.join();
    return failure(ErrorCode::not_supported,
                   "the shell takes no notification icon");
  }
  return std::unique_ptr<WinNotifications>(
      new WinNotifications(std::move(impl)));
}

WinNotifications::~WinNotifications() {
  (void)PostMessageW(impl_->window, WM_CLOSE, 0, 0);
  impl_->thread.join();
}

void WinNotifications::show(const extension::NotificationSpec& spec) {
  {
    const std::scoped_lock guard(impl_->lock);
    impl_->queue.push_back(spec);
  }
  (void)PostMessageW(impl_->window, show_message, 0, 0);
}

bool WinNotifications::is_connected() const { return !impl_->ended; }

void* WinNotifications::window() const { return impl_->window; }

std::size_t WinNotifications::count_shown() const { return impl_->shown; }

std::expected<void, Error> WinNotifications::notify(
    const extension::NotificationSpec& spec, std::string_view /*app_id*/) {
  show(spec);
  return {};
}

std::expected<std::unique_ptr<SystemNotifications>, Error>
create_system_notifications() {
  return WinNotifications::create();
}

}  // namespace ngui::platform::details
