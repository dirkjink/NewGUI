// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/headless_platform.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/private/application_link.hpp>
#include <libngui/private/platform_event.hpp>

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace ngui::platform {

// What the platform and its windows share. Every window holds it, and no
// member of HeadlessWindow uses the platform's object, so a window goes on
// working after its HeadlessPlatform is destroyed. (Callers may not rely on
// that: Platform::create_platform_window() asks them to destroy the windows
// first.)
//
// Invariant: the rules everything here keeps:
// - `lock` guards every member that is not const.
// - The windows are held as raw pointers (windows, active, stacking). Such a
//   pointer is used only while `lock` is held: ~HeadlessWindow takes `lock`
//   first, to take the window out of all three, so a window found here
//   cannot go away before `lock` is released. That is why activate(),
//   set_screen() and deactivate_all() send to the windows they found while
//   they still hold `lock`.
// - Lock order: `lock` first, then a window's lock_, never `lock` while a
//   lock_ is held. A member of HeadlessWindow that needs both leaves lock_
//   before it takes `lock`, as show() does.
struct HeadlessWindow::Shared {
  explicit Shared(const HeadlessPlatform::Options& options)
      : screen(options.screen),
        scale(options.scale),
        color_scheme(options.color_scheme),
        accent_color(options.accent_color),
        system_fonts(options.system_fonts),
        system_menu_bar(options.system_menu_bar),
        system_drag(options.system_drag) {}

  mutable std::mutex lock;
  std::condition_variable changed;
  std::deque<std::function<void()>> work;
  // wake() was called and no wait_for_events() has returned since: the next
  // one returns at once (the latch Platform::wake() asks for)
  bool woken = false;
  bool processing = false;
  std::uint64_t activity = 0;
  std::vector<HeadlessWindow*> windows;
  HeadlessWindow* active = nullptr;
  // front to back
  std::vector<HeadlessWindow*> stacking;
  // the virtual screen and the virtual system's colors as they are now
  // (set_screen(), set_color_scheme(), set_accent_color())
  gfx::Size screen;
  float scale;
  // the user's scale (set_ui_scale()), not part of the two above
  float ui_scale = 1;
  extension::SystemColorScheme color_scheme;
  std::optional<gfx::Color> accent_color;
  const extension::SystemFontNames system_fonts;
  extension::ClipboardData clipboard;
  extension::CursorSpec cursor;
  bool cursor_visible = true;
  HeadlessPlatform::FileDialogAnswer answer;
  std::vector<extension::FileDialogSpec> dialogs;
  std::vector<extension::NotificationSpec> notifications;
  extension::AppMetadata app_metadata;
  // fixed when the platform is made, read without the lock
  const bool system_menu_bar;
  const bool system_drag;

  // Tells the windows that are no popups the screen as it is; `lock` is held.
  void send_screen_changed() const {
    Message changed(msg_screen_changed);
    (void)changed.add_rect("frame",
                           {0, 0, screen.w / ui_scale, screen.h / ui_scale});
    (void)changed.add_float("scale", scale * ui_scale);
    for (const HeadlessWindow* window : windows) {
      if (!window->is_popup()) {
        (void)window->send(changed);
      }
    }
  }
};

namespace {

// The application became active or inactive, as a window system tells it.
void send_app_activated(bool active) {
  Message message(msg_app_activated);
  (void)message.add_bool("active", active);
  (void)details::application_messenger().send_message(message);
}

}  // namespace

HeadlessWindow::HeadlessWindow(std::shared_ptr<Shared> shared,
                               const extension::WindowSpec& spec,
                               float screen_scale, float ui_scale)
    : shared_(std::move(shared)),
      title_(spec.title),
      frame_(spec.frame),
      screen_scale_(screen_scale),
      scale_(screen_scale * ui_scale),
      target_(spec.target),
      parent_(spec.parent),
      popup_(spec.popup),
      decorated_(spec.decorated),
      transparent_(spec.transparent) {}

HeadlessWindow::~HeadlessWindow() {
  bool was_active = false;
  {
    // out of all three under the lock, which every user of the raw pointers
    // holds (Shared)
    const std::scoped_lock lock(shared_->lock);
    std::erase(shared_->windows, this);
    std::erase(shared_->stacking, this);
    was_active = shared_->active == this;
    if (was_active) {
      shared_->active = nullptr;
    }
  }
  if (was_active) {
    send_app_activated(false);
  }
}

void HeadlessWindow::set_title(std::string_view title) {
  const std::scoped_lock lock(lock_);
  title_ = title;
}

void HeadlessWindow::show() {
  {
    const std::scoped_lock lock(lock_);
    shown_ = true;
  }
  to_front();
}

void HeadlessWindow::to_front() {
  const std::scoped_lock lock(shared_->lock);
  std::erase(shared_->stacking, this);
  shared_->stacking.insert(shared_->stacking.begin(), this);
}

std::expected<void, Error> HeadlessWindow::send_behind(
    extension::PlatformWindow* other) {
  auto* behind = dynamic_cast<HeadlessWindow*>(other);
  if ((other != nullptr && behind == nullptr) || behind == this) {
    return failure(ErrorCode::invalid_argument,
                   "no other window of this platform");
  }
  const std::scoped_lock lock(shared_->lock);
  std::erase(shared_->stacking, this);
  const auto place = behind != nullptr
                         ? std::ranges::find(shared_->stacking, behind)
                         : shared_->stacking.end();
  shared_->stacking.insert(place == shared_->stacking.end() ? place : place + 1,
                           this);
  return {};
}

void HeadlessWindow::hide() {
  const std::scoped_lock lock(lock_);
  shown_ = false;
}

void HeadlessWindow::move_to(gfx::Point where) {
  const std::scoped_lock lock(lock_);
  frame_ = {where.x, where.y, where.x + frame_.width(),
            where.y + frame_.height()};
}

void HeadlessWindow::resize_to(gfx::Size size) {
  const std::scoped_lock lock(lock_);
  frame_ = {frame_.x0, frame_.y0, frame_.x0 + size.w, frame_.y0 + size.h};
}

void HeadlessWindow::set_size_limits(gfx::Size min, gfx::Size max) {
  const std::scoped_lock lock(lock_);
  min_size_ = min;
  max_size_ = max;
}

gfx::Rect HeadlessWindow::frame() const {
  const std::scoped_lock lock(lock_);
  return frame_;
}

float HeadlessWindow::scale() const {
  const std::scoped_lock lock(lock_);
  return scale_;
}

gfx::extension::NativeWindow HeadlessWindow::native() const {
  const std::scoped_lock lock(lock_);
  gfx::extension::NativeWindow native;
  native.size = {frame_.width(), frame_.height()};
  native.scale = scale_;
  return native;
}

void HeadlessWindow::activate() {
  // as a window system tells both windows
  Message inactive(msg_window_activated);
  (void)inactive.add_bool("active", false);
  const HeadlessWindow* previous = nullptr;
  {
    const std::scoped_lock lock(shared_->lock);
    previous = shared_->active;
    std::erase(shared_->stacking, this);
    shared_->stacking.insert(shared_->stacking.begin(), this);
    if (previous == this) {
      return;
    }
    shared_->active = this;
    // sent while the lock is held (Shared): previous cannot go away
    if (previous != nullptr) {
      (void)previous->send(inactive);
    }
  }
  Message active(msg_window_activated);
  (void)active.add_bool("active", true);
  (void)send(active);
  if (previous == nullptr) {
    send_app_activated(true);
  }
}

std::expected<void, Error> HeadlessWindow::present(
    const gfx::extension::CpuPixels& pixels,
    std::span<const gfx::IntRect> /*dirty*/) {
  auto frame = std::make_shared<PresentedFrame>();
  frame->width = pixels.width;
  frame->height = pixels.height;
  frame->stride = pixels.stride;
  frame->format = pixels.format;
  frame->bytes.assign(pixels.bytes.begin(), pixels.bytes.end());
  const std::scoped_lock lock(lock_);
  last_frame_ = std::move(frame);
  frames_++;
  return {};
}

std::string HeadlessWindow::title() const {
  const std::scoped_lock lock(lock_);
  return title_;
}

bool HeadlessWindow::is_shown() const {
  const std::scoped_lock lock(lock_);
  return shown_;
}

void HeadlessWindow::set_always_on_top(bool on_top) {
  const std::scoped_lock lock(lock_);
  on_top_ = on_top;
}

bool HeadlessWindow::is_always_on_top() const {
  const std::scoped_lock lock(lock_);
  return on_top_;
}

void HeadlessWindow::set_decorated(bool decorated) {
  const std::scoped_lock lock(lock_);
  decorated_ = decorated;
}

bool HeadlessWindow::is_decorated() const {
  const std::scoped_lock lock(lock_);
  return decorated_;
}

bool HeadlessWindow::is_transparent() const {
  const std::scoped_lock lock(lock_);
  return transparent_;
}

bool HeadlessWindow::is_minimized() const {
  const std::scoped_lock lock(lock_);
  return minimized_;
}

void HeadlessWindow::minimize(bool minimize) {
  {
    const std::scoped_lock lock(lock_);
    minimized_ = minimize;
  }
  Message message(msg_minimize);
  (void)message.add_bool("minimize", minimize);
  (void)message.add_bool(reported_field, true);
  (void)send(message);
}

bool HeadlessWindow::is_popup() const { return popup_; }

extension::PlatformWindow* HeadlessWindow::parent() const { return parent_; }

std::pair<gfx::Size, gfx::Size> HeadlessWindow::size_limits() const {
  const std::scoped_lock lock(lock_);
  return {min_size_, max_size_};
}

Messenger HeadlessWindow::target() const { return target_; }

std::shared_ptr<const HeadlessWindow::PresentedFrame>
HeadlessWindow::last_frame() const {
  const std::scoped_lock lock(lock_);
  return last_frame_;
}

std::size_t HeadlessWindow::count_frames() const {
  const std::scoped_lock lock(lock_);
  return frames_;
}

bool HeadlessWindow::is_accessibility_active() const {
  const std::scoped_lock lock(lock_);
  return accessibility_active_;
}

void HeadlessWindow::update_accessibility(
    const accessibility::AccessibleTree& tree) {
  const std::scoped_lock lock(lock_);
  accessible_tree_ = tree;
  accessible_updates_++;
}

void HeadlessWindow::set_accessibility_active(bool active) {
  {
    const std::scoped_lock lock(lock_);
    accessibility_active_ = active;
  }
  // not an input event (Record & Replay leaves it out)
  if (active) {
    (void)target().send_message(accessibility::accessibility_requested);
  }
}

std::optional<accessibility::AccessibleTree>
HeadlessWindow::last_accessible_tree() const {
  const std::scoped_lock lock(lock_);
  return accessible_tree_;
}

std::size_t HeadlessWindow::count_accessible_updates() const {
  const std::scoped_lock lock(lock_);
  return accessible_updates_;
}

bool HeadlessWindow::can_drag_to_system() const {
  return shared_->system_drag && !popup_;
}

std::expected<void, Error> HeadlessWindow::start_system_drag(
    std::vector<extension::DragItem> items) {
  if (!can_drag_to_system()) {
    return failure(ErrorCode::not_supported, "no drags to other applications");
  }
  const std::scoped_lock lock(lock_);
  system_drags_.push_back(std::move(items));
  return {};
}

void HeadlessWindow::set_frame_layout(
    const extension::WindowFrameLayout& layout) {
  const std::scoped_lock lock(lock_);
  frame_layout_ = layout;
}

extension::WindowFrameLayout HeadlessWindow::frame_layout() const {
  const std::scoped_lock lock(lock_);
  return frame_layout_;
}

void HeadlessWindow::set_materials(
    const std::vector<extension::MaterialArea>& areas) {
  const std::scoped_lock lock(lock_);
  materials_ = areas;
}

std::vector<extension::MaterialArea> HeadlessWindow::materials() const {
  const std::scoped_lock lock(lock_);
  return materials_;
}

std::vector<std::vector<extension::DragItem>> HeadlessWindow::system_drags()
    const {
  const std::scoped_lock lock(lock_);
  return system_drags_;
}

bool HeadlessWindow::has_system_menu_bar() const {
  return shared_->system_menu_bar && !popup_;
}

void HeadlessWindow::set_system_menu_bar(
    std::vector<extension::SystemMenuItem> menus) {
  const std::scoped_lock lock(lock_);
  system_menus_ = std::move(menus);
  system_menu_updates_++;
}

std::vector<extension::SystemMenuItem> HeadlessWindow::system_menu_bar() const {
  const std::scoped_lock lock(lock_);
  return system_menus_;
}

std::size_t HeadlessWindow::count_system_menu_bar_updates() const {
  const std::scoped_lock lock(lock_);
  return system_menu_updates_;
}

std::expected<void, Error> HeadlessWindow::choose_system_menu_item(
    std::uint64_t id) const {
  if (auto opened = send(Message(extension::system_menus_beginning));
      !opened.has_value()) {
    return opened;
  }
  Message chosen(extension::system_menu_invoked);
  (void)chosen.add_int64("id", static_cast<std::int64_t>(id));
  if (auto sent = send(chosen); !sent.has_value()) {
    return sent;
  }
  return send(Message(extension::system_menus_ended));
}

std::expected<void, Error> HeadlessWindow::send(const Message& message) const {
  // an event of the platform, for Record & Replay
  Message event(message);
  ngui::details::PlatformEventMark::set(event);
  return target().send_message(event);
}

std::expected<void, Error> HeadlessWindow::request_close() const {
  // the user's request, which a window that is not closable ignores
  Message message(msg_quit_requested);
  (void)message.add_bool(user_close_field, true);
  return send(message);
}

HeadlessPlatform::HeadlessPlatform() : HeadlessPlatform(Options{}) {}

HeadlessPlatform::HeadlessPlatform(const Options& options)
    : options_(options),
      shared_(std::make_shared<HeadlessWindow::Shared>(options)) {}

std::string_view HeadlessPlatform::name() const { return "headless"; }

std::expected<std::unique_ptr<extension::PlatformWindow>, Error>
HeadlessPlatform::create_platform_window(const extension::WindowSpec& spec) {
  if (spec.popup && spec.parent == nullptr) {
    return failure(ErrorCode::invalid_argument,
                   "a popup needs a parent window");
  }
  const std::scoped_lock lock(shared_->lock);
  std::unique_ptr<HeadlessWindow> window(
      new HeadlessWindow(shared_, spec, shared_->scale, shared_->ui_scale));
  shared_->windows.push_back(window.get());
  return window;
}

std::vector<extension::DisplayInfo> HeadlessPlatform::displays() const {
  const std::scoped_lock lock(shared_->lock);
  const float ui_scale = shared_->ui_scale;
  const gfx::Rect& usable = options_.usable;
  return {{.frame = {0, 0, shared_->screen.w / ui_scale,
                     shared_->screen.h / ui_scale},
           .scale = shared_->scale * ui_scale,
           .primary = true,
           .usable = {usable.x0 / ui_scale, usable.y0 / ui_scale,
                      usable.x1 / ui_scale, usable.y1 / ui_scale}}};
}

void HeadlessPlatform::set_screen(gfx::Size size, float scale) {
  // sent while the lock is held (Shared): no window goes away meanwhile
  const std::scoped_lock lock(shared_->lock);
  shared_->screen = size;
  shared_->scale = scale;
  shared_->send_screen_changed();
}

void HeadlessPlatform::set_ui_scale(float scale) {
  const std::scoped_lock lock(shared_->lock);
  if (shared_->ui_scale == scale) {
    return;
  }
  shared_->ui_scale = scale;
  for (HeadlessWindow* window : shared_->windows) {
    Message resized(msg_window_resized);
    {
      const std::scoped_lock window_lock(window->lock_);
      window->scale_ = window->screen_scale_ * scale;
      (void)resized.add_float("width", window->frame_.width());
      (void)resized.add_float("height", window->frame_.height());
      (void)resized.add_float("be:scale", window->scale_);
    }
    (void)window->send(resized);
  }
  shared_->send_screen_changed();
}

void HeadlessPlatform::process_events() {
  std::deque<std::function<void()>> work;
  {
    const std::scoped_lock lock(shared_->lock);
    if (shared_->work.empty()) {
      return;
    }
    work.swap(shared_->work);
    shared_->processing = true;
  }
  for (std::function<void()> const& item : work) {
    item();
  }
  const std::scoped_lock lock(shared_->lock);
  shared_->processing = false;
  shared_->activity++;
}

void HeadlessPlatform::wait_for_events() {
  std::unique_lock lock(shared_->lock);
  shared_->changed.wait(
      lock, [&] { return shared_->woken || !shared_->work.empty(); });
  shared_->woken = false;
}

void HeadlessPlatform::wake() {
  {
    const std::scoped_lock lock(shared_->lock);
    shared_->woken = true;
  }
  shared_->changed.notify_all();
}

std::expected<void, Error> HeadlessPlatform::set_clipboard(
    const extension::ClipboardData& data) {
  const std::scoped_lock lock(shared_->lock);
  shared_->clipboard = data;
  return {};
}

std::expected<extension::ClipboardData, Error> HeadlessPlatform::clipboard()
    const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->clipboard;
}

