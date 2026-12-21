/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl_platform.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/cpu_presenter.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/platform/sdl3/private/drop_payload.hpp>
#include <libngui/platform/sdl3/private/frame_hit.hpp>
#include <libngui/platform/sdl3/private/sdl_events.hpp>
#include <libngui/platform/sdl3/private/sdl_gpu.hpp>
#include <libngui/platform/sdl3/private/sdl_native_window.hpp>
#include <libngui/platform/sdl3/private/sdl_platform_state.hpp>
#include <libngui/platform/sdl3/private/sdl_window.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_accent.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/environment.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/function_symbol.hpp>
#include <libngui/private/platform_event.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <exception>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>
#ifdef LIBNGUI_WITH_ACCESSKIT
#include <libngui/platform/sdl3/private/accesskit_bridge.hpp>
#endif
#ifdef LIBNGUI_WITH_X11_DND
#include <libngui/platform/sdl3/private/x11_drag_drop.hpp>
#endif
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
#include <libngui/platform/sdl3/private/dbus_notifications.hpp>
#endif
#ifdef _WIN32
#include <libngui/platform/sdl3/private/win_notifications.hpp>
#endif
#if defined(LIBNGUI_WITH_WAYLAND_INPUT_SHAPE) || \
    defined(LIBNGUI_WITH_X11_INPUT_SHAPE)
#include <libngui/platform/sdl3/private/linux_input_shape.hpp>
#endif
#ifdef __APPLE__
#include <libngui/platform/sdl3/private/cocoa_drag_drop.hpp>
#include <libngui/platform/sdl3/private/cocoa_input_shape.hpp>
#include <libngui/platform/sdl3/private/cocoa_materials.hpp>
#include <libngui/platform/sdl3/private/cocoa_menu_bar.hpp>
#include <libngui/platform/sdl3/private/cocoa_notifications.hpp>
#endif
#ifdef _WIN32
#include <libngui/platform/sdl3/private/ole_drag_drop.hpp>
#endif

namespace ngui::platform {

namespace {

// Whether \a event may change the screen a window is on.
bool changes_screens(const SDL_Event& event) {
  switch (event.type) {
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
    case SDL_EVENT_DISPLAY_ADDED:
    case SDL_EVENT_DISPLAY_REMOVED:
    case SDL_EVENT_DISPLAY_MOVED:
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
      return true;
    default:
      return false;
  }
}

// A window the CPU presenter draws, popup if \a parent is given (\a x and
// \a y then relative to it). Without a graphics context of SDL: under macOS
// SDL gives a window without one of OpenGL, Metal or Vulkan an OpenGL
// context, which fails where there is no OpenGL (the offscreen driver
// without EGL).
SDL_Window* create_cpu_window(const std::string& title, int width, int height,
                              SDL_WindowFlags flags,
                              SDL_Window* parent = nullptr, int x = 0,
                              int y = 0) {
  const SDL_PropertiesID properties = SDL_CreateProperties();
  if (properties == 0) {
    return nullptr;
  }
  (void)SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING,
                              title.c_str());
  (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER,
                              width);
  (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER,
                              height);
  (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                              static_cast<Sint64>(flags));
  (void)SDL_SetBooleanProperty(
      properties, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN,
      true);
  if (parent != nullptr) {
    (void)SDL_SetPointerProperty(properties,
                                 SDL_PROP_WINDOW_CREATE_PARENT_POINTER, parent);
    (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_X_NUMBER, x);
    (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_Y_NUMBER, y);
  }
  SDL_Window* window = SDL_CreateWindowWithProperties(properties);
  SDL_DestroyProperties(properties);
  // The surface now, while the window is hidden: SDL may back it with an
  // OpenGL renderer and then makes the window anew (SDL_RecreateWindow()),
  // which hides and shows it again. Done at the first frame, after show(),
  // that took the focus away for a moment (a window that closes when it
  // loses the focus closed at once).
  if (window != nullptr) {
    (void)SDL_GetWindowSurface(window);
  }
  return window;
}

}  // namespace

SdlPlatform::SdlPlatform()
    : data_(std::make_shared<details::PlatformState>()) {}

