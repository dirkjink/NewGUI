/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/window.hpp>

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

namespace ngui {

namespace {

// Draw a frame: the window posts it to itself once per batch of changes
// (Haiku's _UPDATE_).
constexpr std::uint32_t msg_update = four_char_code("_UPD");

// Asks a window to activate itself (from a window a modal one blocks).
constexpr std::uint32_t msg_activate_request = four_char_code("_ACQ");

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

WindowRegistry& window_registry() {
  static WindowRegistry value;
  return value;
}

// A drag of the application over a window (drag_message()): sent to the
// window under the mouse, with the drag_track_* fields below.
constexpr std::uint32_t msg_drag_track = four_char_code("_DTK");
// Point: the mouse, on the screen
constexpr std::string_view drag_track_where = "where";
// Message: what is dragged
constexpr std::string_view drag_track_message = "message";
// Point: the mouse in the drag's image, the offset of Message::drop_point()
constexpr std::string_view drag_track_offset = "offset";
// int32: drag_over, drag_dropped or drag_gone; a message without it counts
// as drag_over
constexpr std::string_view drag_track_phase = "phase";
// over the window
constexpr std::int32_t drag_over = 0;
// dropped on it
constexpr std::int32_t drag_dropped = 1;
// gone from it, or ended without a drop
constexpr std::int32_t drag_gone = 2;

// A number for a drag, by which its window tells the drag it runs from one
// that a hook started in its place.
std::int64_t next_drag_number() {
  static std::atomic<std::int64_t> value = 1;
  return value++;
}

// The window of the application in front at \a screen, if any.
Messenger window_at(gfx::Point screen) {
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  Messenger found;
  std::uint64_t front = 0;
  for (const WindowRecord& record : registry.windows) {
    if (record.shown && record.frame.contains(screen) &&
        record.front >= front) {
      found = record.messenger;
      front = record.front;
    }
  }
  return found;
}

// What of \a message goes to other applications: its MIME
// fields, and its "paths" as a text/uri-list.
std::vector<platform::extension::DragItem> drag_items_of(
    const Message& message) {
  std::vector<platform::extension::DragItem> items;
  for (const FieldInfo& field : message.fields(TypeCode::mime)) {
    if (auto data = message.find_data(field.name, TypeCode::mime);
        data.has_value()) {
      items.push_back(
          {field.name, std::vector<std::byte>(data->begin(), data->end())});
    }
  }
  std::string uris;
  for (std::int32_t i = 0; auto path = message.find_string("paths", i); i++) {
    uris += details::file_uri(*path) + "\r\n";
  }
  if (!uris.empty() && !message.has_data("text/uri-list", TypeCode::mime)) {
    const std::span<const std::byte> bytes = std::as_bytes(std::span(uris));
    items.push_back(
        {"text/uri-list", std::vector<std::byte>(bytes.begin(), bytes.end())});
  }
  return items;
}

// Mouse and keyboard input, which a modal window takes from the others.
bool is_input(std::uint32_t what) {
  return what == msg_mouse_down || what == msg_mouse_up ||
         what == msg_mouse_moved || what == msg_mouse_wheel_changed ||
         what == msg_key_down || what == msg_key_up ||
         what == msg_input_method_event;
}

// The deepest visible view at \a point, given in \a view's coordinates.
View* view_at(View* view, gfx::Point point) {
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
void present(platform::extension::PlatformWindow& window,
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

// NewGUI (18.9): the cursor over a frame's \a region that resizes; the
// arrow for a region that is no border or corner.
StandardCursor resize_cursor(look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  switch (region) {
    case Region::left_border:
    case Region::right_border:
      return StandardCursor::resize_east_west;
    case Region::top_border:
    case Region::bottom_border:
      return StandardCursor::resize_north_south;
    case Region::left_top_corner:
    case Region::right_bottom_corner:
      return StandardCursor::resize_north_west_south_east;
    case Region::right_top_corner:
    case Region::left_bottom_corner:
      return StandardCursor::resize_north_east_south_west;
    default:
      return StandardCursor::system_default;
  }
}

// NewGUI (18.9): what a press on a frame's \a region that resizes does in
// the window system; nullopt for a region that is no border or corner.
std::optional<platform::extension::WindowFrameHit> resize_hit(
    look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  using Hit = platform::extension::WindowFrameHit;
  switch (region) {
    case Region::left_border:
      return Hit::resize_left;
    case Region::right_border:
      return Hit::resize_right;
    case Region::top_border:
      return Hit::resize_top;
    case Region::bottom_border:
      return Hit::resize_bottom;
    case Region::left_top_corner:
      return Hit::resize_top_left;
    case Region::right_top_corner:
      return Hit::resize_top_right;
    case Region::left_bottom_corner:
      return Hit::resize_bottom_left;
    case Region::right_bottom_corner:
      return Hit::resize_bottom_right;
    default:
      return std::nullopt;
  }
}

}  // namespace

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

namespace {

// NewGUI (18.16): the farthest a menu's shadow may reach beyond it on a
// side, so that a look cannot make its window huge
constexpr float max_menu_shadow = 64;

// \a root's list in a popup of \a size, cut to corners of \a radius (a
// menu's, 18.16) if it has them.
gfx::DisplayListRef popup_list(const gfx::DisplayListRef& root, gfx::Size size,
                               float radius) {
  if (radius <= 0) {
    return root;
  }
  gfx::Canvas canvas({0, 0, size.w, size.h});
  canvas.clip_rrect(
      {.rect = {0, 0, size.w, size.h}, .radii = gfx::Radii::uniform(radius)});
  canvas.draw_list(root, {0, 0});
  return canvas.finish();
}

// The window whose message this thread dispatches: set only while
// Window::dispatch_message() runs, so nullptr in its message filters and
// between messages. The window of this thread, filters included, is
// details::looper_of_this_thread().
Window*& window_dispatching_now() {
  thread_local Window* value = nullptr;
  return value;
}

}  // namespace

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
    const ModifierFlags allowed =
        ModifierFlags::from_raw(modifiers.raw() & allowed_modifiers().raw());
    if (modifiers.has(Modifier::no_command)) {
      return ModifierFlags::from_raw(allowed.raw() &
                                     ~ModifierFlags(Modifier::command).raw());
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
                               std::uint32_t modifiers);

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

namespace {

// Tells on stderr why the platform made no window. A constructor and
// open_popup() cannot return the error, and the window goes on without a
// platform window, as it does without a platform: it still records and
// renders, but nobody sees it, and without this line nobody learns why.
void report_no_platform_window(std::string_view title, std::string_view what,
                               const Error& error) {
  std::fputs(std::format("ngui: window \"{}\": no platform window{}: {}\n",
                         title, what, error.message)
                 .c_str(),
             stderr);
}

}  // namespace

Window::Window(gfx::Rect frame, std::string_view title, WindowLook look,
               WindowFlags flags)
    : Looper(title),
      title_(title),
      flags_(flags),
      frame_(frame),
      window_look_(look) {
  {
    WindowRegistry& registry = window_registry();
    const std::scoped_lock lock(registry.lock);
    serial_ = registry.next_serial++;
    registry.windows.push_back({.messenger = Messenger(this),
                                .title = title_,
                                .serial = serial_,
                                .frame = frame});
  }
  look_ = look::LookRegistry::default_look();
  palette_ = look::Palette::current();
  root_ = std::make_unique<View>(bounds(), "root", follow_all, ViewFlags());
  root_->set_view_color(look::ColorRole::panel_background);
  root_->attach(this);

  const details::PlatformUse use;
  if (platform::extension::Platform* platform = use.get()) {
    // NewGUI draws the frame where it is asked to and can (the look has
    // a decorator, the window may be transparent)
    if (Application::window_frames() == WindowFrames::look &&
        look != WindowLook::no_border && platform->has_transparent_windows()) {
      const std::shared_ptr<const look::ControlLook> frame_look =
          this->frame_look();
      decorator_ =
          frame_look->create_window_decorator(text::TextSystem::get_default());
      if (decorator_ != nullptr) {
        decorator_look_ = frame_look;
      }
    }
    if (decorator_ != nullptr) {
      decorator_->set_window_look(look);
      decorator_->set_flags(flags);
      decorator_->set_title(title_);
      decorator_->set_content_size({frame.width(), frame.height()});
    }
    platform::extension::WindowSpec spec;
    spec.title = title_;
    spec.frame = platform_frame(frame);
    spec.decorated = look != WindowLook::no_border && decorator_ == nullptr;
    spec.utility = look == WindowLook::floating;
    spec.transparent = decorator_ != nullptr;
    look_frames_ = spec.transparent;
    spec.resizable = !flags.has(WindowFlag::not_resizable);
    spec.target = Messenger(this);
    auto window = platform->create_platform_window(spec);
    if (window.has_value()) {
      platform_window_ = std::move(*window);
      scale_ = platform_window_->scale();
      WindowRegistry& registry = window_registry();
      const std::scoped_lock lock(registry.lock);
      if (WindowRecord* own = registry.find(Messenger(this))) {
        own->platform_window = platform_window_.get();
      }
    } else {
      report_no_platform_window(title_, "", window.error());
    }
    if (decorator_ != nullptr) {
      frame_changed();
    }
  }
  add_dirty(bounds());

  // Haiku's shortcuts of every window (Command+Q is handled directly, its
  // message goes to the application). NewGUI: not the ones of window
  // management (minimize, zoom, hide, front, back).
  if (!flags_.has(WindowFlag::not_closable)) {
    add_shortcut('W', Modifier::command,
                 std::make_unique<Message>(msg_quit_requested));
  }
  add_shortcut('X', Modifier::command, std::make_unique<Message>(msg_cut),
               nullptr);
  add_shortcut('C', Modifier::command, std::make_unique<Message>(msg_copy),
               nullptr);
  add_shortcut('V', Modifier::command, std::make_unique<Message>(msg_paste),
               nullptr);
  add_shortcut('A', Modifier::command,
               std::make_unique<Message>(msg_select_all), nullptr);
}

Window::Window(gfx::Rect frame, std::string_view title, WindowLook look,
               WindowFeel feel, WindowFlags flags)
    : Window(frame, title, look, flags) {
  feel_ = feel;
  apply_feel();
}

Window::~Window() {
  {
    // Invariant: the record goes under the registry's lock, before the
    // platform window is destroyed below. Another window's send_behind()
    // reads WindowRecord::platform_window and calls into it while it holds
    // that lock (ADR-073), so this order must stay.
    const Messenger self(this);
    WindowRegistry& registry = window_registry();
    const std::scoped_lock lock(registry.lock);
    std::erase_if(registry.windows, [&self](const WindowRecord& record) {
      return record.messenger == self;
    });
    std::erase_if(registry.modal, [this](const ModalWindow& modal) {
      return modal.window == this;
    });
  }
  // another window may be in front now
  tell_floating_subsets();
  // done already when the window quit on its thread. A window destroyed
  // without quit(), one that never ran, closes them here, after the
  // destructor of its subclass: menus_ended() is Window's own then, and a
  // menu's done callback that uses the subclass finds it gone.
  close_popups();
  root_->detach();
  root_.reset();
  disposals_.clear();
  surface_.reset();
  platform_window_.reset();
  if (flags_.has(WindowFlag::quit_on_window_close)) {
    (void)app_messenger().send_message(msg_quit_requested);
  }
}

void Window::quit() {
  // The same check as Looper::quit(), which ignores the call from another
  // thread without telling (ADR-138): the popups, the menus and a drag belong
  // to the window's thread as well.
  assert(on_looper_thread() &&
         "Window::quit() from another thread; send msg_quit_requested");
  if (!on_looper_thread()) {
    return;
  }
  Looper::quit();
  close_popups();
}

// Ends the menus, the tooltip and a drag and closes the popups. Before the
// window quits, while it is whole: the menus' done callbacks and
// menus_ended() may use the subclass (NewGUI; Haiku closes the menu windows
// with their own loopers).
void Window::close_popups() {
  // Open menus give their popups back before the popups close; so does
  // the tooltip. Also a menu that a done callback opened meanwhile: its
  // popup must not destroy it while it is open.
  while (menu_tracking_ != nullptr) {
    menu_tracking_->cancel_tracking();
  }
  // NewGUI: retired, not destroyed. The tip's detached_from_window() may
  // show a tip again; in a new popup of the closing window its surface
  // would be closed below with the tip's view in it, which the tip would
  // go on pointing at.
  if (tool_tip_ != nullptr) {
    tool_tip_->retire();
  }
  idle_runner_.reset();
  // a drag from here ends; its image is one of the popups
  end_drag();
  while (!popups_.empty()) {
    (void)close_popup_surface(popups_.back()->root.get());
  }
}

std::expected<void, Error> Window::use_backend(
    std::unique_ptr<gfx::extension::Backend> backend) {
  if (backend == nullptr) {
    return failure(ErrorCode::invalid_argument, "no backend");
  }
  if (frame_count_ > 0) {
    return failure(ErrorCode::invalid_argument, "the window has drawn already");
  }
  surface_.reset();
  backend_ = std::move(backend);
  fonts_of_ = nullptr;
  return {};
}

View* Window::add_child(std::unique_ptr<View> child, View* before) {
  return root_->add_child(std::move(child), before);
}

std::unique_ptr<View> Window::remove_child(View* child) {
  return root_->remove_child(child);
}

std::int32_t Window::count_children() const { return root_->count_children(); }

View* Window::child_at(std::int32_t index) const {
  return root_->child_at(index);
}

View* Window::find_view(std::string_view name) const {
  return root_->find_view(name);
}

View* Window::find_view(gfx::Point where) const {
  return view_at(root_.get(), where);
}

View* Window::current_focus() const { return focus_; }

View* Window::root_view() const { return root_.get(); }

const look::ControlLook& Window::look() const { return *look_; }

void Window::take_look() {
  look_ = own_look_ != nullptr ? own_look_ : look::LookRegistry::default_look();
  // the colors too: one palette for the whole frame
  palette_ = look::Palette::current();
}

// The look whose frame the window gets: the application's choice
// (Application::set_window_frames() with a look), if it is registered, fits
// the backend and has a frame; otherwise the window's own look.
std::shared_ptr<const look::ControlLook> Window::frame_look() const {
  const std::string id = Application::window_frames_look();
  if (id.empty()) {
    return look_;
  }
  const gfx::extension::Caps caps =
      backend_ != nullptr ? backend_->capabilities()
                          : look::LookRegistry::get_default().backend_caps();
  auto found = look::LookRegistry::get_default().find(id, caps);
  if (!found.has_value() || *found == nullptr ||
      (*found)->create_window_decorator(text::TextSystem::get_default()) ==
          nullptr) {
    return look_;
  }
  return *found;
}

const look::Palette& Window::frame_palette() const { return palette_; }

std::expected<void, Error> Window::set_control_look(std::string_view id) {
  std::shared_ptr<const look::ControlLook> look;
  if (!id.empty()) {
    const gfx::extension::Caps caps =
        backend_ != nullptr ? backend_->capabilities()
                            : look::LookRegistry::get_default().backend_caps();
    auto found = look::LookRegistry::get_default().find(id, caps);
    if (!found.has_value()) {
      return std::unexpected(found.error());
    }
    look = std::move(*found);
  }
  if (look == own_look_) {
    return {};
  }
  own_look_ = std::move(look);
  look_changed();
  return {};
}

// Rule L11: the metrics may have changed, so the layout is redone, and every
// view records its DisplayList anew with the new look, popups included.
void Window::look_changed() {
  take_look();
  // NewGUI's frame follows the look, if the new one has a decorator; a
  // frame of the application's chosen look stays (set_window_frames())
  const std::shared_ptr<const look::ControlLook> frame_look =
      this->frame_look();
  if (decorator_ != nullptr && frame_look != decorator_look_) {
    std::unique_ptr<look::WindowDecorator> next =
        frame_look->create_window_decorator(text::TextSystem::get_default());
    if (next != nullptr) {
      next->set_window_look(decorator_->window_look());
      next->set_flags(decorator_->window_flags());
      next->set_title(decorator_->title());
      next->set_focus(decorator_->is_focus());
      next->set_content_size({frame_.width(), frame_.height()});
      // the old frame goes before the look that made it
      decorator_ = std::move(next);
      decorator_look_ = frame_look;
      // the content stays where it is; the window around it changes
      if (platform_window_ != nullptr) {
        const gfx::Rect outer = platform_frame(frame_);
        platform_window_->move_to({outer.x0, outer.y0});
        platform_window_->resize_to({outer.width(), outer.height()});
        set_size_limits(min_size_.w, max_size_.w, min_size_.h, max_size_.h);
      }
      surface_.reset();
      frame_changed();
    }
  }
  root_->invalidate_layout(true);
  for_each_view(root_.get(), [](View* view) { view->invalidate(); });
  // a layout hook may open or close popups (next_popup())
  std::vector<std::int32_t> visited;
  while (const PopupSurface* popup = next_popup(visited)) {
    View* const root = popup->root.get();
    root->invalidate_layout(true);
    // View::layout_invalidated() may have closed this popup
    if (popup_of(root) != nullptr) {
      for_each_view(root, [](View* view) { view->invalidate(); });
    }
  }
}

widgets::Button* Window::default_button() const { return default_button_; }

void Window::set_default_button(widgets::Button* button) {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69).
  // NewGUI: a button of no window or of another one is a programming error,
  // asserted and ignored (ADR-138). The window forgets its default button
  // when that leaves it; a button that never was in it would stay, also
  // once it is destroyed.
  assert((button == nullptr || button->window() == this) &&
         "Window::set_default_button() with a button that is not in this "
         "window");
  if (button != nullptr && button->window() != this) {
    return;
  }
  if (default_button_ == button) {
    return;
  }

  if (default_button_ != nullptr) {
    // tell old button it's no longer the default one
    widgets::Button* old_default = default_button_;
    old_default->make_default(false);
    old_default->invalidate();
  }

  default_button_ = button;

  if (button != nullptr) {
    // notify new default button
    default_button_->make_default(true);
    default_button_->invalidate();
  }
}

// Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69), the
// layout part. NewGUI: there is no app_server, so set_size_limits() keeps the
// limits itself, passes them to the platform window and resizes into them;
// layout runs before a frame instead of on B_LAYOUT_WINDOW.

layout::Layout* Window::set_layout(std::unique_ptr<layout::Layout> layout) {
  return root_->set_layout(std::move(layout));
}

layout::Layout* Window::get_layout() const { return root_->get_layout(); }

layout::LayoutItem* Window::add_child(
    std::unique_ptr<layout::LayoutItem> child) {
  return root_->add_child(std::move(child));
}

void Window::invalidate_layout(bool descendants) {
  root_->invalidate_layout(descendants);
}

void Window::layout(bool force) {
  update_size_limits();

  // Do the actual layout
  root_->layout(force);
}

void Window::resize_to_preferred() {
  layout(false);

  float width = root_->preferred_size().w;
  width = std::min(width, root_->max_size().w);
  width = std::max(width, root_->min_size().w);

  float height = root_->preferred_size().h;
  height = std::min(height, root_->max_size().h);
  height = std::max(height, root_->min_size().h);

  if (get_layout() != nullptr && get_layout()->has_height_for_width()) {
    get_layout()->get_height_for_width(width, nullptr, nullptr, &height);
  }

  resize_to(width, height);
}

void Window::set_size_limits(float min_width, float max_width, float min_height,
                             float max_height) {
  // NewGUI: a limit that is NaN keeps its value (ADR-138); every comparison
  // below would let it through
  min_width = std::isnan(min_width) ? min_size_.w : min_width;
  max_width = std::isnan(max_width) ? max_size_.w : max_width;
  min_height = std::isnan(min_height) ? min_size_.h : min_height;
  max_height = std::isnan(max_height) ? max_size_.h : max_height;
  if (min_width > max_width || min_height > max_height) {
    return;
  }

  // what the app_server does: no size below 0, the maximum at least the
  // minimum
  min_width = std::max(min_width, 0.0F);
  min_height = std::max(min_height, 0.0F);
  max_width = std::max(max_width, min_width);
  max_height = std::max(max_height, min_height);
  min_size_ = {min_width, min_height};
  max_size_ = {max_width, max_height};
  if (platform_window_ != nullptr) {
    // with NewGUI's frame, the limits of the whole window
    const gfx::Rect outer = platform_frame(frame_);
    const float extra_width = outer.width() - frame_.width();
    const float extra_height = outer.height() - frame_.height();
    platform_window_->set_size_limits(
        {min_size_.w + extra_width, min_size_.h + extra_height},
        {max_size_.w + extra_width, max_size_.h + extra_height});
  }

  // what the app_server does: the window is resized into the limits
  const float width = std::clamp(frame_.width(), min_width, max_width);
  const float height = std::clamp(frame_.height(), min_height, max_height);
  if (width != frame_.width() || height != frame_.height()) {
    resize_to(width, height);
  }
}

SizeLimits Window::size_limits() const {
  return {.min_width = min_size_.w,
          .max_width = max_size_.w,
          .min_height = min_size_.h,
          .max_height = max_size_.h};
}

void Window::update_size_limits() {
  if (flags_.has(WindowFlag::auto_update_size_limits)) {
    // Get min/max constraints of the top view and enforce window
    // size limits respectively.
    const gfx::Size min_size = root_->min_size();
    const gfx::Size max_size = root_->max_size();
    set_size_limits(min_size.w, max_size.w, min_size.h, max_size.h);
  }
}

void Window::layout_invalidated() {
  // Haiku posts B_LAYOUT_WINDOW; NewGUI lays out before the next frame.
  main_update_wanted_ = true;
  schedule_update();
}

void Window::show() {
  if (hide_level_ == 0) {
    return;
  }
  if (--hide_level_ == 0) {
    // a floating_app window of an inactive application waits, a
    // floating_subset one also for a window of its subset in front
    hidden_by_feel_ =
        (feel_ == WindowFeel::floating_app && !details::app_is_active()) ||
        (feel_ == WindowFeel::floating_subset &&
         (!details::app_is_active() || !front_in_subset()));
    if (platform_window_ != nullptr && !hidden_by_feel_) {
      platform_window_->show();
    }
    add_dirty(bounds());
    update_modal();
    publish_place(true);
    tell_floating_subsets();
  }
}

void Window::hide() {
  if (hide_level_++ == 0) {
    if (tool_tip_ != nullptr) {
      tool_tip_->close();
    }
    if (platform_window_ != nullptr && !hidden_by_feel_) {
      platform_window_->hide();
    }
    hidden_by_feel_ = false;
    update_modal();
    publish_place(false);
    tell_floating_subsets();
  }
}

bool Window::is_hidden() const { return hide_level_ > 0; }

gfx::Rect Window::frame() const { return frame_; }

gfx::Rect Window::bounds() const {
  return {0, 0, frame_.width(), frame_.height()};
}

void Window::move_to(gfx::Point where) {
  // NewGUI: a coordinate that is no finite number keeps its value (ADR-138)
  if (!std::isfinite(where.x)) {
    where.x = frame_.x0;
  }
  if (!std::isfinite(where.y)) {
    where.y = frame_.y0;
  }
  if (platform_window_ != nullptr) {
    const gfx::Point offset = content_offset();
    platform_window_->move_to({where.x - offset.x, where.y - offset.y});
  }
  const gfx::Point old = {frame_.x0, frame_.y0};
  frame_ = {where.x, where.y, where.x + frame_.width(),
            where.y + frame_.height()};
  publish_place(false);
  if (old.x != where.x || old.y != where.y) {
    frame_moved(where);
  }
}

void Window::resize_to(float width, float height) {
  // what the app_server does: the size stays within the limits. NewGUI: a
  // size that is NaN keeps its value (ADR-138); the limits would let it
  // through, and the root view would never have a size again
  width = std::clamp(std::isnan(width) ? frame_.width() : width, min_size_.w,
                     max_size_.w);
  height = std::clamp(std::isnan(height) ? frame_.height() : height,
                      min_size_.h, max_size_.h);
  if (decorator_ != nullptr) {
    const gfx::Point before = content_offset();
    decorator_->set_content_size({width, height});
    // a narrow window's tab may change where the content lies
    const gfx::Point after = content_offset();
    if (platform_window_ != nullptr &&
        (before.x != after.x || before.y != after.y)) {
      platform_window_->move_to({frame_.x0 - after.x, frame_.y0 - after.y});
    }
  }
  if (platform_window_ != nullptr) {
    const gfx::Rect outer = platform_frame({0, 0, width, height});
    platform_window_->resize_to({outer.width(), outer.height()});
  }
  resized(width, height, scale_);
  // the frame of the new size
  frame_changed();
}

void Window::move_by(float dx, float dy) {
  if (dx != 0 || dy != 0) {
    move_to({frame_.x0 + dx, frame_.y0 + dy});
  }
}

void Window::resize_by(float dw, float dh) {
  if (dw != 0 || dh != 0) {
    resize_to(frame_.width() + dw, frame_.height() + dh);
  }
}

void Window::center_in(const gfx::Rect& rect) {
  // Haiku's BLayoutUtils::AlignInFrame() with both centered, on whole
  // pixels
  const float x = std::round(rect.x0 + ((rect.width() - frame_.width()) / 2));
  const float y = std::round(rect.y0 + ((rect.height() - frame_.height()) / 2));
  move_to({x, y});
}

void Window::center_on_screen() {
  if (const std::optional<gfx::Rect> area = screen_area()) {
    center_in(*area);
  }
}

void Window::move_on_screen(MoveOnScreenFlags flags) {
  const std::optional<gfx::Rect> area = screen_area();
  if (!area) {
    return;
  }
  const gfx::Rect screen = *area;
  gfx::Rect frame = decorator_frame();
  // the frame around the content
  const float left = frame_.x0 - frame.x0;
  const float top = frame_.y0 - frame.y0;
  const float right = frame.x1 - frame_.x1;
  const float bottom = frame.y1 - frame_.y1;

  if (!flags.has(MoveOnScreenFlag::do_not_resize_to_fit)) {
    // fits onto the screen
    if (frame.width() > screen.width()) {
      frame.x1 = frame.x0 + screen.width();
    }
    if (frame.height() > screen.height()) {
      frame.y1 = frame.y0 + screen.height();
    }
    resize_to(frame.width() - left - right, frame.height() - top - bottom);
  }

  const bool contained = screen.x0 <= frame.x0 && screen.y0 <= frame.y0 &&
                         frame.x1 <= screen.x1 && frame.y1 <= screen.y1;
  const bool intersects = frame.x0 < screen.x1 && screen.x0 < frame.x1 &&
                          frame.y0 < screen.y1 && screen.y0 < frame.y1;
  if ((!flags.has(MoveOnScreenFlag::move_if_partially_offscreen) &&
       !contained) ||
      !intersects) {
    // off and away
    center_on_screen();
    return;
  }

  // so that the left top corner and most of the window are visible (Haiku
  // limits at 0, NewGUI at the screen's edge)
  float x = frame.x0;
  if (x < screen.x0) {
    x = screen.x0;
  } else if (frame.x1 > screen.x1) {
    x = std::max(screen.x0, screen.x1 - frame.width());
  }
  float y = frame.y0;
  if (y < screen.y0) {
    y = screen.y0;
  } else if (frame.y1 > screen.y1) {
    y = std::max(screen.y0, screen.y1 - frame.height());
  }
  if (x != frame.x0 || y != frame.y0) {
    move_to({x + left, y + top});
  }
}

gfx::Rect Window::decorator_frame() const {
  if (decorator_ != nullptr) {
    return platform_frame(frame_);
  }
  if (platform_window_ != nullptr) {
    if (const std::optional<gfx::Rect> outer =
            platform_window_->outer_frame()) {
      return *outer;
    }
  }
  // Haiku's values without decorator settings: a border, no tab
  float border = 5.0F;
  if (window_look_ == WindowLook::no_border) {
    border = 0.0F;
  } else if (window_look_ == WindowLook::bordered) {
    border = 1.0F;
  }
  return {frame_.x0 - border, frame_.y0 - border, frame_.x1 + border,
          frame_.y1 + border};
}

bool Window::is_offscreen_window() { return false; }

bool Window::needs_update() const {
  return update_pending_ || update_deferred_;
}

void Window::begin_view_transaction() { in_view_transaction_ = true; }

void Window::end_view_transaction() {
  if (!std::exchange(in_view_transaction_, false)) {
    return;
  }
  if (!updates_disabled_ && std::exchange(update_deferred_, false)) {
    schedule_update();
  }
}

bool Window::in_view_transaction() const { return in_view_transaction_; }

void Window::flush() const {}

void Window::sync() const {}

std::expected<void, Error> Window::set_decorator_settings(
    const Message& settings) {
  if (decorator_ == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the window system draws the frame");
  }
  if (const std::expected<float, Error> location =
          settings.find_float("tab location")) {
    if (decorator_->set_tab_location(*location)) {
      frame_changed();
    }
  }
  return {};
}

std::expected<void, Error> Window::get_decorator_settings(
    Message* settings) const {
  if (decorator_ == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the window system draws the frame");
  }
  if (settings == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message");
  }
  // the tab on the desktop, as Haiku's decorators give it
  const gfx::Rect tab = decorator_->title_bar_rect();
  (void)settings->add_rect(
      "tab frame", {frame_.x0 + tab.x0, frame_.y0 + tab.y0, frame_.x0 + tab.x1,
                    frame_.y0 + tab.y1});
  // the frame's left side, which is the border's width in Haiku's frames
  (void)settings->add_float("border width", -decorator_->bounds().x0);
  (void)settings->add_float("tab location", decorator_->tab_offset());
  return {};
}

std::expected<void, Error> Window::set_window_alignment(
    WindowAlignment mode, std::int32_t h, std::int32_t h_offset,
    std::int32_t width, std::int32_t width_offset, std::int32_t v,
    std::int32_t v_offset, std::int32_t height, std::int32_t height_offset) {
  // each step 0 (none) or more, each offset from 0 to below its step
  const auto valid = [](std::int32_t step, std::int32_t offset) {
    return step >= 0 && offset >= 0 &&
           (step == 0 ? offset == 0 : offset < step);
  };
  if (!valid(h, h_offset) || !valid(width, width_offset) ||
      !valid(v, v_offset) || !valid(height, height_offset)) {
    return failure(ErrorCode::invalid_argument,
                   "an alignment step or offset is out of range");
  }
  alignment_ = {.mode = mode,
                .h = h,
                .h_offset = h_offset,
                .width = width,
                .width_offset = width_offset,
                .v = v,
                .v_offset = v_offset,
                .height = height,
                .height_offset = height_offset};
  return {};
}

WindowAlignmentInfo Window::get_window_alignment() const { return alignment_; }

std::optional<gfx::Rect> Window::screen_area() const {
  // the screen with the window's middle, else the first; without the
  // system's panels
  const details::PlatformUse use;
  platform::extension::Platform* platform = use.get();
  if (platform == nullptr) {
    return std::nullopt;
  }
  const std::vector<platform::extension::DisplayInfo> displays =
      platform->displays();
  if (displays.empty()) {
    return std::nullopt;
  }
  const gfx::Point center = {(frame_.x0 + frame_.x1) / 2,
                             (frame_.y0 + frame_.y1) / 2};
  const platform::extension::DisplayInfo* screen = &displays.front();
  for (const platform::extension::DisplayInfo& display : displays) {
    if (display.frame.contains(center)) {
      screen = &display;
    }
  }
  return screen->usable.width() > 0 && screen->usable.height() > 0
             ? screen->usable
             : screen->frame;
}

gfx::Point Window::convert_to_screen(gfx::Point point) const {
  return {point.x + frame_.x0, point.y + frame_.y0};
}

gfx::Rect Window::convert_to_screen(const gfx::Rect& rect) const {
  return {rect.x0 + frame_.x0, rect.y0 + frame_.y0, rect.x1 + frame_.x0,
          rect.y1 + frame_.y0};
}

gfx::Point Window::convert_from_screen(gfx::Point point) const {
  return {point.x - frame_.x0, point.y - frame_.y0};
}

gfx::Rect Window::convert_from_screen(const gfx::Rect& rect) const {
  return {rect.x0 - frame_.x0, rect.y0 - frame_.y0, rect.x1 - frame_.x0,
          rect.y1 - frame_.y0};
}

void Window::zoom() {
  // Haiku's BWindow::Zoom(): the smallest of the zoom limits, the size
  // limits and the screen
  float max_zoom_width = std::min(max_zoom_.w, max_size_.w);
  float max_zoom_height = std::min(max_zoom_.h, max_size_.h);

  // NewGUI: the part free of the system's panels, as Haiku removes the
  // area taken up by Deskbar
  const std::optional<gfx::Rect> screen_area = this->screen_area();
  if (!screen_area.has_value()) {
    return;
  }
  const gfx::Rect screen_frame = *screen_area;
  max_zoom_width = std::min(max_zoom_width, screen_frame.width());
  max_zoom_height = std::min(max_zoom_height, screen_frame.height());

  gfx::Rect zoom_area = screen_frame;

  // remove the area taken up by the tab and border (NewGUI: the frame
  // around the content, whatever its look draws)
  if (decorator_ != nullptr) {
    const gfx::Rect bounds = decorator_->bounds();
    zoom_area.x0 -= bounds.x0;
    zoom_area.y0 -= bounds.y0;
    zoom_area.x1 -= bounds.x1 - frame_.width();
    zoom_area.y1 -= bounds.y1 - frame_.height();
  }
  // NewGUI: a screen smaller than the frame leaves the content empty, not
  // negative
  zoom_area.x1 = std::max(zoom_area.x1, zoom_area.x0);
  zoom_area.y1 = std::max(zoom_area.y1, zoom_area.y0);

  // inset towards center (NewGUI: to the limit exactly, so that a second
  // zoom() finds the size it gave and puts the window back)
  if (zoom_area.height() > max_zoom_height) {
    zoom_area.y0 += std::floor((zoom_area.height() - max_zoom_height) / 2);
    zoom_area.y1 = zoom_area.y0 + max_zoom_height;
  }
  if (zoom_area.width() > max_zoom_width) {
    zoom_area.x0 += std::floor((zoom_area.width() - max_zoom_width) / 2);
    zoom_area.x1 = zoom_area.x0 + max_zoom_width;
  }

  // at the zoomed size already: back to the frame before
  if (previous_frame_.has_value() && frame_.width() == zoom_area.width() &&
      frame_.height() == zoom_area.height()) {
    const gfx::Rect previous = *previous_frame_;
    zoom({previous.x0, previous.y0}, previous.width(), previous.height());
    return;
  }

  // the frame to go back to on the next zoom()
  previous_frame_ = frame_;
  zoom({zoom_area.x0, zoom_area.y0}, zoom_area.width(), zoom_area.height());
}

void Window::zoom(gfx::Point origin, float width, float height) {
  move_to(origin);
  resize_to(width, height);
}

void Window::set_zoom_limits(float max_width, float max_height) {
  max_zoom_ = {max_width, max_height};
}

const std::string& Window::title() const { return title_; }

void Window::set_title(std::string_view title) {
  title_ = title;
  {
    const Messenger self(this);
    WindowRegistry& registry = window_registry();
    const std::scoped_lock lock(registry.lock);
    if (WindowRecord* own = registry.find(self)) {
      own->title = title_;
    }
  }
  // the window's own copy from here on: \a title may be a view into the
  // old title, which the assignment above changed
  // (WindowMiscTest.ATitleMayBePartOfTheOldOne)
  if (platform_window_ != nullptr) {
    platform_window_->set_title(title_);
  }
  if (decorator_ != nullptr) {
    decorator_->set_title(title_);
    frame_changed();
  }
}

WindowFlags Window::flags() const { return flags_; }

bool Window::is_active() const { return active_; }

void Window::activate(bool active) {
  // Haiku's app_server brings a minimized window back first
  if (active && minimized_) {
    minimize(false);
  }
  if (active && platform_window_ != nullptr) {
    platform_window_->activate();
  }
}

void Window::set_look(WindowLook look) {
  if (look == window_look_) {
    return;
  }
  window_look_ = look;
  if (!look_frames_) {
    // the window system's frame
    if (platform_window_ != nullptr) {
      platform_window_->set_decorated(look != WindowLook::no_border);
    }
    return;
  }
  // NewGUI's frame, made, changed or taken away (the window is
  // transparent, so it can go without)
  if (look == WindowLook::no_border) {
    decorator_.reset();
    decorator_look_.reset();
    // its drag and its cursor go with it (finding 30 of the defect
    // analysis of 2026-12-06): the views' cursor at once.
    // Invariant: a hook of the window or its views may get here while
    // frame_tracking_moved() or resize_by_borders() hold a reference to
    // *frame_tracking_ and use decorator_; neither reads them after a call
    // that runs hooks (move_to(), resize_to()).
    frame_tracking_.reset();
    if (frame_cursor_.has_value()) {
      frame_cursor_.reset();
      update_cursor(cursor_view_);
    }
  } else {
    if (decorator_ == nullptr) {
      const std::shared_ptr<const look::ControlLook> frame_look =
          this->frame_look();
      decorator_ =
          frame_look->create_window_decorator(text::TextSystem::get_default());
      if (decorator_ == nullptr) {
        return;
      }
      decorator_look_ = frame_look;
      decorator_->set_flags(flags_);
      decorator_->set_title(title_);
      decorator_->set_focus(active_);
      decorator_->set_content_size({frame_.width(), frame_.height()});
    }
    decorator_->set_window_look(look);
  }
  // the content stays where it is; the window around it changes
  if (platform_window_ != nullptr) {
    const gfx::Rect outer = platform_frame(frame_);
    platform_window_->move_to({outer.x0, outer.y0});
    platform_window_->resize_to({outer.width(), outer.height()});
    set_size_limits(min_size_.w, max_size_.w, min_size_.h, max_size_.h);
    if (decorator_ == nullptr) {
      platform_window_->set_frame_layout({});
    }
  }
  surface_.reset();
  main_update_wanted_ = true;
  frame_changed();
  schedule_update();
}

WindowLook Window::window_look() const { return window_look_; }

void Window::set_type(WindowType type) {
  switch (type) {
    case WindowType::titled:
      set_look(WindowLook::titled);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::document:
      set_look(WindowLook::document);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::modal:
      set_look(WindowLook::modal);
      set_feel(WindowFeel::modal_app);
      break;
    case WindowType::bordered:
      set_look(WindowLook::bordered);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::untyped:
      break;
  }
}

WindowType Window::type() const {
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::titled) {
    return WindowType::titled;
  }
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::document) {
    return WindowType::document;
  }
  if (feel_ == WindowFeel::modal_app && window_look_ == WindowLook::modal) {
    return WindowType::modal;
  }
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::bordered) {
    return WindowType::bordered;
  }
  return WindowType::untyped;
}

