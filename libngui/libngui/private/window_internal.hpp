/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the translation units of Window share (window.cpp, window_*.cpp):
// the registry of the windows of the process, the walks over views, the
// presentation of a frame, and the nested types of Window, which window.cpp
// needs complete to destroy a Window and the other units to use them.
// Included by these units only.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/drag_data.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui::details {

// One window of the process as the other threads see it: what they need of
// a window without touching it.
struct WindowRecord {
  Messenger messenger;
  // Window::title(), for window_entries()
  std::string title;
  // its place in the order the windows were made
  std::uint64_t serial = 0;
  // where it is on the screen: a drag from a window of the application must
  // find the window under the mouse
  gfx::Rect frame = {0, 0, 0, 0};
  // on the screen: neither hidden nor minimized nor away with the application
  bool shown = false;
  // larger: activated or shown later
  std::uint64_t front = 0;
  // its feel: the subsets of floating and modal windows read it
  WindowFeel feel = WindowFeel::normal;
  // Its platform window, for send_behind() of another window. Invariant: the
  // window's destructor takes the record out under the registry's lock before
  // it destroys the platform window, so the pointer is valid for whoever
  // holds the lock (ADR-073).
  platform::extension::PlatformWindow* platform_window = nullptr;
};

// A shown window with a modal feel (Window::is_modal()).
struct ModalWindow {
  const Window* window;
  Messenger messenger;
  WindowFeel feel;
  // modal_subset: the windows it blocks
  std::vector<Messenger> subset;
};

// The windows of the process (Haiku's looper list).
//
// Invariant: `lock` guards every other member, the fields of the records
// included; whoever reads or writes one holds it. Nothing waits for another
// thread while it holds the lock (ADR-073): every thread that makes a window
// takes it, the main thread too.
struct WindowRegistry {
  std::mutex lock;
  // one record per window, in the order the windows were made
  std::vector<WindowRecord> windows;
  // the serial the next window gets
  std::uint64_t next_serial = 0;
  // the WindowRecord::front the next window brought to the front gets
  std::uint64_t next_front = 1;
  // the modal windows shown, in the order they were shown: the last one has
  // the input (Window::update_modal(), Window::blocked_by_modal())
  std::vector<ModalWindow> modal;

  // The record of \a window, nullptr if it is no window of the process (or
  // none any more); with the lock held.
  WindowRecord* find(const Messenger& window) {
    const auto found =
        std::ranges::find(windows, window, &WindowRecord::messenger);
    return found != windows.end() ? &*found : nullptr;
  }
};

inline WindowRegistry& window_registry() {
  static WindowRegistry value;
  return value;
}

// A drag of the application over a window (drag_message()): sent to the
// window under the mouse, with the drag_track_* fields of the drag code.
inline constexpr std::uint32_t msg_drag_track = four_char_code("_DTK");

// The deepest visible view at \a point, given in \a view's coordinates.
inline View* view_at(View* view, gfx::Point point) {
  if (!view->bounds().contains(point)) {
    return nullptr;
  }
  for (std::int32_t i = view->count_children() - 1; i >= 0; i--) {
    View* child = view->child_at(i);
    if (child->is_hidden()) {
      continue;
    }
    if (View* found = view_at(child, child->convert_from_parent(point))) {
      return found;
    }
  }
  return view;
}

// Shows the \a dirty areas of \a surface in \a window, in device pixels
// rounded outwards.
inline void present(platform::extension::PlatformWindow& window,
                    gfx::extension::Surface& surface,
                    const std::vector<gfx::Rect>& dirty, float scale) {
  const std::optional<gfx::extension::CpuPixels> pixels = surface.pixels();
  if (!pixels.has_value()) {
    return;
  }
  // a huge content size stays in the range of the device pixels
  const auto device = [](double value) {
    return static_cast<std::int32_t>(std::clamp(
        value, static_cast<double>(std::numeric_limits<std::int32_t>::min()),
        static_cast<double>(std::numeric_limits<std::int32_t>::max())));
  };
  std::vector<gfx::IntRect> areas;
  for (const gfx::Rect& rect : dirty) {
    if (!rect.is_finite()) {
      continue;
    }
    areas.push_back({device(std::floor(static_cast<double>(rect.x0) * scale)),
                     device(std::floor(static_cast<double>(rect.y0) * scale)),
                     device(std::ceil(static_cast<double>(rect.x1) * scale)),
                     device(std::ceil(static_cast<double>(rect.y1) * scale))});
  }
  (void)window.present(*pixels, areas);
}

