/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of SdlPlatform that handles the services of the system: the
// file dialog, the clipboard, the color scheme and the accent color,
// materials and transparent windows, the application's metadata and the
// notifications. The other parts are in sdl_platform.cpp and the other
// sdl_*.cpp files.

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
#include <libngui/platform/sdl3/private/sdl_platform_state.hpp>
#include <libngui/platform/sdl3/private/sdl_window.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_accent.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>
#include <libngui/platform/sdl_platform.hpp>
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

// What a file dialog needs until SDL calls back: the filters (SDL reads
// them until then) and the callback.
struct FileDialogRequest {
  std::vector<std::string> names;
  std::vector<std::string> patterns;
  std::vector<SDL_DialogFileFilter> filters;
  std::function<void(extension::FileDialogResult)> done;

  static void callback(void* userdata, const char* const* files,
                       int /* filter*/) {
    const std::unique_ptr<FileDialogRequest> request(
        static_cast<FileDialogRequest*>(userdata));
    if (files == nullptr) {
      request->done(failure(ErrorCode::io_error, SDL_GetError()));
      return;
    }
    std::vector<std::string> paths;
    // SDL's list of paths ends with a null pointer.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    for (const char* const* file = files; *file != nullptr; file++) {
      paths.emplace_back(*file);
    }
    request->done(std::move(paths));
  }
};

}  // namespace

std::expected<void, Error> SdlPlatform::show_file_dialog(
    const extension::FileDialogSpec& spec,
    std::function<void(extension::FileDialogResult)> done) {
  if (!done) {
    return failure(ErrorCode::invalid_argument, "no callback");
  }
  auto request = std::make_unique<FileDialogRequest>();
  for (const auto& [name, pattern] : spec.filters) {
    request->names.push_back(name);
    request->patterns.push_back(pattern);
  }
  for (std::size_t i = 0; i < request->names.size(); i++) {
    request->filters.push_back(
        {request->names[i].c_str(), request->patterns[i].c_str()});
  }
  request->done = std::move(done);

  std::shared_ptr<details::WindowState> parent;
  if (const auto* window =
          dynamic_cast<const details::SdlWindow*>(spec.parent)) {
    parent = window->state();
  }

  // SDL shows dialogs from the main thread; the caller does not wait. The
  // callback may come on another thread (zenity's under Linux).
  // The portal's comes from the event loop, on the main thread.
  FileDialogRequest* raw = request.release();
  run_on_main_thread([spec, parent, raw] {
    SDL_FileDialogType type = SDL_FILEDIALOG_OPENFILE;
    if (spec.kind == extension::FileDialogSpec::Kind::save) {
      type = SDL_FILEDIALOG_SAVEFILE;
    } else if (spec.kind == extension::FileDialogSpec::Kind::folder) {
      type = SDL_FILEDIALOG_OPENFOLDER;
    }
    const SDL_PropertiesID properties = SDL_CreateProperties();
    if (!raw->filters.empty()) {
      (void)SDL_SetPointerProperty(properties,
                                   SDL_PROP_FILE_DIALOG_FILTERS_POINTER,
                                   raw->filters.data());
      (void)SDL_SetNumberProperty(properties,
                                  SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER,
                                  static_cast<Sint64>(raw->filters.size()));
    }
    if (parent != nullptr) {
      SDL_Window* handle = nullptr;
      {
        const std::scoped_lock lock(parent->lock);
        handle = parent->window;
      }
      if (handle != nullptr) {
        (void)SDL_SetPointerProperty(
            properties, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, handle);
      }
    }
    const auto set_string = [&](const char* name, const std::string& value) {
      if (!value.empty()) {
        (void)SDL_SetStringProperty(properties, name, value.c_str());
      }
    };
    set_string(SDL_PROP_FILE_DIALOG_LOCATION_STRING, spec.location);
    set_string(SDL_PROP_FILE_DIALOG_TITLE_STRING, spec.title);
    set_string(SDL_PROP_FILE_DIALOG_ACCEPT_STRING, spec.accept_label);
    set_string(SDL_PROP_FILE_DIALOG_CANCEL_STRING, spec.cancel_label);
    (void)SDL_SetBooleanProperty(properties, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN,
                                 spec.many);
    SDL_ShowFileDialogWithProperties(type, &FileDialogRequest::callback, raw,
                                     properties);
    SDL_DestroyProperties(properties);
  });
  return {};
}