void Window::set_feel(WindowFeel feel) {
  feel_ = feel;
  update_modal();
  apply_feel();
}

void Window::apply_feel() {
  // floating and modal_all windows lie above the others; floating_app and
  // floating_subset windows hide while they are away, as show() says
  // (Haiku's app_server), is_hidden() unchanged
  const bool on_top =
      feel_ == WindowFeel::floating_app || feel_ == WindowFeel::floating_all ||
      feel_ == WindowFeel::floating_subset || feel_ == WindowFeel::modal_all;
  if (on_top != on_top_ && platform_window_ != nullptr) {
    platform_window_->set_always_on_top(on_top);
  }
  on_top_ = on_top;
  publish_place(false);
  const bool away =
      (feel_ == WindowFeel::floating_app && !details::app_is_active()) ||
      (feel_ == WindowFeel::floating_subset &&
       (!details::app_is_active() || !front_in_subset()));
  if (is_hidden() || away == hidden_by_feel_) {
    return;
  }
  hidden_by_feel_ = away;
  if (platform_window_ != nullptr) {
    if (away) {
      platform_window_->hide();
    } else {
      platform_window_->show();
    }
  }
  publish_place(!away);
}

WindowFeel Window::feel() const { return feel_; }

bool Window::is_front() const {
  const Messenger self(this);
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  const WindowRecord* own = registry.find(self);
  if (own == nullptr || !own->shown) {
    return false;
  }
  return std::ranges::none_of(
      registry.windows, [own](const WindowRecord& record) {
        return record.shown && record.front > own->front;
      });
}

std::expected<void, Error> Window::send_behind(const Messenger& window) {
  const Messenger self(this);
  WindowRegistry& registry = window_registry();
  std::unique_lock lock(registry.lock);
  WindowRecord* const own = registry.find(self);
  if (own == nullptr) {
    return failure(ErrorCode::invalid_argument, "the window is not registered");
  }
  WindowRecord* const behind =
      window.is_valid() ? registry.find(window) : nullptr;
  // NewGUI: a messenger that is no window is not_found, as for snapshot()
  // and record() (ADR-138); itself is a wrong argument
  if (window.is_valid() && behind == nullptr) {
    return failure(ErrorCode::not_found, "no window of the application");
  }
  if (behind == own) {
    return failure(ErrorCode::invalid_argument, "the window itself");
  }
  // Invariant: called with the registry's lock held. The other window's
  // destructor takes its record out under this lock before it destroys its
  // platform window, so `behind->platform_window` lives during the call. The
  // platform must not wait for another thread in it: it copies its state
  // and works on the main thread afterwards (ADR-073); the main thread takes
  // this lock when it makes a window.
  if (platform_window_ != nullptr) {
    const std::expected<void, Error> sent = platform_window_->send_behind(
        behind != nullptr ? behind->platform_window : nullptr);
    if (!sent.has_value()) {
      return sent;
    }
  }
  // the order of the application's windows: right behind, or behind all
  if (behind == nullptr) {
    std::uint64_t lowest = own->front;
    for (const WindowRecord& each : registry.windows) {
      lowest = std::min(lowest, each.front);
    }
    for (WindowRecord& each : registry.windows) {
      if (&each != own) {
        each.front++;
      }
    }
    own->front = lowest;
    registry.next_front++;
    lock.unlock();
    tell_floating_subsets();
    return {};
  }
  const std::uint64_t target = behind->front;
  for (WindowRecord& each : registry.windows) {
    if (&each != own && each.front >= target) {
      each.front++;
    }
  }
  own->front = target;
  registry.next_front++;
  lock.unlock();
  tell_floating_subsets();
  return {};
}

void Window::minimize(bool minimize) {
  // as Haiku's
  if (is_modal() || is_floating() || is_hidden() || minimized_ == minimize) {
    return;
  }
  minimized_ = minimize;
  if (platform_window_ != nullptr) {
    platform_window_->minimize(minimize);
  }
  // brought back, it comes to the front
  publish_place(!minimize);
  tell_floating_subsets();
}

bool Window::is_minimized() const { return minimized_; }

void Window::screen_changed(gfx::Rect /*unused*/, float /*unused*/) {}

bool Window::is_modal() const {
  return feel_ == WindowFeel::modal_app || feel_ == WindowFeel::modal_subset ||
         feel_ == WindowFeel::modal_all;
}

std::expected<void, Error> Window::add_to_subset(const Messenger& window) {
  // as Haiku's: a subset feel takes windows of the normal feel
  if (feel_ != WindowFeel::modal_subset &&
      feel_ != WindowFeel::floating_subset) {
    return failure(ErrorCode::invalid_argument,
                   "the window has no subset feel");
  }
  {
    WindowRegistry& registry = window_registry();
    const std::scoped_lock lock(registry.lock);
    const WindowRecord* const found = registry.find(window);
    if (found == nullptr) {
      return failure(ErrorCode::not_found, "no window of the application");
    }
    if (window == Messenger(this)) {
      return failure(ErrorCode::invalid_argument, "the window itself");
    }
    if (found->feel != WindowFeel::normal) {
      return failure(ErrorCode::invalid_argument,
                     "the window has not the normal feel");
    }
  }
  if (std::ranges::find(subset_, window) == subset_.end()) {
    subset_.push_back(window);
  }
  update_modal();
  apply_feel();
  return {};
}

std::expected<void, Error> Window::remove_from_subset(const Messenger& window) {
  if (std::erase(subset_, window) == 0) {
    return failure(ErrorCode::not_found, "the window is not in the subset");
  }
  update_modal();
  apply_feel();
  return {};
}

bool Window::front_in_subset() const {
  // the application's front window of the normal feel is in the subset
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  std::uint64_t front = 0;
  Messenger front_window;
  for (const WindowRecord& record : registry.windows) {
    if (record.shown && record.feel == WindowFeel::normal &&
        record.front >= front) {
      front = record.front;
      front_window = record.messenger;
    }
  }
  return front_window.is_valid() &&
         std::ranges::find(subset_, front_window) != subset_.end();
}

void Window::tell_floating_subsets() const {
  // the front window may have changed: the floating_subset windows look
  if (feel_ != WindowFeel::normal) {
    return;
  }
  std::vector<Messenger> floating;
  {
    WindowRegistry& registry = window_registry();
    const std::scoped_lock lock(registry.lock);
    for (const WindowRecord& record : registry.windows) {
      if (record.feel == WindowFeel::floating_subset) {
        floating.push_back(record.messenger);
      }
    }
  }
  for (const Messenger& window : floating) {
    (void)window.send_message(details::app_active_changed);
  }
}

bool Window::is_floating() const {
  return feel_ == WindowFeel::floating_app ||
         feel_ == WindowFeel::floating_all ||
         feel_ == WindowFeel::floating_subset;
}