// The views of a subtree, depth first.
template <typename Visit>
void for_each_view(View* view, Visit visit) {
  visit(view);
  for (std::int32_t i = 0; i < view->count_children(); i++) {
    for_each_view(view->child_at(i), visit);
  }
}

// \a root's list in a popup of \a size, cut to corners of \a radius (a
// menu's, 18.16) if it has them.
inline gfx::DisplayListRef popup_list(const gfx::DisplayListRef& root,
                                      gfx::Size size, float radius) {
  if (radius <= 0) {
    return root;
  }
  gfx::Canvas canvas({0, 0, size.w, size.h});
  canvas.clip_rrect(
      {.rect = {0, 0, size.w, size.h}, .radii = gfx::Radii::uniform(radius)});
  canvas.draw_list(root, {0, 0});
  return canvas.finish();
}

// Tells on stderr why the platform made no window. A constructor and
// open_popup() cannot return the error, and the window goes on without a
// platform window, as it does without a platform: it still records and
// renders, but nobody sees it, and without this line nobody learns why.
inline void report_no_platform_window(std::string_view title,
                                      std::string_view what,
                                      const Error& error) {
  std::fputs(std::format("ngui: window \"{}\": no platform window{}: {}\n",
                         title, what, error.message)
                 .c_str(),
             stderr);
}

}  // namespace ngui::details

namespace ngui {

// A popup of the window (NewGUI): a root view whose frame is on the
// screen, the platform popup it is shown in and what is drawn there. It is
// a handler of the window, so that the popup's events arrive in the
// window's thread.
class Window::PopupSurface : public Handler {
 public:
  explicit PopupSurface(Window* window) : Handler("popup"), window(window) {}

  void message_received(Message* message) override {
    window->popup_event(this, message);
  }

  Window* window;
  std::unique_ptr<View> root;
  std::unique_ptr<platform::extension::PlatformWindow> platform_window;
  gfx::extension::SurfaceRef surface;
  float scale = 1;
  std::vector<gfx::Rect> dirty;
  gfx::DisplayListRef last_frame;
  // NewGUI: a menu's rounded corners (18.16), 0 for square
  float corner_radius = 0;
  // NewGUI: how far a menu's shadow reaches beyond it (18.16); the
  // platform window is that much larger, the root at (left, top) in it
  look::Insets shadow{.left = 0, .top = 0, .right = 0, .bottom = 0};
  // NewGUI: the window system draws the look's material behind the menu
  // (18.20); the look's shadow stays outside it
  bool material = false;

  [[nodiscard]] bool has_shadow() const {
    return shadow != look::Insets{.left = 0, .top = 0, .right = 0, .bottom = 0};
  }

  // The platform window's frame on the screen around the root's \a frame.
  [[nodiscard]] gfx::Rect outer(const gfx::Rect& frame) const {
    return {frame.x0 - shadow.left, frame.y0 - shadow.top,
            frame.x1 + shadow.right, frame.y1 + shadow.bottom};
  }

  // The root's \a frame in the platform window: where the menu takes the
  // mouse.
  [[nodiscard]] gfx::Rect inner(const gfx::Rect& frame) const {
    return {shadow.left, shadow.top, shadow.left + frame.width(),
            shadow.top + frame.height()};
  }