std::expected<void, Error> SdlPlatform::add_to_registry(
    PlatformRegistry& registry, int priority) {
  return registry.add(
      "sdl3", priority,
      []() -> std::expected<std::unique_ptr<extension::Platform>, Error> {
        auto platform = create();
        if (!platform.has_value()) {
          return std::unexpected(platform.error());
        }
        return std::unique_ptr<extension::Platform>(std::move(*platform));
      });
}

std::expected<std::unique_ptr<SdlPlatform>, Error> SdlPlatform::create() {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    return failure(ErrorCode::not_supported,
                   std::string("SDL: ") + SDL_GetError());
  }
  // on this thread, the main thread, with SDL's video up: the state notes
  // the thread, its event types and the video driver
  std::unique_ptr<SdlPlatform> platform(new SdlPlatform());
  // Phase G on request, until it is the default
  static constexpr std::array<std::string_view, 2> renderers = {"cpu", "gpu"};
  if (ngui::details::environment_choice("NGUI_RENDERER", renderers) == 1U) {
    platform->data_->gpu_wanted = true;
  }
  if (platform->data_->wake_event == 0) {
    SDL_Quit();
    return failure(ErrorCode::not_supported, "SDL has no user events left");
  }
  return platform;
}

SdlPlatform::~SdlPlatform() {
  data_->run_work();
  data_->destroy_cursors();
#ifdef LIBNGUI_WITH_WAYLAND_INPUT_SHAPE
  details::release_wayland_compositors();
#endif
  SDL_Quit();
}

std::string_view SdlPlatform::name() const { return "sdl3"; }

std::string_view SdlPlatform::video_driver() {
  const char* driver = SDL_GetCurrentVideoDriver();
  return driver != nullptr ? driver : "";
}

