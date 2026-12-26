// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The test driver of specification 20.4 over the headless platform: input
// as the platform's messages to the windows (as the SDL platform's
// translate() makes them), queries on the windows' threads
// (run_on_looper()), the idle state from the loopers' ports
// (LooperPort::states() and activity()).

#include <libngui/test/driver.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/private/foundation/start_thread.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/platform_event.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/recording.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace ngui::test {

namespace {

using namespace std::chrono_literals;

// How long a query waits for a busy window.
constexpr std::chrono::microseconds query_timeout = 5s;

// Whether \a view is \a wanted or below it.
bool contains(View* view, const View* wanted) {
  if (view == wanted) {
    return true;
  }
  for (std::int32_t i = 0; i < view->count_children(); i++) {
    if (contains(view->child_at(i), wanted)) {
      return true;
    }
  }
  return false;
}

bool in_window(Window& window, const View* wanted) {
  for (std::int32_t i = 0; i < window.count_children(); i++) {
    if (contains(window.child_at(i), wanted)) {
      return true;
    }
  }
  return false;
}

// The views of \a view's tree that \a matches, depth first.
void collect(View* view, const std::function<bool(View&)>& matches, bool all,
             std::vector<View*>* found) {
  if (!all && !found->empty()) {
    return;
  }
  if (matches(*view)) {
    found->push_back(view);
  }
  for (std::int32_t i = 0; i < view->count_children(); i++) {
    collect(view->child_at(i), matches, all, found);
  }
}

std::string four_characters(std::uint32_t what) {
  std::string text;
  for (int shift = 24; shift >= 0; shift -= 8) {
    const auto c = static_cast<char>((what >> shift) & 0xff);
    text.push_back(c >= 0x20 && c < 0x7f ? c : '?');
  }
  return text;
}

// The result of sending what follows a press (the release, the moves of a
// drag): a press that closed its window (a button that acts on the press,
// Escape in an alert) leaves them nobody to go to, as on a window system,
// where they go nowhere. The window's looper has quit then, which is no
// error of the input.
std::expected<void, Error> after_press(std::expected<void, Error> sent) {
  if (!sent.has_value() && sent.error().code == ErrorCode::not_found) {
    return {};
  }
  return sent;
}

}  // namespace

TestEnvironment::TestEnvironment() {
  Clock::set_default(&clock_);
  locale::LocaleRoster::get_default().set_preferred_languages({"en"});
  locale::LocaleRoster::get_default().set_catalog(nullptr);
  // Haiku's light colors, whatever the system or the environment chose
  Application::set_color_scheme(ColorScheme::light);
}

TestEnvironment::~TestEnvironment() {
  Clock::set_default(nullptr);
  locale::LocaleRoster::get_default().set_preferred_languages({});
  Application::set_color_scheme(ColorScheme::system);
  Application::set_dark_colors(DarkColors::designed);
  Application::set_accent_color(AccentColor::system);
}

ManualClock& TestEnvironment::clock() { return clock_; }

ViewRef::ViewRef(Messenger window, View* view)
    : window_(std::move(window)), view_(view) {}

bool ViewRef::is_valid() const { return view_ != nullptr; }

std::expected<void, Error> ViewRef::run(
    const std::function<void(View&)>& work) const {
  if (view_ == nullptr) {
    return failure(ErrorCode::not_found, "no view");
  }
  bool found = false;
  View* view = view_;
  auto ran = ngui::details::run_on_looper(
      window_,
      [&](Looper& looper) {
        auto* window = dynamic_cast<Window*>(&looper);
        if (window == nullptr || !in_window(*window, view)) {
          return;
        }
        found = true;
        work(*view);
      },
      query_timeout);
  if (!ran.has_value()) {
    return ran;
  }
  if (!found) {
    return failure(ErrorCode::not_found, "the view is gone");
  }
  return {};
}

bool ViewRef::exists() const {
  return run([](View&) {}).has_value();
}

std::string ViewRef::name() const {
  std::string name;
  (void)run([&](View& view) { name = view.name(); });
  return name;
}

std::optional<gfx::Rect> ViewRef::frame() const {
  std::optional<gfx::Rect> frame;
  (void)run([&](View& view) { frame = view.convert_to_window(view.bounds()); });
  return frame;
}