View* Window::last_mouse_moved_view() const { return mouse_view_; }

void Window::update_modal() {
  // registered while shown with a modal feel
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  std::erase_if(registry.modal, [this](const ModalWindow& modal) {
    return modal.window == this;
  });
  if (is_modal() && !is_hidden()) {
    registry.modal.push_back({this, Messenger(this), feel_, subset_});
  }
}

bool Window::blocked_by_modal(Messenger* modal) const {
  // The modal window shown last takes the input; the others, earlier
  // modal ones too, are blocked. A modal_subset window only those of its
  // subset.
  const Messenger self(this);
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  for (auto& modal_window : std::ranges::reverse_view(registry.modal)) {
    if (modal_window.window == this) {
      return false;
    }
    if (modal_window.feel == WindowFeel::modal_subset &&
        std::ranges::find(modal_window.subset, self) ==
            modal_window.subset.end()) {
      continue;
    }
    if (modal != nullptr) {
      *modal = modal_window.messenger;
    }
    return true;
  }
  return false;
}

gfx::DisplayListRef Window::display_list() const { return last_frame_; }

std::uint64_t Window::frame_count() const { return frame_count_; }

void Window::update_if_needed() {
  if (update_pending_) {
    update();
  }
}

void Window::disable_updates() { updates_disabled_ = true; }

void Window::enable_updates() {
  if (!updates_disabled_) {
    return;
  }
  updates_disabled_ = false;
  if (!in_view_transaction_ && std::exchange(update_deferred_, false)) {
    schedule_update();
  }
}

void Window::set_pulse_rate(Clock::Time rate) {
  // Haiku's: a negative rate is refused; NewGUI: a programming error,
  // asserted (API consistency analysis 2026-12-16T15-02-14, finding 61)
  assert(rate >= Clock::Time::zero() && "Window::set_pulse_rate(): negative");
  if (rate < Clock::Time::zero()) {
    return;
  }
  pulse_rate_ = rate;
  if (rate == Clock::Time::zero()) {
    pulse_runner_.reset();
    return;
  }
  if (pulse_runner_ != nullptr) {
    (void)pulse_runner_->set_interval(rate);
    return;
  }
  if (pulse(nullptr)) {
    pulse_runner_ = std::make_unique<MessageRunner>(Messenger(this),
                                                    Message(msg_pulse), rate);
  }
}

Clock::Time Window::pulse_rate() const { return pulse_rate_; }

void Window::need_pulse() {
  // a view with ViewFlag::pulse_needed came (Haiku's BView::_Attach())
  if (pulse_runner_ == nullptr && pulse_rate_ > Clock::Time::zero()) {
    pulse_runner_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(msg_pulse), pulse_rate_);
  }
}

bool Window::pulse(View* view) {
  // Haiku's BView::_Pulse() for \a view and its children, or with nullptr
  // only whether a view needs it; true if one has ViewFlag::pulse_needed.
  std::vector<View*> pulsing = views_below(view);
  std::erase_if(pulsing, [](const View* node) {
    return !node->flags().has(ViewFlag::pulse_needed);
  });
  const bool needed = !pulsing.empty();
  if (view == nullptr) {
    return needed;
  }
  // NewGUI: a pulse() may take views out of the window and destroy them,
  // the pulsing one too (a display that ran out): each one still in the
  // window when its turn comes pulses
  // (WindowPlacementTest.AViewMayEndItselfInItsPulse).
  visit_views_that_stay(std::move(pulsing), [](View* node) {
    if (node->flags().has(ViewFlag::pulse_needed)) {
      node->pulse();
    }
  });
  return needed;
}

std::vector<View*> Window::views_below(View* root) const {
  std::vector<View*> views;
  const auto list = [&views](View* node) { views.push_back(node); };
  if (root != nullptr) {
    for_each_view(root, list);
    return views;
  }
  for_each_view(root_.get(), list);
  for (const std::unique_ptr<PopupSurface>& popup : popups_) {
    for_each_view(popup->root.get(), list);
  }
  return views;
}

void Window::visit_views_that_stay(std::vector<View*> views,
                                   const std::function<void(View*)>& visit) {
  // The views are listed before the first hook runs, not walked from
  // inside the tree: a hook may take views out of the window and destroy
  // them, and the walk would go on with the children of a view that is
  // gone. Once a view left (views_detached_), the rest of the list is
  // looked up among the views the window has now, not followed.
  std::uint64_t detached = views_detached_;
  for (std::size_t i = 0; i < views.size(); i++) {
    if (views_detached_ != detached) {
      detached = views_detached_;
      std::vector<View*> attached = views_below(nullptr);
      std::ranges::sort(attached, std::less<>());
      const auto gone = [&attached](View* node) {
        return !std::ranges::binary_search(attached, node, std::less<>());
      };
      views.erase(std::remove_if(views.begin() + static_cast<std::ptrdiff_t>(i),
                                 views.end(), gone),
                  views.end());
      if (i >= views.size()) {
        break;
      }
    }
    visit(views[i]);
  }
}

void Window::frame_moved(gfx::Point /*unused*/) {}

void Window::frame_resized(float /*unused*/, float /*unused*/) {}

void Window::window_activated(bool /*unused*/) {}

void Window::menus_beginning() {}

void Window::menus_ended() {}

// Whether \a message is input for the window itself or one of its popups.
bool Window::is_own_input(const Message& message,
                          const Handler* handler) const {
  return is_input(message.what) && !message.was_dropped() &&
         (handler == this ||
          std::ranges::any_of(
              popups_, [handler](const std::unique_ptr<PopupSurface>& popup) {
                return static_cast<const Handler*>(popup.get()) == handler;
              }));
}

// View::delayed_invalidate(): \a handler invalidated, if it is a view of
// this window.
void Window::on_delayed_invalidate(Handler* handler) {
  if (auto* view = dynamic_cast<View*>(handler);
      view != nullptr && view->window() == this) {
    view->invalidate();
  }
}

// Whether a shown modal window takes \a message, input of this window or of
// its popups; a click brings the modal window to the front.
bool Window::blocked_input(const Message& message, const Handler* handler) {
  if (is_own_input(message, handler)) {
    Messenger modal;
    if (blocked_by_modal(&modal)) {
      if (message.what == msg_mouse_down) {
        (void)modal.send_message(msg_activate_request);
      }
      return true;
    }
  }
  return false;
}

// msg_minimize: the window minimized or restored.
void Window::on_minimize(const Message& message) {
  // from the window system; the hook only for a change
  const bool minimize = message.get_bool("minimize", !minimized_);
  if (minimize != minimized_) {
    this->minimize(minimize);
  }
}

// msg_pulse (Haiku's B_PULSE): the views that need it pulse; the pulse ends
// once none does.
void Window::on_pulse() {
  bool needed = pulse(root_.get());
  // a pulse may open or close popups (next_popup())
  std::vector<std::int32_t> visited;
  while (const PopupSurface* popup = next_popup(visited)) {
    needed = pulse(popup->root.get()) || needed;
  }
  if (!needed) {
    pulse_runner_.reset();
  }
}

// A mouse press, release or move to the frame or the views.
void Window::on_mouse(Message* message) {
  // with NewGUI's frame: the content's coordinates, and the frame
  // takes what is meant for it
  to_content(message);
  if (decorator_ != nullptr && frame_mouse(message)) {
    return;
  }
  mouse_event(message, root_.get());
}

// msg_input_method_event to the focus view, as Haiku's _DetermineTarget();
// not while menus are open.
void Window::on_input_method(Message* message) {
  if (focus_ != nullptr && menu_tracking_ == nullptr) {
    focus_->message_received(message);
  }
}

// msg_mouse_wheel_changed: while menus are open to their tracking (Haiku: to
// the menu window's view under the mouse), else to the view under the mouse,
// as Haiku's _DetermineTarget(); it passes the wheel on to its parents if it
// cannot scroll.
void Window::on_mouse_wheel(Message* message) {
  if (menu_tracking_ != nullptr) {
    wheel_to_menus(message);
    return;
  }
  if (mouse_view_ != nullptr) {
    mouse_view_->message_received(message);
  }
}

// msg_window_resized: the content area takes the new size.
void Window::on_window_resized(const Message& message) {
  // the whole window with NewGUI's frame; a window system may report
  // less than the frame (GNOME for a transparent window), the
  // content is then empty, never negative
  const gfx::Rect outer = platform_frame(frame_);
  const float width = std::max(0.0F, message.get_float("width", outer.width()) -
                                         (outer.width() - frame_.width()));
  const float height =
      std::max(0.0F, message.get_float("height", outer.height()) -
                         (outer.height() - frame_.height()));
  if (decorator_ != nullptr) {
    decorator_->set_content_size({width, height});
  }
  resized(width, height, message.get_float("be:scale", scale_));
  frame_changed();
}

// msg_colors_updated (Haiku's B_COLORS_UPDATED), the application's colors
// changed: the views hear it and draw anew, the frame NewGUI draws too. Then
// it goes on to \a handler, unless a view took the message.
void Window::on_colors_updated(Message* message, Handler* handler) {
  take_look();
  const bool still_dispatched = tell_views(message);
  if (decorator_ != nullptr) {
    frame_changed();
  }
  if (still_dispatched) {
    Looper::dispatch_message(message, handler);
  }
}

// Lets the views of the window and of its popups hear \a message; false if
// one of them took it (Looper::detach_current_message()), so that the caller
// does not use it any more.
bool Window::tell_views(Message* message) {
  // The message is the taker's then, who may destroy it at once: the views
  // after it hear a copy. Such a message comes seldom (the colors or the
  // look changed), so the copy does not count.
  const details::DispatchedMessage dispatched(this, message);
  Message copy = *message;
  // a view may take views out of the window as it hears it
  const auto tell = [&dispatched, &copy, message](View* view) {
    view->message_received(dispatched.taken() ? &copy : message);
  };
  visit_views_that_stay(views_below(root_.get()), tell);
  // the views may open or close popups (next_popup())
  std::vector<std::int32_t> visited;
  while (const PopupSurface* popup = next_popup(visited)) {
    visit_views_that_stay(views_below(popup->root.get()), tell);
  }
  return !dispatched.taken();
}

// msg_look_changed: the window and its views take the application's look.
// Then it goes on to \a handler, unless a view took the message.
void Window::on_look_changed(Message* message, Handler* handler) {
  // a window with a look of its own keeps it (18.5)
  if (own_look_ == nullptr) {
    look_changed();
  } else {
    // NewGUI: the role fonts follow the application's look
    // (LookInfo::fonts), so laid out and drawn anew
    root_->invalidate_layout(true);
    for_each_view(root_.get(), [](View* view) { view->invalidate(); });
  }
  // the views hear it: a text view takes the new role fonts
  if (tell_views(message)) {
    Looper::dispatch_message(message, handler);
  }
}

// An item chosen in the system's menu bar is invoked, if it still is there.
void Window::on_system_menu_invoked(const Message& message) {
  if (widgets::MenuItem* item = system_menu_item(
          static_cast<std::uint64_t>(message.get_int64("id", 0)));
      item != nullptr && item->is_enabled()) {
    (void)item->invoke();
  }
}

// msg_window_activated: the window, its frame and its views hear whether it
// is active.
void Window::on_window_activated(const Message& message) {
  active_ = message.get_bool("active", false);
  if (active_) {
    publish_place(true);
    tell_floating_subsets();
  }
  if (!active_ && menu_tracking_ != nullptr) {
    menu_tracking_->cancel_tracking();
  }
  if (active_) {
    // activated by the window system, but a modal window has the
    // input: it comes to the front
    Messenger modal;
    if (blocked_by_modal(&modal)) {
      (void)modal.send_message(msg_activate_request);
    }
  }
  if (decorator_ != nullptr) {
    decorator_->set_focus(active_);
    frame_changed();
  }
  window_activated(active_);
  // a view may take views out of the window as it hears it (one that
  // closes when the window is no longer active)
  visit_views_that_stay(views_below(root_.get()), [this](View* view) {
    view->window_activated(active_);
  });
}

void Window::dispatch_message(Message* message, Handler* handler) {
  // The window dispatching on this thread; what was disposed of while
  // dispatching goes when the outermost dispatch is done.
  const struct Scope {
    Window* window;
    Window* previous = window_dispatching_now();
    explicit Scope(Window* self) : window(self) {
      window_dispatching_now() = self;
    }
    ~Scope() {
      window_dispatching_now() = previous;
      if (previous != window) {
        window->disposals_.clear();
      }
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    Scope(Scope&&) = delete;
    Scope& operator=(Scope&&) = delete;
  } scope(this);

  // View::delayed_invalidate(): before the view's own message_received()
  if (message->what == details::delayed_invalidate) {
    on_delayed_invalidate(handler);
    return;
  }
  // NewGUI: a shown modal window of the application takes the input of
  // the others, that of their popups too (Haiku's app_server does that;
  // open question Q5 of the defect analysis of 2026-12-06); a click
  // brings it to the front.
  if (blocked_input(*message, handler)) {
    return;
  }
  // a dropped message is data whatever its what, also for the window
  if (handler != this || message->was_dropped()) {
    Looper::dispatch_message(message, handler);
    return;
  }

  switch (message->what) {
    case msg_update:
      if (update_pending_) {
        update();
      }
      return;
    case details::app_active_changed:
      apply_feel();
      return;
    case msg_minimize:
      on_minimize(*message);
      return;
    case msg_screen_changed:
      screen_changed(message->get_rect("frame", {}),
                     message->get_float("scale", scale_));
      return;
    case msg_pulse:
      on_pulse();
      return;
    case msg_activate_request:
      activate();
      return;
    case msg_mouse_down:
    case msg_mouse_up:
    case msg_mouse_moved:
      on_mouse(message);
      return;
    case msg_key_down:
    case msg_key_up:
      key_event(message);
      return;
    case msg_input_method_event:
      on_input_method(message);
      return;
    case widgets::details::menu_tracker_tick:
      if (menu_tracking_ != nullptr) {
        menu_tracking_->tick();
      }
      return;
    case widgets::details::menu_tracker_hook_tick:
      if (menu_tracking_ != nullptr) {
        menu_tracking_->poll_hook();
      }
      return;
    case widgets::details::mouse_idle_check:
      mouse_idle_check();
      return;
    case msg_drop_begin:
    case msg_drop_position:
    case msg_drop_file:
    case msg_drop_text:
    case msg_drop_complete:
    case platform::extension::drop_data:
      to_content(message);
      drop_event(message);
      return;
    case msg_drag_track:
      drag_track(message, message->return_address());
      return;
    case widgets::details::tool_tip_close:
      if (tool_tip_ != nullptr) {
        tool_tip_->close_if_hidden();
      }
      return;
    case msg_mouse_wheel_changed:
      on_mouse_wheel(message);
      return;
    case msg_window_resized:
      on_window_resized(*message);
      return;
    case msg_window_moved: {
      const gfx::Point offset = content_offset();
      const gfx::Point outer = message->get_point(
          "where", {frame_.x0 - offset.x, frame_.y0 - offset.y});
      const gfx::Point where = {outer.x + offset.x, outer.y + offset.y};
      frame_ = {where.x, where.y, where.x + frame_.width(),
                where.y + frame_.height()};
      publish_place(false);
      frame_moved(where);
      return;
    }
    case msg_colors_updated:
      // the views first, then the window's message_received(), as Haiku's
      // BWindow does
      on_colors_updated(message, handler);
      return;
    case msg_blending_changed:
      // the application blends otherwise (specification 24.1): every
      // surface anew, all of it drawn
      surface_.reset();
      for (const std::unique_ptr<PopupSurface>& popup : popups_) {
        popup->surface.reset();
      }
      main_update_wanted_ = true;
      schedule_update();
      return;
    case msg_look_changed:
      // the views first, then the window's message_received()
      on_look_changed(message, handler);
      return;
    case msg_command_key_changed: {
      // the menus show the key's symbol: measured and drawn anew, open
      // ones too
      root_->invalidate_layout(true);
      for_each_view(root_.get(), [](View* view) { view->invalidate(); });
      // a layout hook may open or close popups (next_popup())
      std::vector<std::int32_t> visited;
      while (const PopupSurface* popup = next_popup(visited)) {
        View* const root = popup->root.get();
        root->invalidate_layout(true);
        // View::layout_invalidated() may have closed this popup
        if (popup_of(root) != nullptr) {
          for_each_view(root, [](View* view) { view->invalidate(); });
        }
      }
      return;
    }
    case accessibility::accessible_action:
      accessible_action(message);
      return;
    case accessibility::announce:
      announcement_ = message->get_string("text", "");
      announcement_live_ =
          static_cast<accessibility::AccessibleLive>(message->get_int32(
              "live", static_cast<std::int32_t>(
                          accessibility::AccessibleLive::polite)));
      announcements_++;
      schedule_update();
      return;
    case accessibility::accessibility_requested:
      // assistive technology listens: the whole tree at the next update
      accessible_tree_.reset();
      schedule_update();
      return;
    case platform::extension::system_menu_invoked:
      on_system_menu_invoked(*message);
      return;
    case platform::extension::system_menus_beginning:
      // the items as the program makes them up for the opening menu
      menus_beginning();
      update_system_menu_bar();
      return;
    case platform::extension::system_menus_ended:
      menus_ended();
      return;
    case remote::details::window_state_request:
      // a recording begins: its frame and scale as it has them
      remote::details::record_window_state(*this, frame_, scale_);
      return;
    case msg_window_activated:
      on_window_activated(*message);
      return;
    case msg_quit_requested: {
      // The user's request to close a window that may not be closed: the
      // close event of the window system, or the close button of NewGUI's
      // frame (frame_tracking_released()), which both mark it with
      // user_close_field. A request of the program still counts, whatever
      // else it carries: a control, a menu item or a shortcut adds "when".
      if (flags_.has(WindowFlag::not_closable) &&
          message->get_bool(user_close_field, false)) {
        return;
      }
      // otherwise as Looper's; quit() closes the menus and popups
      break;
    }
    default:
      break;
  }
  Looper::dispatch_message(message, handler);
}

void Window::add_dirty(const gfx::Rect& rect) {
  const gfx::Rect bounds = this->bounds();
  const gfx::Rect clipped = {
      std::max(rect.x0, bounds.x0), std::max(rect.y0, bounds.y0),
      std::min(rect.x1, bounds.x1), std::min(rect.y1, bounds.y1)};
  if (clipped.x1 <= clipped.x0 || clipped.y1 <= clipped.y0) {
    return;
  }
  // An area inside one already noted adds nothing; noted areas inside
  // the new one are dropped, so that the presenter copies each pixel
  // once.
  const auto contains = [](const gfx::Rect& outer, const gfx::Rect& inner) {
    return outer.x0 <= inner.x0 && outer.y0 <= inner.y0 &&
           outer.x1 >= inner.x1 && outer.y1 >= inner.y1;
  };
  const bool covered = std::ranges::any_of(
      dirty_, [&](const gfx::Rect& noted) { return contains(noted, clipped); });
  if (!covered) {
    std::erase_if(dirty_, [&](const gfx::Rect& noted) {
      return contains(clipped, noted);
    });
    dirty_.push_back(clipped);
  }
  main_update_wanted_ = true;
  schedule_update();
}

void Window::add_dirty(const View* root, const gfx::Rect& rect) {
  if (root == root_.get()) {
    add_dirty(rect);
    return;
  }
  PopupSurface* popup = popup_of(root);
  if (popup == nullptr) {
    return;
  }
  const gfx::Rect bounds = {0, 0, root->frame().width(),
                            root->frame().height()};
  const gfx::Rect clipped = {
      std::max(rect.x0, bounds.x0), std::max(rect.y0, bounds.y0),
      std::min(rect.x1, bounds.x1), std::min(rect.y1, bounds.y1)};
  if (clipped.x1 <= clipped.x0 || clipped.y1 <= clipped.y0) {
    return;
  }
  // in the platform window, beside the shadow
  popup->dirty.emplace_back(
      clipped.x0 + popup->shadow.left, clipped.y0 + popup->shadow.top,
      clipped.x1 + popup->shadow.left, clipped.y1 + popup->shadow.top);
  schedule_update();
}

void Window::schedule_update() {
  if (update_pending_) {
    return;
  }
  update_pending_ = true;
  (void)post_message(Message(msg_update), this);
}

gfx::Point Window::surface_origin(const View* root) const {
  // The content area's origin on the screen, or the popup's.
  if (root == root_.get() || root == nullptr) {
    return {frame_.x0, frame_.y0};
  }
  const gfx::Rect frame = root->frame();
  return {frame.x0, frame.y0};
}

Window::PopupSurface* Window::popup_of(const View* root) const {
  for (const std::unique_ptr<PopupSurface>& popup : popups_) {
    if (popup->root.get() == root) {
      return popup.get();
    }
  }
  return nullptr;
}

// The first open popup that is not among \a visited, which it joins;
// nullptr once every open popup is there. For a walk over the popups whose
// steps run hooks of the views, which may open and close popups:
// `while (PopupSurface* popup = next_popup(visited))` comes to every popup
// that is open when its turn comes, once, also to those opened meanwhile. A
// walk by index left out the popup behind one that closed. The popups are
// told apart by their handler tokens, which no other handler of the process
// gets, not by their addresses, which a new popup may get again.
Window::PopupSurface* Window::next_popup(
    std::vector<std::int32_t>& visited) const {
  for (const std::unique_ptr<PopupSurface>& popup : popups_) {
    const std::int32_t token = static_cast<const Handler&>(*popup).token_;
    if (std::ranges::find(visited, token) == visited.end()) {
      visited.push_back(token);
      return popup.get();
    }
  }
  return nullptr;
}

bool Window::in_popup(const View* view) const {
  if (view == nullptr) {
    return false;
  }
  while (view->parent() != nullptr) {
    view = view->parent();
  }
  return popup_of(view) != nullptr;
}

void Window::root_frame_changed(View* root) {
  PopupSurface* popup = popup_of(root);
  if (popup == nullptr) {
    return;
  }
  const gfx::Rect frame = root->frame();
  const gfx::Rect outer = popup->outer(frame);
  if (popup->platform_window != nullptr) {
    const gfx::Rect current = popup->platform_window->frame();
    if (current.x0 != outer.x0 || current.y0 != outer.y0) {
      popup->platform_window->move_to({outer.x0, outer.y0});
    }
    if (current.width() != outer.width() ||
        current.height() != outer.height()) {
      popup->platform_window->resize_to({outer.width(), outer.height()});
      popup->set_input_shape(frame);
      popup->set_material(frame, palette_.is_dark());
    }
  }
  // A frame that changed, also by a move only, gets a new surface.
  popup->surface.reset();
  popup->dirty.clear();
  popup->dirty.emplace_back(0.0F, 0.0F, outer.width(), outer.height());
  schedule_update();
}

View* Window::open_popup(std::unique_ptr<View> view) {
  return open_popup_surface(std::move(view), false);
}

View* Window::open_popup_surface(std::unique_ptr<View> view, bool tooltip) {
  if (view == nullptr || view->parent() != nullptr ||
      view->window() != nullptr) {
    return nullptr;
  }

  auto popup = std::make_unique<PopupSurface>(this);
  add_handler(popup.get());
  const gfx::Rect frame = view->frame();
  // NewGUI: a menu with the look's rounded corners (18.16), where the
  // platform's windows can be transparent there
  const bool menu =
      dynamic_cast<const widgets::details::MenuFrame*>(view.get()) != nullptr;
  popup->corner_radius = menu ? look().menu_corner_radius() : 0.0F;
  if (menu) {
    // and its shadow around it, none where the look gives no sensible
    // one
    const look::Insets insets = look().menu_shadow_insets();
    const auto reach = [](float value) {
      return std::isfinite(value) && value > 0
                 ? std::min(value, max_menu_shadow)
                 : 0.0F;
    };
    popup->shadow = {.left = reach(insets.left),
                     .top = reach(insets.top),
                     .right = reach(insets.right),
                     .bottom = reach(insets.bottom)};
  }
  if (platform_window_ != nullptr) {
    const details::PlatformUse use;
    platform::extension::Platform* platform = use.get();
    if (platform == nullptr || !platform->has_transparent_windows()) {
      popup->corner_radius = 0;
      popup->shadow = {.left = 0, .top = 0, .right = 0, .bottom = 0};
    } else if (menu && platform->has_materials() &&
               look()
                   .material_tint(look::Material::menu, palette_)
                   .has_value()) {
      // NewGUI (18.20): the window system's material behind the menu;
      // the look draws its shadow beside it, not over the material
      popup->material = true;
    }
    if (platform != nullptr) {
      platform::extension::WindowSpec spec;
      spec.transparent =
          popup->corner_radius > 0 || popup->has_shadow() || popup->material;
      spec.title = title_;
      spec.frame = popup->outer(frame);
      spec.decorated = false;
      spec.resizable = false;
      spec.target = Messenger(popup.get(), this);
      spec.parent = platform_window_.get();
      spec.popup = true;
      spec.tooltip = tooltip;
      auto window = platform->create_platform_window(spec);
      if (window.has_value()) {
        popup->platform_window = std::move(*window);
        popup->scale = popup->platform_window->scale();
        popup->set_input_shape(frame);
        popup->set_material(frame, palette_.is_dark());
        popup->platform_window->show();
      } else {
        report_no_platform_window(title_, " for a popup", window.error());
      }
    }
  }
  popup->root = std::move(view);
  View* root = popup->root.get();
  const gfx::Rect outer = popup->outer(frame);
  popup->dirty.emplace_back(0.0F, 0.0F, outer.width(), outer.height());
  popups_.push_back(std::move(popup));
  root->attach(this);
  schedule_update();
  return root;
}

std::unique_ptr<View> Window::close_popup(View* view) {
  // The window's own popups close with their owners, which keep their
  // views: the tooltip, the drag image and a menu still in its frame (a
  // menu takes itself out before it closes its frame).
  if (view == nullptr || (tool_tip_ != nullptr && view == tool_tip_->popup()) ||
      (drag_ != nullptr && view == drag_->image)) {
    return nullptr;
  }
  if (dynamic_cast<widgets::details::MenuFrame*>(view) != nullptr) {
    for (std::int32_t i = 0; i < view->count_children(); i++) {
      if (dynamic_cast<widgets::Menu*>(view->child_at(i)) != nullptr) {
        return nullptr;
      }
    }
  }
  return close_popup_surface(view);
}

std::unique_ptr<View> Window::close_popup_surface(View* view) {
  const auto found = std::ranges::find_if(
      popups_, [view](const std::unique_ptr<PopupSurface>& popup) {
        return popup->root.get() == view;
      });
  if (found == popups_.end()) {
    return nullptr;
  }
  std::unique_ptr<PopupSurface> popup = std::move(*found);
  popups_.erase(found);
  popup->root->detach();
  (void)remove_handler(popup.get());
  popup->surface.reset();
  popup->platform_window.reset();
  return std::move(popup->root);
}

std::int32_t Window::count_popups() const {
  return static_cast<std::int32_t>(popups_.size());
}

View* Window::popup_at(std::int32_t index) const {
  if (index < 0 || index >= count_popups()) {
    return nullptr;
  }
  return popups_[static_cast<std::size_t>(index)]->root.get();
}

void Window::popup_event(PopupSurface* popup, Message* message) {
  // The tooltip takes no input; should the mouse reach it anyway, it
  // follows or closes (Haiku's ToolTipView::MouseMoved()).
  if (tool_tip_ != nullptr && popup->root.get() == tool_tip_->popup()) {
    if (message->what == msg_mouse_moved && message->has_point("where")) {
      const gfx::Point where = message->get_point("where", {0, 0});
      const gfx::Point origin = surface_origin(popup->root.get());
      tool_tip_->mouse_moved_over({where.x + origin.x, where.y + origin.y});
    }
    return;
  }

  switch (message->what) {
    case msg_mouse_down:
    case msg_mouse_up:
    case msg_mouse_moved:
      // in the root's coordinates, beside a menu's shadow
      if (popup->has_shadow() && message->has_point("where")) {
        const gfx::Point where = message->get_point("where", {0, 0});
        (void)message->replace_point("where", {where.x - popup->shadow.left,
                                               where.y - popup->shadow.top});
      }
      mouse_event(message, popup->root.get());
      return;
    case msg_mouse_wheel_changed:
      if (menu_tracking_ != nullptr) {
        wheel_to_menus(message);
        return;
      }
      if (mouse_view_ != nullptr) {
        mouse_view_->message_received(message);
      }
      return;
    case msg_key_down:
    case msg_key_up:
      // Popups get no keyboard focus; should a key arrive, it goes
      // where the window's keys go.
      key_event(message);
      return;
    case msg_window_resized: {
      const float scale = message->get_float("be:scale", popup->scale);
      if (scale != popup->scale) {
        popup->scale = scale > 0 ? scale : 1;
        popup->surface.reset();
        for_each_view(popup->root.get(),
                      [](View* view) { view->invalidate(); });
      }
      return;
    }
    case msg_quit_requested:
      // The window system closed the popup (Wayland does on a click
      // elsewhere): the menus end.
      if (menu_tracking_ != nullptr) {
        menu_tracking_->cancel_tracking();
      }
      return;
    default:
      // The opener decides when a popup closes.
      return;
  }
}

void Window::view_detached(View* view) {
  if (focus_ == view) {
    focus_ = nullptr;
  }
  if (mouse_view_ == view) {
    mouse_view_ = nullptr;
  }
  if (capture_ == view) {
    capture_ = nullptr;
  }
  if (key_capture_ == view) {
    key_capture_ = nullptr;
  }
  std::erase(pointer_listeners_, view);
  std::erase(key_listeners_, view);
  if (default_button_ == view) {
    default_button_ = nullptr;
  }
  if (key_menu_bar_ == view) {
    key_menu_bar_ = nullptr;
  }
  if (menu_tracking_ != nullptr) {
    menu_tracking_->view_detached(view);
  }
  if (tool_tip_ != nullptr) {
    tool_tip_->view_detached(view);
  }
  if (cursor_view_ == view) {
    cursor_view_ = nullptr;
  }
  if (drag_view_ == view) {
    drag_view_ = nullptr;
  }
  // NewGUI: a shortcut for the view goes with it (Haiku keeps the
  // pointer)
  std::erase_if(shortcuts_, [view](const std::unique_ptr<Shortcut>& shortcut) {
    return shortcut->target == view;
  });
  views_detached_++;
}

void Window::set_focus(View* view) {
  if (view == focus_) {
    return;
  }
  View* old = focus_;
  focus_ = view;
  // Focused views usually draw a mark.
  if (old != nullptr) {
    old->invalidate();
  }
  if (view != nullptr) {
    view->invalidate();
  }
}

void Window::set_mouse_capture(View* view) {
  // Only while a button is down, as Haiku's SetMouseEventMask() in
  // mouse_down().
  if (buttons_ != 0) {
    capture_ = view;
  }
}

void Window::set_key_capture(View* view) {
  // the keys until the buttons are up
  // (set_mouse_event_mask(EventMask::keyboard))
  if (buttons_ != 0) {
    key_capture_ = view;
  }
}

void Window::set_event_mask(View* view, EventMaskFlags mask) {
  std::erase(pointer_listeners_, view);
  std::erase(key_listeners_, view);
  if (mask.has(EventMask::pointer)) {
    pointer_listeners_.push_back(view);
  }
  if (mask.has(EventMask::keyboard)) {
    key_listeners_.push_back(view);
  }
}

void Window::to_listeners(const std::vector<View*>& listeners, const View* skip,
                          const std::function<void(View&)>& send) {
  // a copy: a hook may change the views; each still listening hears it
  // once
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization): see above
  const std::vector<View*> copy = listeners;
  for (View* view : copy) {
    if (view != skip && std::ranges::find(listeners, view) != listeners.end()) {
      send(*view);
    }
  }
}