namespace {

// The parent window of a popup; null for other windows.
std::expected<std::shared_ptr<details::WindowState>, Error> parent_of(
    const extension::WindowSpec& spec) {
  std::shared_ptr<details::WindowState> parent;
  if (spec.popup) {
    const auto* parent_window =
        dynamic_cast<const details::SdlWindow*>(spec.parent);
    if (parent_window == nullptr) {
      return failure(ErrorCode::invalid_argument,
                     "a popup needs an SDL parent window");
    }
    parent = parent_window->state();
  }
  return parent;
}

// What SDL made for a new window: the window, and on the GPU its OpenGL
// context and surface.
struct CreatedWindow {
  SDL_Window* window = nullptr;
  SDL_GLContext gl = nullptr;
  gfx::extension::SurfaceRef gpu_surface;
};

// The SDL window of a popup, placed relative to its parent's content area.
std::expected<SDL_Window*, Error> create_popup_window(
    const extension::WindowSpec& spec, details::WindowState& parent) {
  // SDL places a popup relative to its parent's content area; it
  // gets no keyboard focus.
  gfx::Point offset{};
  SDL_Window* parent_handle = nullptr;
  {
    const std::scoped_lock lock(parent.lock);
    parent_handle = parent.window;
    offset = {spec.frame.x0 - parent.frame.x0, spec.frame.y0 - parent.frame.y0};
  }
  if (parent_handle == nullptr) {
    return failure(ErrorCode::invalid_argument, "the parent window is closed");
  }
  // Not focusable: SDL would give a popup menu the keyboard focus
  // (under Wayland), and the window it belongs to would lose it,
  // which ends the menus' tracking. The keys go to that window.
  // A tooltip takes no input at all (SDL gives it no input region
  // under Wayland).
  SDL_Window* window = create_cpu_window(
      spec.title, static_cast<int>(std::lround(spec.frame.width())),
      static_cast<int>(std::lround(spec.frame.height())),
      (spec.tooltip ? SDL_WINDOW_TOOLTIP : SDL_WINDOW_POPUP_MENU) |
          SDL_WINDOW_NOT_FOCUSABLE | SDL_WINDOW_HIDDEN |
          SDL_WINDOW_HIGH_PIXEL_DENSITY
          // a menu's rounded corners and shadow (18.16): without
          // it macOS shows the window opaque, the shadow black
          | (spec.transparent ? SDL_WINDOW_TRANSPARENT : SDL_WindowFlags{0}),
      parent_handle, static_cast<int>(std::lround(offset.x)),
      static_cast<int>(std::lround(offset.y)));
  if (window == nullptr) {
    return failure(ErrorCode::not_supported,
                   std::string("SDL: ") + SDL_GetError());
  }
  return window;
}

// The SDL window flags of a window that is no popup.
SDL_WindowFlags top_level_flags(const extension::WindowSpec& spec) {
  SDL_WindowFlags flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  if (spec.resizable) {
    flags |= SDL_WINDOW_RESIZABLE;
  }
  if (!spec.decorated) {
    flags |= SDL_WINDOW_BORDERLESS;
  } else if (spec.utility) {
    flags |= SDL_WINDOW_UTILITY;
  }
  // NewGUI's frame: the desktop shows beside the tab
  if (spec.transparent) {
    flags |= SDL_WINDOW_TRANSPARENT;
  }
  return flags;
}

// The SDL window of a window that is no popup, on the GPU when wanted
// and possible, else on the CPU; placed and taking text input.
std::expected<CreatedWindow, Error> create_top_level_window(
    details::PlatformState& data, const extension::WindowSpec& spec) {
  CreatedWindow created;
  const SDL_WindowFlags flags = top_level_flags(spec);
  // Phase G on request; without OpenGL on the CPU, said once (a
  // transparent window keeps the CPU's surface for now)
  if (data.gpu_wanted && !spec.transparent) {
    auto made = details::make_gpu_window(data, spec, flags);
    if (made.has_value()) {
      created.window = made->window;
      created.gl = made->gl;
      created.gpu_surface = std::move(made->surface);
    } else if (!data.gpu_warned) {
      data.gpu_warned = true;
      std::fputs(
          std::format("ngui: no GPU rendering ({}), drawing on the CPU\n",
                      made.error())
              .c_str(),
          stderr);
    }
  }
  if (created.window == nullptr) {
    created.window = create_cpu_window(
        spec.title, static_cast<int>(std::lround(spec.frame.width())),
        static_cast<int>(std::lround(spec.frame.height())), flags);
  }
  if (created.window == nullptr) {
    return failure(ErrorCode::not_supported,
                   std::string("SDL: ") + SDL_GetError());
  }
  SDL_SetWindowPosition(created.window,
                        static_cast<int>(std::lround(spec.frame.x0)),
                        static_cast<int>(std::lround(spec.frame.y0)));
  SDL_StartTextInput(created.window);
  return created;
}

// The platform's state of a new SDL window, registered with the platform.
std::shared_ptr<details::WindowState> register_window(
    details::PlatformState& data, const extension::WindowSpec& spec,
    CreatedWindow& created,
    const std::shared_ptr<details::WindowState>& parent) {
  SDL_Window* const window = created.window;
  auto state = std::make_shared<details::WindowState>();
  state->parent = parent;
  state->window = window;
  state->id = SDL_GetWindowID(window);
  state->target = spec.target;
  // the final native window: SDL made a CPU window anew for its
  // surface, if at all, already in create_cpu_window() (see there); the
  // handle and what follows (drops, accessibility) would otherwise
  // belong to a replaced one
  state->native = details::native_of(window);
  state->gl = created.gl;
  state->gpu_surface = std::move(created.gpu_surface);
#ifdef __APPLE__
  state->cocoa = !spec.popup &&
                 SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                        SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
                                        nullptr) != nullptr;
  // drops with all their data
  if (state->cocoa) {
    details::accept_cocoa_drops(window, data.drop_data_event);
  }
#endif
#ifdef LIBNGUI_WITH_X11_DND
  // drops with all their data
  state->x11_drops =
      !spec.popup &&
      state->native.kind == gfx::extension::NativeWindow::Kind::x11 &&
      details::accept_x11_drops(window, data.drop_data_event);
#endif
#ifdef _WIN32
  // drops with all their data, drags out to other programs
  if (!spec.popup && state->native.window != 0) {
    state->drop_target = details::register_drop_target(
        // the platform layer keeps the HWND as an integer
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        reinterpret_cast<void*>(state->native.window), spec.target,
        [window] { return SDL_GetWindowPixelDensity(window); });
  }
#endif
  details::update_geometry(*state);
  state->told_scale = state->scale;
  (void)details::screen_of(*state);
#ifdef LIBNGUI_WITH_ACCESSKIT
  // while the window is hidden, as the Windows adapter requires
  if (!spec.popup) {
    state->accessibility =
        details::AccessKitBridge::create(window, spec.target, spec.title);
  }
#endif
  {
    const std::scoped_lock guard(data.lock);
    data.windows[state->id] = state;
  }
  return state;
}

}  // namespace