bool ViewRef::is_visible() const {
  bool visible = false;
  (void)run([&](View& view) {
    visible = true;
    for (const View* at = &view; at != nullptr; at = at->parent()) {
      if (at->is_hidden()) {
        visible = false;
      }
    }
  });
  return visible;
}

bool ViewRef::is_enabled() const {
  bool enabled = false;
  (void)run([&](View& view) {
    const auto* control = dynamic_cast<const widgets::Control*>(&view);
    enabled = control == nullptr || control->is_enabled();
  });
  return enabled;
}

bool ViewRef::has_focus() const {
  bool focus = false;
  (void)run([&](View& view) { focus = view.is_focus(); });
  return focus;
}

std::optional<std::int32_t> ViewRef::value() const {
  return with<widgets::Control>(
      [](widgets::Control& control) { return control.value(); });
}

std::string ViewRef::text() const {
  std::string text;
  (void)run([&](View& view) {
    if (const auto* text_view = dynamic_cast<const widgets::TextView*>(&view)) {
      text = text_view->text();
    } else if (const auto* text_control =
                   dynamic_cast<const widgets::TextField*>(&view)) {
      text = text_control->text();
    } else if (const auto* string_view =
                   dynamic_cast<const widgets::Label*>(&view)) {
      text = string_view->text();
    } else if (const auto* control =
                   dynamic_cast<const widgets::Control*>(&view)) {
      text = control->label();
    }
  });
  return text;
}

std::string ViewRef::label() const {
  return with<widgets::Control>(
             [](widgets::Control& control) { return control.label(); })
      .value_or("");
}

WindowRef::WindowRef(Driver* driver, Messenger target)
    : driver_(driver), target_(std::move(target)) {}

platform::HeadlessWindow* WindowRef::platform_window() const {
  return driver_ != nullptr ? driver_->platform_window(target_) : nullptr;
}

bool WindowRef::is_valid() const { return platform_window() != nullptr; }

std::string WindowRef::title() const {
  const platform::HeadlessWindow* window = platform_window();
  return window != nullptr ? window->title() : std::string();
}

gfx::Rect WindowRef::frame() const {
  const platform::HeadlessWindow* window = platform_window();
  if (window == nullptr) {
    return {0, 0, 0, 0};
  }
  const gfx::Rect frame = window->frame();
  // inside the frame NewGUI draws, if it draws one
  const platform::extension::WindowFrameLayout layout = window->frame_layout();
  // (a frame has a shape; its content may be empty)
  if (layout.shape.empty()) {
    return frame;
  }
  const gfx::Point origin = {frame.x0 + layout.content_offset.x,
                             frame.y0 + layout.content_offset.y};
  return {origin.x, origin.y, origin.x + layout.content_size.w,
          origin.y + layout.content_size.h};
}

std::expected<gfx::Bitmap, Error> WindowRef::snapshot(
    const ngui::SnapshotOptions& options) const {
  return Window::snapshot(target_, options).get();
}

std::expected<gfx::Bitmap, Error> WindowRef::capture_frame() const {
  return Window::capture_frame(target_).get();
}

std::vector<ViewRef> WindowRef::find_all_if(
    const std::function<bool(View&)>& matches) const {
  std::vector<ViewRef> refs;
  std::vector<View*> found;
  Messenger window_messenger;
  (void)ngui::details::run_on_looper(
      target_,
      [&](Looper& looper) {
        auto* window = dynamic_cast<Window*>(&looper);
        if (window == nullptr) {
          return;
        }
        window_messenger = Messenger(window);
        for (std::int32_t i = 0; i < window->count_children(); i++) {
          collect(window->child_at(i), matches, true, &found);
        }
      },
      query_timeout);
  refs.reserve(found.size());
  for (View* view : found) {
    refs.push_back(ViewRef(window_messenger, view));
  }
  return refs;
}