namespace {

// \a rect with its edges in order (a rubber band drawn up or left), one
// pixel at least.
gfx::Rect ordered(const gfx::Rect& rect) {
  const float x0 = std::min(rect.x0, rect.x1);
  const float y0 = std::min(rect.y0, rect.y1);
  return {x0, y0, std::max({rect.x0, rect.x1, x0 + 1}),
          std::max({rect.y0, rect.y1, y0 + 1})};
}

}  // namespace

void Window::begin_rect_tracking(gfx::Rect rect, ngui::RectTracking style) {
  if (rect_tracking_.has_value()) {
    add_dirty(ordered(rect_tracking_->rect));
  }
  rect_tracking_ = RectTracking{.rect = rect, .style = style};
  add_dirty(ordered(rect));
}

void Window::end_rect_tracking() {
  if (!rect_tracking_.has_value()) {
    return;
  }
  add_dirty(ordered(rect_tracking_->rect));
  rect_tracking_.reset();
}

void Window::track_rect(gfx::Point screen) {
  // the rectangle follows the mouse: moved by its motion, or its corner
  // to it (Haiku's app_server)
  if (!rect_tracking_.has_value() || !last_mouse_.has_value()) {
    return;
  }
  const gfx::Point before = {last_mouse_->x - frame_.x0,
                             last_mouse_->y - frame_.y0};
  const gfx::Point now = {screen.x - frame_.x0, screen.y - frame_.y0};
  gfx::Rect& rect = rect_tracking_->rect;
  const gfx::Rect old = rect;
  if (rect_tracking_->style == ngui::RectTracking::whole_rect) {
    const float dx = now.x - before.x;
    const float dy = now.y - before.y;
    rect = {rect.x0 + dx, rect.y0 + dy, rect.x1 + dx, rect.y1 + dy};
  } else {
    rect.x1 = now.x;
    rect.y1 = now.y;
  }
  add_dirty(ordered(old));
  add_dirty(ordered(rect));
}

gfx::DisplayListRef Window::with_tracking(gfx::DisplayListRef content) const {
  if (!rect_tracking_.has_value() || content == nullptr) {
    return content;
  }
  // a dotted frame of one pixel: dark dashes on light (Haiku inverts a
  // dotted pattern; a list cannot invert)
  const gfx::Rect bounds = this->bounds();
  const gfx::Rect rect = ordered(rect_tracking_->rect);
  if (!rect.is_finite()) {
    return content;
  }
  gfx::Canvas canvas(bounds);
  canvas.draw_list(content, {0, 0});
  const gfx::Paint light{.color = gfx::Color{1, 1, 1, 1}};
  const gfx::Paint dark{.color = gfx::Color{0, 0, 0, 1}};
  const float width = std::max(rect.width(), 1.0F);
  const float height = std::max(rect.height(), 1.0F);
  const std::array<gfx::Rect, 4> edges = {
      gfx::Rect{rect.x0, rect.y0, rect.x0 + width, rect.y0 + 1},
      gfx::Rect{rect.x0, rect.y0 + height - 1, rect.x0 + width,
                rect.y0 + height},
      gfx::Rect{rect.x0, rect.y0, rect.x0 + 1, rect.y0 + height},
      gfx::Rect{rect.x0 + width - 1, rect.y0, rect.x0 + width,
                rect.y0 + height}};
  constexpr float dash = 2;
  for (const gfx::Rect& edge : edges) {
    // NewGUI: only the part in the window, with a counted number of
    // dashes in step with the edge's start, so that a huge rectangle
    // ends
    const gfx::Rect shown = edge & bounds;
    const bool across = edge.width() >= edge.height();
    const double start = across ? edge.x0 : edge.y0;
    if (shown.is_empty() || !std::isfinite(start)) {
      continue;
    }
    canvas.fill_rect(shown, light);
    const double from = across ? shown.x0 : shown.y0;
    const double to = across ? shown.x1 : shown.y1;
    constexpr double period = 2 * dash;
    const double first = from - std::fmod(from - start, period);
    const auto count =
        static_cast<std::int64_t>(std::ceil((to - first) / period));
    for (std::int64_t i = 0; i < count; i++) {
      const double at =
          std::max(first + (static_cast<double>(i) * period), from);
      const double end =
          std::min(first + (static_cast<double>(i) * period) + dash, to);
      if (end <= at) {
        continue;
      }
      const auto dash_start = static_cast<float>(at);
      const auto dash_end = static_cast<float>(end);
      canvas.fill_rect(across
                           ? gfx::Rect{dash_start, edge.y0, dash_end, edge.y1}
                           : gfx::Rect{edge.x0, dash_start, edge.x1, dash_end},
                       dark);
    }
  }
  return canvas.finish();
}

void Window::wheel_to_menus(const Message* message) {
  const auto modifiers = ModifierFlags::from_raw(
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0)));
  menu_tracking_->track_wheel(message->get_float("be:wheel_delta_y", 0),
                              modifiers.has(Modifier::shift));
}

void Window::mouse_moved_for_tool_tip(gfx::Point screen) {
  // Haiku's ToolTipView gets every mouse move: a sticky tip follows, another
  // one hides.
  if (tool_tip_ != nullptr) {
    tool_tip_->mouse_moved(screen);
  }

  // Haiku's app_server sends B_MOUSE_IDLE once the mouse has rested for the
  // show delay; one runner checks, and runs again for the time left.
  last_move_ = Clock::get_default().now();
  idle_pending_ = true;
  if (idle_runner_ == nullptr) {
    idle_runner_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(widgets::details::mouse_idle_check),
        widgets::ToolTipManager::show_delay(), 1);
  }
}

void Window::mouse_idle_check() {
  idle_runner_.reset();
  if (!idle_pending_) {
    return;
  }
  const Clock::Time delay = widgets::ToolTipManager::show_delay();
  const Clock::Time rested = Clock::get_default().now() - last_move_;
  if (rested < delay) {
    idle_runner_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(widgets::details::mouse_idle_check),
        delay - rested, 1);
    return;
  }
  idle_pending_ = false;

  // To the view the mouse events go to; not while menus are open.
  View* target = capture_ != nullptr ? capture_ : mouse_view_;
  if (menu_tracking_ != nullptr || target == nullptr ||
      !last_mouse_.has_value()) {
    return;
  }
  Message idle(msg_mouse_idle);
  (void)idle.add_point("where", target->convert_from_screen(*last_mouse_));
  target->message_received(&idle);
}

void Window::check_tool_tip_owner(const View* under) {
  // The mouse left the view whose tip is shown (Haiku's HideToolTip() on
  // B_EXITED_VIEW and B_OUTSIDE_VIEW); a view's tip also stays over its
  // children.
  if (tool_tip_ == nullptr || tool_tip_->popup() == nullptr) {
    return;
  }
  for (const View* view = under; view != nullptr; view = view->parent()) {
    if (view == tool_tip_->owner()) {
      return;
    }
  }
  tool_tip_->hide();
}

// Notes the data of a drop from another application, and the paths of its
// "text/uri-list".
void Window::take_drop_data(const Message& message) {
  // everything at once, by MIME type
  for (const FieldInfo& field : message.fields(TypeCode::mime)) {
    const auto data = message.find_data(field.name, TypeCode::mime);
    if (!data.has_value()) {
      continue;
    }
    if (field.name == "text/uri-list") {
      const std::string_view list(
          ngui::details::byte_pointer<char>(data->data()), data->size());
      for (std::string& path : details::paths_of(list)) {
        drop_paths_.push_back(std::move(path));
      }
    }
    (void)drop_data_.add_data(field.name, TypeCode::mime, *data);
  }
}

void Window::drop_event(Message* message) {
  // NewGUI: files and text dragged from other applications.
  // The platform reports them one by one; the drop goes, as Haiku's
  // app_server delivers it, to the view under the drop point as
  // msg_simple_data with the paths, or msg_mime_data with "text/plain".
  const gfx::Point where = message->get_point("where", {0, 0});
  switch (message->what) {
    case msg_drop_begin:
      drop_paths_.clear();
      drop_text_.clear();
      drop_text_seen_ = false;
      drop_data_.make_empty();
      return;
    case platform::extension::drop_data:
      take_drop_data(*message);
      return;
    case msg_drop_position:
      drag_moved(where, Message(msg_simple_data));
      return;
    case msg_drop_file:
      if (auto path = message->find_string("path")) {
        drop_paths_.emplace_back(*path);
      }
      return;
    case msg_drop_text:
      if (auto text = message->find_string("text")) {
        drop_text_ += *text;
        drop_text_seen_ = true;
      }
      return;
    default:
      break;
  }

  // msg_drop_complete: the drag ends over the window
  const Message drag(msg_simple_data);
  if (drag_view_ != nullptr) {
    drag_view_->mouse_moved(drag_view_->convert_from_window(where),
                            MouseTransit::exited, &drag);
    drag_view_ = nullptr;
  }
  if (drop_paths_.empty() && !drop_text_seen_ && drop_data_.is_empty()) {
    return;
  }

  // files as msg_simple_data with "paths", other data as msg_mime_data; the
  // MIME fields of the drop are kept in both
  Message dropped(drop_paths_.empty() ? msg_mime_data : msg_simple_data);
  for (const std::string& path : drop_paths_) {
    (void)dropped.add_string("paths", path);
  }
  if (drop_text_seen_ && !drop_data_.has_data("text/plain", TypeCode::mime)) {
    (void)dropped.add_data(
        "text/plain", TypeCode::mime,
        std::as_bytes(std::span(drop_text_.data(), drop_text_.size())));
  }
  for (const FieldInfo& field : drop_data_.fields(TypeCode::mime)) {
    if (auto data = drop_data_.find_data(field.name, TypeCode::mime);
        data.has_value()) {
      (void)dropped.add_data(field.name, TypeCode::mime, *data);
    }
  }
  drop_data_.make_empty();
  dropped.drop_point_ = gfx::Point{where.x + frame_.x0, where.y + frame_.y0};
  drop_paths_.clear();
  drop_text_.clear();
  drop_text_seen_ = false;

  // to the view under the drop point, through the filters as a message
  // of the queue; its parents and the window get it if it does not handle
  // it (Handler's next handler)
  View* target = view_at(root_.get(), where);
  dispatch_nested(std::make_unique<Message>(std::move(dropped)),
                  target != nullptr ? static_cast<Handler*>(target) : this);
}

void Window::drag_moved(gfx::Point where, const Message& drag) {
  // Haiku: the views get MouseMoved() with the drag message. NewGUI: from
  // another application the platform tells the content only at the drop,
  // so that message has no fields while dragging.
  View* under = view_at(root_.get(), where);
  if (under != drag_view_) {
    // noted before the hook: should it remove the view, view_detached()
    // clears it
    View* previous = drag_view_;
    drag_view_ = under;
    if (previous != nullptr) {
      previous->mouse_moved(previous->convert_from_window(where),
                            MouseTransit::exited, &drag);
    }
    if (under != nullptr && drag_view_ == under) {
      under->mouse_moved(under->convert_from_window(where),
                         MouseTransit::entered, &drag);
    }
  } else if (under != nullptr) {
    under->mouse_moved(under->convert_from_window(where), MouseTransit::inside,
                       &drag);
  }
}

namespace {

// The image of a drag, in a popup under the mouse.
class DragImageView final : public View {
 public:
  DragImageView(gfx::Rect frame, std::unique_ptr<gfx::Bitmap> image)
      : View(frame, "drag image", follow_left_top, ViewFlag::will_draw),
        image_(std::move(image)) {}

  void draw(look::DrawContext& context) override {
    const gfx::Rect bounds = image_->bounds();
    context.canvas.draw_image(image_->image(), bounds, bounds);
  }

 private:
  std::unique_ptr<gfx::Bitmap> image_;
};

}  // namespace

void Window::start_drag(const Message& message,
                        std::unique_ptr<gfx::Bitmap> image, gfx::Point offset,
                        Messenger reply_to) {
  // a drag that is running ends first, without a drop
  end_drag();
  drag_ = std::make_unique<Drag>();
  drag_->message = message;
  drag_->reply_to = std::move(reply_to);
  drag_->offset = offset;
  drag_->number = next_drag_number();
  const gfx::Point mouse =
      last_mouse_.value_or(gfx::Point{frame_.x0, frame_.y0});
  if (image != nullptr && image->is_valid()) {
    const gfx::Rect bounds = image->bounds();
    const gfx::Rect frame{mouse.x - offset.x, mouse.y - offset.y,
                          mouse.x - offset.x + bounds.width(),
                          mouse.y - offset.y + bounds.height()};
    // a tooltip's popup: it takes no input, the mouse stays the window's
    drag_->image = open_popup_surface(
        std::make_unique<DragImageView>(frame, std::move(image)), true);
  }
  drag_to(mouse, false);
}

