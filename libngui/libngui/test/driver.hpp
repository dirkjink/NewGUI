/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Driver: drives an application in tests, with repeatable time and
/// input.

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export_testkit.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/remote/recording.hpp>
#include <libngui/view.hpp>

namespace ngui::test {

class Driver;
class WindowRef;

/// What a test fixes so that runs repeat (specification 20.3): a ManualClock as
/// Clock::get_default() (rule T1: time moves only by Driver::advance()),
/// English without a catalog. The text system stays the application's
/// (FontTextSystem::create_bundled() gives the same metrics everywhere).
/// Restores the defaults when it goes; one at a time.
class LIBNGUI_TESTKIT_EXPORT TestEnvironment {
 public:
  /// Sets the clock, the language and Haiku's light colors
  /// (ColorScheme::light).
  TestEnvironment();
  /// Restores the system clock and the user's languages.
  ~TestEnvironment();

  TestEnvironment(const TestEnvironment&) = delete;
  TestEnvironment& operator=(const TestEnvironment&) = delete;
  TestEnvironment(TestEnvironment&&) = delete;
  TestEnvironment& operator=(TestEnvironment&&) = delete;

  /// The clock of the test.
  ManualClock& clock();

 private:
  ManualClock clock_;
};

/// A view found by a query (specification 20.4). The view lives on its window's
/// thread, so every question runs there; a view that is gone since gives
/// nothing (std::nullopt, false, empty). Copyable.
class LIBNGUI_TESTKIT_EXPORT ViewRef {
 public:
  /// Refers to nothing.
  ViewRef() = default;

  /// Whether the query found a view.
  [[nodiscard]] bool is_valid() const;
  /// Whether the view is still in its window.
  [[nodiscard]] bool exists() const;
  /// Its name.
  [[nodiscard]] std::string name() const;
  /// Its bounds in window coordinates.
  [[nodiscard]] std::optional<gfx::Rect> frame() const;
  /// Neither it nor a parent is hidden.
  [[nodiscard]] bool is_visible() const;
  /// A Control's is_enabled(), true for other views.
  [[nodiscard]] bool is_enabled() const;
  /// Whether it is the focus of its window.
  [[nodiscard]] bool has_focus() const;
  /// A Control's value.
  [[nodiscard]] std::optional<std::int32_t> value() const;
  /// The text of a TextView, TextField or Label, else a Control's label.
  [[nodiscard]] std::string text() const;
  /// A Control's label.
  [[nodiscard]] std::string label() const;

  /// Runs \a work with the view on its window's thread; not_found if it is
  /// gone.
  std::expected<void, Error> run(const std::function<void(View&)>& work) const;

  /// \a work's result for the view as a \a T, on its window's thread; nullopt
  /// if it is gone or no \a T.
  template <typename T, typename Work>
  auto with(Work work) const
      -> std::optional<decltype(work(std::declval<T&>()))>;

 private:
  friend class WindowRef;
  friend class Driver;

  ViewRef(Messenger window, View* view);

  Messenger window_;
  View* view_ = nullptr;
};

/// A window of the application under test, on the headless platform. Copyable;
/// a window that closed answers with nothing.
class LIBNGUI_TESTKIT_EXPORT WindowRef {
 public:
  /// Refers to nothing.
  WindowRef() = default;

  /// Whether it refers to a window that is still there.
  [[nodiscard]] bool is_valid() const;
  /// Its title.
  [[nodiscard]] std::string title() const;
  /// Its content area on the virtual screen.
  [[nodiscard]] gfx::Rect frame() const;
  /// Its window of the headless platform, nullptr if it closed.
  [[nodiscard]] platform::HeadlessWindow* platform_window() const;
  /// Window::snapshot() of the window (its popups' Window for a popup), waited
  /// for.
  [[nodiscard]] std::expected<gfx::Bitmap, Error> snapshot(
      const ngui::SnapshotOptions& options = {}) const;
  /// Window::capture_frame(), waited for.
  [[nodiscard]] std::expected<gfx::Bitmap, Error> capture_frame() const;