ViewRef WindowRef::find_if(const std::function<bool(View&)>& matches) const {
  std::vector<View*> found;
  Messenger window_messenger;
  (void)ngui::details::run_on_looper(
      target_,
      [&](Looper& looper) {
        auto* window = dynamic_cast<Window*>(&looper);
        if (window == nullptr) {
          return;
        }
        window_messenger = Messenger(window);
        for (std::int32_t i = 0; i < window->count_children() && found.empty();
             i++) {
          collect(window->child_at(i), matches, false, &found);
        }
      },
      query_timeout);
  return found.empty() ? ViewRef() : ViewRef(window_messenger, found.front());
}

ngui::accessibility::AccessibleTree WindowRef::accessible_tree() const {
  ngui::accessibility::AccessibleTree tree;
  (void)ngui::details::run_on_looper(
      target_,
      [&](Looper& looper) {
        if (const auto* window = dynamic_cast<const Window*>(&looper)) {
          tree = window->get_accessible_tree();
        }
      },
      query_timeout);
  return tree;
}

ViewRef WindowRef::find_by_label(std::string_view label) const {
  const std::string wanted(label);
  return find_if([&](View& view) {
    if (const auto* control = dynamic_cast<const widgets::Control*>(&view)) {
      return control->label() == wanted;
    }
    if (const auto* string_view = dynamic_cast<const widgets::Label*>(&view)) {
      return string_view->text() == wanted;
    }
    return false;
  });
}

ViewRef WindowRef::find_by_path(std::string_view path) const {
  std::vector<std::string> names;
  while (!path.empty()) {
    const std::size_t end = std::min(path.find('/'), path.size());
    names.emplace_back(path.substr(0, end));
    path.remove_prefix(std::min(end + 1, path.size()));
  }
  if (names.empty()) {
    return {};
  }
  View* found = nullptr;
  Messenger window_messenger;
  (void)ngui::details::run_on_looper(
      target_,
      [&](Looper& looper) {
        auto* window = dynamic_cast<Window*>(&looper);
        if (window == nullptr) {
          return;
        }
        window_messenger = Messenger(window);
        // each name among the children of the view before
        std::vector<View*> level;
        level.reserve(static_cast<std::size_t>(window->count_children()));
        for (std::int32_t i = 0; i < window->count_children(); i++) {
          level.push_back(window->child_at(i));
        }
        for (std::size_t n = 0; n < names.size(); n++) {
          View* match = nullptr;
          for (View* view : level) {
            if (view->name() == names[n]) {
              match = view;
              break;
            }
          }
          if (match == nullptr) {
            return;
          }
          if (n + 1 == names.size()) {
            found = match;
            return;
          }
          level.clear();
          for (std::int32_t i = 0; i < match->count_children(); i++) {
            level.push_back(match->child_at(i));
          }
        }
      },
      query_timeout);
  return found == nullptr ? ViewRef() : ViewRef(window_messenger, found);
}

Driver::Driver(Application& app) : app_(app) {
  // An application that cannot run returns from run() at once and never
  // gets to its platform: said here instead of waiting for it in vain.
  if (auto ready = app.init_check(); !ready.has_value()) {
    error_ = ready.error();
    return;
  }
  if (app.platform() == nullptr) {
    if (auto used = app.use_platform("headless"); !used.has_value()) {
      error_ = used.error();
      return;
    }
  }
  platform_ = dynamic_cast<platform::HeadlessPlatform*>(app.platform());
  if (platform_ == nullptr) {
    error_ = Error{.code = ErrorCode::invalid_argument,
                   .message = "the application has another platform"};
    return;
  }
  // The system may refuse a thread: init_check() says so.
  try {
    runner_ = details::start_thread([this] { (void)app_.run(); });
  } catch (const std::system_error& error) {
    error_ = Error{.code = ErrorCode::out_of_memory,
                   .message = std::string("no thread for the application: ") +
                              error.what()};
    return;
  }
  const auto deadline = std::chrono::steady_clock::now() + default_timeout;
  while (platform::extension::current() != platform_ &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(100us);
  }
  if (platform::extension::current() != platform_) {
    error_ = Error{.code = ErrorCode::timed_out,
                   .message = "the application did not get to run in time"};
  }
}

Driver::~Driver() {
  if (runner_.joinable()) {
    (void)app_messenger().send_message(msg_quit_requested);
    runner_.join();
  }
}

std::expected<void, Error> Driver::init_check() const {
  if (error_.has_value()) {
    return std::unexpected(*error_);
  }
  return {};
}