// The mouse of a drag at \a screen: the image follows, the window under it
// hears of the drag; \a drop ends it there.
void Window::drag_to(gfx::Point screen, bool drop) {
  if (drag_ == nullptr) {
    return;
  }
  // NewGUI: what this window's views hear of the drag may end it (quit()
  // does) or start another; then this one is not touched again
  const std::int64_t number = drag_->number;
  const auto ended = [this, number] {
    return drag_ == nullptr || drag_->number != number;
  };
  if (drag_->image != nullptr) {
    drag_->image->move_to(
        {screen.x - drag_->offset.x, screen.y - drag_->offset.y});
  }
  const Messenger self(this);
  const Messenger over = window_at(screen);
  // \a reply_to: where the replies to a drop go, none for the other phases
  const auto send = [this, &self](const Messenger& window, Message& track,
                                  const Messenger& reply_to) {
    // this window at once, in order with its own events
    if (window == self) {
      drag_track(&track, reply_to);
    } else {
      (void)window.send_message(track, reply_to);
    }
  };
  Message track(msg_drag_track);
  (void)track.add_point(drag_track_where, screen);
  (void)track.add_message(drag_track_message, drag_->message);
  (void)track.add_point(drag_track_offset, drag_->offset);
  if (drag_->over.is_valid() && !(drag_->over == over)) {
    Message gone(track);
    (void)gone.add_int32(drag_track_phase, drag_gone);
    send(drag_->over, gone, Messenger());
    if (ended()) {
      return;
    }
  }
  drag_->over = over;
  // out of the application's windows: to the system, if it takes the data
  if (!over.is_valid() && !drop && platform_window_ != nullptr &&
      platform_window_->can_drag_to_system()) {
    std::vector<platform::extension::DragItem> items =
        drag_items_of(drag_->message);
    if (!items.empty() &&
        platform_window_->start_system_drag(std::move(items)).has_value()) {
      end_drag();
      return;
    }
  }
  (void)track.add_int32(drag_track_phase, drop ? drag_dropped : drag_over);
  if (over.is_valid()) {
    // copied: what the views of this window hear of the drop may end the
    // drag while the message is under way
    const Messenger reply_to = drop ? drag_->reply_to : Messenger();
    send(over, track, reply_to);
    if (ended()) {
      return;
    }
  }
  if (drop) {
    // the window of the drop has heard of it, or will: it is not told
    // that the drag is gone
    drag_->over = Messenger();
    end_drag();
  }
}

// Ends the drag without a drop: the window it is over hears it is gone.
void Window::end_drag() {
  // NewGUI: taken over first, its image closed, before the views hear it
  // is gone: a hook that ends it once more (quit() does) finds no drag
  std::unique_ptr<Drag> drag = std::move(drag_);
  if (drag == nullptr) {
    return;
  }
  if (drag->image != nullptr) {
    (void)close_popup_surface(drag->image);
  }
  if (drag->over.is_valid()) {
    Message gone(msg_drag_track);
    (void)gone.add_int32(drag_track_phase, drag_gone);
    (void)gone.add_point(drag_track_where,
                         last_mouse_.value_or(gfx::Point{0, 0}));
    (void)gone.add_message(drag_track_message, drag->message);
    if (drag->over == Messenger(this)) {
      drag_track(&gone, Messenger());
    } else {
      (void)drag->over.send_message(gone);
    }
  }
}

// A drag of the application over this window (msg_drag_track); the replies
// to a drop go to \a reply_to. Where they go travels with the message of the
// drop, as its reply address (Message::return_address()), set in drag_to()
// and attached here: it ends with that message, also when the window it was
// sent to quits before it gets there. NewGUI kept it in a list of the
// process by the drag's number before, which the window of the drop
// cleared; a drop that was never delivered left its entry there for good.
void Window::drag_track(Message* track, const Messenger& reply_to) {
  const gfx::Point screen = track->get_point(drag_track_where, {0, 0});
  const gfx::Point where{screen.x - frame_.x0, screen.y - frame_.y0};
  const std::int32_t phase = track->get_int32(drag_track_phase, drag_over);
  // read before the views' hooks below, which may take \a track
  // (detach_current_message()) and destroy it
  const gfx::Point drop_offset = track->get_point(drag_track_offset, {0, 0});
  Message drag;
  if (auto found = track->find_message(drag_track_message); found.has_value()) {
    drag = std::move(*found);
  }
  if (phase == drag_over) {
    drag_moved(where, drag);
    drag_over_ = std::move(drag);
    return;
  }
  if (drag_view_ != nullptr) {
    // NewGUI: taken before the hook, which may end the drag once more
    // (quit()): the view hears once that it is gone
    View* const view = std::exchange(drag_view_, nullptr);
    std::optional<Message> over = std::move(drag_over_);
    drag_over_.reset();
    view->mouse_moved(view->convert_from_window(where), MouseTransit::exited,
                      over.has_value() ? &*over : &drag);
  }
  drag_over_.reset();
  if (phase != drag_dropped) {
    return;
  }

  // Haiku's drop: to the view under the mouse, its parents and the window
  // if it does not handle it; replies to the drag's replyTo.
  drag.drop_point_ = screen;
  drag.drop_offset_ = drop_offset;
  if (reply_to.is_valid()) {
    drag.delivery_ = std::make_unique<details::MessageDelivery>();
    drag.delivery_->reply = std::make_unique<details::ReplyToken>(
        std::weak_ptr<details::ReplyWaiter>(), reply_to);
  }
  View* target = view_at(root_.get(), where);
  dispatch_nested(std::make_unique<Message>(std::move(drag)),
                  target != nullptr ? static_cast<Handler*>(target) : this);
}

void Window::publish_place(bool to_front) {
  const Messenger self(this);
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  WindowRecord* const own = registry.find(self);
  if (own == nullptr) {
    return;
  }
  own->frame = frame_;
  own->shown = !is_hidden() && !minimized_ && !hidden_by_feel_;
  own->feel = feel_;
  if (to_front) {
    own->front = registry.next_front++;
  }
}

void Window::update_cursor(const View* under) {
  cursor_view_ = under;
  std::optional<platform::extension::CursorSpec> cursor;
  if (frame_cursor_.has_value()) {
    cursor = platform::extension::CursorSpec{.system = *frame_cursor_,
                                             .image = nullptr};
  } else if (under != nullptr && under->cursor_ != nullptr) {
    cursor = under->cursor_->shape();
  }
  details::CursorState::get_default().set_view_cursor(cursor);
}

void Window::view_cursor_changed(const View* view) {
  // Haiku's AS_SET_VIEW_CURSOR: shown at once under the mouse
  if (view == cursor_view_) {
    update_cursor(view);
  }
}

// While menus are open, their tracking gets every mouse event.
void Window::mouse_to_menus(std::uint32_t what,
                            std::optional<std::uint32_t> pressed,
                            gfx::Point screen, bool exited) {
  // but a leave: it says where the mouse is not. The window system
  // sends it as the mouse goes on from a surface (a menu's popup to its
  // submenu's, to the window), and the next surface tells where the
  // mouse is. Taken for a place, its -1, -1 lies just above and left of
  // the surface: for a menu below the bar on the title before its own,
  // which the bar then opened instead (Haiku's menus ask for the mouse
  // themselves and see no leave).
  if (exited) {
    return;
  }
  // the application's cursor over menus (their views have none)
  if (what == msg_mouse_moved) {
    update_cursor(nullptr);
  }
  const std::uint32_t buttons =
      pressed.value_or(what == msg_mouse_up ? 0 : buttons_);
  buttons_ = buttons;
  menu_tracking_->track_mouse(what, screen, buttons);
}

// Whether \a root is the root of the window's or a popup's surface.
bool Window::is_surface_root(const View* root) const {
  return root == root_.get() ||
         std::ranges::any_of(
             popups_, [root](const std::unique_ptr<PopupSurface>& popup) {
               return popup->root.get() == root;
             });
}

// The press to the view that captures the mouse or else the one under it,
// and to the listeners.
void Window::mouse_down_to_views(std::uint32_t buttons, View* under,
                                 gfx::Point screen) {
  buttons_ = buttons;
  View* target = capture_ != nullptr ? capture_ : under;
  if (target != nullptr) {
    target->mouse_down(target->convert_from_screen(screen));
  }
  // set_event_mask(EventMask::pointer): the listeners hear it too
  to_listeners(pointer_listeners_, target, [&screen](View& view) {
    view.mouse_down(view.convert_from_screen(screen));
  });
}

// The release to the view that captures the mouse or else the one under
// it, and to the listeners; the capture ends with the last button.
void Window::mouse_up_to_views(std::uint32_t buttons, View* under,
                               gfx::Point screen) {
  buttons_ = buttons;
  View* target = capture_ != nullptr ? capture_ : under;
  if (buttons_ == 0) {
    capture_ = nullptr;
    key_capture_ = nullptr;
  }
  if (target != nullptr) {
    target->mouse_up(target->convert_from_screen(screen));
  }
  to_listeners(pointer_listeners_, target, [&screen](View& view) {
    view.mouse_up(view.convert_from_screen(screen));
  });
}

// The move to the listeners and to the view that captures the mouse: true
// if one does.
bool Window::mouse_moved_to_capture(View* under, gfx::Point screen,
                                    bool exited) {
  // set_event_mask(EventMask::pointer): the listeners hear it, inside or
  // outside them (not the view that captures the mouse or, without one,
  // the view under the mouse, which hears it anyway)
  to_listeners(pointer_listeners_, capture_ != nullptr ? capture_ : under,
               [&screen, exited](View& view) {
                 const gfx::Point local = view.convert_from_screen(screen);
                 view.mouse_moved(local,
                                  view.bounds().contains(local) && !exited
                                      ? MouseTransit::inside
                                      : MouseTransit::outside,
                                  nullptr);
               });
  if (capture_ != nullptr) {
    const gfx::Point local = capture_->convert_from_screen(screen);
    capture_->mouse_moved(local,
                          capture_->bounds().contains(local) && !exited
                              ? MouseTransit::inside
                              : MouseTransit::outside,
                          nullptr);
    return true;
  }
  return false;
}

// The move to the view under the mouse: exited and entered when that
// changed, inside otherwise.
void Window::mouse_moved_over(View* under, gfx::Point screen) {
  if (under != mouse_view_) {
    // noted before the hook: should it remove the view,
    // view_detached() clears it
    View* previous = mouse_view_;
    mouse_view_ = under;
    if (previous != nullptr) {
      previous->mouse_moved(previous->convert_from_screen(screen),
                            MouseTransit::exited, nullptr);
    }
    if (under != nullptr && mouse_view_ == under) {
      under->mouse_moved(under->convert_from_screen(screen),
                         MouseTransit::entered, nullptr);
    }
  } else if (under != nullptr) {
    under->mouse_moved(under->convert_from_screen(screen), MouseTransit::inside,
                       nullptr);
  }
}

namespace {

// The mouse buttons \a message names as held down; none if it names none.
std::optional<std::uint32_t> buttons_of(const Message& message) {
  const std::expected<std::int32_t, Error> buttons =
      message.find_int32("buttons");
  if (!buttons.has_value()) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(*buttons);
}

}  // namespace

void Window::mouse_event(Message* message, View* root) {
  // NewGUI: what the event needs is read here, before the first hook. A
  // hook may take the current message (detach_current_message()), which is
  // its own then, and destroy it: \a message is not read further down.
  const std::uint32_t what = message->what;
  const bool has_where = message->has_point("where");
  const gfx::Point where = message->get_point("where", {-1, -1});
  const bool exited = message->get_bool("be:exited", false);
  const std::optional<std::uint32_t> buttons = buttons_of(*message);
  // NewGUI: the position on the screen, so that a view of another surface
  // (the window, a popup) gets it in its own coordinates.
  const gfx::Point origin = surface_origin(root);
  const gfx::Point screen = {where.x + origin.x, where.y + origin.y};
  if (what == msg_mouse_moved && has_where && root == root_.get()) {
    track_rect(screen);
  }
  if (has_where) {
    last_mouse_ = screen;
  }
  if (what == msg_mouse_moved) {
    details::CursorState::get_default().mouse_moved();
  }

  if (menu_tracking_ != nullptr) {
    mouse_to_menus(what, buttons, screen, exited);
    return;
  }

  // in root's surface
  gfx::Point at = where;

  // While something is dragged (drag_message()), the drag gets the moves;
  // the release drops it, then goes on to the views as usual.
  if (drag_ != nullptr && has_where) {
    if (what == msg_mouse_moved) {
      drag_to(screen, false);
      return;
    }
    if (what == msg_mouse_up) {
      drag_to(screen, true);
      // NewGUI: the release may have come to the drag image, whose
      // popup closed with the drag (defect analysis of 2026-11-30,
      // question Q18); it goes on in the window's own views
      if (!is_surface_root(root)) {
        root = root_.get();
        const gfx::Point root_origin = surface_origin(root);
        at = {screen.x - root_origin.x, screen.y - root_origin.y};
      }
    }
  }

  View* under = exited ? nullptr : view_at(root, root->convert_from_window(at));
  // The hooks may remove views (NewGUI): then the view under the mouse is
  // looked up anew, in a root that is still there.
  const std::uint64_t detached = views_detached_;
  if (what == msg_mouse_moved) {
    mouse_moved_for_tool_tip(screen);
    // the cursor of the view under the mouse, also while another one
    // gets the events (Haiku's Window::MouseMoved())
    update_cursor(under);
  }

  switch (what) {
    case msg_mouse_down:
      mouse_down_to_views(buttons.value_or(1), under, screen);
      break;
    case msg_mouse_up:
      mouse_up_to_views(buttons.value_or(0), under, screen);
      break;
    case msg_mouse_moved:
      check_tool_tip_owner(under);
      if (mouse_moved_to_capture(under, screen, exited)) {
        break;
      }
      if (views_detached_ != detached) {
        under = exited || !is_surface_root(root)
                    ? nullptr
                    : view_at(root, root->convert_from_window(at));
      }
      mouse_moved_over(under, screen);
      break;
    default:
      break;
  }
}

namespace {

// NewGUI: whether the key opens a context menu: the Menu key, or Shift+F10
// (Windows and the Linux desktops do so).
bool opens_context_menu(std::int32_t key_code, ModifierFlags modifiers) {
  return key_code == keys::menu_key_code ||
         (key_code == keys::f10_key_code && modifiers.has(Modifier::shift) &&
          !modifiers.has_any(Modifier::command | Modifier::control |
                             Modifier::option));
}

}  // namespace

// Opens the context menu of the focus view or of a parent: false if none
// opened one.
bool Window::focus_context_menu() {
  for (View* view = focus_; view != nullptr; view = view->parent()) {
    const gfx::Rect bounds = view->bounds();
    if (view->context_menu_requested(
            {(bounds.x0 + bounds.x1) / 2, (bounds.y0 + bounds.y1) / 2})) {
      return true;
    }
  }
  return false;
}

void Window::key_event(Message* message) {
  // NewGUI: what the key needs is read here, before the first hook, and the
  // typed text is copied. A hook may take the current message
  // (detach_current_message()), which is its own then, and destroy it:
  // \a message is not read further down, also not for the views that hear
  // the key after the focus view.
  const std::uint32_t what = message->what;
  const std::string bytes(message->get_string("bytes", ""));
  const auto modifiers = ModifierFlags::from_raw(
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0)));
  const std::int32_t key_code = message->get_int32("key", 0);
  // A key hides a tooltip that is not sticky (Haiku's ToolTipView::KeyDown()).
  if (what == msg_key_down && tool_tip_ != nullptr) {
    tool_tip_->key_down();
  }
  // While menus are open, their tracking gets the keys first.
  if (menu_tracking_ != nullptr && menu_tracking_->track_key(what, bytes)) {
    return;
  }
  // Then the window's own keys (Haiku's _HandleKeyDown()).
  if (what == msg_key_down && handle_key_down(bytes, modifiers)) {
    return;
  }
  // NewGUI: the Menu key, or Shift+F10, opens the context menu of the
  // focus view or of a parent (Windows and the Linux desktops do so)
  if (what == msg_key_down && focus_ != nullptr &&
      opens_context_menu(key_code, modifiers) && focus_context_menu()) {
    return;
  }
  if (what == msg_key_down && bytes == "\t" &&
      modifiers.has(Modifier::option)) {
    // Option+Tab navigates even out of views that use Tab themselves.
    keyboard_navigation();
    return;
  }
  // The default button hears Enter without modifiers, as in Haiku's
  // _DetermineTarget(); not while the focus is in a popup, which in Haiku
  // would be a window of its own, without the default button.
  if (default_button_ != nullptr && !in_popup(focus_) && bytes.size() == 1 &&
      bytes[0] == keys::enter &&
      !modifiers.has_any(Modifier::shift | Modifier::command |
                         Modifier::control | Modifier::option)) {
    if (what == msg_key_down) {
      default_button_->key_down(bytes);
    } else {
      default_button_->key_up(bytes);
    }
    return;
  }
  key_to_views(what, bytes);
}

// The key to the focus view, then to the views that hear keys besides it;
// without a focus the window navigates, as Haiku's MessageReceived().
void Window::key_to_views(std::uint32_t what, std::string_view bytes) {
  // set_mouse_event_mask(EventMask::keyboard) while the buttons are down, and
  // set_event_mask(EventMask::keyboard): they hear the key besides the focus
  const auto to_listener = [what, bytes](View& view) {
    if (what == msg_key_down) {
      view.key_down(bytes);
    } else {
      view.key_up(bytes);
    }
  };
  if (focus_ == nullptr) {
    if (what == msg_key_down) {
      keyboard_navigation();
    }
  } else if (what == msg_key_down) {
    focus_->key_down(bytes);
  } else {
    focus_->key_up(bytes);
  }
  // after the focus; the hook may have removed them
  if (key_capture_ != nullptr && key_capture_ != focus_ &&
      std::ranges::find(key_listeners_, key_capture_) == key_listeners_.end()) {
    to_listener(*key_capture_);
  }
  to_listeners(key_listeners_, focus_, to_listener);
}

void Window::keyboard_navigation() {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69).
  const Message* message = current_message();
  if (message == nullptr || message->get_string("bytes", "") != "\t") {
    return;
  }
  const auto modifiers = ModifierFlags::from_raw(
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0)));
  const ViewFlags jump_groups = modifiers.has(Modifier::option)
                                    ? ViewFlags(ViewFlag::navigable_jump)
                                    : ViewFlags(ViewFlag::navigable);
  View* next_focus = modifiers.has(Modifier::shift)
                         ? find_previous_navigable(focus_, jump_groups)
                         : find_next_navigable(focus_, jump_groups);
  if (next_focus != nullptr && next_focus != focus_) {
    next_focus->make_focus(true);
  }
}

namespace {

// NewGUI: the root of the surface of \a focus, where the navigation goes
// round: the window's root view \a root, or a popup's when the focus is in
// one (in Haiku a popup is a window of its own); \a root without a focus.
View* navigation_top(View* focus, View* root) {
  if (focus == nullptr) {
    return root;
  }
  View* top = focus;
  while (top->parent() != nullptr) {
    top = top->parent();
  }
  return top;
}

}  // namespace

View* Window::find_next_navigable(View* focus, ViewFlags flags) const {
  // Ported from Haiku: the next view in depth-first order, wrapping
  // around at navigation_top() (the root view, or a popup's root while
  // the focus is in a popup).
  View* const top = navigation_top(focus, root_.get());
  if (focus == nullptr) {
    focus = top;
  }
  View* next_focus = focus;
  while (true) {
    if (next_focus->child_at(0) != nullptr) {
      next_focus = next_focus->child_at(0);
    } else if (next_focus->next_sibling() != nullptr) {
      next_focus = next_focus->next_sibling();
    } else {
      // go to the nearest parent with a next sibling
      while (next_focus->next_sibling() == nullptr &&
             next_focus->parent() != nullptr) {
        next_focus = next_focus->parent();
      }
      if (next_focus == top) {
        // if we started with the top view, we traversed the whole
        // tree already
        if (next_focus == focus) {
          return nullptr;
        }
        next_focus = next_focus->child_at(0);
      } else {
        next_focus = next_focus->next_sibling();
      }
    }
    if (next_focus == focus || next_focus == nullptr) {
      return nullptr;
    }
    if (!next_focus->is_hidden() && next_focus->flags().has_any(flags)) {
      return next_focus;
    }
  }
}

View* Window::find_previous_navigable(View* focus, ViewFlags flags) const {
  View* const top = navigation_top(focus, root_.get());
  if (focus == nullptr) {
    focus = top;
  }
  View* previous_focus = focus;
  while (true) {
    if (previous_focus->previous_sibling() != nullptr) {
      // find the last child in the previous sibling
      previous_focus = last_view_child(previous_focus->previous_sibling());
    } else {
      previous_focus = previous_focus->parent();
      // NewGUI: without a focus the walk starts at the last view (Haiku
      // returns NULL); back at the top view, it went through the whole
      // tree then, as in find_next_navigable()
      if (previous_focus == top && focus == top) {
        return nullptr;
      }
      if (previous_focus == top || previous_focus == nullptr) {
        previous_focus = last_view_child(top);
      }
    }
    if (previous_focus == focus || previous_focus == nullptr) {
      return nullptr;
    }
    if (!previous_focus->is_hidden() &&
        previous_focus->flags().has_any(flags)) {
      return previous_focus;
    }
  }
}

View* Window::last_view_child(View* parent) {
  while (true) {
    const std::int32_t count = parent->count_children();
    if (count == 0) {
      return parent;
    }
    parent = parent->child_at(count - 1);
  }
}

void Window::get_accessible_info(accessibility::AccessibleInfo* info) const {
  if (info == nullptr) {
    return;
  }
  const bool modal = feel_ == WindowFeel::modal_app;
  info->role = modal ? accessibility::AccessibleRole::dialog
                     : accessibility::AccessibleRole::window;
  info->name = title_;
  if (modal) {
    info->states |= accessibility::AccessibleState::modal;
  }
}

void Window::announce(std::string_view text,
                      accessibility::AccessibleLive live) {
  Message message(accessibility::announce);
  (void)message.add_string("text", text);
  (void)message.add_int32("live", static_cast<std::int32_t>(live));
  (void)post_message(message);
}

namespace {

// The nodes of the items of \a view, whose node is at \a index and has the
// id \a token; \a offset moves a popup's views into window coordinates.
void add_accessible_items(accessibility::AccessibleTree& tree, const View& view,
                          std::uint64_t token, std::size_t index,
                          gfx::Point offset) {
  std::vector<accessibility::AccessibleItem> items;
  view.get_accessible_items(&items);
  // where each item's node is, for the items that lie in it
  std::vector<std::size_t> item_nodes;
  item_nodes.reserve(items.size());
  for (std::size_t i = 0; i < items.size(); i++) {
    accessibility::AccessibleNode item;
    item.id = (token << 32) | (static_cast<std::uint64_t>(i) + 1);
    item.info = std::move(items[i].info);
    item.bounds = view.convert_to_window(items[i].frame)
                      .offset_by_copy(offset.x, offset.y);
    const std::optional<std::int32_t> in = items[i].parent;
    const std::size_t parent_node =
        in.has_value() && *in >= 0 && std::cmp_less(*in, i)
            ? item_nodes[static_cast<std::size_t>(*in)]
            : index;
    tree.nodes[parent_node].children.push_back(item.id);
    item_nodes.push_back(tree.nodes.size());
    tree.nodes.push_back(std::move(item));
  }
}

}  // namespace