  /// The first view, depth first, that \a matches.
  ViewRef find_if(const std::function<bool(View&)>& matches) const;
  /// All views that \a matches, depth first.
  std::vector<ViewRef> find_all_if(
      const std::function<bool(View&)>& matches) const;
  /// The first \a T named \a name.
  template <typename T = View>
  [[nodiscard]] ViewRef find(std::string_view name) const;
  /// All \a Ts.
  template <typename T = View>
  [[nodiscard]] std::vector<ViewRef> find_all() const;
  /// The first view whose label (or a string view's text) is \a label.
  [[nodiscard]] ViewRef find_by_label(std::string_view label) const;
  /// The view at \a path of names from the window's top views down, separated
  /// by "/" ("box/ok").
  [[nodiscard]] ViewRef find_by_path(std::string_view path) const;
  /// Window::get_accessible_tree() of the window, from its thread; empty if it
  /// is gone.
  [[nodiscard]] ngui::accessibility::AccessibleTree accessible_tree() const;

 private:
  friend class Driver;

  WindowRef(Driver* driver, Messenger target);

  Driver* driver_ = nullptr;
  Messenger target_;
};

/// Drives an application in a test (specification 20.4): runs it on the
/// headless platform on a thread of its own, feeds input the way the
/// platform feeds real input (rule T2: hit testing, focus, event masks and
/// mouse tracking take part), waits until it is idle (rule T3) and finds
/// its windows and views.
///
/// \code
/// TestEnvironment environment;
/// MyApplication app;
/// Driver driver(app);
/// WindowRef window = driver.window("Settings");
/// ASSERT_TRUE(driver.click(window.find<Button>("ok")));
/// ASSERT_TRUE(driver.wait_for_idle());
/// \endcode
///
/// The input methods return at once; wait_for_idle() waits for what they
/// cause. Use from one thread.
class LIBNGUI_TESTKIT_EXPORT Driver {
 public:
  /// The longest wait_for_idle() waits by default.
  static constexpr std::chrono::milliseconds default_timeout{5000};

  /// Runs \a app on the headless platform (choosing it if \a app has no
  /// platform yet) on a thread of its own. init_check() tells whether that
  /// worked.
  explicit Driver(Application& app);
  /// Quits the application and waits for its thread.
  ~Driver();

  Driver(const Driver&) = delete;
  Driver& operator=(const Driver&) = delete;
  Driver(Driver&&) = delete;
  Driver& operator=(Driver&&) = delete;

  /// invalid_argument if the application has another platform.
  [[nodiscard]] std::expected<void, Error> init_check() const;
  /// The headless platform.
  [[nodiscard]] platform::HeadlessPlatform& platform() const;

  /// Waits until the application is idle: no looper has a message queued or in
  /// hand, the platform has no work, and no timer of Clock::get_default() is
  /// due (layout and drawing go as messages). timed_out with a report of what
  /// is busy otherwise.
  std::expected<void, Error> wait_for_idle(
      std::chrono::milliseconds timeout = default_timeout);
  /// Moves the TestEnvironment's clock forward (its timers run) and waits until
  /// idle; invalid_argument without a ManualClock.
  std::expected<void, Error> advance(Clock::Time duration);

  /// The first window with \a title, after waiting until idle; invalid if there
  /// is none.
  WindowRef window(std::string_view title);
  /// The windows (popups too), after waiting until idle.
  std::vector<WindowRef> windows();