  // Tells the platform window to take the mouse only on the menu, not on
  // its shadow, for the root's \a frame.
  void set_input_shape(const gfx::Rect& frame) const {
    if (platform_window == nullptr || !has_shadow()) {
      return;
    }
    platform::extension::WindowFrameLayout layout;
    layout.input = {inner(frame)};
    platform_window->set_frame_layout(layout);
  }

  // Tells the platform window where the menu's material lies, for the
  // root's \a frame (18.20), dark for a \a dark palette.
  void set_material(const gfx::Rect& frame, bool dark) {
    if (platform_window == nullptr || !material) {
      return;
    }
    platform_window->set_materials({{.rect = inner(frame),
                                     .radius = corner_radius,
                                     .material = look::Material::menu,
                                     .dark = dark}});
  }
};

// A keyboard shortcut (Haiku's BWindow::Shortcut): a key with prepared
// modifiers and either a menu item or a message for a target.
struct Window::Shortcut {
  std::uint32_t key = 0;
  ModifierFlags modifiers;
  widgets::MenuItem* menu_item = nullptr;
  std::unique_ptr<Message> message;
  Handler* target = nullptr;
  // The target's token (Handler::token_), 0 without a target: what the
  // target is looked up by when the key comes. The pointer is only
  // compared, never followed: a handler that is no view may be destroyed
  // while its shortcut stays.
  std::int32_t target_token = 0;

  static ModifierFlags allowed_modifiers() {
    // NewGUI: no Menu key
    return Modifier::command | Modifier::option | Modifier::shift |
           Modifier::control;
  }

  static std::uint32_t prepare_key(std::uint32_t key) {
    // NewGUI: ASCII only (Haiku: BUnicodeChar::ToUpper())
    if (key >= 'a' && key <= 'z') {
      return key - 'a' + 'A';
    }
    return key;
  }

  static ModifierFlags prepare_modifiers(ModifierFlags modifiers) {
    ModifierFlags allowed = modifiers & allowed_modifiers();
    if (modifiers.has(Modifier::no_command)) {
      return allowed.clear(Modifier::command);
    }
    return allowed | Modifier::command;
  }
};

// What a drag started in this window keeps (drag_message()).
struct Window::Drag {
  Message message;
  Messenger reply_to;
  gfx::Point offset{};      // the mouse in the image
  std::int64_t number = 0;  // next_drag_number()
  View* image = nullptr;    // its popup, if it has one
  Messenger over;           // the window the mouse is over
};

// The mouse pressed on the frame NewGUI draws (Haiku's DefaultWindowBehaviour
// and its states).
struct Window::FrameTracking {
  // Which button on which part of the frame starts which action is decided
  // in Window::frame_mouse_down().
  enum class Action : std::uint8_t {
    drag,           // DragState: the window moves
    resize,         // ResizeState: the right bottom corner
    resize_border,  // ResizeBorderState: the borders nearest to the press
    slide_tab,      // SlideTabState: the tab along the top
    button          // DecoratorButtonState: close, zoom or minimize
  };

  Action action = Action::drag;
  look::WindowDecorator::Region region = look::WindowDecorator::Region::none;
  gfx::Point start{};  // the mouse on the screen
  gfx::Rect frame{};   // the content area then
  float tab_offset = 0;

  // the action of the primary button on a part of the frame
  static Action primary_action(const look::WindowDecorator& decorator,
                               look::WindowDecorator::Region region,
                               ModifierFlags modifiers);

  // The name of \a action, for the trace (NGUI_TRACE_FRAME). A switch
  // without a default, so that the compiler reports an action that has no
  // name here (-Wswitch).
  static const char* action_name(Action action) {
    switch (action) {
      case Action::drag:
        return "move";
      case Action::resize:
        return "resize at the corner";
      case Action::resize_border:
        return "resize at a border";
      case Action::slide_tab:
        return "slide the tab";
      case Action::button:
        return "button";
    }
    // a value outside the enumeration, only possible through a cast
    return "unknown";
  }
};

}  // namespace ngui