platform::HeadlessPlatform& Driver::platform() const { return *platform_; }

std::expected<void, Error> Driver::wait_for_idle(
    std::chrono::milliseconds timeout) {
  if (error_.has_value() || platform_ == nullptr) {
    return std::unexpected(error_.value_or(
        Error{.code = ErrorCode::invalid_argument, .message = "no platform"}));
  }
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (true) {
    // Idle only if nothing happened while every part was looked at: a
    // message on its way from one looper to another would otherwise go
    // unseen.
    const std::uint64_t loopers = ngui::details::LooperPort::activity();
    const std::uint64_t platform = platform_->activity();
    bool idle = platform_->is_idle();
    for (const ngui::details::LooperPort::State& state :
         ngui::details::LooperPort::states()) {
      idle = idle && state.queued == 0 && !state.dispatching && !state.ending;
    }
    const std::optional<Clock::Time> next = Clock::get_default().next_timer();
    idle = idle && (!next.has_value() || *next > Clock::get_default().now());
    if (idle && loopers == ngui::details::LooperPort::activity() &&
        platform == platform_->activity()) {
      return {};
    }
    if (std::chrono::steady_clock::now() > deadline) {
      return failure(ErrorCode::timed_out,
                     "not idle after the timeout:\n" + report());
    }
    std::this_thread::sleep_for(100us);
  }
}

std::expected<void, Error> Driver::advance(Clock::Time duration) {
  auto* clock = dynamic_cast<ManualClock*>(&Clock::get_default());
  if (clock == nullptr) {
    return failure(ErrorCode::invalid_argument, "the clock is no ManualClock");
  }
  if (auto idle = wait_for_idle(); !idle.has_value()) {
    return idle;
  }
  clock->advance(duration);
  return wait_for_idle();
}

std::expected<void, Error> Driver::perform_accessible_action(
    const WindowRef& window, std::uint64_t node,
    accessibility::AccessibleAction action, const Message& data) {
  if (auto idle = wait_for_idle(); !idle.has_value()) {
    return idle;
  }
  Message message(data);
  message.what = accessibility::accessible_action;
  (void)message.remove_name("node");
  (void)message.remove_name("action");
  (void)message.add_int64("node", static_cast<std::int64_t>(node));
  (void)message.add_int32("action", static_cast<std::int32_t>(action));
  Message reply;
  if (auto sent = window.target_.send_message(message, &reply);
      !sent.has_value()) {
    return sent;
  }
  if (auto idle = wait_for_idle(); !idle.has_value()) {
    return idle;
  }
  return scripting_result(reply);
}

std::expected<void, Error> Driver::replay(const remote::Recording& recording) {
  if (dynamic_cast<ManualClock*>(&Clock::get_default()) == nullptr) {
    return failure(ErrorCode::invalid_argument, "the clock is no ManualClock");
  }
  if (auto idle = wait_for_idle(); !idle.has_value()) {
    return idle;
  }
  if (!recording.start.look.empty()) {
    if (auto look =
            look::LookRegistry::get_default().set_current(recording.start.look);
        !look.has_value()) {
      return look;
    }
    if (auto idle = wait_for_idle(); !idle.has_value()) {
      return idle;
    }
  }
  const std::vector<ngui::details::WindowEntry> windows =
      ngui::details::window_entries();
  if (windows.size() != recording.start.windows.size()) {
    return failure(ErrorCode::not_found,
                   "the recording began with " +
                       std::to_string(recording.start.windows.size()) +
                       " windows, there are " + std::to_string(windows.size()));
  }
  std::vector<std::uint64_t> start_serials;
  start_serials.reserve(windows.size());
  for (const ngui::details::WindowEntry& window : windows) {
    start_serials.push_back(window.serial);
  }
  const std::uint64_t first_new_serial = ngui::details::next_window_serial();

  Clock::Time elapsed{};
  for (std::size_t i = 0; i < recording.events.size(); i++) {
    const remote::RecordedEvent& event = recording.events[i];
    if (event.time > elapsed) {
      if (auto advanced = advance(event.time - elapsed);
          !advanced.has_value()) {
        return advanced;
      }
      elapsed = event.time;
    }
    if (auto sent = replay_event(event, start_serials, first_new_serial);
        !sent.has_value()) {
      return failure(sent.error().code, "event " + std::to_string(i) + ": " +
                                            sent.error().message);
    }
    if (auto idle = wait_for_idle(); !idle.has_value()) {
      return idle;
    }
  }
  return {};
}