void HeadlessPlatform::set_cursor(const extension::CursorSpec& cursor) {
  const std::scoped_lock lock(shared_->lock);
  shared_->cursor = cursor;
}

void HeadlessPlatform::set_cursor_visible(bool visible) {
  const std::scoped_lock lock(shared_->lock);
  shared_->cursor_visible = visible;
}

std::expected<void, Error> HeadlessPlatform::show_file_dialog(
    const extension::FileDialogSpec& spec,
    std::function<void(extension::FileDialogResult)> done) {
  if (!done) {
    return failure(ErrorCode::invalid_argument, "no callback");
  }
  FileDialogAnswer answer;
  {
    const std::scoped_lock lock(shared_->lock);
    shared_->dialogs.push_back(spec);
    answer = shared_->answer;
  }
  // later, as a real dialog answers
  post([spec, answer = std::move(answer), done = std::move(done)] {
    done(answer ? answer(spec)
                : extension::FileDialogResult(std::vector<std::string>()));
  });
  return {};
}

bool HeadlessPlatform::has_transparent_windows() const { return true; }

bool HeadlessPlatform::has_materials() const { return options_.materials; }

extension::SystemColorScheme HeadlessPlatform::color_scheme() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->color_scheme;
}

std::optional<gfx::Color> HeadlessPlatform::accent_color() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->accent_color;
}

