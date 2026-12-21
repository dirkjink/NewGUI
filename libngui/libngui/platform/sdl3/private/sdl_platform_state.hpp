/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// details::PlatformState, what SdlPlatform and its windows share, which
// the parts of the platform use: sdl_platform.cpp and the other
// sdl_*.cpp files.

#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_accent.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>

#include <SDL3/SDL.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>
#ifdef LIBNGUI_WITH_X11_DND
#include <libngui/platform/sdl3/private/x11_drag_drop.hpp>
#endif
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
#include <libngui/platform/sdl3/private/dbus_notifications.hpp>
#endif
#ifdef _WIN32
#include <libngui/platform/sdl3/private/win_notifications.hpp>
#endif
#ifdef __APPLE__
#include <libngui/platform/sdl3/private/cocoa_notifications.hpp>
#endif

namespace ngui::platform {

// What the platform and its windows share; the windows keep it alive, but
// not SDL: once ~SdlPlatform has shut SDL down, nothing here may be used
// any more, and the windows have to be gone by then
// (Platform::create_platform_window()). The fields stay grouped by their
// use; there is one per process.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding)
class details::PlatformState {
 public:
  // Made by SdlPlatform::create(): on the main thread, SDL's video
  // initialized.
  PlatformState()
      : main_thread(std::this_thread::get_id()),
        wake_event(SDL_RegisterEvents(1)),
        drop_data_event(SDL_RegisterEvents(1)),
        video_driver(SdlPlatform::video_driver()) {}

  // The four below are fixed from then on and read from any thread.
  const std::thread::id main_thread;
  const std::uint32_t wake_event;
  // a drop with all its data (details::DropPayload says who pushes and who
  // frees it)
  const std::uint32_t drop_data_event;
  // SDL's video driver; SDL tells it on the main thread only
  const std::string video_driver;
  // whether one of the windows had the input focus after the last events
  // (msg_app_activated); only the main thread uses it
  bool app_active = false;
  std::atomic<bool> wake_pending = false;
  // Invariant: guards work and windows. A leaf: nothing is locked while it
  // is held (the order of the locks stands at WindowState).
  std::mutex lock;
  std::deque<std::function<void()>> work;
  std::map<SDL_WindowID, std::weak_ptr<WindowState>> windows;
  // the cursors made so far (main thread only): system ones by
  // StandardCursor, the image cursor shown last
  std::map<StandardCursor, SDL_Cursor*> system_cursors;
  SDL_Cursor* image_cursor = nullptr;
  // Phase G: whether new windows render on the GPU (NGUI_RENDERER=gpu,
  // set_gpu_rendering()); the backend that renders them and the fonts it
  // has, main thread only, made on first use
  std::atomic<bool> gpu_wanted = false;
  std::unique_ptr<gfx::extension::Backend> gpu_backend;
  bool gpu_backend_tried = false;
  std::unordered_set<gfx::FontId> gpu_fonts;
  bool gpu_warned = false;
#ifdef __APPLE__
  // the window whose menus the menu bar shows (main thread only)
  std::weak_ptr<WindowState> menu_owner;
#endif
  // guards app_id and notifications
  std::mutex notify_lock;
  // the application's ID (set_app_metadata()), under notify_lock: the
  // notifications' desktop-entry
  std::string app_id;
  // the system's notifications, made on first use, under notify_lock: the
  // desktop's over D-Bus on Linux, the icon in the notification area on
  // Windows, UNUserNotificationCenter on macOS
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
  std::unique_ptr<details::DbusNotifications> notifications;
#elif defined(_WIN32)
  std::unique_ptr<details::WinNotifications> notifications;
#elif defined(__APPLE__)
  std::unique_ptr<details::CocoaNotifications> notifications;
#endif
  // guards accent_asked and accent
  std::mutex accent_lock;
  // whether accent was asked for (accent_color()), under accent_lock
  bool accent_asked = false;
  // the system's accent color, asked on first use, under accent_lock;
  // nullptr where it cannot be asked
  std::unique_ptr<details::SystemAccent> accent;

  // The backend with GPU surfaces that renders GPU windows, or nullptr;
  // on the main thread.
  gfx::extension::Backend* ensure_gpu_backend() {
    if (!gpu_backend_tried) {
      gpu_backend_tried = true;
      auto backend = gfx::BackendRegistry::get_default().create_preferred({});
      if (backend.has_value() && (*backend)->capabilities().gpu_surfaces) {
        gpu_backend = std::move(*backend);
      }
    }
    return gpu_backend.get();
  }