WindowRef Driver::window(std::string_view title) {
  (void)wait_for_idle();
  for (WindowRef const& window : windows()) {
    if (window.title() == title) {
      return window;
    }
  }
  return {};
}

std::vector<WindowRef> Driver::windows() {
  (void)wait_for_idle();
  std::vector<WindowRef> windows;
  if (platform_ == nullptr) {
    return windows;
  }
  for (const platform::HeadlessWindow* window : platform_->windows()) {
    windows.push_back(WindowRef(this, window->target()));
  }
  return windows;
}

std::expected<void, Error> Driver::click(const ViewRef& view,
                                         MouseButtons buttons,
                                         std::int32_t clicks) {
  if (auto idle = wait_for_idle(); !idle.has_value()) {
    return idle;
  }
  const std::optional<gfx::Rect> frame = view.frame();
  if (!frame.has_value()) {
    return failure(ErrorCode::not_found, "the view is gone");
  }
  platform::HeadlessWindow* window = platform_window(view.window_);
  if (window == nullptr) {
    return failure(ErrorCode::not_found, "the view's window is gone");
  }
  const gfx::Point middle{(frame->x0 + frame->x1) / 2,
                          (frame->y0 + frame->y1) / 2};
  window->activate();
  const InputTarget target = input_target(*window);
  if (auto moved = mouse(target, msg_mouse_moved, middle, {}, 0);
      !moved.has_value()) {
    return moved;
  }
  if (auto down = mouse(target, msg_mouse_down, middle, buttons, clicks);
      !down.has_value()) {
    return down;
  }
  return after_press(mouse(target, msg_mouse_up, middle, {}, 0));
}

std::expected<void, Error> Driver::click_at(const WindowRef& window_ref,
                                            gfx::Point where,
                                            MouseButtons buttons,
                                            std::int32_t clicks) {
  platform::HeadlessWindow* window = window_ref.platform_window();
  if (window == nullptr) {
    return failure(ErrorCode::not_found, "the window is gone");
  }
  if (!window->is_popup()) {
    window->activate();
  }
  const InputTarget target = input_target(*window);
  if (auto moved = mouse(target, msg_mouse_moved, where, {}, 0);
      !moved.has_value()) {
    return moved;
  }
  if (auto down = mouse(target, msg_mouse_down, where, buttons, clicks);
      !down.has_value()) {
    return down;
  }
  return after_press(mouse(target, msg_mouse_up, where, {}, 0));
}

std::expected<void, Error> Driver::drag(const WindowRef& window_ref,
                                        gfx::Point from, gfx::Point to,
                                        std::int32_t steps) {
  platform::HeadlessWindow* window = window_ref.platform_window();
  if (window == nullptr) {
    return failure(ErrorCode::not_found, "the window is gone");
  }
  if (!window->is_popup()) {
    window->activate();
  }
  const InputTarget target = input_target(*window);
  if (auto moved = mouse(target, msg_mouse_moved, from, {}, 0);
      !moved.has_value()) {
    return moved;
  }
  if (auto down = mouse(target, msg_mouse_down, from, MouseButton::primary, 1);
      !down.has_value()) {
    return down;
  }
  steps = std::max(steps, 1);
  for (std::int32_t i = 1; i <= steps; i++) {
    const float t = static_cast<float>(i) / static_cast<float>(steps);
    const gfx::Point at{from.x + ((to.x - from.x) * t),
                        from.y + ((to.y - from.y) * t)};
    if (const auto moved =
            mouse(target, msg_mouse_moved, at, MouseButton::primary, 0);
        !moved.has_value()) {
      return after_press(moved);
    }
  }
  return after_press(mouse(target, msg_mouse_up, to, {}, 0));
}

