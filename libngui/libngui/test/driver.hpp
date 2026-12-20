/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Driver: drives an application in tests, with repeatable time and
/// input.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export_testkit.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/remote/recording.hpp>
#include <libngui/view.hpp>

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
#include <utility>
#include <vector>

namespace ngui::test {

class Driver;
class WindowRef;

/// What a test fixes so that runs repeat (specification 20.3): a ManualClock as
/// Clock::get_default() (rule T1: time moves only by Driver::advance()),
/// English without a catalog. The text system stays the application's
/// (FontTextSystem::create_bundled() gives the same metrics everywhere).
/// When it goes it sets the defaults, not the values that held before it; one
/// at a time.
class LIBNGUI_TESTKIT_EXPORT TestEnvironment {
 public:
  /// Sets the clock, the language (English, and no catalog) and Haiku's light
  /// colors (ColorScheme::light).
  TestEnvironment();
  /// Sets the defaults, whatever held before the environment was made: the
  /// system clock, the user's languages, the system's color scheme
  /// (ColorScheme::system) and the system's accent color
  /// (AccentColor::system), which the constructor did not touch. A catalog,
  /// color scheme or accent color that a test program set before it made the
  /// environment is not brought back.
  ~TestEnvironment();

  TestEnvironment(const TestEnvironment&) = delete;
  TestEnvironment& operator=(const TestEnvironment&) = delete;
  TestEnvironment(TestEnvironment&&) = delete;
  TestEnvironment& operator=(TestEnvironment&&) = delete;

  /// The clock of the test.
  /// \return The test's clock, owned by the environment; Clock::get_default()
  /// while it lives.
  [[nodiscard]] ManualClock& clock();

 private:
  ManualClock clock_;
};

/// A view found by a query (specification 20.4). The view lives on its window's
/// thread, so every question runs there; a view that is gone since gives
/// nothing (std::nullopt, false, empty). Copyable.
///
/// "Nothing" is not proof that the view is gone. A question waits 5 s of real
/// time (not the test's clock) for the window to take it; a window busy for
/// longer answers with the same nothing. Asked on the window's own thread
/// (inside the work of run() or the matches of WindowRef::find_if()), a
/// question cannot reach the window and gives nothing at once. A test that
/// asserts absence (`EXPECT_FALSE(view.exists())`) therefore also passes for
/// a hung window; run() tells the cases apart by its error.
///
/// The view is recognized by its address: each question looks, on the window's
/// thread, for a view at that address among the views of the window and
/// answers for the one it finds. A reference therefore never reaches into a
/// destroyed view; but once the view is destroyed and the window has got
/// another view at the same address, the reference answers for that view and
/// not with nothing. A test that rebuilds part of a window finds its views
/// again instead of keeping the references.
class LIBNGUI_TESTKIT_EXPORT ViewRef {
 public:
  /// Refers to nothing.
  ViewRef() = default;

  /// Whether the query found a view.
  /// \return true if the query found a view, false for an empty reference.
  [[nodiscard]] bool is_valid() const;
  /// Whether the view is still in its window.
  /// \return true if the view is still in its window, false if it or its window
  /// is gone.
  [[nodiscard]] bool exists() const;
  /// Its name.
  /// \return The view's name; empty if the view is gone.
  [[nodiscard]] std::string name() const;
  /// Its bounds in window coordinates.
  /// \return The view's bounds, in its window's coordinates; std::nullopt if
  /// the view is gone.
  [[nodiscard]] std::optional<gfx::Rect> frame() const;
  /// Neither it nor a parent is hidden.
  /// \return true if neither the view nor a parent is hidden, false otherwise
  /// or if the view is gone.
  [[nodiscard]] bool is_visible() const;
  /// A Control's is_enabled(), true for other views.
  /// \return The Control's is_enabled(), true for other views; false if the
  /// view is gone.
  [[nodiscard]] bool is_enabled() const;
  /// Whether it is the focus of its window.
  /// \return true if the view is the focus of its window, false otherwise or if
  /// it is gone.
  [[nodiscard]] bool has_focus() const;
  /// A Control's value.
  /// \return The Control's value; std::nullopt for other views or if the view
  /// is gone.
  [[nodiscard]] std::optional<std::int32_t> value() const;
  /// The text of a TextView, TextField or Label, else a Control's label.
  /// \return The text or label; empty for other views or if the view is gone.
  [[nodiscard]] std::string text() const;
  /// A Control's label.
  /// \return The Control's label; empty for other views or if the view is gone.
  [[nodiscard]] std::string label() const;