  // Hands the fonts of the text system to the GPU backend, those it does
  // not have yet; on the main thread.
  void add_gpu_fonts() {
    for (const text::FontFile& font : text::TextSystem::get_default().fonts()) {
      if (gpu_fonts.insert(font.id).second) {
        (void)gpu_backend->add_font(font.id, font.data, font.face_index);
      }
    }
  }

  bool on_main_thread() const {
    return std::this_thread::get_id() == main_thread;
  }

  void wake() {
    // One pending wake event is enough.
    if (wake_pending.exchange(true)) {
      return;
    }
    SDL_Event event{};
    event.type = wake_event;
    SDL_PushEvent(&event);
  }

  void queue(std::function<void()> task) {
    {
      const std::scoped_lock guard(lock);
      work.push_back(std::move(task));
    }
    wake();
  }

  // Runs the work queued so far, one task at a time: a task that waits
  // for a window runs the tasks after it meanwhile (run_queued_work()), in
  // their order.
  void run_work() {
    std::size_t count = 0;
    {
      const std::scoped_lock guard(lock);
      count = work.size();
    }
    for (; count > 0; count--) {
      std::function<void()> task;
      {
        const std::scoped_lock guard(lock);
        if (work.empty()) {
          return;
        }
        task = std::move(work.front());
        work.pop_front();
      }
      task();
    }
  }

  // Runs \a task on the main thread and returns its result; from the
  // main thread directly. An exception of \a task reaches the caller.
  // A queued task is never dropped unrun, so the caller sees no
  // std::future_error: the queue lives in this state, which the caller
  // holds, and ~SdlPlatform runs what is queued before it shuts SDL down.
  // A call that came after that would wait for ever, since no main thread
  // takes the queue any more. NewGUI's own callers hold the platform for
  // the length of their call (ADR-003), and the windows are gone by then.
  //
  // Workaround (GCC 13, -Wfree-nonheap-object): a promise, not
  // std::packaged_task: the packaged task moves the result out of a
  // temporary and destroys that, and GCC 13 at -O3 misreads the
  // destruction of a moved-from std::vector in it as operator delete on an
  // object not on the heap (-Wfree-nonheap-object, for
  // read_shown_frame()'s ShownFrame). It can go once every GCC of the
  // matrix builds std::packaged_task here with warnings as errors; whether
  // GCC 14 and later still warn was not tried.
  template <typename Task>
  auto on_main(Task task) -> decltype(task()) {
    using Result = decltype(task());
    if (on_main_thread()) {
      return task();
    }
    struct Call {
      Task task;
      std::promise<Result> promise;
    };
    auto call = std::make_shared<Call>(std::move(task), std::promise<Result>{});
    auto result = call->promise.get_future();
    queue([call] {
      try {
        if constexpr (std::is_void_v<Result>) {
          call->task();
          call->promise.set_value();
        } else {
          call->promise.set_value(call->task());
        }
      } catch (...) {
        call->promise.set_exception(std::current_exception());
      }
    });
    return result.get();
  }

  // Shows \a shape; on the main thread.
  void apply_cursor(const extension::CursorSpec& shape) {
    apply_cursor_on_main(shape);
#ifdef LIBNGUI_WITH_X11_DND
    // a drag to other applications keeps its cursor
    details::show_x11_drag_cursor();
#endif
  }

  void apply_cursor_on_main(const extension::CursorSpec& shape) {
    if (shape.image != nullptr) {
      const extension::CursorImage& image = *shape.image;
      if (image.width <= 0 || image.height <= 0 ||
          image.rgba.size() != static_cast<std::size_t>(image.width) *
                                   static_cast<std::size_t>(image.height) * 4) {
        return;
      }
      std::vector<std::uint8_t> pixels = image.rgba;
      SDL_Surface* surface = SDL_CreateSurfaceFrom(
          image.width, image.height, SDL_PIXELFORMAT_RGBA32, pixels.data(),
          image.width * 4);
      if (surface == nullptr) {
        return;
      }
      SDL_Cursor* cursor =
          SDL_CreateColorCursor(surface, static_cast<int>(image.hotspot.x),
                                static_cast<int>(image.hotspot.y));
      SDL_DestroySurface(surface);
      if (cursor == nullptr) {
        return;
      }
      SDL_SetCursor(cursor);
      if (image_cursor != nullptr) {
        SDL_DestroyCursor(image_cursor);
      }
      image_cursor = cursor;
      return;
    }
    if (SDL_Cursor* cursor = system_cursor(shape.system)) {
      SDL_SetCursor(cursor);
    }
  }

