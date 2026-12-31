// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl_platform.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/platform/private/application_link.hpp>
#include <libngui/platform/sdl3/private/accesskit_bridge.hpp>
#include <libngui/platform/sdl3/private/drop_payload.hpp>
#include <libngui/platform/sdl3/private/interface_scale.hpp>
#include <libngui/platform/sdl3/private/sdl_events.hpp>
#include <libngui/platform/sdl3/private/sdl_gpu.hpp>
#include <libngui/platform/sdl3/private/sdl_native_window.hpp>
#include <libngui/platform/sdl3/private/sdl_platform_state.hpp>
#include <libngui/platform/sdl3/private/sdl_window.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_drag_drop.hpp>
#include <libngui/platform/sdl3/private/window_input_shape.hpp>
#include <libngui/private/foundation/environment.hpp>
#include <libngui/private/platform_event.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
      [] -> std::expected<std::unique_ptr<extension::Platform>, Error> {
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
    platform->data_->gpu.set_wanted(true);
  }
  if (platform->data_->wake_event == 0) {
    SDL_Quit();
    return failure(ErrorCode::not_supported, "SDL has no user events left");
  }
  return platform;
}

SdlPlatform::~SdlPlatform() {
  data_->main_thread.run_work();
  data_->cursors.destroy();
  details::release_native_input_shapes();
  if (SDL_WasInit(SDL_INIT_AUDIO) != 0) {
    // an SdlSoundPlayer goes on using SDL's audio
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
  } else {
    SDL_Quit();
  }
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
  float scale = 1;
  SDL_Window* parent_handle = nullptr;
  {
    const std::scoped_lock lock(parent.lock);
    parent_handle = parent.guarded.window;
    offset = {spec.frame.x0 - parent.guarded.frame.x0,
              spec.frame.y0 - parent.guarded.frame.y0};
    scale = parent.guarded.interface_scale;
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
      spec.title, details::units_of(spec.frame.width(), scale),
      details::units_of(spec.frame.height(), scale),
      (spec.tooltip ? SDL_WINDOW_TOOLTIP : SDL_WINDOW_POPUP_MENU) |
          SDL_WINDOW_NOT_FOCUSABLE | SDL_WINDOW_HIDDEN |
          SDL_WINDOW_HIGH_PIXEL_DENSITY
          // a menu's rounded corners and shadow (18.16): without
          // it macOS shows the window opaque, the shadow black
          | (spec.transparent ? SDL_WINDOW_TRANSPARENT : SDL_WindowFlags{0}),
      parent_handle, details::units_of(offset.x, scale),
      details::units_of(offset.y, scale));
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
  // its size and place in the units of the screen it goes to (ADR-165)
  const details::DesktopScale screen =
      details::desktop_scale_for(spec.frame, data.ui_scale);
  const SDL_Point size = {
      .x = details::units_of(spec.frame.width(), screen.interface_scale()),
      .y = details::units_of(spec.frame.height(), screen.interface_scale())};
  const gfx::Point where =
      details::from_logical({spec.frame.x0, spec.frame.y0}, screen);
  // Phase G on request; without OpenGL on the CPU, said once (a
  // transparent window keeps the CPU's surface for now)
  if (data.gpu.wanted() && !spec.transparent) {
    auto made = details::make_gpu_window(data, spec.title, size, flags);
    if (made.has_value()) {
      created.window = made->window;
      created.gl = made->gl;
      created.gpu_surface = std::move(made->surface);
    } else {
      data.gpu.warn_once(made.error());
    }
  }
  if (created.window == nullptr) {
    created.window = create_cpu_window(spec.title, size.x, size.y, flags);
  }
  if (created.window == nullptr) {
    return failure(ErrorCode::not_supported,
                   std::string("SDL: ") + SDL_GetError());
  }
  SDL_SetWindowPosition(created.window, static_cast<int>(std::lround(where.x)),
                        static_cast<int>(std::lround(where.y)));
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
  state->fixed.parent = parent;
  state->main.user_scale = data.ui_scale;
  state->guarded.window = window;
  state->fixed.id = SDL_GetWindowID(window);
  state->fixed.target = spec.target;
  // the final native window: SDL made a CPU window anew for its
  // surface, if at all, already in create_cpu_window() (see there); the
  // handle and what follows (drops, accessibility) would otherwise
  // belong to a replaced one
  state->guarded.native = details::native_of(window);
  state->guarded.gl = created.gl;
  state->main.gpu_surface = std::move(created.gpu_surface);
#if LIBNGUI_IS(OS_MACOS)
  state->fixed.cocoa = !spec.popup && SDL_GetPointerProperty(
                                          SDL_GetWindowProperties(window),
                                          SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
                                          nullptr) != nullptr;
#endif
  // drops with all their data, drags out to other programs
  if (!spec.popup) {
    details::accept_system_drops(*state, data.drop_data_event);
  }
  state->guarded.asked_size = {spec.frame.width(), spec.frame.height()};
  state->guarded.asked_position = {spec.frame.x0, spec.frame.y0};
  if (parent != nullptr) {
    const std::scoped_lock lock(parent->lock);
    state->guarded.asked_position.x -= parent->guarded.frame.x0;
    state->guarded.asked_position.y -= parent->guarded.frame.y0;
  }
  details::update_geometry(*state);
  state->guarded.told_scale = state->guarded.scale;
  (void)details::screen_of(*state);
  // while the window is hidden, as the Windows adapter requires
  if (!spec.popup) {
    state->fixed.accessibility =
        details::AccessKitBridge::create(window, spec.target, spec.title);
  }
  data.windows.add(state);
  return state;
}

}  // namespace