namespace {

// SDL's names of plain text, besides Haiku's "text/plain".
bool is_text_mime_type(std::string_view mime) {
  return mime.starts_with("text/plain") || mime == "UTF8_STRING" ||
         mime == "TEXT" || mime == "STRING";
}

// What SDL_SetClipboardData() serves: the data, and the MIME types in the
// form SDL wants them.
struct ClipboardOffer {
  extension::ClipboardData data;
  std::vector<std::string> mime_types;

  static const void* serve(void* userdata, const char* mime_type,
                           std::size_t* size) {
    const auto* offer = static_cast<const ClipboardOffer*>(userdata);
    std::string_view wanted = mime_type != nullptr ? mime_type : "";
    if (is_text_mime_type(wanted)) {
      wanted = "text/plain";
    }
    for (const auto& [mime, bytes] : offer->data) {
      if (mime == wanted) {
        *size = bytes.size();
        return bytes.data();
      }
    }
    *size = 0;
    return nullptr;
  }

  static void cleanup(void* userdata) {
    // taken back from SDL, which held it since set_clipboard(); nothing
    // else frees an offer
    const std::unique_ptr<ClipboardOffer> offer(
        static_cast<ClipboardOffer*>(userdata));
  }
};

}  // namespace

extension::SystemColorScheme SdlPlatform::color_scheme() const {
  return data_->on_main([] {
    switch (SDL_GetSystemTheme()) {
      case SDL_SYSTEM_THEME_LIGHT:
        return extension::SystemColorScheme::light;
      case SDL_SYSTEM_THEME_DARK:
        return extension::SystemColorScheme::dark;
      default:
        return extension::SystemColorScheme::unknown;
    }
  });
}

std::optional<gfx::Color> SdlPlatform::accent_color() const {
#if defined(LIBNGUI_WITH_DBUS_NOTIFICATIONS) || defined(_WIN32) || \
    defined(__APPLE__)
  // Made without accent_lock, which a thread asking meanwhile must not wait
  // for: on macOS the making waits for the main thread, which may be the
  // one asking, and on Linux its D-Bus calls may take long. Threads asking
  // at the same time may each make one; the first made is kept.
  const auto ask = [this] {
    {
      const std::scoped_lock lock(data_->accent_lock);
      if (data_->accent_asked) {
        return;
      }
    }
    // a change makes the application take its colors anew
    std::unique_ptr<details::SystemAccent> made =
        details::create_system_accent([] {
          (void)app_messenger().send_message(extension::system_colors_changed);
        });
    {
      const std::scoped_lock lock(data_->accent_lock);
      if (!data_->accent_asked) {
        data_->accent_asked = true;
        data_->accent = std::move(made);
      }
    }
    // one made too late ends here, without the lock
  };
#ifdef __APPLE__
  // AppKit's colors and notifications on the main thread
  data_->on_main(ask);
#else
  ask();
#endif
  const std::scoped_lock lock(data_->accent_lock);
  return data_->accent != nullptr ? data_->accent->color() : std::nullopt;
#else
  return std::nullopt;
#endif
}

bool SdlPlatform::has_materials() const {
#ifdef __APPLE__
  // the driver as create() noted it: callers are on any thread
  return data_->video_driver == "cocoa";
#else
  return false;
#endif
}

bool SdlPlatform::has_transparent_windows() const {
  // the driver as create() noted it: callers are on any thread, and SDL
  // tells its driver on the main thread only
  const std::string_view driver = data_->video_driver;
  if (driver == "wayland" || driver == "windows" || driver == "cocoa") {
    return true;
  }
#ifdef LIBNGUI_WITH_X11_DND
  if (driver == "x11") {
    // on the caller's thread: it opens a display connection of its own
    return details::x11_has_compositor();
  }
#endif
  return false;
}

void SdlPlatform::set_app_metadata(const extension::AppMetadata& metadata) {
  // SDL reads them as it opens a window (and for its audio and the
  // screen saver); safe from any thread
  const auto value_of = [](const std::string& value) {
    return value.empty() ? nullptr : value.c_str();
  };
  (void)SDL_SetAppMetadata(value_of(metadata.name), value_of(metadata.version),
                           value_of(metadata.id));
  const std::scoped_lock lock(data_->notify_lock);
  data_->app_id = metadata.id;
}