std::expected<std::unique_ptr<extension::PlatformWindow>, Error>
SdlPlatform::create_platform_window(const extension::WindowSpec& spec) {
  const std::shared_ptr<details::PlatformState> data = data_;
  return data_->on_main(
      [data, spec]()
          -> std::expected<std::unique_ptr<extension::PlatformWindow>, Error> {
        auto parent = parent_of(spec);
        if (!parent.has_value()) {
          return std::unexpected(std::move(parent).error());
        }

        CreatedWindow created;
        if (*parent != nullptr) {
          auto window = create_popup_window(spec, **parent);
          if (!window.has_value()) {
            return std::unexpected(std::move(window).error());
          }
          created.window = *window;
        } else {
          auto made = create_top_level_window(*data, spec);
          if (!made.has_value()) {
            return std::unexpected(std::move(made).error());
          }
          created = std::move(*made);
        }

        std::shared_ptr<details::WindowState> state =
            register_window(*data, spec, created, *parent);
        return std::make_unique<details::SdlWindow>(data, std::move(state));
      });
}

std::vector<extension::DisplayInfo> SdlPlatform::displays() const {
  return data_->on_main([] {
    std::vector<extension::DisplayInfo> displays;
    int count = 0;
    SDL_DisplayID* list = SDL_GetDisplays(&count);
    const std::span<const SDL_DisplayID> ids =
        list != nullptr && count > 0
            ? std::span(list, static_cast<std::size_t>(count))
            : std::span<const SDL_DisplayID>();
    const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
    for (const SDL_DisplayID id : ids) {
      SDL_Rect bounds{};
      if (!SDL_GetDisplayBounds(id, &bounds)) {
        continue;
      }
      const float scale = SDL_GetDisplayContentScale(id);
      extension::DisplayInfo display{
          .frame = {static_cast<float>(bounds.x), static_cast<float>(bounds.y),
                    static_cast<float>(bounds.x + bounds.w),
                    static_cast<float>(bounds.y + bounds.h)},
          .scale = scale > 0 ? scale : 1,
          .primary = id == primary};
      // without the system's panels (GNOME's top bar, a task bar)
      SDL_Rect usable{};
      if (SDL_GetDisplayUsableBounds(id, &usable) && usable.w > 0 &&
          usable.h > 0) {
        display.usable = {static_cast<float>(usable.x),
                          static_cast<float>(usable.y),
                          static_cast<float>(usable.x + usable.w),
                          static_cast<float>(usable.y + usable.h)};
      }
      if (display.primary) {
        displays.insert(displays.begin(), display);
      } else {
        displays.push_back(display);
      }
    }
    SDL_free(list);
    return displays;
  });
}