extension::SystemFontNames HeadlessPlatform::system_fonts() const {
  return shared_->system_fonts;
}

void HeadlessPlatform::set_accent_color(std::optional<gfx::Color> accent) {
  {
    const std::scoped_lock lock(shared_->lock);
    if (shared_->accent_color == accent) {
      return;
    }
    shared_->accent_color = accent;
  }
  (void)details::application_messenger().send_message(
      extension::system_colors_changed);
}

void HeadlessPlatform::set_color_scheme(extension::SystemColorScheme scheme) {
  {
    const std::scoped_lock lock(shared_->lock);
    if (shared_->color_scheme == scheme) {
      return;
    }
    shared_->color_scheme = scheme;
  }
  (void)details::application_messenger().send_message(
      extension::system_colors_changed);
}

std::expected<void, Error> HeadlessPlatform::show_notification(
    const extension::NotificationSpec& spec) {
  const std::scoped_lock lock(shared_->lock);
  if (!spec.id.empty()) {
    for (extension::NotificationSpec& shown : shared_->notifications) {
      if (shown.id == spec.id) {
        shown = spec;
        return {};
      }
    }
  }
  shared_->notifications.push_back(spec);
  return {};
}

void HeadlessPlatform::post(std::function<void()> work) {
  {
    const std::scoped_lock lock(shared_->lock);
    shared_->work.push_back(std::move(work));
    shared_->activity++;
  }
  shared_->changed.notify_all();
}