std::expected<void, Error> Driver::scroll(const ViewRef& view, float dx,
                                          float dy) {
  if (auto idle = wait_for_idle(); !idle.has_value()) {
    return idle;
  }
  const std::optional<gfx::Rect> frame = view.frame();
  const platform::HeadlessWindow* window = platform_window(view.window_);
  if (!frame.has_value() || window == nullptr) {
    return failure(ErrorCode::not_found, "the view is gone");
  }
  const gfx::Point middle{(frame->x0 + frame->x1) / 2,
                          (frame->y0 + frame->y1) / 2};
  const InputTarget target = input_target(*window);
  if (auto moved = mouse(target, msg_mouse_moved, middle, {}, 0);
      !moved.has_value()) {
    return moved;
  }
  Message wheel(msg_mouse_wheel_changed);
  (void)wheel.add_int64("when", Clock::get_default().now().count());
  (void)wheel.add_float("be:wheel_delta_x", dx);
  (void)wheel.add_float("be:wheel_delta_y", dy);
  return send_event(target, wheel);
}

std::expected<void, Error> Driver::type(const ViewRef& view,
                                        std::string_view text) {
  if (auto clicked = click(view); !clicked.has_value()) {
    return clicked;
  }
  return type(text);
}

std::expected<void, Error> Driver::type(std::string_view text) {
  const platform::HeadlessWindow* window = key_window();
  if (window == nullptr) {
    return failure(ErrorCode::not_found, "no window to type into");
  }
  const InputTarget target = input_target(*window);
  // a key per character: a lead byte and its continuation bytes
  std::size_t i = 0;
  while (i < text.size()) {
    std::size_t end = i + 1;
    while (end < text.size() &&
           ngui::details::is_utf8_continuation(text[end])) {
      end++;
    }
    if (auto sent = send_key(target, text.substr(i, end - i), {});
        !sent.has_value()) {
      return sent;
    }
    i = end;
  }
  return {};
}

std::expected<void, Error> Driver::key(char key, ModifierFlags modifiers) {
  const platform::HeadlessWindow* window = key_window();
  if (window == nullptr) {
    return failure(ErrorCode::not_found, "no window for the key");
  }
  return send_key(input_target(*window), std::string_view(&key, 1), modifiers);
}

platform::HeadlessWindow* Driver::platform_window(
    const Messenger& target) const {
  if (platform_ == nullptr) {
    return nullptr;
  }
  for (platform::HeadlessWindow* window : platform_->windows()) {
    if (window->target() == target) {
      return window;
    }
  }
  return nullptr;
}

// Sends \a event of a recording to where it went: its window, its popup or
// the application.
std::expected<void, Error> Driver::replay_event(
    const remote::RecordedEvent& event,
    const std::vector<std::uint64_t>& start_serials,
    std::uint64_t first_new_serial) {
  if (event.window < 0) {
    Message message(event.message);
    ngui::details::PlatformEventMark::set(message);
    return app_messenger().send_message(message);
  }
  const auto number = static_cast<std::uint64_t>(event.window);
  const std::uint64_t serial =
      number < start_serials.size()
          ? start_serials[static_cast<std::size_t>(number)]
          : first_new_serial + (number - start_serials.size());
  Messenger target;
  for (const ngui::details::WindowEntry& window :
       ngui::details::window_entries()) {
    if (window.serial == serial) {
      target = window.messenger;
    }
  }
  if (!target.is_valid()) {
    return failure(ErrorCode::not_found, "window " +
                                             std::to_string(event.window) +
                                             " of the recording is not there");
  }
  platform::HeadlessWindow* headless = platform_window(target);
  if (event.popup >= 0) {
    // the window's open popups, in the order they opened
    std::vector<platform::HeadlessWindow*> popups;
    if (platform_ != nullptr && headless != nullptr) {
      for (platform::HeadlessWindow* window : platform_->windows()) {
        if (window->is_popup() && window->parent() == headless) {
          popups.push_back(window);
        }
      }
    }
    if (static_cast<std::size_t>(event.popup) >= popups.size()) {
      return failure(ErrorCode::not_found,
                     "popup " + std::to_string(event.popup) + " of window " +
                         std::to_string(event.window) + " is not open");
    }
    return popups[static_cast<std::size_t>(event.popup)]->send(event.message);
  }
  if (headless == nullptr) {
    Message message(event.message);
    ngui::details::PlatformEventMark::set(message);
    return target.send_message(message);
  }
  // the window system's own idea of the window, as before such an event
  if (event.message.what == msg_window_moved) {
    headless->move_to(
        event.message.get_point("where", headless->frame().left_top()));
  }
  if (event.message.what == msg_window_resized) {
    const gfx::Rect frame = headless->frame();
    headless->resize_to({event.message.get_float("width", frame.width()),
                         event.message.get_float("height", frame.height())});
  }
  return headless->send(event.message);
}

