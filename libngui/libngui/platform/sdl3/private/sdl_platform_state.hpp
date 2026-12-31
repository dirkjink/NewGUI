// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// details::PlatformState, what SdlPlatform and its windows share, which
// the parts of the platform use: sdl_platform.cpp and the other
// sdl_*.cpp files.

#include <libngui/details/platform_config.hpp>
#include <libngui/platform/sdl3/private/cursor_cache.hpp>
#include <libngui/platform/sdl3/private/gpu_renderer.hpp>
#include <libngui/platform/sdl3/private/main_thread_queue.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_services.hpp>
#include <libngui/platform/sdl3/private/window_table.hpp>
#include <libngui/platform/sdl_platform.hpp>

#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
#include <string>

namespace ngui::platform {

// What the platform and its windows share; the windows keep it alive, but
// not SDL: once ~SdlPlatform has shut SDL down, nothing here may be used
// any more, and the windows have to be gone by then
// (Platform::create_platform_window()). There is one per process. Each part
// owns its state and says which threads may use it.
class details::PlatformState {
 public:
  // Made by SdlPlatform::create(): on the main thread, SDL's video
  // initialized.
  PlatformState()
      : wake_event(SDL_RegisterEvents(1)),
        drop_data_event(SDL_RegisterEvents(1)),
        video_driver(SdlPlatform::video_driver()),
        main_thread([type = wake_event] {
          SDL_Event event{};
          event.type = type;
          SDL_PushEvent(&event);
        }) {}

  // The three below are fixed from then on and read from any thread.
  const std::uint32_t wake_event;
  // a drop with all its data (details::DropPayload says who pushes and who
  // frees it)
  const std::uint32_t drop_data_event;
  // SDL's video driver; SDL tells it on the main thread only
  const std::string video_driver;

  // for any thread, each with its own lock
  MainThreadQueue main_thread;
  WindowTable windows;
  NotificationService notifications;
  AccentService accent;

  // the main thread's (GpuRenderer::wanted() is for any thread)
  CursorCache cursors;
  GpuRenderer gpu;
  // the user's scale, as set_ui_scale() handed it over
  float ui_scale = 1;
  // whether one of the windows had the input focus after the last events
  // (msg_app_activated)
  bool app_active = false;
#if LIBNGUI_IS(OS_MACOS)
  // the window whose menus the menu bar shows
  std::weak_ptr<WindowState> menu_owner;
#endif
};

}  // namespace ngui::platform