// The children of \a view in \a tree, under the node at \a parent.
void Window::add_accessible_children(accessibility::AccessibleTree& tree,
                                     const View* view, std::size_t parent,
                                     gfx::Point offset) {
  for (std::int32_t i = 0; i < view->count_children(); i++) {
    add_accessible_view(tree, view->child_at(i), parent, offset);
  }
}

// \a view in \a tree, if shown: a node if its role is not none, its items
// first; \a offset moves a popup's views into window coordinates.
void Window::add_accessible_view(accessibility::AccessibleTree& tree,
                                 const View* view, std::size_t parent,
                                 gfx::Point offset) {
  if (view == nullptr || view->is_hidden()) {
    return;
  }
  accessibility::AccessibleNode node;
  view->get_accessible_info(&node.info);
  if (node.info.role == accessibility::AccessibleRole::none) {
    add_accessible_children(tree, view, parent, offset);
    return;
  }
  const auto token =
      static_cast<std::uint64_t>(static_cast<const Handler*>(view)->token_);
  node.id = token;
  node.bounds = view->convert_to_window(view->bounds())
                    .offset_by_copy(offset.x, offset.y);
  tree.nodes[parent].children.push_back(node.id);
  const std::size_t index = tree.nodes.size();
  tree.nodes.push_back(std::move(node));
  add_accessible_items(tree, *view, token, index, offset);
  add_accessible_children(tree, view, index, offset);
}

// The open menus (not tooltips) in \a tree, where they are on the screen.
void Window::add_accessible_menus(accessibility::AccessibleTree& tree) const {
  const gfx::Point origin = surface_origin(nullptr);
  for (const std::unique_ptr<PopupSurface>& popup : popups_) {
    // a menu in its frame (MenuFrame), not a tooltip
    bool menu = false;
    for_each_view(popup->root.get(), [&](View* view) {
      menu = menu || dynamic_cast<const widgets::Menu*>(view) != nullptr;
    });
    if (!menu) {
      continue;
    }
    const gfx::Point at = surface_origin(popup->root.get());
    add_accessible_view(tree, popup->root.get(), 0,
                        {at.x - origin.x, at.y - origin.y});
  }
}

// The focus of \a tree: the node of the focus view or of a parent, or an
// item of it that has the focus itself (a table's focus row).
void Window::find_accessible_focus(accessibility::AccessibleTree& tree) const {
  for (const View* view = focus_; view != nullptr; view = view->parent()) {
    const auto id =
        static_cast<std::uint64_t>(static_cast<const Handler*>(view)->token_);
    if (tree.find(id) != nullptr) {
      tree.focus = id;
      break;
    }
  }
  if (tree.focus != tree.nodes.front().id) {
    for (const accessibility::AccessibleNode& node : tree.nodes) {
      if (node.id >> 32 == tree.focus &&
          node.info.states.has(accessibility::AccessibleState::focused)) {
        tree.focus = node.id;
        break;
      }
    }
  }
}

// The focus of \a tree while menus are tracked, the selected item of the
// innermost menu, and the focused state on the focus alone.
void Window::mark_accessible_focus(accessibility::AccessibleTree& tree) const {
  if (menu_tracking_ != nullptr) {
    for (const accessibility::AccessibleNode& node : tree.nodes) {
      if (node.info.role == accessibility::AccessibleRole::menu_item &&
          node.info.states.has(accessibility::AccessibleState::selected)) {
        tree.focus = node.id;
      }
    }
  }
  // only the focus is focused, while the window is active
  for (accessibility::AccessibleNode& node : tree.nodes) {
    if (is_active() && node.id == tree.focus && &node != &tree.nodes.front()) {
      node.info.states |= accessibility::AccessibleState::focused;
    } else {
      node.info.states.clear(accessibility::AccessibleState::focused);
    }
  }
}

accessibility::AccessibleTree Window::get_accessible_tree() const {
  accessibility::AccessibleTree tree;
  accessibility::AccessibleNode window;
  window.id =
      static_cast<std::uint64_t>(static_cast<const Handler*>(this)->token_);
  get_accessible_info(&window.info);
  window.bounds = {0, 0, frame_.width(), frame_.height()};
  tree.nodes.push_back(std::move(window));
  tree.focus = tree.nodes.front().id;

  if (root_ != nullptr) {
    add_accessible_children(tree, root_.get(), 0, {0, 0});
  }
  add_accessible_menus(tree);

  find_accessible_focus(tree);
  // the last announcement: a node of its own, new for each one
  if (!announcement_.empty()) {
    accessibility::AccessibleNode announcement;
    announcement.id = (tree.nodes.front().id << 32) | announcements_;
    announcement.info.role = accessibility::AccessibleRole::label;
    announcement.info.name = announcement_;
    announcement.info.live = announcement_live_;
    announcement.bounds = {0, 0, 0, 0};
    tree.nodes.front().children.push_back(announcement.id);
    tree.nodes.push_back(std::move(announcement));
  }

  mark_accessible_focus(tree);
  return tree;
}

View* Window::view_with_token(std::int32_t token) const {
  View* found = nullptr;
  const auto match = [&](View* view) {
    if (static_cast<const Handler*>(view)->token_ == token) {
      found = view;
    }
  };
  for_each_view(root_.get(), match);
  // and the views of open popups (menus)
  for (const std::unique_ptr<PopupSurface>& popup : popups_) {
    for_each_view(popup->root.get(), match);
  }
  return found;
}

// accessible_action: an action of assistive technology for a view.
void Window::accessible_action(Message* message) {
  const details::DispatchedMessage dispatched(this, message);
  const std::int64_t node = message->get_int64("node", 0);
  const auto action = static_cast<accessibility::AccessibleAction>(
      message->get_int32("action", 0));
  std::expected<void, Error> result;
  // a view's token, or its token times 2^32 plus one of its items' index + 1
  const auto id = static_cast<std::uint64_t>(node);
  const std::uint64_t token = id >> 32 != 0 ? id >> 32 : id;
  const auto item =
      static_cast<std::int64_t>(id >> 32 != 0 ? (id & 0xffffffffU) : 0) - 1;
  View* view =
      node > 0 && token <= static_cast<std::uint64_t>(
                               std::numeric_limits<std::int32_t>::max())
          ? view_with_token(static_cast<std::int32_t>(token))
          : nullptr;
  if (view == nullptr) {
    result = failure(ErrorCode::not_found, "no view is that node");
  } else if (item >= 0) {
    result = view->perform_accessible_item_action(
        static_cast<std::int32_t>(item), action, *message);
  } else {
    result = view->perform_accessible_action(action, *message);
  }
  // what changed reaches assistive technology at the next update, also
  // when nothing is drawn anew (a selection without the focus)
  schedule_update();
  // a message that the action's hook took is answered by whoever has it
  if (!dispatched.taken() && message->is_source_waiting()) {
    details::send_scripting_reply(*message, Message(msg_reply), result);
  }
}

std::vector<Messenger> Window::windows() {
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  std::vector<Messenger> windows;
  windows.reserve(registry.windows.size());
  for (const WindowRecord& record : registry.windows) {
    windows.push_back(record.messenger);
  }
  return windows;
}

std::vector<details::WindowEntry> details::window_entries() {
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  std::vector<details::WindowEntry> entries;
  entries.reserve(registry.windows.size());
  for (const WindowRecord& record : registry.windows) {
    entries.push_back({record.messenger, record.title, record.serial});
  }
  return entries;
}

std::uint64_t details::next_window_serial() {
  WindowRegistry& registry = window_registry();
  const std::scoped_lock lock(registry.lock);
  return registry.next_serial;
}

std::uint64_t details::WindowAccess::serial(const Window& window) {
  return window.serial_;
}

float details::WindowAccess::scale(const Window& window) {
  return window.scale_;
}