  /// Runs \a work with the view on its window's thread; not_found if it is
  /// gone.
  /// \param work Called with the view on its window's thread; not called if the
  /// view is gone.
  /// \return Nothing on success; ErrorCode::not_found for an empty reference or
  /// a view that is gone, or the error of reaching the window's thread:
  /// ErrorCode::timed_out if the window did not take the work within 5 s,
  /// ErrorCode::invalid_argument on the window's own thread. timed_out does
  /// not say that \a work did not run: work that started just as the time ran
  /// out has run to its end when run() returns, so a test that simply tries
  /// again may run it twice.
  [[nodiscard]] std::expected<void, Error> run(
      const std::function<void(View&)>& work) const;

  /// \a work's result for the view as a \a T, on its window's thread; nullopt
  /// if it is gone or no \a T.
  /// \param work Called with the view as a \a T on its window's thread.
  /// \return The result of \a work; std::nullopt if the view is gone or no
  /// \a T.
  template <typename T, typename Work>
  [[nodiscard]] auto with(Work work) const
      -> std::optional<decltype(work(std::declval<T&>()))>;

 private:
  friend class WindowRef;
  friend class Driver;

  ViewRef(Messenger window, View* view);

  Messenger window_;
  View* view_ = nullptr;
};

/// A window of the application under test, on the headless platform. Copyable;
/// a window that closed answers with nothing. It must not outlive the Driver it
/// came from: is_valid(), title(), frame() and platform_window() ask that
/// driver, and one destroyed since leaves them a dangling pointer (snapshot(),
/// capture_frame() and the finders use only the window's Messenger). The
/// finders and accessible_tree() reach the window as ViewRef's questions do,
/// with the same limits.
class LIBNGUI_TESTKIT_EXPORT WindowRef {
 public:
  /// Refers to nothing.
  WindowRef() = default;

  /// Whether it refers to a window that is still there.
  /// \return true while the window is there, false for an empty reference or a
  /// window that closed.
  [[nodiscard]] bool is_valid() const;
  /// Its title.
  /// \return The window's title; empty if it closed.
  [[nodiscard]] std::string title() const;
  /// Its content area on the virtual screen.
  /// \return The content area, in logical pixels on the virtual screen (inside
  /// the frame NewGUI draws, if it draws one); an empty rectangle if the window
  /// closed.
  [[nodiscard]] gfx::Rect frame() const;
  /// Its window of the headless platform, nullptr if it closed.
  /// \return The window of the headless platform, owned by the platform and
  /// valid until the window closes, which happens on the application's thread
  /// beside the test's; nullptr if it closed.
  [[nodiscard]] platform::HeadlessWindow* platform_window() const;
  /// Window::snapshot() of the window (its popups' Window for a popup), waited
  /// for.
  /// \param options The area, scale and backend; the defaults give all of the
  /// window at its scale.
  /// \return The bitmap; ErrorCode::not_found if the window is gone, else the
  /// errors of rendering.
  [[nodiscard]] std::expected<gfx::Bitmap, Error> snapshot(
      const ngui::SnapshotOptions& options = {}) const;
  /// Window::capture_frame(), waited for.
  /// \return The bitmap; ErrorCode::not_found if the window is gone or has
  /// shown no frame yet.
  [[nodiscard]] std::expected<gfx::Bitmap, Error> capture_frame() const;

  /// The first view, depth first, that \a matches.
  /// \param matches Called with the views on the window's thread; true for a
  /// match.
  /// \return The first match; an empty reference if there is none or the window
  /// is gone.
  [[nodiscard]] ViewRef find_if(
      const std::function<bool(View&)>& matches) const;
  /// All views that \a matches, depth first.
  /// \param matches Called with each view on the window's thread; true for a
  /// match.
  /// \return The matches, depth first; empty if there is none or the window is
  /// gone.
  [[nodiscard]] std::vector<ViewRef> find_all_if(
      const std::function<bool(View&)>& matches) const;
  /// The first \a T named \a name.
  /// \param name The view's name.
  /// \return The first match, depth first; an empty reference if there is none.
  template <typename T = View>
  [[nodiscard]] ViewRef find(std::string_view name) const;
  /// All views of type \a T.
  /// \return The views of type \a T, depth first; empty if there is none.
  template <typename T = View>
  [[nodiscard]] std::vector<ViewRef> find_all() const;
  /// The first view whose label (or the text of a widgets::Label) is \a label.
  /// \param label The label of a Control or the text of a Label.
  /// \return The first match, depth first; an empty reference if there is none.
  [[nodiscard]] ViewRef find_by_label(std::string_view label) const;
  /// The view at \a path of names from the window's top views down, separated
  /// by "/" ("box/ok").
  /// \param path The names, separated by "/".
  /// \return The view; an empty reference if a name is not found or \a path is
  /// empty.
  [[nodiscard]] ViewRef find_by_path(std::string_view path) const;
  /// Window::get_accessible_tree() of the window, from its thread; empty if it
  /// is gone.
  /// \return The window's accessibility tree; an empty tree if the window is
  /// gone.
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
  /// platform yet) on a thread of its own, and waits until it runs there, at
  /// most default_timeout. init_check() tells whether that worked. An
  /// application that cannot run (its Application::init_check() fails) or has
  /// another platform is not started.
  /// \param app The application to run; it must outlive the driver.
  explicit Driver(Application& app);
  /// Quits the application and waits for its thread.
  ~Driver();