  // The SDL cursor of \a id, made on first use; nullptr if SDL has none.
  SDL_Cursor* system_cursor(StandardCursor id) {
    const auto found = system_cursors.find(id);
    if (found != system_cursors.end()) {
      return found->second;
    }
    SDL_Cursor* cursor = nullptr;
    if (id == StandardCursor::no_cursor) {
      // a transparent pixel (SDL has no such system cursor; hiding it
      // would mix with hide_cursor())
      std::array<std::uint8_t, 4> clear = {0, 0, 0, 0};
      SDL_Surface* surface =
          SDL_CreateSurfaceFrom(1, 1, SDL_PIXELFORMAT_RGBA32, clear.data(), 4);
      if (surface != nullptr) {
        cursor = SDL_CreateColorCursor(surface, 0, 0);
        SDL_DestroySurface(surface);
      }
    } else {
      cursor = SDL_CreateSystemCursor(system_cursor_for(id));
    }
    if (cursor != nullptr) {
      system_cursors[id] = cursor;
    }
    return cursor;
  }

  // The nearest SDL cursor of a StandardCursor value; the arrow for a value
  // that is none. Without a default, so that the compiler asks for a place
  // here when StandardCursor gets a new enumerator (-Wswitch).
  static SDL_SystemCursor system_cursor_for(StandardCursor id) {
    switch (id) {
      case StandardCursor::i_beam:
      case StandardCursor::i_beam_horizontal:
        return SDL_SYSTEM_CURSOR_TEXT;
      case StandardCursor::cross_hair:
        return SDL_SYSTEM_CURSOR_CROSSHAIR;
      case StandardCursor::follow_link:
        return SDL_SYSTEM_CURSOR_POINTER;
      case StandardCursor::grab:
      case StandardCursor::grabbing:
      case StandardCursor::move:
        return SDL_SYSTEM_CURSOR_MOVE;
      case StandardCursor::not_allowed:
        return SDL_SYSTEM_CURSOR_NOT_ALLOWED;
      case StandardCursor::progress:
        return SDL_SYSTEM_CURSOR_PROGRESS;
      case StandardCursor::resize_north:
        return SDL_SYSTEM_CURSOR_N_RESIZE;
      case StandardCursor::resize_east:
        return SDL_SYSTEM_CURSOR_E_RESIZE;
      case StandardCursor::resize_south:
        return SDL_SYSTEM_CURSOR_S_RESIZE;
      case StandardCursor::resize_west:
        return SDL_SYSTEM_CURSOR_W_RESIZE;
      case StandardCursor::resize_north_east:
        return SDL_SYSTEM_CURSOR_NE_RESIZE;
      case StandardCursor::resize_north_west:
        return SDL_SYSTEM_CURSOR_NW_RESIZE;
      case StandardCursor::resize_south_east:
        return SDL_SYSTEM_CURSOR_SE_RESIZE;
      case StandardCursor::resize_south_west:
        return SDL_SYSTEM_CURSOR_SW_RESIZE;
      case StandardCursor::resize_north_south:
        return SDL_SYSTEM_CURSOR_NS_RESIZE;
      case StandardCursor::resize_east_west:
        return SDL_SYSTEM_CURSOR_EW_RESIZE;
      case StandardCursor::resize_north_east_south_west:
        return SDL_SYSTEM_CURSOR_NESW_RESIZE;
      case StandardCursor::resize_north_west_south_east:
        return SDL_SYSTEM_CURSOR_NWSE_RESIZE;
      case StandardCursor::system_default:
      // SDL has no context menu, copy, link, help or zoom cursor
      case StandardCursor::context_menu:
      case StandardCursor::copy:
      case StandardCursor::help:
      case StandardCursor::zoom_in:
      case StandardCursor::zoom_out:
      case StandardCursor::create_link:
      // never asked here: system_cursor() shows a transparent pixel for it
      case StandardCursor::no_cursor:
        return SDL_SYSTEM_CURSOR_DEFAULT;
    }
    return SDL_SYSTEM_CURSOR_DEFAULT;
  }

  // Frees the cursors; on the main thread, before SDL_Quit().
  void destroy_cursors() {
    for (const auto& [id, cursor] : system_cursors) {
      SDL_DestroyCursor(cursor);
    }
    system_cursors.clear();
    if (image_cursor != nullptr) {
      SDL_DestroyCursor(image_cursor);
    }
    image_cursor = nullptr;
  }
};

}  // namespace ngui::platform