std::int32_t details::WindowAccess::popup_index(const Window& window,
                                                const Handler* handler) {
  for (std::size_t i = 0; i < window.popups_.size(); i++) {
    if (window.popups_[i].get() == handler) {
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

namespace {

// Whether what \a receiver hears of the keyboard is kept out of recordings:
// it, or a view it is in, is View::is_input_private(), or a text view that
// hides typing.
bool keeps_typing_private(const View* receiver) {
  for (const View* view = receiver; view != nullptr; view = view->parent()) {
    if (view->is_input_private()) {
      return true;
    }
    if (const auto* text = dynamic_cast<const widgets::TextView*>(view);
        text != nullptr && text->is_typing_hidden()) {
      return true;
    }
  }
  return false;
}

}  // namespace

bool details::WindowAccess::masks_input(const Window& window) {
  // Every view that hears a key counts (key_to_views()), not the focus
  // alone: a private view gets the same characters through
  // set_event_mask() or set_mouse_event_mask() with EventMask::keyboard.
  return keeps_typing_private(window.current_focus()) ||
         keeps_typing_private(window.key_capture_) ||
         std::ranges::any_of(window.key_listeners_, keeps_typing_private);
}

void details::post_to_windows(std::uint32_t what) {
  std::vector<Messenger> windows;
  {
    WindowRegistry& registry = window_registry();
    const std::scoped_lock lock(registry.lock);
    windows.reserve(registry.windows.size());
    for (const WindowRecord& record : registry.windows) {
      windows.push_back(record.messenger);
    }
  }
  for (const Messenger& window : windows) {
    (void)window.send_message(what);
  }
}

void Window::resized(float width, float height, float scale) {
  const bool sized = width != frame_.width() || height != frame_.height();
  const bool scaled = scale != scale_;
  if (!sized && !scaled) {
    return;
  }
  frame_ = {frame_.x0, frame_.y0, frame_.x0 + width, frame_.y0 + height};
  publish_place(false);
  scale_ = scale > 0 ? scale : 1;
  surface_.reset();
  if (sized) {
    root_->resize_to(width, height);
    frame_resized(width, height);
  }
  if (scaled) {
    for_each_view(root_.get(), [](View* view) { view->invalidate(); });
  }
  add_dirty(bounds());
}

// The window with NewGUI's frame: \a content inside it.
gfx::Rect Window::platform_frame(gfx::Rect content) const {
  if (decorator_ == nullptr) {
    return content;
  }
  const gfx::Rect bounds = decorator_->bounds();
  return {content.x0 + bounds.x0, content.y0 + bounds.y0,
          content.x0 + bounds.x1, content.y0 + bounds.y1};
}

// The content's left top corner in the window, (0, 0) without NewGUI's frame.
gfx::Point Window::content_offset() const {
  if (decorator_ == nullptr) {
    return {0, 0};
  }
  const gfx::Rect bounds = decorator_->bounds();
  return {-bounds.x0, -bounds.y0};
}

// A position of the window system (in the window) in the content's
// coordinates.
void Window::to_content(Message* message) const {
  if (decorator_ == nullptr || !message->has_point("where")) {
    return;
  }
  const gfx::Point offset = content_offset();
  const gfx::Point where = message->get_point("where", {0, 0});
  (void)message->replace_point("where",
                               {where.x - offset.x, where.y - offset.y});
}

// The frame changed (its size, title, focus or a button): it is drawn
// anew, and the window system hears where the content lies.
void Window::frame_changed() {
  if (decorator_ == nullptr) {
    return;
  }
  frame_dirty_ = true;
  main_update_wanted_ = true;
  if (platform_window_ != nullptr) {
    platform::extension::WindowFrameLayout layout;
    layout.content_offset = content_offset();
    layout.content_size = {frame_.width(), frame_.height()};
    const gfx::Point offset = layout.content_offset;
    const auto moved = [offset](const gfx::Rect& area) {
      return gfx::Rect{area.x0 + offset.x, area.y0 + offset.y,
                       area.x1 + offset.x, area.y1 + offset.y};
    };
    for (const gfx::Rect& area : decorator_->footprint()) {
      layout.shape.push_back(moved(area));
    }
    // the mouse only on the frame and the content, not on a shadow
    // around them (18.16)
    layout.input = layout.shape;
    layout.input.push_back(moved({0, 0, frame_.width(), frame_.height()}));
    // for a window system that moves and resizes by itself (Wayland):
    // the buttons for the window, the corner resizes, the rest moves
    using Region = look::WindowDecorator::Region;
    for (const Region region :
         {Region::close_button, Region::zoom_button, Region::minimize_button}) {
      const gfx::Rect button = decorator_->button_rect(region);
      if (button.x1 > button.x0 && button.y1 > button.y0) {
        layout.areas.push_back(
            {moved(button), platform::extension::WindowFrameHit::normal});
      }
    }
    if (const gfx::Rect corner = decorator_->resize_rect();
        corner.x1 > corner.x0 && corner.y1 > corner.y0) {
      layout.areas.push_back(
          {moved(corner),
           platform::extension::WindowFrameHit::resize_bottom_right});
    }
    // NewGUI (18.9): the borders and corners that resize, before the
    // frame's parts that move
    if (decorator_->is_resizable()) {
      for (const look::WindowDecorator::ResizeArea& area :
           decorator_->resize_areas()) {
        if (const std::optional<platform::extension::WindowFrameHit> hit =
                resize_hit(area.region)) {
          layout.areas.push_back({moved(area.rect), *hit});
        }
      }
    }
    for (const gfx::Rect& area : layout.shape) {
      layout.areas.push_back({area, platform::extension::WindowFrameHit::move});
    }
    platform_window_->set_frame_layout(layout);
  }
  schedule_update();
}

// \a content inside NewGUI's frame, as the window shows them.
gfx::DisplayListRef Window::with_frame(const gfx::DisplayListRef& content,
                                       const DrawEnvironment& environment) {
  const gfx::Rect outer =
      platform_frame({0, 0, frame_.width(), frame_.height()});
  const gfx::Point offset = content_offset();
  gfx::Canvas canvas({0, 0, outer.width(), outer.height()});
  look::DrawContext context{.canvas = canvas,
                            .caps = environment.caps,
                            .palette = environment.palette,
                            .text = environment.text,
                            .scale = environment.scale};
  canvas.save();
  canvas.translate(offset.x, offset.y);
  decorator_->draw(context);
  canvas.restore();
  if (content != nullptr) {
    // the content leaves out what the frame covers (a document window's
    // resize knob), as Haiku's footprint does
    canvas.save();
    if (const gfx::Rect cutout = decorator_->content_cutout();
        cutout.x1 > cutout.x0) {
      canvas.clip_out_rect({cutout.x0 + offset.x, cutout.y0 + offset.y,
                            cutout.x1 + offset.x, cutout.y1 + offset.y});
    }
    // NewGUI: cut to the frame's rounded corners (18.16)
    if (const gfx::RRect shape = decorator_->content_shape();
        !shape.rect.is_empty()) {
      canvas.clip_rrect(
          {.rect = {shape.rect.x0 + offset.x, shape.rect.y0 + offset.y,
                    shape.rect.x1 + offset.x, shape.rect.y1 + offset.y},
           .radii = shape.radii});
    }
    canvas.draw_list(content, offset);
    canvas.restore();
  }
  return canvas.finish();
}

namespace {

// The name of a part of the frame, for the trace (NGUI_TRACE_FRAME). A
// switch without a default, so that the compiler reports a part that has no
// name here (-Wswitch).
const char* frame_region_name(look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  switch (region) {
    case Region::none:
      return "none";
    case Region::title_bar:
      return "title bar";
    case Region::close_button:
      return "close button";
    case Region::zoom_button:
      return "zoom button";
    case Region::minimize_button:
      return "minimize button";
    case Region::left_border:
      return "left border";
    case Region::right_border:
      return "right border";
    case Region::top_border:
      return "top border";
    case Region::bottom_border:
      return "bottom border";
    case Region::left_top_corner:
      return "left top corner";
    case Region::left_bottom_corner:
      return "left bottom corner";
    case Region::right_top_corner:
      return "right top corner";
    case Region::right_bottom_corner:
      return "right bottom corner";
  }
  // a value outside the enumeration, only possible through a cast
  return "unknown";
}

// The borders a resize by the borders moves: those nearest to where it was
// pressed.
struct ResizedBorders {
  bool left = false;
  bool right = false;
  bool top = false;
  bool bottom = false;
};

// The borders nearest to \a region, the part of the frame pressed.
ResizedBorders resized_borders(look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  ResizedBorders borders;
  borders.left = region == Region::left_border ||
                 region == Region::left_top_corner ||
                 region == Region::left_bottom_corner;
  borders.right = region == Region::right_border ||
                  region == Region::right_top_corner ||
                  region == Region::right_bottom_corner;
  borders.top =
      region == Region::top_border || region == Region::title_bar ||
      region == Region::close_button || region == Region::zoom_button ||
      region == Region::minimize_button || region == Region::left_top_corner ||
      region == Region::right_top_corner;
  borders.bottom = region == Region::bottom_border ||
                   region == Region::left_bottom_corner ||
                   region == Region::right_bottom_corner;
  return borders;
}

// The region of the first resize area of \a decorator that contains
// \a where, if one does.
std::optional<look::WindowDecorator::Region> resize_area_at(
    const look::WindowDecorator& decorator, gfx::Point where) {
  for (const look::WindowDecorator::ResizeArea& area :
       decorator.resize_areas()) {
    if (area.rect.contains(where)) {
      return area.region;
    }
  }
  return std::nullopt;
}

// The resize cursor (a StandardCursor) where \a decorator resizes, if it
// does at \a where.
std::optional<std::uint8_t> frame_resize_cursor(
    const look::WindowDecorator& decorator, gfx::Point where) {
  if (const auto region = resize_area_at(decorator, where);
      region.has_value()) {
    return static_cast<std::uint8_t>(resize_cursor(*region));
  }
  if (decorator.resize_rect().contains(where)) {
    return static_cast<std::uint8_t>(
        resize_cursor(look::WindowDecorator::Region::right_bottom_corner));
  }
  return std::nullopt;
}

}  // namespace

// DefaultWindowBehaviour::MouseDown(): the action of the primary button on
// \a region of \a decorator.
Window::FrameTracking::Action Window::FrameTracking::primary_action(
    const look::WindowDecorator& decorator,
    look::WindowDecorator::Region region, std::uint32_t modifiers) {
  using Region = look::WindowDecorator::Region;
  switch (region) {
    case Region::title_bar:
      // tab sliding in any case if either shift key is held down
      if ((modifiers & static_cast<std::uint32_t>(Modifier::shift)) != 0) {
        return Action::slide_tab;
      }
      break;
    case Region::close_button:
      if (decorator.is_closable()) {
        return Action::button;
      }
      break;
    case Region::zoom_button:
      if (decorator.is_zoomable()) {
        return Action::button;
      }
      break;
    case Region::minimize_button:
      if (decorator.is_minimizable()) {
        return Action::button;
      }
      break;
    case Region::right_bottom_corner:
      if (decorator.is_resizable()) {
        return Action::resize;
      }
      break;
    default:
      break;
  }
  return Action::drag;
}

// The window resized by the borders nearest to where the frame was
// pressed, by \a dx, \a dy since then (frame_tracking_).
void Window::resize_by_borders(float dx, float dy) {
  // not read after move_to() or resize_to(): a hook may drop the frame
  // (the invariant at set_look())
  const FrameTracking& tracking = *frame_tracking_;
  const ResizedBorders borders = resized_borders(tracking.region);
  float width = tracking.frame.width();
  float height = tracking.frame.height();
  if (borders.left) {
    width -= dx;
  } else if (borders.right) {
    width += dx;
  }
  if (borders.top) {
    height -= dy;
  } else if (borders.bottom) {
    height += dy;
  }
  width = std::clamp(width, min_size_.w, max_size_.w);
  height = std::clamp(height, min_size_.h, max_size_.h);
  const float x = borders.left ? tracking.frame.x1 - width : tracking.frame.x0;
  const float y = borders.top ? tracking.frame.y1 - height : tracking.frame.y0;
  if (x != frame_.x0 || y != frame_.y0) {
    move_to({x, y});
  }
  resize_to(width, height);
}

// The mouse moved while the frame tracks it: the window moves or resizes,
// the tab slides, or a pressed button shows whether the mouse is on it.
void Window::frame_tracking_moved(gfx::Point where, gfx::Point screen) {
  using Action = FrameTracking::Action;
  // not read after move_to(), resize_to() or resize_by_borders(): a hook may
  // drop the frame (the invariant at set_look())
  FrameTracking const& tracking = *frame_tracking_;
  const float dx = screen.x - tracking.start.x;
  const float dy = screen.y - tracking.start.y;
  switch (tracking.action) {
    case Action::drag:
      move_to({tracking.frame.x0 + dx, tracking.frame.y0 + dy});
      break;
    case Action::resize:
      resize_to(tracking.frame.width() + dx, tracking.frame.height() + dy);
      break;
    case Action::resize_border:
      resize_by_borders(dx, dy);
      break;
    case Action::slide_tab:
      if (decorator_->set_tab_location(tracking.tab_offset + dx)) {
        frame_changed();
      }
      break;
    case Action::button: {
      const bool inside = decorator_->region_at(where) == tracking.region;
      if (inside != decorator_->is_pressed(tracking.region)) {
        decorator_->set_pressed(tracking.region, inside);
        frame_changed();
      }
      break;
    }
  }
}

// The buttons are up while the frame tracks the mouse: the tracking ends,
// a pressed button acts.
void Window::frame_tracking_released() {
  using Region = look::WindowDecorator::Region;
  using Action = FrameTracking::Action;
  std::unique_ptr<FrameTracking> ended = std::move(frame_tracking_);
  details::frame_trace(std::format("release: content {} x {} at ({}, {})",
                                   frame_.width(), frame_.height(), frame_.x0,
                                   frame_.y0));
  if (ended->action == Action::button &&
      decorator_->is_pressed(ended->region)) {
    decorator_->set_pressed(ended->region, false);
    frame_changed();
    if (ended->region == Region::close_button) {
      // the user's request, as the window system's close event
      Message quit(msg_quit_requested);
      (void)quit.add_int64("when", Clock::get_default().now().count());
      (void)quit.add_bool(user_close_field, true);
      (void)post_message(quit, this);
    } else if (ended->region == Region::zoom_button) {
      zoom();
    } else if (ended->region == Region::minimize_button) {
      minimize(true);
    }
  }
}

// The mouse moved over the frame, nothing pressed on it: the part under the
// mouse, and the resize cursor where it resizes.
void Window::frame_mouse_moved(const Message& message, gfx::Point where) {
  using Region = look::WindowDecorator::Region;
  // NewGUI: the part of the frame under the mouse, for frames that
  // show their buttons then (macOS); the views hear the move as well
  const bool exited = message.get_bool("be:exited", false);
  const Region hover = exited ? Region::none : decorator_->region_at(where);
  if (hover != decorator_->hover()) {
    if (details::frame_trace_on()) {
      details::frame_trace(std::format("hover ({}, {}): {}", where.x, where.y,
                                       frame_region_name(hover)));
    }
    decorator_->set_hover(hover);
    frame_changed();
  }
  // NewGUI (18.9): the resize cursor where the frame resizes, also where
  // the window system does not show its own (SDL under macOS); the
  // cursor of the views elsewhere (update_cursor())
  std::optional<std::uint8_t> cursor;
  if (!exited && decorator_->is_resizable()) {
    cursor = frame_resize_cursor(*decorator_, where);
  }
  frame_cursor_ = cursor;
}

// The mouse pressed on the window: true if the frame takes it, and tracks
// the mouse then.
bool Window::frame_mouse_down(const Message& message, gfx::Point where,
                              gfx::Point screen) {
  using Region = look::WindowDecorator::Region;
  using Action = FrameTracking::Action;
  const Region region = decorator_->region_at(where);
  const auto buttons = message.get_int32("buttons", 1);

  // NewGUI (18.9): where the frame resizes by a border or corner with the
  // primary button, also beyond the parts region_at() names
  std::optional<Region> resizing;
  if ((buttons & 1) != 0 && decorator_->is_resizable()) {
    resizing = resize_area_at(*decorator_, where);
  }
  if (region == Region::none && !resizing.has_value()) {
    // beside the tab, where the window is transparent
    details::frame_trace(
        std::format("press ({}, {}) buttons {}: no part of the frame", where.x,
                    where.y, buttons));
    return !bounds().contains(where);
  }

  // DefaultWindowBehaviour::MouseDown(): the region's action
  const auto modifiers =
      static_cast<std::uint32_t>(message.get_int32("modifiers", 0));
  Action action = Action::drag;
  Region tracked_region = region;
  if (resizing.has_value()) {
    action = Action::resize_border;
    tracked_region = *resizing;
  } else if ((buttons & 1) != 0) {
    action = FrameTracking::primary_action(*decorator_, region, modifiers);
  } else if ((buttons & 2) != 0) {
    if (!decorator_->is_resizable()) {
      return true;
    }
    action = Action::resize_border;
  } else {
    return true;
  }

  // activate the window, except for resizing by the borders
  if (action != Action::resize_border && !active_) {
    activate();
  }

  if (details::frame_trace_on()) {
    details::frame_trace(std::format(
        "press ({}, {}) buttons {}: {}, {}{}", where.x, where.y, buttons,
        frame_region_name(region), FrameTracking::action_name(action),
        resizing.has_value() ? std::format(" (resize area: {})",
                                           frame_region_name(tracked_region))
                             : ""));
  }

  auto tracking = std::make_unique<FrameTracking>();
  tracking->action = action;
  tracking->region = tracked_region;
  tracking->start = screen;
  tracking->frame = frame_;
  tracking->tab_offset = decorator_->tab_offset();
  if (action == Action::button) {
    decorator_->set_pressed(region, true);
    frame_changed();
  }
  frame_tracking_ = std::move(tracking);
  return true;
}

// The mouse on NewGUI's frame (Haiku's DefaultWindowBehaviour): true if the
// frame takes \a message, false if it is for the views.
bool Window::frame_mouse(Message* message) {
  if (!message->has_point("where")) {
    return false;
  }
  const gfx::Point where = message->get_point("where", {0, 0});
  const gfx::Point screen = {where.x + frame_.x0, where.y + frame_.y0};

  if (frame_tracking_ != nullptr) {
    if (message->what == msg_mouse_moved) {
      frame_tracking_moved(where, screen);
      return true;
    }
    if (message->what == msg_mouse_up) {
      if (message->get_int32("buttons", 0) != 0) {
        return true;
      }
      frame_tracking_released();
      return true;
    }
    return true;
  }

  if (message->what == msg_mouse_moved) {
    frame_mouse_moved(*message, where);
    return false;
  }
  if (message->what != msg_mouse_down) {
    return false;
  }
  return frame_mouse_down(*message, where, screen);
}

// The platform renders the frame (phase G): the content's list goes to it,
// with NewGUI's frame around it.
void Window::present_main_list(const gfx::extension::Caps& caps,
                               const text::TextSystem& text) {
  const DrawEnvironment environment{
      .caps = caps, .palette = palette_, .text = text, .scale = scale_};
  last_frame_ = with_tracking(root_->record_tree(environment));
  frame_count_++;
  if (decorator_ != nullptr) {
    // NewGUI's frame around the content, on a transparent window
    (void)platform_window_->present_list(with_frame(last_frame_, environment),
                                         gfx::Color{0, 0, 0, 0});
  } else {
    (void)platform_window_->present_list(
        last_frame_, palette_.get(look::ColorRole::panel_background));
  }
  dirty_.clear();
  frame_dirty_ = false;
}

// Makes the surface of the whole window, with NewGUI's frame, all of it to
// be drawn; false if the backend has none.
bool Window::create_main_surface() {
  gfx::extension::NativeWindow native;
  if (platform_window_ != nullptr) {
    native = platform_window_->native();
  }
  const gfx::Rect outer = platform_frame(frame_);
  native.size = {outer.width(), outer.height()};
  native.scale = scale_;
  surface_ = backend_->create_window_surface(
      native, gfx::extension::SurfaceKind::cpu_raster);
  if (surface_ == nullptr) {
    return false;
  }
  frame_dirty_ = decorator_ != nullptr;
  // Workaround (GCC 13, -Warray-bounds): not `dirty_ = {bounds()}`. GCC 13,
  // the host compiler when this was written (2026-11-23), warned wrongly about
  // the bounds of the initializer list in optimized builds. Checked again on
  // 2026-12-19: GCC 13.3.0 accepts the short form in the preset `ci`; GCC 14
  // and the other presets were not tried. Remove once the short form builds
  // on every GCC of docs/TOOLSET.md, here and in the test
  // AccessibilityTest.EveryRoleHasAName, which has a copy.
  dirty_.clear();
  dirty_.push_back(bounds());
  return true;
}

// The surface's changed areas: with NewGUI's frame the content's moved by
// its offset, all of it when the frame changed.
std::vector<gfx::Rect> Window::surface_areas() const {
  std::vector<gfx::Rect> areas;
  if (decorator_ != nullptr) {
    const gfx::Rect outer = platform_frame(frame_);
    const gfx::Point offset = content_offset();
    if (frame_dirty_) {
      areas.emplace_back(0.0F, 0.0F, outer.width(), outer.height());
    } else {
      for (const gfx::Rect& rect : dirty_) {
        areas.emplace_back(rect.x0 + offset.x, rect.y0 + offset.y,
                           rect.x1 + offset.x, rect.y1 + offset.y);
      }
    }
  } else {
    areas = dirty_;
  }
  return areas;
}

// Rasters the content area, with NewGUI's frame, into the window's surface
// and presents it; false if there is no surface, or none any more after the
// views drew.
bool Window::draw_main_surface(const gfx::extension::Caps& caps,
                               const text::TextSystem& text) {
  if (surface_ == nullptr && !create_main_surface()) {
    return false;
  }

  const DrawEnvironment environment{
      .caps = caps, .palette = palette_, .text = text, .scale = scale_};
  last_frame_ = with_tracking(root_->record_tree(environment));
  // The views' draw() may change the window in a way that drops the surface
  // (a resize, new size limits, zoom(), another look, another backend
  // before the first frame). As for a popup, this frame ends here; the
  // next update draws the window as it is then. It is asked for here, since
  // not every such change asks for one itself.
  if (surface_ == nullptr) {
    main_update_wanted_ = true;
    schedule_update();
    return false;
  }
  add_fonts(text);
  frame_count_++;
  const std::vector<gfx::Rect> areas = surface_areas();
  // only those rastered anew, the surface keeps the rest (24.12)
  if (decorator_ != nullptr) {
    // NewGUI's frame around the content, on a transparent window
    backend_->begin_partial_frame(*surface_, gfx::Color{0, 0, 0, 0}, areas);
    backend_->render(*with_frame(last_frame_, environment), {0, 0});
  } else {
    backend_->begin_partial_frame(
        *surface_, palette_.get(look::ColorRole::panel_background), areas);
    backend_->render(*last_frame_, {0, 0});
  }
  backend_->end_frame(*surface_);

  if (platform_window_ != nullptr) {
    present(*platform_window_, *surface_, areas, scale_);
  }
  dirty_.clear();
  frame_dirty_ = false;
  return true;
}

void Window::update() {
  // A new cycle takes the look anew (L10).
  take_look();
  // Layout first, while the update is still pending: views it moves add
  // their areas to this frame instead of asking for another one.
  if (!root_->is_layout_valid()) {
    layout(false);
  }
  // the layout hooks may open or close popups (next_popup())
  std::vector<std::int32_t> laid_out;
  while (const PopupSurface* popup = next_popup(laid_out)) {
    View* const root = popup->root.get();
    if (!root->is_layout_valid()) {
      root->layout(false);
    }
  }
  update_pending_ = false;
  // disable_updates() or a view transaction: the frame waits, with its
  // areas, for enable_updates() or end_view_transaction()
  if (updates_disabled_ || in_view_transaction_) {
    update_deferred_ = true;
    return;
  }
  // The platform renders the frames itself (phase G, on the GPU): the
  // window hands over its list.
  const bool platform_draws =
      platform_window_ != nullptr && platform_window_->draws_lists();
  // NewGUI: a frame of the content area only if it needs one (not when
  // only a popup changed).
  const bool draw_main = main_update_wanted_ || frame_count_ == 0 ||
                         (!platform_draws && surface_ == nullptr);
  main_update_wanted_ = false;
  if (platform_window_ != nullptr && is_hidden()) {
    return;
  }
  if (backend_ == nullptr) {
    auto backend = gfx::BackendRegistry::get_default().create_preferred({});
    if (!backend.has_value()) {
      return;
    }
    backend_ = std::move(*backend);
  }
  // the application's way of blending (specification 24.1)
  backend_->set_blending(Application::blending());
  const text::TextSystem& text = text::TextSystem::get_default();
  const gfx::extension::Caps caps = backend_->capabilities();

  if (draw_main && platform_draws) {
    present_main_list(caps, text);
  } else if (draw_main) {
    if (!draw_main_surface(caps, text)) {
      return;
    }
  }

  // a draw() may open or close popups, its own too (next_popup()): the
  // popup behind one that closed itself is drawn in this frame as well
  std::vector<std::int32_t> drawn;
  while (PopupSurface* popup = next_popup(drawn)) {
    update_popup(*popup, caps, text);
  }
  update_accessibility();
  update_system_menu_bar();
}

// Passes the accessibility tree on to the platform when it changed, while
// assistive technology listens.
void Window::update_accessibility() {
  if (platform_window_ == nullptr ||
      !platform_window_->is_accessibility_active()) {
    accessible_tree_.reset();
    return;
  }
  accessibility::AccessibleTree tree = get_accessible_tree();
  if (accessible_tree_.has_value() && *accessible_tree_ == tree) {
    return;
  }
  if (decorator_ != nullptr) {
    // the platform's window has NewGUI's frame around the content
    accessibility::AccessibleTree in_window = tree;
    const gfx::Point offset = content_offset();
    for (accessibility::AccessibleNode& node : in_window.nodes) {
      node.bounds = {node.bounds.x0 + offset.x, node.bounds.y0 + offset.y,
                     node.bounds.x1 + offset.x, node.bounds.y1 + offset.y};
    }
    platform_window_->update_accessibility(in_window);
  } else {
    platform_window_->update_accessibility(tree);
  }
  accessible_tree_ = std::move(tree);
}

void Window::update_popup(PopupSurface& popup, const gfx::extension::Caps& caps,
                          const text::TextSystem& text) {
  if (popup.dirty.empty() && popup.surface != nullptr) {
    return;
  }
  const gfx::Rect frame = popup.root->frame();
  const gfx::Rect outer = popup.outer(frame);
  if (popup.surface == nullptr) {
    gfx::extension::NativeWindow native;
    if (popup.platform_window != nullptr) {
      native = popup.platform_window->native();
    }
    native.size = {outer.width(), outer.height()};
    native.scale = popup.scale;
    popup.surface = backend_->create_window_surface(
        native, gfx::extension::SurfaceKind::cpu_raster);
    if (popup.surface == nullptr) {
      return;
    }
    popup.dirty.clear();
    popup.dirty.emplace_back(0.0F, 0.0F, outer.width(), outer.height());
  }

  const DrawEnvironment environment{.caps = caps,
                                    .palette = palette_,
                                    .text = text,
                                    .scale = popup.scale,
                                    .materials = popup.material};
  // The views' draw() may close this popup, which destroys `popup`, and
  // open another one at its address: it is found again by its handler token,
  // which no other handler of the process gets. A draw() that resizes the
  // popup's view drops the surface; the update it asks for draws the popup.
  const std::int32_t token = static_cast<const Handler&>(popup).token_;
  const gfx::DisplayListRef recorded = popup.root->record_tree(environment);
  const bool still_open = std::ranges::any_of(
      popups_, [token](const std::unique_ptr<PopupSurface>& each) {
        return static_cast<const Handler&>(*each).token_ == token;
      });
  if (!still_open || popup.surface == nullptr) {
    return;
  }
  popup.last_frame = popup_list(recorded, {frame.width(), frame.height()},
                                popup.corner_radius);
  if (popup.has_shadow()) {
    // the look's shadow around the menu, the menu beside it (18.16)
    gfx::Canvas canvas({0, 0, outer.width(), outer.height()});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = palette_,
                              .text = text,
                              .scale = popup.scale};
    context.materials = popup.material;
    look().draw_menu_shadow(context, popup.inner(frame));
    canvas.draw_list(popup.last_frame, {popup.shadow.left, popup.shadow.top});
    popup.last_frame = canvas.finish();
  }
  add_fonts(text);
  // only the changed areas rastered anew (24.12); transparent beside a
  // menu's rounded corners and in its shadow (18.16)
  backend_->begin_partial_frame(
      *popup.surface,
      popup.corner_radius > 0 || popup.has_shadow() || popup.material
          ? gfx::Color{0, 0, 0, 0}
          : palette_.get(look::ColorRole::menu_background),
      popup.dirty);
  backend_->render(*popup.last_frame, {0, 0});
  backend_->end_frame(*popup.surface);

  if (popup.platform_window != nullptr) {
    present(*popup.platform_window, *popup.surface, popup.dirty, popup.scale);
  }
  popup.dirty.clear();
}

// The backend draws the glyph runs of the text system, so it needs its
// fonts: all of them for a new text system, then those it has loaded
// since (fallbacks found while recording the frame).
void Window::add_fonts(const text::TextSystem& text) {
  if (fonts_of_ != &text) {
    // another text system's fonts may have the same ids
    if (fonts_of_ != nullptr) {
      backend_->remove_fonts();
    }
    fonts_of_ = &text;
    fonts_added_ = 0;
  }
  const std::vector<text::FontFile> fonts = text.fonts();
  for (std::size_t i = fonts_added_; i < fonts.size(); i++) {
    (void)backend_->add_font(fonts[i].id, fonts[i].data, fonts[i].face_index);
  }
  fonts_added_ = fonts.size();
}

namespace {

// \a pixels of a CPU surface as a B_RGBA32 bitmap (B, G, R, A, not
// premultiplied), rounded as the test kit's Image::from_cpu_pixels().
std::expected<gfx::Bitmap, Error> bitmap_of(
    const gfx::extension::CpuPixels& pixels) {
  gfx::Bitmap bitmap({0, 0, static_cast<float>(pixels.width),
                      static_cast<float>(pixels.height)},
                     gfx::ColorSpace::rgba32);
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::out_of_range, "the snapshot is too large");
  }
  const bool bgra = pixels.format == gfx::extension::PixelFormat::bgra8_premul;
  const std::span<std::uint8_t> bits = bitmap.bits();
  const auto bytes_per_row = static_cast<std::size_t>(bitmap.bytes_per_row());
  const std::size_t row_bytes = static_cast<std::size_t>(pixels.width) * 4;
  for (std::size_t y = 0; std::cmp_less(y, pixels.height); y++) {
    const std::span<const std::byte> row =
        pixels.bytes.subspan(y * pixels.stride, row_bytes);
    const std::span<std::uint8_t> out =
        bits.subspan(y * bytes_per_row, row_bytes);
    for (std::size_t x = 0; x < row_bytes; x += 4) {
      const std::span<const std::byte> p = row.subspan(x, 4);
      const int alpha = static_cast<int>(p[3]);
      const auto straight = [alpha](std::byte value) {
        if (alpha == 0) {
          return std::uint8_t{0};
        }
        const int unpremultiplied =
            (static_cast<int>(value) * 255 + alpha / 2) / alpha;
        return static_cast<std::uint8_t>(std::min(unpremultiplied, 255));
      };
      const std::byte red = bgra ? p[2] : p[0];
      const std::byte blue = bgra ? p[0] : p[2];
      const std::span<std::uint8_t> q = out.subspan(x, 4);
      q[0] = straight(blue);
      q[1] = straight(p[1]);
      q[2] = straight(red);
      q[3] = static_cast<std::uint8_t>(alpha);
    }
  }
  return bitmap;
}

// A future that is ready with \a value.
template <typename T>
std::future<std::expected<T, Error>> ready(std::expected<T, Error> value) {
  std::promise<std::expected<T, Error>> promise;
  promise.set_value(std::move(value));
  return promise.get_future();
}

// The window whose loop runs on this thread if \a messenger targets it or
// one of its handlers, else nullptr. NewGUI: by the thread, not only while
// the window dispatches: its filters run on that thread before (finding 9
// of the defect analysis of 2026-12-06).
Window* own_window_of(const Messenger& messenger) {
  auto* const window = dynamic_cast<Window*>(details::looper_of_this_thread());
  if (window == nullptr) {
    return nullptr;
  }
  for (std::int32_t i = 0; i < window->count_handlers(); i++) {
    if (Messenger(window->handler_at(i)) == messenger) {
      return window;
    }
  }
  return nullptr;
}

// \a work's result, run on the thread of the window \a window: at once on
// its own thread; on a thread that serves work while it waits (the main
// thread) at once as well, after a wait that serves it; else from a thread
// of its own that waits for the window.
template <typename T>
std::future<std::expected<T, Error>> on_window_thread(
    const Messenger& window,
    std::function<std::expected<T, Error>(Window&)> work) {
  // NewGUI: waiting for the window's own thread would never end
  if (Window* own = own_window_of(window)) {
    return ready(work(*own));
  }
  const auto wait = [window, work = std::move(work)] {
    std::expected<T, Error> result =
        failure(ErrorCode::not_found, "the window is gone");
    auto ran = details::run_on_looper(
        window,
        [&](Looper& looper) {
          if (auto* target = dynamic_cast<Window*>(&looper)) {
            result = work(*target);
          }
        },
        infinite_timeout);
    if (!ran.has_value()) {
      return std::expected<T, Error>(std::unexpected(ran.error()));
    }
    return result;
  };
  // NewGUI: the window may need the main thread for its work (a GPU
  // window reads its frame there); a future the main thread waited for
  // would not serve that, the wait for the reply does (finding 8 of the
  // defect analysis of 2026-12-06, ADR-002)
  if (details::WaitingWork::current() != nullptr) {
    return ready(wait());
  }
  // The system may refuse a thread: an error like the looper's
  // (Looper::run()), in a future that is ready.
  try {
    return std::async(std::launch::async, wait);
  } catch (const std::system_error& error) {
    return ready(std::expected<T, Error>(failure(
        ErrorCode::out_of_memory,
        std::string("no thread to wait for the window: ") + error.what())));
  }
}

}  // namespace

// The member forms: at once on the window's thread, which for a window that
// does not run yet is the thread that made it (Handler::on_looper_thread());
// a window that does not run answers no message, so the Messenger form would
// report it as not found to that thread. From another thread as the
// Messenger form, also before the window runs.
std::future<std::expected<gfx::Bitmap, Error>> Window::snapshot(
    const SnapshotOptions& options) {
  if (on_looper_thread()) {
    return ready(take_snapshot(options, nullptr));
  }
  return snapshot(Messenger(this), options);
}

std::future<std::expected<gfx::Bitmap, Error>> Window::snapshot(
    const Messenger& window, const SnapshotOptions& options) {
  return on_window_thread<gfx::Bitmap>(window, [options](Window& target) {
    return target.take_snapshot(options, nullptr);
  });
}

std::future<std::expected<gfx::Bitmap, Error>> Window::capture_frame() {
  if (on_looper_thread()) {
    return ready(capture_frame_now());
  }
  return capture_frame(Messenger(this));
}

std::future<std::expected<gfx::Bitmap, Error>> Window::capture_frame(
    const Messenger& window) {
  return on_window_thread<gfx::Bitmap>(
      window, [](Window& target) { return target.capture_frame_now(); });
}

std::future<std::expected<gfx::DisplayListRef, Error>> Window::record(
    const SnapshotOptions& options) {
  if (on_looper_thread()) {
    return ready(record_for_export(options, nullptr));
  }
  return record(Messenger(this), options);
}

std::future<std::expected<gfx::DisplayListRef, Error>> Window::record(
    const Messenger& window, const SnapshotOptions& options) {
  return on_window_thread<gfx::DisplayListRef>(
      window, [options](Window& target) {
        return target.record_for_export(options, nullptr);
      });
}