std::expected<std::unique_ptr<extension::PlatformWindow>, Error>
SdlPlatform::create_platform_window(const extension::WindowSpec& spec) {
  const std::shared_ptr<details::PlatformState> data = data_;
  return data_->main_thread.on_main(
      [data, spec]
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
  return data_->main_thread.on_main([data = data_] {
    const float user = data->ui_scale;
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
      const details::DesktopScale screen = details::desktop_scale_of(id, user);
      extension::DisplayInfo display{
          .frame = details::to_logical(
              gfx::Rect{static_cast<float>(bounds.x),
                        static_cast<float>(bounds.y),
                        static_cast<float>(bounds.x + bounds.w),
                        static_cast<float>(bounds.y + bounds.h)},
              screen),
          .scale = screen.interface_scale(),
          .primary = id == primary};
      // without the system's panels (GNOME's top bar, a task bar)
      SDL_Rect usable{};
      if (SDL_GetDisplayUsableBounds(id, &usable) && usable.w > 0 &&
          usable.h > 0) {
        display.usable = details::to_logical(
            gfx::Rect{static_cast<float>(usable.x),
                      static_cast<float>(usable.y),
                      static_cast<float>(usable.x + usable.w),
                      static_cast<float>(usable.y + usable.h)},
            screen);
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
        data.windows.find(shown.window.windowID);
    if (state == nullptr) {
      continue;
    }
    if (state->guarded.gl != nullptr) {
      // at another size the window draws a new frame itself
      if (shown.type == SDL_EVENT_WINDOW_EXPOSED) {
        details::show_gpu_frame_again(data, *state);
      }
      continue;
    }
    {
      const std::scoped_lock lock(state->lock);
      if (state->guarded.pixels.empty()) {
        continue;
      }
      state->guarded.dirty.assign(1, gfx::IntRect{.x0 = 0,
                                                  .y0 = 0,
                                                  .x1 = state->guarded.width,
                                                  .y1 = state->guarded.height});
    }
    details::show_frame(*state);
  }
}

// Device pixels per logical pixel of \a state's window as it is now, 1 for a
// closed one.
float drawing_scale_of(const details::WindowState& state) {
  return state.guarded.window != nullptr
             ? details::pixel_density_of(state.guarded.window) *
                   details::current_interface_scale(state)
             : 1.0F;
}

// A window the user cannot resize keeps its logical size when its scale
// changes: SDL leaves it its pixels. Of the others the window system decides
// the size (Windows scales a window dragged to another screen). The limits of
// all are given to SDL in the new units.
void follow_scale_changes(details::PlatformState& data,
                          const std::vector<SDL_Event>& events) {
  for (const SDL_Event& event : events) {
    if (event.type != SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
      continue;
    }
    const std::shared_ptr<details::WindowState> state =
        data.windows.find(event.window.windowID);
    if (state == nullptr) {
      continue;
    }
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window == nullptr ||
        drawing_scale_of(*state) == state->guarded.told_scale) {
      continue;
    }
    details::apply_size_limits(*state);
    if ((SDL_GetWindowFlags(state->guarded.window) & SDL_WINDOW_RESIZABLE) ==
        0) {
      details::keep_logical_size(*state);
    }
    // a popup keeps its place in its window
    if (state->fixed.parent.lock() != nullptr) {
      details::place_window(*state);
    }
  }
}

// What translating SDL's events needs to know now.
details::TranslationContext translation_context(details::PlatformState& data) {
  details::TranslationContext context;
  context.when = Clock::get_default().now();
  context.modifiers = details::modifiers_of(SDL_GetModState());
  context.buttons = details::buttons_of(SDL_GetMouseState(nullptr, nullptr));
  context.drop_data = data.drop_data_event;
  // The functions are used while \a data lives (deliver_events()).
  context.scale = [&data](SDL_WindowID id) {
    const std::shared_ptr<details::WindowState> state = data.windows.find(id);
    return state != nullptr ? drawing_scale_of(*state) : 1.0F;
  };
  context.interface_scale = [&data](SDL_WindowID id) {
    const std::shared_ptr<details::WindowState> state = data.windows.find(id);
    return state != nullptr ? details::current_interface_scale(*state) : 1.0F;
  };
  context.frame = [&data](SDL_WindowID id) -> std::optional<gfx::Rect> {
    const std::shared_ptr<details::WindowState> state = data.windows.find(id);
    if (state == nullptr) {
      return std::nullopt;
    }
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window == nullptr) {
      return std::nullopt;
    }
    details::update_geometry(*state);
    return state->guarded.frame;
  };
  // a window whose scale is not the one it was told: its size now
  context.rescaled = [&data](SDL_WindowID id) -> std::optional<gfx::Size> {
    const std::shared_ptr<details::WindowState> state = data.windows.find(id);
    if (state == nullptr) {
      return std::nullopt;
    }
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window == nullptr ||
        drawing_scale_of(*state) == state->guarded.told_scale) {
      return std::nullopt;
    }
    details::update_geometry(*state);
    return state->guarded.native.size;
  };
  return context;
}