  /// Moves the mouse to the middle of \a view, presses and releases \a buttons,
  /// as a click of the user; its window is activated first, as a window system
  /// does. not_found if the view is gone.
  std::expected<void, Error> click(const ViewRef& view,
                                   std::int32_t buttons = 1,
                                   std::int32_t clicks = 1);
  /// A click at \a where in \a window (a popup's own coordinates for a popup).
  static std::expected<void, Error> click_at(const WindowRef& window,
                                             gfx::Point where,
                                             std::int32_t buttons = 1,
                                             std::int32_t clicks = 1);
  /// Presses at \a from, moves in \a steps to \a to, releases.
  static std::expected<void, Error> drag(const WindowRef& window,
                                         gfx::Point from, gfx::Point to,
                                         std::int32_t steps = 4);
  /// Turns the mouse wheel over \a view (positive \a dy scrolls down, as Haiku
  /// counts).
  std::expected<void, Error> scroll(const ViewRef& view, float dx, float dy);
  /// Clicks into \a view, then types \a text.
  std::expected<void, Error> type(const ViewRef& view, std::string_view text);
  /// Types \a text into the active window, one key per character (UTF-8).
  std::expected<void, Error> type(std::string_view text);
  /// Presses and releases a key of InterfaceDefs.h's keys (keys::tab,
  /// keys::enter, an arrow, ...) or a character, with \a modifiers, in the
  /// active window.
  std::expected<void, Error> key(char key, ModifierFlags modifiers = {});
  /// Asks the view \a node of \a window's accessibility tree to do \a action,
  /// as assistive technology does (accessible_action with the items of \a
  /// data), and waits until idle: the view's answer, not_found if there is no
  /// such node.
  std::expected<void, Error> perform_accessible_action(
      const WindowRef& window, std::uint64_t node,
      accessibility::AccessibleAction action, const Message& data = Message());
  /// Plays \a recording back (specification 20.8): makes its look current, then
  /// sends each event to its window, popup or the application as the platform
  /// does, at its time: the TestEnvironment's clock moves on to it, and the
  /// application gets idle after each event. The windows of its start are the
  /// windows now, in the order they were made, the windows made later follow in
  /// that order. not_found if there are not as many windows at the start, or
  /// the window or popup of an event is not there when it comes (the
  /// application went another way); invalid_argument without a ManualClock.
  /// Masked typing comes as it was recorded, as bullets.
  std::expected<void, Error> replay(const remote::Recording& recording);

 private:
  friend class WindowRef;

  [[nodiscard]] platform::HeadlessWindow* platform_window(
      const Messenger& target) const;
  [[nodiscard]] platform::HeadlessWindow* key_window() const;
  static std::expected<void, Error> send_key(platform::HeadlessWindow* window,
                                             std::string_view bytes,
                                             ModifierFlags modifiers);
  std::expected<void, Error> replay_event(
      const remote::RecordedEvent& event,
      const std::vector<std::uint64_t>& start_serials,
      std::uint64_t first_new_serial);
  static std::expected<void, Error> mouse(platform::HeadlessWindow* window,
                                          std::uint32_t what, gfx::Point where,
                                          std::int32_t buttons,
                                          std::int32_t clicks);
  [[nodiscard]] std::string report() const;

  Application& app_;
  platform::HeadlessPlatform* platform_ = nullptr;
  std::thread runner_;
  std::optional<Error> error_;
};

// #pragma mark - templates

template <typename T, typename Work>
auto ViewRef::with(Work work) const
    -> std::optional<decltype(work(std::declval<T&>()))> {
  using Result = decltype(work(std::declval<T&>()));
  std::optional<Result> result;
  (void)run([&](View& view) {
    if (T* typed = dynamic_cast<T*>(&view)) {
      result = work(*typed);
    }
  });
  return result;
}

template <typename T>
ViewRef WindowRef::find(std::string_view name) const {
  const std::string wanted(name);
  return find_if([&](View& view) {
    if constexpr (std::is_same_v<T, View>) {
      return view.name() == wanted;
    } else {
      return view.name() == wanted && dynamic_cast<T*>(&view) != nullptr;
    }
  });
}

template <typename T>
std::vector<ViewRef> WindowRef::find_all() const {
  return find_all_if([]([[maybe_unused]] View& view) {
    if constexpr (std::is_same_v<T, View>) {
      return true;
    } else {
      return dynamic_cast<T*>(&view) != nullptr;
    }
  });
}

}  // namespace ngui::test