// The window keys go to: the active one, else the first that is no popup.
platform::HeadlessWindow* Driver::key_window() const {
  if (platform_ == nullptr) {
    return nullptr;
  }
  if (platform::HeadlessWindow* active = platform_->active_window()) {
    return active;
  }
  for (platform::HeadlessWindow* window : platform_->windows()) {
    if (!window->is_popup()) {
      return window;
    }
  }
  return nullptr;
}

// A key down and up, as the SDL platform's translate() makes them: "key" 0
// (no scan code), the bytes and modifiers.
std::expected<void, Error> Driver::send_key(const InputTarget& target,
                                            std::string_view bytes,
                                            ModifierFlags modifiers) {
  for (const std::uint32_t what : {msg_key_down, msg_key_up}) {
    Message key(what);
    (void)key.add_int64("when", Clock::get_default().now().count());
    (void)key.add_int32("key", 0);
    (void)add_modifiers(key, modifiers);
    (void)key.add_string("bytes", bytes);
    if (what == msg_key_down) {
      (void)key.add_int32("be:key_repeat", 0);
    }
    if (what == msg_key_up) {
      return after_press(send_event(target, key));
    }
    if (auto sent = send_event(target, key); !sent.has_value()) {
      return sent;
    }
  }
  return {};
}

Driver::InputTarget Driver::input_target(
    const platform::HeadlessWindow& window) {
  return {.window = window.target(),
          .content_offset = window.frame_layout().content_offset};
}

// As HeadlessWindow::send(): an event of the platform, for Record & Replay.
std::expected<void, Error> Driver::send_event(const InputTarget& target,
                                              const Message& message) {
  Message event(message);
  ngui::details::PlatformEventMark::set(event);
  return target.window.send_message(event);
}

// A mouse message as the SDL platform's translate() makes it.
std::expected<void, Error> Driver::mouse(const InputTarget& target,
                                         std::uint32_t what, gfx::Point where,
                                         MouseButtons buttons,
                                         std::int32_t clicks) {
  Message message(what);
  (void)message.add_int64("when", Clock::get_default().now().count());
  // in the window: with a frame NewGUI draws, the content lies inside it
  const gfx::Point offset = target.content_offset;
  (void)message.add_point("where", {where.x + offset.x, where.y + offset.y});
  (void)add_mouse_buttons(message, buttons);
  (void)message.add_int32("modifiers", 0);
  if (what == msg_mouse_down) {
    (void)message.add_int32("clicks", clicks);
  }
  return send_event(target, message);
}

// What keeps the application busy, for a wait_for_idle() that times out.
std::string Driver::report() const {
  std::ostringstream report;
  for (const ngui::details::LooperPort::State& state :
       ngui::details::LooperPort::states()) {
    if (state.queued == 0 && !state.dispatching && !state.ending) {
      continue;
    }
    report << "  looper \"" << state.name << "\":";
    if (state.ending) {
      report << " ending;";
    }
    if (state.dispatching) {
      report << " handling " << four_characters(state.handling) << ";";
    }
    if (state.queued > 0) {
      report << " " << state.queued << " queued (";
      for (std::size_t i = 0; i < state.waiting.size() && i < 8; i++) {
        report << (i > 0 ? ", " : "") << four_characters(state.waiting[i]);
      }
      report << (state.waiting.size() > 8 ? ", ...)" : ")");
    }
    report << "\n";
  }
  if (platform_ != nullptr && !platform_->is_idle()) {
    report << "  the platform has work\n";
  }
  const std::optional<Clock::Time> next = Clock::get_default().next_timer();
  if (next.has_value() && *next <= Clock::get_default().now()) {
    report << "  a timer is due at " << next->count() << " us\n";
  }
  return report.str();
}

}  // namespace ngui::test