std::expected<void, Error> SdlPlatform::show_notification(
    const extension::NotificationSpec& spec) {
#if defined(LIBNGUI_WITH_DBUS_NOTIFICATIONS) || defined(_WIN32) || \
    defined(__APPLE__)
  const std::scoped_lock lock(data_->notify_lock);
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
  // the session bus went away (D-Bus restarted): a new connection
  if (data_->notifications != nullptr &&
      !data_->notifications->is_connected()) {
    data_->notifications.reset();
  }
#endif
  if (data_->notifications == nullptr) {
#ifdef _WIN32
    auto connected = details::WinNotifications::create();
#elif defined(__APPLE__)
    auto connected = details::CocoaNotifications::create();
#else
    auto connected = details::DbusNotifications::create();
#endif
    if (!connected.has_value()) {
      return std::unexpected(connected.error());
    }
    data_->notifications = std::move(*connected);
  }
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
  return data_->notifications->show(spec, data_->app_id);
#else
  data_->notifications->show(spec);
  return {};
#endif
#else
  (void)spec;
  return failure(ErrorCode::not_supported, "no notifications");
#endif
}

std::expected<void, Error> SdlPlatform::set_clipboard(
    const extension::ClipboardData& data) {
  return data_->on_main([&data]() -> std::expected<void, Error> {
    bool done = false;
    if (data.empty()) {
      done = SDL_ClearClipboardData();
    } else if (data.size() == 1 && data.front().first == "text/plain") {
      const std::vector<std::byte>& bytes = data.front().second;
      const std::string text(ngui::details::byte_pointer<char>(bytes.data()),
                             bytes.size());
      done = SDL_SetClipboardText(text.c_str());
    } else {
      auto offer = std::make_unique<ClipboardOffer>();
      offer->data = data;
      for (const auto& entry : data) {
        offer->mime_types.push_back(entry.first);
        if (entry.first == "text/plain") {
          offer->mime_types.emplace_back("text/plain;charset=utf-8");
        }
      }
      std::vector<const char*> mime_types;
      for (const std::string& mime : offer->mime_types) {
        mime_types.push_back(mime.c_str());
      }
      // SDL owns the offer from this call on, also when the call fails:
      // ClipboardOffer::cleanup() is the one place that frees it. SDL calls
      // it when the clipboard gets other data or is cleared and when the
      // video subsystem ends; after a failure at once where it gave the
      // offer up (it could not keep the MIME types), later where it kept
      // it (the window system refused the data). So the offer is not freed
      // here after a failure: that would free it a second time. SDL leaves
      // an offer untaken only without a video subsystem or without MIME
      // types; the platform has the one as long as it lives, and \a data
      // is not empty here. This is SDL_SetClipboardData() as SDL 3.4.20 of
      // the vcpkg baseline implements it (SDL_clipboard.c), not its
      // documented contract: check it again with an SDL update. The test
      // AClipboardOfferSdlCannotKeepIsFreedOnce covers the first failure.
      done = SDL_SetClipboardData(&ClipboardOffer::serve,
                                  &ClipboardOffer::cleanup, offer.release(),
                                  mime_types.data(), mime_types.size());
    }
    if (!done) {
      return failure(ErrorCode::io_error, SDL_GetError());
    }
    return {};
  });
}

std::expected<extension::ClipboardData, Error> SdlPlatform::clipboard() const {
  return data_->on_main([]() -> std::expected<extension::ClipboardData, Error> {
    extension::ClipboardData result;
    if (SDL_HasClipboardText()) {
      char* text = SDL_GetClipboardText();
      if (text != nullptr) {
        const std::string_view view(text);
        const std::span<const std::byte> bytes =
            ngui::details::as_byte_span(view);
        result.emplace_back("text/plain",
                            std::vector<std::byte>(bytes.begin(), bytes.end()));
        SDL_free(text);
      }
    }

    std::size_t count = 0;
    char** mime_types = SDL_GetClipboardMimeTypes(&count);
    const std::span<char* const> types = mime_types != nullptr
                                             ? std::span(mime_types, count)
                                             : std::span<char* const>();
    for (const char* type : types) {
      const std::string_view mime(type);
      if (is_text_mime_type(mime)) {
        continue;
      }
      std::size_t size = 0;
      void* data = SDL_GetClipboardData(type, &size);
      if (data == nullptr) {
        continue;
      }
      const std::span<const std::byte> bytes(
          static_cast<const std::byte*>(data), size);
      result.emplace_back(std::string(mime),
                          std::vector<std::byte>(bytes.begin(), bytes.end()));
      SDL_free(data);
    }
    SDL_free(static_cast<void*>(mime_types));
    return result;
  });
}

}  // namespace ngui::platform