  Driver(const Driver&) = delete;
  Driver& operator=(const Driver&) = delete;
  Driver(Driver&&) = delete;
  Driver& operator=(Driver&&) = delete;

  /// Whether the constructor got the application running on the headless
  /// platform. After an error wait_for_idle() returns that error, and so does
  /// everything that waits until idle first.
  /// \return Nothing if the application runs on the headless platform;
  /// the error of Application::init_check() if the application cannot run,
  /// ErrorCode::invalid_argument if it has another platform, the error of
  /// choosing the headless one, or ErrorCode::timed_out if the application did
  /// not get to run within default_timeout.
  [[nodiscard]] std::expected<void, Error> init_check() const;
  /// The headless platform.
  /// \return The application's headless platform; only valid if init_check()
  /// succeeded.
  [[nodiscard]] platform::HeadlessPlatform& platform() const;

  /// Waits until the application is idle: no looper has a message queued or in
  /// hand, the platform has no work, and no timer of Clock::get_default() is
  /// due (layout and drawing go as messages). timed_out with a report of what
  /// is busy otherwise.
  /// \param timeout The longest time to wait, in real time (not the test's
  /// clock).
  /// \return Nothing once idle; ErrorCode::timed_out with a report of what is
  /// busy, or the error of init_check().
  [[nodiscard]] std::expected<void, Error> wait_for_idle(
      std::chrono::milliseconds timeout = default_timeout);
  /// Moves the TestEnvironment's clock forward (its timers run) and waits until
  /// idle; invalid_argument without a ManualClock.
  /// \param duration How far to move the clock, in microseconds.
  /// \return Nothing on success; ErrorCode::invalid_argument if
  /// Clock::get_default() is no ManualClock, or the error of wait_for_idle().
  [[nodiscard]] std::expected<void, Error> advance(Clock::Time duration);

  /// The first window with \a title, after waiting until idle; invalid if there
  /// is none.
  /// \param title The window's title.
  /// \return The window; an invalid reference if no window has \a title.
  [[nodiscard]] WindowRef window(std::string_view title);
  /// The windows (popups too), after waiting until idle.
  /// \return The windows, oldest first; empty if there is none.
  [[nodiscard]] std::vector<WindowRef> windows();