// The window, or \a view and its children, recorded anew over the area of
// \a options with \a caps at \a scale, after pending layout and drawing
// (S1); on the panel background if \a background.
std::expected<gfx::DisplayListRef, Error> Window::record_display_list(
    const SnapshotOptions& options, View* view,
    const gfx::extension::Caps& caps, float scale, bool background) {
  // NewGUI: the pending frame and the layout run hooks of the views, which
  // may take \a view out of the window or destroy it. There is nothing of
  // this window to record then, and a view that is gone is not touched.
  const details::ViewWatch watch(view != nullptr ? view : root_.get());
  const auto gone = [this, view, &watch] {
    return view != nullptr && (watch.destroyed() || view->window() != this);
  };
  update_if_needed();
  if (gone()) {
    return failure(ErrorCode::invalid_argument, "the view left its window");
  }
  if (view != nullptr && !view->is_layout_valid()) {
    view->layout(false);
    if (gone()) {
      return failure(ErrorCode::invalid_argument, "the view left its window");
    }
  }

  // a view in a group on the group's surface (18.11)
  const look::Palette palette = view != nullptr ? view->palette() : palette_;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = palette,
                                    .text = text::TextSystem::get_default(),
                                    .scale = scale};
  View* root = view != nullptr ? view : root_.get();
  const gfx::Rect bounds = view != nullptr ? view->bounds() : this->bounds();
  const gfx::Rect area = options.area.value_or(bounds);
  if (!area.is_finite() || !(area.width() > 0) || !(area.height() > 0)) {
    return failure(ErrorCode::invalid_argument, "an empty area");
  }

  // The window as its frames have it, then its popups at their places on
  // the screen, each on its menu background.
  gfx::Canvas canvas({area.x0, area.y0, area.x1, area.y1});
  if (background) {
    canvas.fill_rect(
        area,
        gfx::Paint{.color = palette.get(look::ColorRole::panel_background)});
  }
  canvas.draw_list(root->record_tree(environment), {0, 0});
  if (view == nullptr && options.include_popups) {
    // what the list needs of the popup is taken before the drawing hooks,
    // which may close it or another one (next_popup())
    std::vector<std::int32_t> recorded;
    while (const PopupSurface* open = next_popup(recorded)) {
      const PopupSurface& popup = *open;
      const gfx::Rect frame = popup.root->frame();
      const gfx::Point at{frame.x0 - frame_.x0, frame.y0 - frame_.y0};
      const float radius = popup.corner_radius;
      if (popup.has_shadow()) {
        look::DrawContext context{.canvas = canvas,
                                  .caps = caps,
                                  .palette = palette,
                                  .text = text::TextSystem::get_default(),
                                  .scale = scale};
        look().draw_menu_shadow(
            context, {at.x, at.y, at.x + frame.width(), at.y + frame.height()});
      }
      canvas.fill_rrect(
          {.rect = {at.x, at.y, at.x + frame.width(), at.y + frame.height()},
           .radii = gfx::Radii::uniform(radius)},
          gfx::Paint{.color = palette_.get(look::ColorRole::menu_background)});
      const gfx::DisplayListRef list = popup.root->record_tree(environment);
      canvas.draw_list(
          popup_list(list, {frame.width(), frame.height()}, radius), at);
    }
  }
  return canvas.finish();
}

// The window, or \a view and its children, recorded for an export
// (specification 19): with the capabilities of the options' backend.
std::expected<gfx::DisplayListRef, Error> Window::record_for_export(
    const SnapshotOptions& options, View* view) {
  gfx::extension::Caps caps;
  if (!options.backend.empty() || backend_ == nullptr) {
    auto made =
        options.backend.empty()
            ? gfx::BackendRegistry::get_default().create_preferred({})
            : gfx::BackendRegistry::get_default().create(options.backend);
    if (!made.has_value()) {
      return std::unexpected(made.error());
    }
    caps = (*made)->capabilities();
  } else {
    caps = backend_->capabilities();
  }
  return record_display_list(options, view, caps,
                             options.scale > 0 ? options.scale : scale_, true);
}

// \a view and its children recorded for a print job: drawn anew while
// View::is_printing() is true, and anew for the screen afterwards.
std::expected<gfx::DisplayListRef, Error> Window::record_for_print(
    const SnapshotOptions& options, View* view) {
  View* root = view != nullptr ? view : root_.get();
  for_each_view(root, [](View* each) { each->invalidate(); });
  // NewGUI: draw() is a hook also while a view is printed, and it may take
  // \a view out of the window and destroy it: a subtree that is gone is not
  // touched afterwards. One that was taken out and lives on drops what it
  // drew for the job like one that stayed.
  const details::ViewWatch watch(root);
  printing_ = true;
  auto recorded = record_for_export(options, view);
  printing_ = false;
  if (!watch.destroyed()) {
    for_each_view(root, [](View* each) { each->invalidate(); });
  }
  return recorded;
}

// The window, or \a view and its children, rendered anew into an
// offscreen CPU surface (specification 19.1, level a).
std::expected<gfx::Bitmap, Error> Window::take_snapshot(
    const SnapshotOptions& options, View* view) {
  std::unique_ptr<gfx::extension::Backend> own;
  gfx::extension::Backend* backend = backend_.get();
  if (!options.backend.empty() || backend == nullptr) {
    auto made =
        options.backend.empty()
            ? gfx::BackendRegistry::get_default().create_preferred({})
            : gfx::BackendRegistry::get_default().create(options.backend);
    if (!made.has_value()) {
      return std::unexpected(made.error());
    }
    own = std::move(*made);
    backend = own.get();
  }
  const text::TextSystem& text = text::TextSystem::get_default();
  if (own != nullptr) {
    for (const text::FontFile& font : text.fonts()) {
      (void)own->add_font(font.id, font.data, font.face_index);
    }
  }
  backend->set_blending(Application::blending());

  const float scale = options.scale > 0 ? options.scale : scale_;
  const auto recorded =
      record_display_list(options, view, backend->capabilities(), scale, false);
  if (!recorded.has_value()) {
    return std::unexpected(recorded.error());
  }
  const gfx::DisplayListRef& list = *recorded;
  const gfx::Rect area = list->bounds();
  // fonts the recording loaded (fallbacks) for the window's backend too
  if (own == nullptr) {
    add_fonts(text);
  } else {
    const std::vector<text::FontFile> fonts = text.fonts();
    for (const text::FontFile& font : fonts) {
      (void)own->add_font(font.id, font.data, font.face_index);
    }
  }

  const gfx::Size device{std::ceil(area.width() * scale),
                         std::ceil(area.height() * scale)};
  const gfx::extension::SurfaceRef surface =
      backend->create_offscreen_surface(device, scale);
  if (surface == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the backend has no offscreen surfaces");
  }
  backend->begin_frame(*surface,
                       palette_.get(look::ColorRole::panel_background));
  backend->render(*list, {-area.x0, -area.y0});
  backend->end_frame(*surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface->pixels();
  if (!pixels.has_value()) {
    return failure(ErrorCode::not_supported, "the backend gives no CPU pixels");
  }
  return bitmap_of(*pixels);
}

// The frame shown last (specification 19.1, level b).
std::expected<gfx::Bitmap, Error> Window::capture_frame_now() {
  if (frame_count_ == 0) {
    return failure(ErrorCode::not_found, "no frame shown yet");
  }
  // a frame the platform rendered (phase G): what it shows
  if (platform_window_ != nullptr && platform_window_->draws_lists()) {
    const auto shown = platform_window_->read_shown_frame();
    if (!shown.has_value()) {
      return std::unexpected(shown.error());
    }
    return bitmap_of(gfx::extension::CpuPixels{
        .width = shown->width,
        .height = shown->height,
        .stride = static_cast<std::size_t>(shown->width) * 4,
        .format = gfx::extension::PixelFormat::rgba8_premul,
        .bytes = shown->rgba});
  }
  if (surface_ == nullptr) {
    return failure(ErrorCode::not_found, "no frame shown yet");
  }
  const std::optional<gfx::extension::CpuPixels> pixels = surface_->pixels();
  if (!pixels.has_value()) {
    return failure(ErrorCode::not_supported,
                   "the window's surface has no CPU pixels");
  }
  return bitmap_of(*pixels);
}

Window* Window::dispatching_window() { return window_dispatching_now(); }

void Window::dispose_later(std::unique_ptr<View> view) {
  disposals_.push_back(std::move(view));
}

void Window::set_text_input_area(gfx::Rect rect, std::int32_t cursor) {
  if (platform_window_ != nullptr) {
    // in the window, with NewGUI's frame around the content
    const gfx::Point offset = content_offset();
    platform_window_->set_text_input_area(
        {rect.x0 + offset.x, rect.y0 + offset.y, rect.x1 + offset.x,
         rect.y1 + offset.y},
        cursor);
  }
}

void Window::clear_composition() {
  if (platform_window_ != nullptr) {
    platform_window_->clear_composition();
  }
}

void Window::add_shortcut(std::uint32_t key, ModifierFlags modifiers,
                          std::unique_ptr<Message> message) {
  add_shortcut(key, modifiers, std::move(message), this);
}

void Window::add_shortcut(std::uint32_t key, ModifierFlags modifiers,
                          std::unique_ptr<Message> message, Handler* target) {
  if (message == nullptr) {
    return;
  }

  auto shortcut = std::make_unique<Shortcut>();
  shortcut->key = Shortcut::prepare_key(key);
  shortcut->modifiers = Shortcut::prepare_modifiers(modifiers);
  shortcut->message = std::move(message);
  shortcut->target = target;
  shortcut->target_token = target != nullptr ? target->token_ : 0;

  // removes the shortcut if it already exists!
  (void)remove_shortcut(shortcut->key,
                        shortcut->modifiers.has(Modifier::command)
                            ? shortcut->modifiers
                            : shortcut->modifiers | Modifier::no_command);
  shortcuts_.push_back(std::move(shortcut));
}

std::expected<void, Error> Window::remove_shortcut(std::uint32_t key,
                                                   ModifierFlags modifiers) {
  Shortcut* shortcut = find_shortcut(key, modifiers);
  if (shortcut != nullptr) {
    std::erase_if(shortcuts_,
                  [shortcut](const std::unique_ptr<Shortcut>& entry) {
                    return entry.get() == shortcut;
                  });
    return {};
  }
  if (Shortcut::prepare_key(key) == 'Q' &&
      Shortcut::prepare_modifiers(modifiers) ==
          ModifierFlags(Modifier::command) &&
      !no_quit_shortcut_) {
    no_quit_shortcut_ = true;  // the quit shortcut is a fake shortcut
    return {};
  }
  return failure(ErrorCode::not_found, "no such shortcut");
}

// Removes the shortcut for these keys only if it still goes to \a target:
// one the application added for the same keys in the meantime stays
// (TextView::deactivate()).
void Window::remove_shortcut_to(std::uint32_t key, ModifierFlags modifiers,
                                const Handler* target) {
  const Shortcut* shortcut = find_shortcut(key, modifiers);
  if (shortcut == nullptr || shortcut->target != target) {
    return;
  }
  std::erase_if(shortcuts_, [shortcut](const std::unique_ptr<Shortcut>& entry) {
    return entry.get() == shortcut;
  });
}

bool Window::has_shortcut(std::uint32_t key, ModifierFlags modifiers) const {
  return find_shortcut(key, modifiers) != nullptr;
}

void Window::set_key_menu_bar(widgets::MenuBar* bar) { key_menu_bar_ = bar; }

widgets::MenuBar* Window::key_menu_bar() const { return key_menu_bar_; }

namespace {

// The items of \a menu for the system's menu bar; the id of an
// entry is its item's address, checked against the menus when chosen.
std::vector<platform::extension::SystemMenuItem> system_items_of(
    const widgets::Menu& menu) {
  std::vector<platform::extension::SystemMenuItem> items;
  for (std::int32_t index = 0; index < menu.count_items(); index++) {
    const widgets::MenuItem* item = menu.item_at(index);
    platform::extension::SystemMenuItem entry;
    entry.id = std::bit_cast<std::uintptr_t>(item);
    if (dynamic_cast<const widgets::SeparatorItem*>(item) != nullptr) {
      entry.separator = true;
      items.push_back(std::move(entry));
      continue;
    }
    entry.label = item->label();
    entry.enabled = item->is_enabled();
    entry.marked = item->is_marked();
    entry.shortcut = item->shortcut(&entry.modifiers);
    if (const widgets::Menu* submenu = item->submenu()) {
      entry.items = system_items_of(*submenu);
    }
    items.push_back(std::move(entry));
  }
  return items;
}

// The item of \a menu or its submenus with the address \a id.
widgets::MenuItem* find_system_item(const widgets::Menu& menu,
                                    std::uint64_t id) {
  for (std::int32_t index = 0; index < menu.count_items(); index++) {
    widgets::MenuItem* item = menu.item_at(index);
    if (std::bit_cast<std::uintptr_t>(item) == id) {
      return item;
    }
    if (const widgets::Menu* submenu = item->submenu()) {
      if (widgets::MenuItem* found = find_system_item(*submenu, id)) {
        return found;
      }
    }
  }
  return nullptr;
}

}  // namespace

// Passes the key menu bar on to the system's menu bar when it changed, and
// hides it in the window.
void Window::update_system_menu_bar() {
  if (platform_window_ == nullptr || !platform_window_->has_system_menu_bar()) {
    return;
  }
  std::vector<platform::extension::SystemMenuItem> menus;
  if (key_menu_bar_ != nullptr && key_menu_bar_->uses_system_menu_bar()) {
    if (!key_menu_bar_->hidden_for_system_menu_bar_) {
      key_menu_bar_->hidden_for_system_menu_bar_ = true;
      key_menu_bar_->hide();
    }
    menus = system_items_of(*key_menu_bar_);
  }
  if (menus == system_menus_) {
    return;
  }
  system_menus_ = menus;
  platform_window_->set_system_menu_bar(std::move(menus));
}

widgets::MenuItem* Window::system_menu_item(std::uint64_t id) const {
  if (id == 0 || key_menu_bar_ == nullptr ||
      !key_menu_bar_->uses_system_menu_bar()) {
    return nullptr;
  }
  return find_system_item(*key_menu_bar_, id);
}

void Window::add_item_shortcut(std::uint32_t* key, ModifierFlags* modifiers,
                               widgets::MenuItem* item) {
  auto shortcut = std::make_unique<Shortcut>();
  shortcut->key = Shortcut::prepare_key(*key);
  shortcut->modifiers = Shortcut::prepare_modifiers(*modifiers);
  shortcut->menu_item = item;

  // removes the shortcut if it already exists!
  (void)remove_shortcut(shortcut->key,
                        shortcut->modifiers.has(Modifier::command)
                            ? shortcut->modifiers
                            : shortcut->modifiers | Modifier::no_command);

  // pass the prepared key and modifiers back to caller (Haiku's
  // Shortcut::Modifiers(): with B_NO_COMMAND_KEY if without Command)
  *key = shortcut->key;
  *modifiers = shortcut->modifiers.has(Modifier::command)
                   ? shortcut->modifiers
                   : shortcut->modifiers | Modifier::no_command;
  shortcuts_.push_back(std::move(shortcut));
}

Window::Shortcut* Window::find_shortcut(std::uint32_t key,
                                        ModifierFlags modifiers) const {
  key = Shortcut::prepare_key(key);
  const ModifierFlags prepared = Shortcut::prepare_modifiers(modifiers);
  for (const std::unique_ptr<Shortcut>& shortcut : shortcuts_) {
    if (shortcut->key == key && shortcut->modifiers == prepared) {
      return shortcut.get();
    }
  }
  return nullptr;
}

// Posts the message of \a shortcut, to its target or else to the focus or
// the window.
void Window::post_shortcut_message(const Shortcut& shortcut) {
  Handler* target = nullptr;
  if (shortcut.target == nullptr) {
    target = current_focus();
  } else {
    // NewGUI: the target is the handler of the window that has its token.
    // One that left the window gets nothing, and it may be destroyed by
    // now: a view takes its shortcuts with it, another handler does not
    // (WindowMiscTest.AShortcutOutlivesItsTargetHandler; Haiku follows the
    // pointer it kept).
    for (std::int32_t i = 0; i < count_handlers() && target == nullptr; i++) {
      Handler* const candidate = handler_at(i);
      if (candidate->token_ == shortcut.target_token) {
        target = candidate;
      }
    }
    if (target == nullptr) {
      return;
    }
  }
  Message message(*shortcut.message);
  const auto now = Clock::get_default().now().count();
  if (message.has_int64("when")) {
    (void)message.replace_int64("when", now);
  } else {
    (void)message.add_int64("when", now);
  }
  if (message.has_bool("shortcut")) {
    (void)message.replace_bool("shortcut", true);
  } else {
    (void)message.add_bool("shortcut", true);
  }
  (void)post_message(message, target != nullptr ? target : this);
}

// The shortcut part of handle_key_down(): true if a shortcut took the key.
bool Window::handle_shortcut(std::uint32_t key, ModifierFlags modifiers) {
  // Pretend that the user opened a menu, to give the subclass a
  // chance to update its menus. This may install new shortcuts,
  // which is why we have to call it here, before trying to find
  // a shortcut for the given key.
  // Only do this if Command key is down, it's too expensive to
  // do this on every key press.
  if (modifiers.has(Modifier::command)) {
    menus_beginning();
  }

  Shortcut* shortcut = find_shortcut(
      key, modifiers.has(Modifier::command) ? modifiers
                                            : modifiers | Modifier::no_command);
  if (shortcut != nullptr) {
    if (shortcut->menu_item != nullptr) {
      widgets::Menu* menu = shortcut->menu_item->menu();
      if (menu != nullptr && shortcut->menu_item->is_enabled()) {
        (void)shortcut->menu_item->invoke();
      } else {
        // Process disabled shortcuts as if they did not exist.
        // (This lets shortcuts without Command, Haiku's B_NO_COMMAND_KEY
        // ones, fall back to regular key events.)
        shortcut = nullptr;
      }
    } else {
      post_shortcut_message(*shortcut);
    }
  }

  if (modifiers.has(Modifier::command)) {
    menus_ended();
  }

  return shortcut != nullptr;
}

bool Window::handle_key_down(std::string_view bytes, ModifierFlags modifiers) {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69),
  // the menu bar key, Command+Q and the shortcuts.
  if (bytes.empty()) {
    return false;
  }

  const std::uint32_t key =
      Shortcut::prepare_key(static_cast<unsigned char>(bytes[0]));

  // handle MenuBar key
  if (key == static_cast<std::uint32_t>(keys::escape) &&
      modifiers.has(Modifier::command) && key_menu_bar_ != nullptr) {
    key_menu_bar_->start_menu_bar(0, true, false, nullptr);
    return true;
  }

  // Special handling for Command+q
  if (modifiers.has(Modifier::command)) {
    // Command+q has been pressed, so, we will quit
    // the shortcut mechanism doesn't allow handlers outside the window
    if (!no_quit_shortcut_ && key == 'Q') {
      Message message(msg_quit_requested);
      (void)message.add_bool("shortcut", true);
      (void)app_messenger().send_message(message);
      return true;
    }
  }

  // Handle shortcuts
  if (handle_shortcut(key, modifiers)) {
    return true;
  }

  // we always eat the event if the command key was pressed
  return modifiers.has(Modifier::command);
}

namespace {

// The indices of the entries of window_properties that message_received()
// answers: they have to follow the order of the table.
constexpr std::int32_t active_entry = 0;
constexpr std::int32_t frame_entry = 1;
constexpr std::int32_t hidden_entry = 2;
constexpr std::int32_t title_entry = 3;

// Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69),
// sWindowPropInfo with the properties NewGUI's windows have.
const std::vector<PropertyInfoEntry> window_properties = {
    {.name = "Active",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is the active window.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Frame",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its content area on the screen.",
     .extra_data = 0,
     .types = {TypeCode::rect}},
    {.name = "Hidden",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is hidden.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Title",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its title.",
     .extra_data = 0,
     .types = {TypeCode::string}},
    {.name = "View",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "How many top views it has.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "View",
     .commands = {},
     .specifiers = {},
     .usage = "A view by index or name; leads on to its properties.",
     .extra_data = 0,
     .types = {}},
};

}  // namespace

// Scripting "Active": whether it is the active window.
std::expected<void, Error> Window::script_active(const Message& message,
                                                 bool get, bool set,
                                                 Message* reply) {
  if (get) {
    return reply->add_bool("result", is_active());
  }
  if (set) {
    const auto active = message.find_bool("data");
    if (active.has_value()) {
      activate(*active);
    }
    return active.has_value() ? std::expected<void, Error>()
                              : std::unexpected(active.error());
  }
  return {};
}

// Scripting "Frame": its content area on the screen.
std::expected<void, Error> Window::script_frame(const Message& message,
                                                bool get, bool set,
                                                Message* reply) {
  if (get) {
    return reply->add_rect("result", frame());
  }
  if (set) {
    const auto frame = message.find_rect("data");
    if (frame.has_value()) {
      move_to({frame->x0, frame->y0});
      resize_to(frame->width(), frame->height());
    }
    return frame.has_value() ? std::expected<void, Error>()
                             : std::unexpected(frame.error());
  }
  return {};
}

// Scripting "Hidden": whether it is hidden.
std::expected<void, Error> Window::script_hidden(const Message& message,
                                                 bool get, bool set,
                                                 Message* reply) {
  if (get) {
    return reply->add_bool("result", is_hidden());
  }
  if (set) {
    const auto hide = message.find_bool("data");
    if (hide.has_value()) {
      if (*hide && !is_hidden()) {
        this->hide();
      } else if (!*hide && is_hidden()) {
        show();
      }
    }
    return hide.has_value() ? std::expected<void, Error>()
                            : std::unexpected(hide.error());
  }
  return {};
}

// Scripting "Title": its title.
std::expected<void, Error> Window::script_title(const Message& message,
                                                bool get, bool set,
                                                Message* reply) {
  if (get) {
    return reply->add_string("result", title());
  }
  if (set) {
    const auto title = message.find_string("data");
    if (title.has_value()) {
      set_title(*title);
    }
    return title.has_value() ? std::expected<void, Error>()
                             : std::unexpected(title.error());
  }
  return {};
}

void Window::message_received(Message* message) {
  const auto specifier =
      message->has_specifiers()
          ? message->get_current_specifier()
          : std::expected<Specifier, Error>(std::unexpected(
                Error{.code = ErrorCode::bad_script_syntax, .message = ""}));
  if (!specifier.has_value()) {
    Looper::message_received(message);
    return;
  }
  const bool get = message->what == msg_get_property;
  const bool set = message->what == msg_set_property;
  Message reply(msg_reply);
  std::expected<void, Error> result;
  // NewGUI: the setters call hooks (frame_moved(), frame_resized(),
  // minimize()), which may take the current message
  // (detach_current_message()) and destroy it: the reply is then up to
  // whoever took it.
  const details::DispatchedMessage dispatched(this, message);
  switch (PropertyInfo(window_properties)
              .find_match(*message, specifier->index, specifier->form,
                          specifier->property)) {
    case active_entry:
      result = script_active(*message, get, set, &reply);
      break;
    case frame_entry:
      result = script_frame(*message, get, set, &reply);
      break;
    case hidden_entry:
      result = script_hidden(*message, get, set, &reply);
      break;
    case title_entry:
      result = script_title(*message, get, set, &reply);
      break;
    default:
      Looper::message_received(message);
      return;
  }
  if (dispatched.taken()) {
    return;
  }
  details::send_scripting_reply(*message, std::move(reply), result);
}

Handler* Window::resolve_specifier(Message* message, std::int32_t index,
                                   const Message& specifier, std::uint32_t form,
                                   std::string_view property) {
  if (PropertyInfo(window_properties)
          .find_match(*message, index, form, property) >= 0) {
    // the root view resolves the same specifier among its children
    if (property == "View") {
      return root_.get();
    }
    return this;
  }
  return Looper::resolve_specifier(message, index, specifier, form, property);
}

std::expected<void, Error> Window::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-window"); !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(window_properties).to_message());
      !added) {
    return added;
  }
  return Looper::get_supported_suites(data);
}

}  // namespace ngui