// Updates the window's geometry and accessibility for a translated
// message; with the window's lock held.
void track_window_message(details::WindowState& state, const Message& message) {
  if (message.what == msg_window_resized || message.what == msg_window_moved) {
    details::update_geometry(state);
    if (message.what == msg_window_resized) {
      state.guarded.told_scale =
          message.get_float("be:scale", state.guarded.scale);
      state.guarded.asked_size = {
          message.get_float("width", state.guarded.asked_size.w),
          message.get_float("height", state.guarded.asked_size.h)};
    } else if (state.fixed.parent.lock() == nullptr) {
      state.guarded.asked_position =
          message.get_point("where", state.guarded.asked_position);
    }
    if (state.fixed.accessibility != nullptr) {
      const gfx::Rect& frame = state.guarded.native_frame;
      const double density = details::pixel_density_of(state.guarded.window);
      state.fixed.accessibility->set_bounds(
          frame.x0 * density, frame.y0 * density, frame.x1 * density,
          frame.y1 * density);
    }
  }
  if (message.what == msg_window_activated &&
      state.fixed.accessibility != nullptr) {
    state.fixed.accessibility->set_focused(message.get_bool("active", false));
  }
}

// Sends a translated message to the application or its window.
void deliver(details::PlatformState& data,
             details::TranslatedEvent& translated) {
  // events of the platform, for Record & Replay
  ngui::details::PlatformEventMark::set(translated.message);
  if (translated.message.what == msg_mouse_moved &&
      !translated.message.get_bool("be:exited", false)) {
    ngui::details::PlatformEventMark::set_may_drop(translated.message);
  }
  if (translated.window == details::application_event) {
    (void)details::application_messenger().send_message(translated.message);
    return;
  }
  const std::shared_ptr<details::WindowState> state =
      data.windows.find(translated.window);
  if (state == nullptr) {
    return;
  }
  // a window whose scale changes is somewhere else in logical pixels, too
  Message moved(msg_window_moved);
  bool rescaled = false;
  {
    const std::scoped_lock lock(state->lock);
    const float known_scale = state->guarded.told_scale;
    track_window_message(*state, translated.message);
    if (state->guarded.told_scale != known_scale &&
        state->fixed.parent.lock() == nullptr) {
      rescaled = true;
      (void)moved.add_point("where",
                            {state->guarded.frame.x0, state->guarded.frame.y0});
    }
  }
#if LIBNGUI_IS(OS_MACOS)
  // the window in front shows its menus in the menu bar
  if (translated.message.what == msg_window_activated &&
      translated.message.get_bool("active", false)) {
    details::show_menus_of(data, state, true);
  }
#endif
  (void)state->fixed.target.send_message(translated.message);
  if (rescaled) {
    ngui::details::PlatformEventMark::set(moved);
    (void)state->fixed.target.send_message(moved);
  }
}