namespace {

// The platform's state of the window with SDL's \a id; null when it is
// gone.
std::shared_ptr<details::WindowState> window_of(details::PlatformState& data,
                                                SDL_WindowID id) {
  std::shared_ptr<details::WindowState> state;
  {
    const std::scoped_lock guard(data.lock);
    const auto found = data.windows.find(id);
    if (found != data.windows.end()) {
      state = found->second.lock();
    }
  }
  return state;
}

// Shows the last frame again, whole, in the windows that \a events show
// anew or at another size.
void show_frames_again(details::PlatformState& data,
                       const std::vector<SDL_Event>& events) {
  for (const SDL_Event& shown : events) {
    if (shown.type != SDL_EVENT_WINDOW_EXPOSED &&
        shown.type != SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED &&
        shown.type != SDL_EVENT_WINDOW_RESIZED) {
      continue;
    }
    const std::shared_ptr<details::WindowState> state =
        window_of(data, shown.window.windowID);
    if (state == nullptr) {
      continue;
    }
    {
      const std::scoped_lock lock(state->lock);
      if (state->pixels.empty()) {
        continue;
      }
      state->dirty.assign(
          1, gfx::IntRect{
                 .x0 = 0, .y0 = 0, .x1 = state->width, .y1 = state->height});
    }
    details::show_frame(*state);
  }
}

// What translating SDL's events needs to know now.
details::TranslationContext translation_context(details::PlatformState& data) {
  details::TranslationContext context;
  context.when = Clock::get_default().now();
  context.modifiers = details::modifiers_of(SDL_GetModState());
  context.buttons = details::buttons_of(SDL_GetMouseState(nullptr, nullptr));
  context.drop_data = data.drop_data_event;
  context.scale = [](SDL_WindowID id) {
    SDL_Window* window = SDL_GetWindowFromID(id);
    const float density =
        window != nullptr ? SDL_GetWindowPixelDensity(window) : 1;
    return density > 0 ? density : 1.0F;
  };
  // a window whose pixel density is not the scale it was told: its size
  // now. The context is used while \a data lives (deliver_events()).
  context.rescaled = [&data](SDL_WindowID id) -> std::optional<gfx::Size> {
    const std::shared_ptr<details::WindowState> state = window_of(data, id);
    if (state == nullptr) {
      return std::nullopt;
    }
    const std::scoped_lock lock(state->lock);
    if (state->window == nullptr) {
      return std::nullopt;
    }
    const float density = SDL_GetWindowPixelDensity(state->window);
    if ((density > 0 ? density : 1.0F) == state->told_scale) {
      return std::nullopt;
    }
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(state->window, &width, &height);
    return gfx::Size{static_cast<float>(width), static_cast<float>(height)};
  };
  return context;
}

// Updates the window's geometry and accessibility for a translated
// message; with the window's lock held.
void track_window_message(details::WindowState& state, const Message& message) {
  if (message.what == msg_window_resized || message.what == msg_window_moved) {
    details::update_geometry(state);
    if (message.what == msg_window_resized) {
      state.told_scale = message.get_float("be:scale", state.scale);
    }
#ifdef LIBNGUI_WITH_ACCESSKIT
    if (state.accessibility != nullptr) {
      const gfx::Rect& frame = state.frame;
      const double scale = state.scale;
      state.accessibility->set_bounds(frame.x0 * scale, frame.y0 * scale,
                                      frame.x1 * scale, frame.y1 * scale);
    }
#endif
  }
#ifdef LIBNGUI_WITH_ACCESSKIT
  if (message.what == msg_window_activated && state.accessibility != nullptr) {
    state.accessibility->set_focused(message.get_bool("active", false));
  }
#endif
}

// Sends a translated message to the application or its window.
void deliver(details::PlatformState& data,
             details::TranslatedEvent& translated) {
  // events of the platform, for Record & Replay
  ngui::details::PlatformEventMark::set(translated.message);
  if (translated.window == details::application_event) {
    (void)app_messenger().send_message(translated.message);
    return;
  }
  const std::shared_ptr<details::WindowState> state =
      window_of(data, translated.window);
  if (state == nullptr) {
    return;
  }
  Messenger target;
  {
    const std::scoped_lock lock(state->lock);
    track_window_message(*state, translated.message);
    target = state->target;
  }
#ifdef __APPLE__
  // the window in front shows its menus in the menu bar
  if (translated.message.what == msg_window_activated &&
      translated.message.get_bool("active", false)) {
    details::show_menus_of(data, state, true);
  }
#endif
  (void)target.send_message(translated.message);
}

// Sends msg_screen_changed to the windows whose screen changed.
void send_screen_changes(details::PlatformState& data) {
  std::vector<std::shared_ptr<details::WindowState>> states;
  {
    const std::scoped_lock guard(data.lock);
    for (const auto& [id, weak] : data.windows) {
      if (std::shared_ptr<details::WindowState> state = weak.lock()) {
        states.push_back(std::move(state));
      }
    }
  }
  for (const std::shared_ptr<details::WindowState>& state : states) {
    Message changed(msg_screen_changed);
    Messenger target;
    {
      const std::scoped_lock lock(state->lock);
      if (state->parent.lock() != nullptr || !details::screen_of(*state)) {
        continue;
      }
      (void)changed.add_rect("frame", state->screen_frame);
      (void)changed.add_float("scale", state->screen_scale);
      target = state->target;
    }
    ngui::details::PlatformEventMark::set(changed);
    (void)target.send_message(changed);
  }
}

// Translates SDL's events and sends them on; then what follows from all
// of them together.
void deliver_events(details::PlatformState& data,
                    const std::vector<SDL_Event>& events) {
  const details::TranslationContext context = translation_context(data);
  std::vector<details::TranslatedEvent> messages =
      details::translate(events, context);
  // the payloads of drops are translated now (translate() only reads
  // them): free each here, the one release that pairs with the drop
  // targets' SDL_PushEvent() (details::DropPayload)
  for (const SDL_Event& taken : events) {
    if (data.drop_data_event != 0 && taken.type == data.drop_data_event) {
      const std::unique_ptr<details::DropPayload> payload(
          static_cast<details::DropPayload*>(taken.user.data1));
    }
  }
  for (details::TranslatedEvent& translated : messages) {
    deliver(data, translated);
  }
  // msg_screen_changed to the windows whose screen changed
  if (std::ranges::any_of(events, changes_screens)) {
    send_screen_changes(data);
  }
  // The application is active while one of its windows has the input
  // focus; looked at after all events, since the focus moving between
  // its windows comes as a loss and a gain.
  const bool app_active = SDL_GetKeyboardFocus() != nullptr;
  if (app_active != data.app_active) {
    data.app_active = app_active;
    Message activated(msg_app_activated);
    (void)activated.add_bool("active", app_active);
    ngui::details::PlatformEventMark::set(activated);
    (void)app_messenger().send_message(activated);
  }
}

}  // namespace