std::vector<HeadlessWindow*> HeadlessPlatform::windows() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->windows;
}

void HeadlessPlatform::deactivate_all() {
  Message inactive(msg_window_activated);
  (void)inactive.add_bool("active", false);
  {
    // sent while the lock is held (Shared): previous cannot go away
    const std::scoped_lock lock(shared_->lock);
    const HeadlessWindow* previous = std::exchange(shared_->active, nullptr);
    if (previous == nullptr) {
      return;
    }
    (void)previous->send(inactive);
  }
  send_app_activated(false);
}

std::vector<HeadlessWindow*> HeadlessPlatform::stacking_order() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->stacking;
}

HeadlessWindow* HeadlessPlatform::active_window() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->active;
}

extension::CursorSpec HeadlessPlatform::cursor() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->cursor;
}

bool HeadlessPlatform::cursor_visible() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->cursor_visible;
}

void HeadlessPlatform::set_file_dialog_answer(FileDialogAnswer answer) {
  const std::scoped_lock lock(shared_->lock);
  shared_->answer = std::move(answer);
}

std::vector<extension::FileDialogSpec> HeadlessPlatform::file_dialogs() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->dialogs;
}

std::vector<extension::NotificationSpec> HeadlessPlatform::notifications()
    const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->notifications;
}

void HeadlessPlatform::set_app_metadata(
    const extension::AppMetadata& metadata) {
  const std::scoped_lock lock(shared_->lock);
  shared_->app_metadata = metadata;
}

extension::AppMetadata HeadlessPlatform::app_metadata() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->app_metadata;
}

std::expected<void, Error> HeadlessPlatform::click_notification(
    std::size_t index) const {
  Messenger target;
  Message click;
  {
    const std::scoped_lock lock(shared_->lock);
    if (index >= shared_->notifications.size()) {
      return failure(ErrorCode::invalid_argument, "no such notification");
    }
    const extension::NotificationSpec& shown = shared_->notifications[index];
    if (!shown.on_click.has_value()) {
      return failure(ErrorCode::invalid_argument,
                     "the notification takes no click");
    }
    target = shown.target;
    click = *shown.on_click;
  }
  return target.send_message(click);
}

bool HeadlessPlatform::is_idle() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->work.empty() && !shared_->processing;
}

std::uint64_t HeadlessPlatform::activity() const {
  const std::scoped_lock lock(shared_->lock);
  return shared_->activity;
}

}  // namespace ngui::platform