// Sends msg_screen_changed to the windows whose screen changed.
void send_screen_changes(details::PlatformState& data) {
  for (const std::shared_ptr<details::WindowState>& state :
       data.windows.all()) {
    Message changed(msg_screen_changed);
    {
      const std::scoped_lock lock(state->lock);
      if (state->fixed.parent.lock() != nullptr ||
          !details::screen_of(*state)) {
        continue;
      }
      (void)changed.add_rect("frame", state->main.screen_frame);
      (void)changed.add_float("scale", state->main.screen_scale);
    }
    ngui::details::PlatformEventMark::set(changed);
    (void)state->fixed.target.send_message(changed);
  }
}

// Translates SDL's events and sends them on; then what follows from all
// of them together.
void deliver_events(details::PlatformState& data,
                    const std::vector<SDL_Event>& events) {
  follow_scale_changes(data, events);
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
    (void)details::application_messenger().send_message(activated);
  }
}

// Gives \a state's window the user's scale \a user: it keeps its logical size,
// as far as the screen has room, and hears its scale, size and place.
void rescale_window(details::WindowState& state, float user) {
  SDL_Window* window = nullptr;
  const bool popup = state.fixed.parent.lock() != nullptr;
  {
    const std::scoped_lock lock(state.lock);
    state.main.user_scale = user;
    window = state.guarded.window;
    if (window == nullptr) {
      return;
    }
    if (popup) {
      details::place_window(state);
    } else {
      details::fit_on_screen(state);
    }
    details::apply_size_limits(state);
    details::keep_logical_size(state);
  }
  (void)SDL_SyncWindow(window);
  Message resized(msg_window_resized);
  Message moved(msg_window_moved);
  {
    const std::scoped_lock lock(state.lock);
    details::update_geometry(state);
    details::WindowState::Guarded& guarded = state.guarded;
    guarded.told_scale = guarded.scale;
    guarded.asked_size = guarded.native.size;
    (void)resized.add_float("width", guarded.native.size.w);
    (void)resized.add_float("height", guarded.native.size.h);
    (void)resized.add_float("be:scale", guarded.scale);
    if (!popup) {
      guarded.asked_position = {guarded.frame.x0, guarded.frame.y0};
      (void)moved.add_point("where", guarded.asked_position);
    }
  }
  ngui::details::PlatformEventMark::set(resized);
  (void)state.fixed.target.send_message(resized);
  if (!popup) {
    ngui::details::PlatformEventMark::set(moved);
    (void)state.fixed.target.send_message(moved);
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
  data_->main_thread.wake_event_taken();
  data_->main_thread.run_work();

  // The window system shows a window anew or at another size: the last
  // frame goes into it again, whole (SDL's new window surface is empty;
  // under Wayland the size arrives after the frame was drawn).
  show_frames_again(*data_, events);

  if (!events.empty()) {
    deliver_events(*data_, events);
  }

  data_->main_thread.run_work();
}

void SdlPlatform::wait_for_events() { SDL_WaitEvent(nullptr); }

void SdlPlatform::wake() { data_->main_thread.wake(); }

void SdlPlatform::run_queued_work() {
  // The wake events of this work stay in SDL's queue: the next
  // process_events() takes them, and wait_for_events() returns at once.
  if (data_->main_thread.on_main_thread()) {
    data_->main_thread.run_work();
  }
}

void SdlPlatform::set_cursor(const extension::CursorSpec& cursor) {
  // The cursor is SDL's, on the main thread; the caller does not wait.
  const std::shared_ptr<details::PlatformState> data = data_;
  run_on_main_thread([data, cursor] { data->cursors.apply(cursor); });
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

void SdlPlatform::set_ui_scale(float scale) {
  const std::shared_ptr<details::PlatformState> data = data_;
  run_on_main_thread([data, scale] {
    if (data->ui_scale == scale) {
      return;
    }
    data->ui_scale = scale;
    // SDL counts its windows up, so a window comes before its popups
    for (const std::shared_ptr<details::WindowState>& state :
         data->windows.all()) {
      rescale_window(*state, scale);
    }
    send_screen_changes(*data);
  });
}

void SdlPlatform::set_gpu_rendering(bool gpu) { data_->gpu.set_wanted(gpu); }

bool SdlPlatform::gpu_rendering() const { return data_->gpu.wanted(); }

void SdlPlatform::run_on_main_thread(std::function<void()> work) {
  if (data_->main_thread.on_main_thread()) {
    work();
  } else {
    data_->main_thread.queue(std::move(work));
  }
}

}  // namespace ngui::platform