void SdlPlatform::process_events() {
  // Invariant: the order matters (a lost wake-up hung the main thread):
  // first take all events, the wake events among them; then reset the flag,
  // so that any wake() from now on pushes a wake event again; only then look
  // at the work here and, in the looper, at its messages. Work or a message
  // that comes after that check has its wake event in the queue, and
  // wait_for_events() returns at once. (Resetting the flag before taking
  // the events left it set after its wake event was taken, and later
  // wake()s pushed nothing.)
  std::vector<SDL_Event> events;
  // The text of the events, copied: SDL frees its own the next time it
  // pumps events, and the work below runs before the events are translated.
  std::deque<std::string> strings;
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (event.type != data_->wake_event) {
      details::own_event_string(event, strings);
      events.push_back(event);
    }
  }
  data_->wake_pending = false;
  data_->run_work();

  // The window system shows a window anew or at another size: the last
  // frame goes into it again, whole (SDL's new window surface is empty;
  // under Wayland the size arrives after the frame was drawn).
  show_frames_again(*data_, events);

  if (!events.empty()) {
    deliver_events(*data_, events);
  }

  data_->run_work();
}

void SdlPlatform::wait_for_events() { SDL_WaitEvent(nullptr); }

void SdlPlatform::wake() { data_->wake(); }

void SdlPlatform::run_queued_work() {
  // The wake events of this work stay in SDL's queue: the next
  // process_events() takes them, and wait_for_events() returns at once.
  if (data_->on_main_thread()) {
    data_->run_work();
  }
}

void SdlPlatform::set_cursor(const extension::CursorSpec& cursor) {
  // The cursor is SDL's, on the main thread; the caller does not wait.
  const std::shared_ptr<details::PlatformState> data = data_;
  run_on_main_thread([data, cursor] { data->apply_cursor(cursor); });
}

void SdlPlatform::set_cursor_visible(bool visible) {
  run_on_main_thread([visible] {
    if (visible) {
      SDL_ShowCursor();
    } else {
      SDL_HideCursor();
    }
  });
}

void SdlPlatform::set_gpu_rendering(bool gpu) { data_->gpu_wanted = gpu; }

bool SdlPlatform::gpu_rendering() const { return data_->gpu_wanted; }

void SdlPlatform::run_on_main_thread(std::function<void()> work) {
  if (data_->on_main_thread()) {
    work();
  } else {
    data_->queue(std::move(work));
  }
}

}  // namespace ngui::platform