  /// Moves the mouse to the middle of \a view, presses and releases \a buttons,
  /// as a click of the user; its window is activated first, as a window system
  /// does. not_found if the view is gone.
  /// A press that closes the window (a button that acts on the press) is a
  /// success: its release goes nowhere, as on a window system.
  /// \param view The view to click.
  /// \param buttons The pressed mouse buttons as a bit mask: 1 the primary, 2
  /// the secondary, 4 the tertiary button.
  /// \param clicks The click count: 2 for a double click.
  /// \return Nothing on success; ErrorCode::not_found if the view or its window
  /// is gone, the error of wait_for_idle(), or the error of sending an event.
  [[nodiscard]] std::expected<void, Error> click(const ViewRef& view,
                                                 std::int32_t buttons = 1,
                                                 std::int32_t clicks = 1);
  /// A click at \a where in \a window (a popup's own coordinates for a popup).
  /// A press that closes the window (a button that acts on the press) is a
  /// success: its release goes nowhere, as on a window system.
  /// \param window The window or popup to click in; a window that is no popup
  /// is activated first.
  /// \param where The mouse position, in the window's coordinates.
  /// \param buttons The pressed mouse buttons as a bit mask: 1 the primary, 2
  /// the secondary, 4 the tertiary button.
  /// \param clicks The click count: 2 for a double click.
  /// \return Nothing on success; ErrorCode::not_found if the window is gone, or
  /// the error of sending an event.
  [[nodiscard]] static std::expected<void, Error> click_at(
      const WindowRef& window, gfx::Point where, std::int32_t buttons = 1,
      std::int32_t clicks = 1);
  /// Presses at \a from, moves in \a steps to \a to, releases. A press that
  /// closes the window is a success: the moves and the release go nowhere.
  /// \param window The window or popup to drag in; a window that is no popup is
  /// activated first.
  /// \param from Where the primary button is pressed, in the window's
  /// coordinates.
  /// \param to Where it is released, in the window's coordinates.
  /// \param steps The number of mouse moves from \a from to \a to; less than 1
  /// counts as 1.
  /// \return Nothing on success; ErrorCode::not_found if the window is gone, or
  /// the error of sending an event.
  [[nodiscard]] static std::expected<void, Error> drag(const WindowRef& window,
                                                       gfx::Point from,
                                                       gfx::Point to,
                                                       std::int32_t steps = 4);
  /// Turns the mouse wheel over \a view (positive \a dy scrolls down, as Haiku
  /// counts).
  /// \param view The view the mouse is moved over first.
  /// \param dx The horizontal wheel delta, sent as "be:wheel_delta_x".
  /// \param dy The vertical wheel delta, sent as "be:wheel_delta_y"; positive
  /// scrolls down.
  /// \return Nothing on success; ErrorCode::not_found if the view is gone, the
  /// error of wait_for_idle(), or the error of sending an event.
  [[nodiscard]] std::expected<void, Error> scroll(const ViewRef& view, float dx,
                                                  float dy);
  /// Clicks into \a view, then types \a text.
  /// \param view The view to click into.
  /// \param text The text to type, UTF-8.
  /// \return Nothing on success; the error of click() or of typing.
  [[nodiscard]] std::expected<void, Error> type(const ViewRef& view,
                                                std::string_view text);
  /// Types \a text, one key per character (UTF-8), into the active window;
  /// if no window is active, into the first of windows() that is no popup.
  /// Nothing tells which of the two it was: click() into a view first (as
  /// type() with a view does) to choose the window.
  /// \param text The text to type, UTF-8.
  /// \return Nothing on success; ErrorCode::not_found if the application has
  /// no window besides popups, or the error of sending a key.
  [[nodiscard]] std::expected<void, Error> type(std::string_view text);
  /// Presses and releases a key of ngui::keys (keys::tab, keys::enter, an
  /// arrow, ...) or a character, with \a modifiers, in the active window; if
  /// no window is active, in the first of windows() that is no popup. A key
  /// that closes the window as it goes down (Escape in an alert) is a
  /// success: its release goes nowhere, as on a window system.
  /// \param key A key of keys (keys::tab, keys::enter ...) or a character.
  /// \param modifiers The modifier keys held down.
  /// \return Nothing on success; ErrorCode::not_found if the application has
  /// no window besides popups, or the error of sending the key.
  [[nodiscard]] std::expected<void, Error> key(char key,
                                               ModifierFlags modifiers = {});
  /// Asks the view \a node of \a window's accessibility tree to do \a action,
  /// as assistive technology does (accessible_action with the items of
  /// \a data), and waits until idle: the view's answer, not_found if there is
  /// no such node.
  /// \param window The window whose tree has the node.
  /// \param node The node's id in the window's accessibility tree.
  /// \param action The action asked for.
  /// \param data What the action needs (the value for set_value); its "node"
  /// and "action" fields are replaced.
  /// \return The view's answer; ErrorCode::not_found if there is no such node,
  /// or the error of wait_for_idle() or of sending.
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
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
  /// \param recording The recorded start and events.
  /// \return Nothing on success; ErrorCode::not_found or
  /// ErrorCode::invalid_argument as above, the error of making the look
  /// current, of sending an event, or of wait_for_idle().
  [[nodiscard]] std::expected<void, Error> replay(
      const remote::Recording& recording);

 private:
  friend class WindowRef;

  [[nodiscard]] platform::HeadlessWindow* platform_window(
      const Messenger& target) const;
  [[nodiscard]] platform::HeadlessWindow* key_window() const;
  // Where input goes: the window's looper and where its content starts in
  // the platform window. Taken before the first event, so that the events
  // after a press that closed the window do not reach for its platform
  // window, which goes with it.
  struct InputTarget {
    Messenger window;
    gfx::Point content_offset{};
  };
  [[nodiscard]] static InputTarget input_target(
      const platform::HeadlessWindow& window);
  [[nodiscard]] static std::expected<void, Error> send_event(
      const InputTarget& target, const Message& message);
  [[nodiscard]] static std::expected<void, Error> send_key(
      const InputTarget& target, std::string_view bytes,
      ModifierFlags modifiers);
  [[nodiscard]] std::expected<void, Error> replay_event(
      const remote::RecordedEvent& event,
      const std::vector<std::uint64_t>& start_serials,
      std::uint64_t first_new_serial);
  [[nodiscard]] static std::expected<void, Error> mouse(
      const InputTarget& target, std::uint32_t what, gfx::Point where,
      std::int32_t buttons, std::int32_t clicks);
  [[nodiscard]] std::string report() const;

  Application& app_;
  platform::HeadlessPlatform* platform_ = nullptr;
  std::thread runner_;
  std::optional<Error> error_;
};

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
