// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// What a window learns from and asks of the window system: minimizing
// (Haiku's B_MINIMIZE and Minimize()), whether it is in front (is_front())
// and changes of its screen (B_SCREEN_CHANGED, screen_changed()).

#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// What the hooks of a StateWindow were told.
struct StateRecord {
  std::mutex lock;
  std::vector<bool> minimized;
  std::vector<std::pair<gfx::Rect, float>> screens;
  std::vector<std::string> clicks;  // the titles of the windows clicked
};

// The content of a StateWindow: it notes the clicks it gets.
class ClickView : public View {
 public:
  ClickView(gfx::Rect frame, std::shared_ptr<StateRecord> record)
      : View(frame, "content", follow_all, ViewFlags()),
        record_(std::move(record)) {}

  void mouse_down(gfx::Point /*where*/) override {
    const std::scoped_lock lock(record_->lock);
    record_->clicks.emplace_back(window()->title());
  }

 private:
  std::shared_ptr<StateRecord> record_;
};

// A window that records its hooks minimize() and screen_changed().
class StateWindow : public Window {
 public:
  StateWindow(gfx::Rect frame, const char* title,
              std::shared_ptr<StateRecord> record,
              WindowFeel feel = WindowFeel::normal)
      : Window(frame, title, WindowLook::titled, feel),
        record_(std::move(record)) {
    (void)use_backend(std::make_unique<PixelBackend>());
    add_child(std::make_unique<ClickView>(bounds(), record_));
  }

  void minimize(bool minimize) override {
    {
      const std::scoped_lock lock(record_->lock);
      record_->minimized.push_back(minimize);
    }
    Window::minimize(minimize);
  }

  void screen_changed(gfx::Rect screen_frame, float scale) override {
    const std::scoped_lock lock(record_->lock);
    record_->screens.emplace_back(screen_frame, scale);
  }

 private:
  std::shared_ptr<StateRecord> record_;
};

// Runs \a work with the window \a title on its thread and waits until idle.
template <typename Work>
void on_window(Driver& driver, const char* title, Work work) {
  (void)driver.window(title).find("content").run(
      [&work](View& view) { work(*view.window()); });
  (void)driver.wait_for_idle();
}

// A shown window \a title of \a record, running.
Messenger show_window(const char* title,
                      const std::shared_ptr<StateRecord>& record,
                      WindowFeel feel = WindowFeel::normal) {
  auto window = std::make_unique<StateWindow>(gfx::Rect{100, 100, 300, 200},
                                              title, record, feel);
  window->show();
  return *Looper::run(std::move(window));
}

void quit(const Messenger& window) {
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

TEST(WindowStateTest, WindowsMinimizeAndComeBack) {
  // What is tested: minimize(true) and minimize(false) of a shown window;
  // the user minimizing it (msg_minimize from the window system), then
  // activate(); msg_minimize false for a window that is not minimized;
  // minimize() of a modal window, of a floating one and of a hidden one.
  // Success criteria: The window and its platform window are minimized
  // and back; the user's minimizing reaches the hook minimize(true) once
  // (the platform's answer to it is no second call); activate() brings it
  // back; "false" for a window not minimized reaches no hook; modal,
  // floating and hidden windows do not minimize (Haiku's rule).
  // Why it matters: Haiku's applications minimize windows and hear when
  // the user does (B_MINIMIZE); an answer of the window system must not
  // loop.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger window = show_window("Doc", record);
  (void)driver.wait_for_idle();
  HeadlessWindow* platform_window = driver.window("Doc").platform_window();
  ASSERT_NE(platform_window, nullptr);
  bool minimized = false;
  bool platform_minimized = false;
  bool back = true;
  bool after_user = false;
  bool after_activate = true;

  // When
  on_window(driver, "Doc", [&](Window& doc) {
    doc.minimize(true);
    minimized = doc.is_minimized();
  });
  platform_minimized = platform_window->is_minimized();
  on_window(driver, "Doc", [&](Window& doc) {
    doc.minimize(false);
    back = doc.is_minimized();
  });
  {
    const std::scoped_lock lock(record->lock);
    record->minimized.clear();
  }
  Message user(msg_minimize);
  (void)user.add_bool("minimize", true);
  ASSERT_TRUE(platform_window->send(user).has_value());
  (void)driver.wait_for_idle();
  on_window(driver, "Doc", [&](Window& doc) {
    after_user = doc.is_minimized();
    doc.activate();
    after_activate = doc.is_minimized();
  });
  Message not_minimized(msg_minimize);
  (void)not_minimized.add_bool("minimize", false);
  ASSERT_TRUE(platform_window->send(not_minimized).has_value());
  (void)driver.wait_for_idle();
  std::vector<bool> hooks;
  {
    const std::scoped_lock lock(record->lock);
    hooks = record->minimized;
  }
  quit(window);
  const Messenger modal = show_window("Modal", record, WindowFeel::modal_app);
  (void)driver.wait_for_idle();
  bool modal_minimized = true;
  bool floating_minimized = true;
  on_window(driver, "Modal", [&](Window& dialog) {
    dialog.minimize(true);
    modal_minimized = dialog.is_minimized();
    dialog.set_feel(WindowFeel::floating_app);
    dialog.minimize(true);
    floating_minimized = dialog.is_minimized();
    dialog.hide();
    dialog.set_feel(WindowFeel::normal);
    dialog.minimize(true);
    modal_minimized = modal_minimized || dialog.is_minimized();
  });
  quit(modal);

  // Then
  EXPECT_TRUE(minimized);
  EXPECT_TRUE(platform_minimized);
  EXPECT_FALSE(back);
  EXPECT_TRUE(after_user);
  EXPECT_FALSE(after_activate);
  // the user's minimizing, then activate() bringing it back
  EXPECT_EQ(hooks, (std::vector<bool>{true, false}));
  EXPECT_FALSE(modal_minimized);
  EXPECT_FALSE(floating_minimized);
}

constexpr std::uint32_t msg_work = four_char_code("work");

// A view that calls its work inside a message of the window, where a menu can
// open (PopUpMenu::go()).
class WorkView : public View {
 public:
  explicit WorkView(std::function<void(View&)> work)
      : View({0, 0, 50, 50}, "work", follow_left_top, ViewFlags()),
        work_(std::move(work)) {}

  void message_received(Message* message) override {
    if (message->what == msg_work) {
      work_(*this);
      return;
    }
    View::message_received(message);
  }

 private:
  std::function<void(View&)> work_;
};

// Calls \a work inside a message of the shown window "Doc" at once.
void in_message(Driver& driver, std::function<void(View&)> work) {
  Messenger target;
  (void)driver.window("Doc").find("content").run([&](View& view) {
    auto owned = std::make_unique<WorkView>(std::move(work));
    view.add_child(std::move(owned));
    target = Messenger(view.child_at(view.count_children() - 1));
  });
  Message reply;
  (void)target.send_message(Message(msg_work), &reply);
  (void)driver.wait_for_idle();
}

// What is open in a window before and after it leaves the screen.
struct OpenThings {
  std::int32_t menu_before = -1;
  std::int32_t menu_after = -1;
  std::int32_t menus_done = 0;
  std::int32_t drag_before = -1;
  std::int32_t drag_after = -1;
};

// Opens a menu in the window "Doc" and calls \a leave, brings the window back
// with \a back; then the same with a drag.
OpenThings leave_with_things_open(Driver& driver,
                                  const std::function<void(Window&)>& leave,
                                  const std::function<void(Window&)>& back) {
  OpenThings seen;
  widgets::PopUpMenu menu("menu", false, false);
  menu.add_item(std::make_unique<widgets::MenuItem>("One", nullptr));
  // the window system's answers to one step come before the next
  const auto come_back = [&](View& view) { back(*view.window()); };
  in_message(driver, [&](View& view) {
    Window& doc = *view.window();
    (void)menu.go(view.convert_to_screen({10, 10}), {.keep_open = true},
                  [&seen](widgets::MenuItem*) { seen.menus_done++; });
    seen.menu_before = doc.count_popups();
    leave(doc);
    seen.menu_after = doc.count_popups();
  });
  in_message(driver, come_back);
  in_message(driver, [&](View& view) {
    Window& doc = *view.window();
    view.drag_message(Message(1), gfx::Rect{0, 0, 20, 20});
    seen.drag_before = doc.count_popups();
    leave(doc);
    seen.drag_after = doc.count_popups();
  });
  in_message(driver, come_back);
  return seen;
}

TEST(WindowStateTest, AWindowThatLeavesTheScreenEndsItsMenusAndDrags) {
  // What is tested: A window with an open pop-up menu, then with a drag
  // started in it, hidden with hide(), and the same with minimize(true); the
  // window system reports nothing meanwhile.
  // Success criteria: The menu and the drag's image are open popups before
  // and gone when the call returns; each menu's done callback is called
  // once.
  // Why it matters: Whether and when a window system reports such a window
  // as inactive, which ends the menus too, differs; without that a menu
  // stayed on the screen without its window.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const Messenger window = show_window("Doc", std::make_shared<StateRecord>());
  (void)driver.wait_for_idle();

  // When
  const OpenThings hidden = leave_with_things_open(
      driver, [](Window& doc) { doc.hide(); }, [](Window& doc) { doc.show(); });
  const OpenThings minimized = leave_with_things_open(
      driver, [](Window& doc) { doc.minimize(true); },
      [](Window& doc) { doc.minimize(false); });
  quit(window);

  // Then
  for (const OpenThings& seen : {hidden, minimized}) {
    EXPECT_EQ(seen.menu_before, 1);
    EXPECT_EQ(seen.menu_after, 0);
    EXPECT_EQ(seen.menus_done, 1);
    EXPECT_EQ(seen.drag_before, 1);
    EXPECT_EQ(seen.drag_after, 0);
  }
}

TEST(WindowStateTest, MinimizingAndComingBackAtOnceSettles) {
  // What is tested: minimize(true) and minimize(false) twice in one message,
  // so that the window system's reports arrive after all four; then a report
  // that the user minimized the window.
  // Success criteria: The application becomes idle with the window and its
  // platform window back; the hook has heard the four calls and at most the
  // four reports. The user's minimizing is followed too.
  // Why it matters: The window asked the window system again for each state
  // it reported, which reported that once more: the window went on being
  // minimized and brought back forever.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger window = show_window("Doc", record);
  (void)driver.wait_for_idle();
  HeadlessWindow* platform_window = driver.window("Doc").platform_window();
  ASSERT_NE(platform_window, nullptr);
  const auto is_minimized = [&driver] {
    bool minimized = false;
    on_window(driver, "Doc",
              [&](Window& doc) { minimized = doc.is_minimized(); });
    return minimized;
  };

  // When
  in_message(driver, [](View& view) {
    for (const bool minimize : {true, false, true, false}) {
      view.window()->minimize(minimize);
    }
  });
  const bool settled = driver.wait_for_idle(1s).has_value();
  const bool minimized = is_minimized();
  const bool platform_minimized = platform_window->is_minimized();
  std::size_t hooks = 0;
  {
    const std::scoped_lock lock(record->lock);
    hooks = record->minimized.size();
  }
  Message user(msg_minimize);
  (void)user.add_bool("minimize", true);
  (void)user.add_bool(reported_field, true);
  ASSERT_TRUE(platform_window->send(user).has_value());
  (void)driver.wait_for_idle();
  const bool after_user = is_minimized();
  quit(window);

  // Then
  EXPECT_TRUE(settled);
  EXPECT_FALSE(minimized);
  EXPECT_FALSE(platform_minimized);
  EXPECT_LE(hooks, 8U);
  EXPECT_TRUE(after_user);
}

TEST(WindowStateTest, AMenuThatEndsMayBringItsWindowBack) {
  // What is tested: hide() and minimize(true) of a window with an open menu
  // whose done callback calls show() and minimize(false).
  // Success criteria: The window is neither hidden nor minimized afterwards,
  // and neither is its platform window.
  // Why it matters: The callback runs inside hide() and minimize(); what it
  // decided must not be overwritten by the call it interrupted.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const Messenger window = show_window("Doc", std::make_shared<StateRecord>());
  (void)driver.wait_for_idle();
  HeadlessWindow* platform_window = driver.window("Doc").platform_window();
  ASSERT_NE(platform_window, nullptr);
  widgets::PopUpMenu menu("menu", false, false);
  menu.add_item(std::make_unique<widgets::MenuItem>("One", nullptr));
  bool hidden = true;
  bool minimized = true;

  // When
  in_message(driver, [&](View& view) {
    Window& doc = *view.window();
    const auto open = [&](const std::function<void()>& done) {
      (void)menu.go(view.convert_to_screen({10, 10}), {.keep_open = true},
                    [done](widgets::MenuItem*) { done(); });
    };
    open([&doc] { doc.show(); });
    doc.hide();
    hidden = doc.is_hidden();
    open([&doc] { doc.minimize(false); });
    doc.minimize(true);
    minimized = doc.is_minimized();
  });
  const bool platform_shown = platform_window->is_shown();
  const bool platform_minimized = platform_window->is_minimized();
  quit(window);

  // Then
  EXPECT_FALSE(hidden);
  EXPECT_FALSE(minimized);
  EXPECT_TRUE(platform_shown);
  EXPECT_FALSE(platform_minimized);
}

TEST(WindowStateTest, TheWindowShownOrActivatedLastIsInFront) {
  // What is tested: is_front() of two shown windows, after the first was
  // activated, after it was minimized, and after both were hidden.
  // Success criteria: The one shown last is in front, then the activated
  // one; a minimized window is not, and the other one is again; hidden
  // windows are not in front.
  // Why it matters: Haiku's code asks IsFront() to decide whether to
  // bring a window forward; minimized and hidden windows are not seen.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger first = show_window("First", record);
  const Messenger second = show_window("Second", record);
  (void)driver.wait_for_idle();
  const auto front = [&driver](const char* title) {
    bool is_front = false;
    on_window(driver, title,
              [&is_front](Window& window) { is_front = window.is_front(); });
    return is_front;
  };

  // When
  const bool first_at_start = front("First");
  const bool second_at_start = front("Second");
  on_window(driver, "First", [](Window& window) { window.activate(); });
  const bool first_activated = front("First");
  const bool second_after_activation = front("Second");
  on_window(driver, "First", [](Window& window) { window.minimize(true); });
  const bool first_minimized = front("First");
  const bool second_after_minimizing = front("Second");
  on_window(driver, "First", [](Window& window) {
    window.minimize(false);
    window.hide();
  });
  on_window(driver, "Second", [](Window& window) { window.hide(); });
  const bool first_hidden = front("First");
  const bool second_hidden = front("Second");
  quit(first);
  quit(second);

  // Then
  EXPECT_FALSE(first_at_start);
  EXPECT_TRUE(second_at_start);
  EXPECT_TRUE(first_activated);
  EXPECT_FALSE(second_after_activation);
  EXPECT_FALSE(first_minimized);
  EXPECT_TRUE(second_after_minimizing);
  EXPECT_FALSE(first_hidden);
  EXPECT_FALSE(second_hidden);
}

TEST(WindowStateTest, WindowsHearWhenTheirScreenChanges) {
  // What is tested: The user changing the screen to 1280 × 720 at scale
  // 2 (HeadlessPlatform::set_screen()) while a window is shown.
  // Success criteria: The window's screen_changed() hears the new screen's
  // frame and scale once; the platform's displays() tells them.
  // Why it matters: Haiku's code relayouts or reloads its bitmaps on
  // B_SCREEN_CHANGED; a window on a screen with another scale needs
  // sharper images.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger window = show_window("Doc", record);
  (void)driver.wait_for_idle();

  // When
  driver.platform().set_screen({1280, 720}, 2);
  (void)driver.wait_for_idle();
  std::vector<std::pair<gfx::Rect, float>> screens;
  {
    const std::scoped_lock lock(record->lock);
    screens = record->screens;
  }
  const std::vector<extension::DisplayInfo> displays =
      driver.platform().displays();
  quit(window);

  // Then
  ASSERT_EQ(screens.size(), 1U);
  EXPECT_EQ(screens[0].first, (gfx::Rect{0, 0, 1280, 720}));
  EXPECT_EQ(screens[0].second, 2);
  ASSERT_EQ(displays.size(), 1U);
  EXPECT_EQ(displays[0].frame, (gfx::Rect{0, 0, 1280, 720}));
  EXPECT_EQ(displays[0].scale, 2);
}

TEST(WindowStateTest, TheUsersScaleEnlargesTheWindowsThatAreOpen) {
  // What is tested: Application::set_ui_scale(1.5) while a window is shown on
  // the virtual screen of 1920 x 1080; a second window made afterwards; then
  // the scale set back to 1.
  // Success criteria: Both windows draw at the scale 1.5: the first one's
  // frame presented last has 1.5 times the pixels, its logical frame stays.
  // Its screen_changed() hears a screen of 1280 x 720 at 1.5, which
  // displays() tells too. Back at 1 it presents the pixels of before.
  // Why it matters: The user sees the change at once, in every window, and
  // layouts, which count in logical pixels, stay as they are (ADR-165).
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger window = show_window("Doc", record);
  (void)driver.wait_for_idle();
  const HeadlessWindow* const shown = driver.platform().windows().front();
  const auto width = [shown] { return shown->last_frame()->width; };
  const std::int32_t before = width();
  const gfx::Rect frame = shown->frame();

  // When
  Application::set_ui_scale(1.5F);
  (void)driver.wait_for_idle();
  const std::int32_t enlarged = width();
  const gfx::Rect frame_enlarged = shown->frame();
  const float scale = shown->scale();
  const std::vector<extension::DisplayInfo> displays =
      driver.platform().displays();
  const Messenger second = show_window("Second", record);
  (void)driver.wait_for_idle();
  const float second_scale = driver.platform().windows().back()->scale();
  std::vector<std::pair<gfx::Rect, float>> screens;
  {
    const std::scoped_lock lock(record->lock);
    screens = record->screens;
  }
  Application::set_ui_scale(1);
  (void)driver.wait_for_idle();
  const std::int32_t after = width();
  quit(second);
  quit(window);

  // Then
  EXPECT_EQ(enlarged, std::lround(static_cast<float>(before) * 1.5F));
  EXPECT_EQ(frame_enlarged, frame);
  EXPECT_EQ(scale, 1.5F);
  EXPECT_EQ(second_scale, 1.5F);
  ASSERT_EQ(displays.size(), 1U);
  EXPECT_EQ(displays[0].frame, (gfx::Rect{0, 0, 1280, 720}));
  EXPECT_EQ(displays[0].scale, 1.5F);
  ASSERT_EQ(screens.size(), 1U);
  EXPECT_EQ(screens[0].first, (gfx::Rect{0, 0, 1280, 720}));
  EXPECT_EQ(screens[0].second, 1.5F);
  EXPECT_EQ(after, before);
}

TEST(WindowStateTest, WindowsGoBehindOthers) {
  // What is tested: Three windows shown one after the other (Three in
  // front); Three sent behind One; Two sent behind all; send_behind() of a
  // window behind itself and behind a looper that is no window.
  // Success criteria: The platform's stacking order and is_front() follow:
  // Two, One, Three; then One, Three, Two. Itself is invalid_argument, a
  // looper not_found (it is no window; ADR-138), and the order stays.
  // Why it matters: Haiku's code sends windows behind others (a palette
  // behind its document, Tracker's windows); the application's own
  // order (is_front(), the target of drags) must agree with the screen.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger one = show_window("One", record);
  (void)driver.wait_for_idle();
  const Messenger two = show_window("Two", record);
  (void)driver.wait_for_idle();
  const Messenger three = show_window("Three", record);
  (void)driver.wait_for_idle();
  auto looper = std::make_unique<Looper>("not a window");
  const Messenger not_window = *Looper::run(std::move(looper));
  const auto order = [&driver] {
    std::string titles;
    for (const HeadlessWindow* window : driver.platform().stacking_order()) {
      titles += (titles.empty() ? "" : " ") + window->title();
    }
    return titles;
  };
  const auto front = [&driver](const char* title) {
    bool is_front = false;
    on_window(driver, title,
              [&is_front](Window& window) { is_front = window.is_front(); });
    return is_front;
  };
  const std::string at_start = order();

  // When
  std::expected<void, Error> behind_one;
  on_window(driver, "Three",
            [&](Window& window) { behind_one = window.send_behind(one); });
  const std::string after_behind_one = order();
  const bool two_in_front = front("Two");
  std::expected<void, Error> behind_all;
  on_window(driver, "Two", [&](Window& window) {
    behind_all = window.send_behind(Messenger());
  });
  const std::string after_behind_all = order();
  const bool one_in_front = front("One");
  const bool two_still_in_front = front("Two");
  std::expected<void, Error> behind_itself;
  std::expected<void, Error> behind_looper;
  on_window(driver, "One", [&](Window& window) {
    behind_itself = window.send_behind(one);
    behind_looper = window.send_behind(not_window);
  });
  const std::string after_refused = order();
  (void)not_window.send_message(msg_quit_requested);
  EXPECT_TRUE(not_window.wait_for_looper_quit(5s).has_value());
  quit(one);
  quit(two);
  quit(three);

  // Then
  EXPECT_EQ(at_start, "Three Two One");
  ASSERT_TRUE(behind_one.has_value()) << behind_one.error().message;
  EXPECT_EQ(after_behind_one, "Two One Three");
  EXPECT_TRUE(two_in_front);
  ASSERT_TRUE(behind_all.has_value()) << behind_all.error().message;
  EXPECT_EQ(after_behind_all, "One Three Two");
  EXPECT_TRUE(one_in_front);
  EXPECT_FALSE(two_still_in_front);
  ASSERT_FALSE(behind_itself.has_value());
  EXPECT_EQ(behind_itself.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(behind_looper.has_value());
  EXPECT_EQ(behind_looper.error().code, ErrorCode::not_found);
  EXPECT_EQ(after_refused, "One Three Two");
}

TEST(WindowStateTest, FloatingWindowsFollowTheApplication) {
  // What is tested: A document window and a palette (floating_app) shown;
  // the user switching to another application (deactivate_all()); the
  // document activated again; the palette hidden while the application is
  // inactive, then the application active again; the palette shown while
  // inactive; a floating_all window while inactive; the palette made
  // normal (set_feel()).
  // Success criteria: The palette floats (is_floating(), always on top). It
  // leaves the screen while the application is inactive and comes back
  // with it, is_hidden() false all the while; hidden by the program it
  // stays hidden; shown while inactive it waits for the application.
  // floating_all stays. Made normal it is no longer on top.
  // Why it matters: Haiku's palettes (B_FLOATING_APP_WINDOW_FEEL) float
  // above their application's windows and vanish when another program is
  // in front, as the app_server does.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger doc = show_window("Doc", record);
  const Messenger palette =
      show_window("Palette", record, WindowFeel::floating_app);
  (void)driver.wait_for_idle();
  HeadlessWindow* doc_window = driver.window("Doc").platform_window();
  HeadlessWindow* palette_window = driver.window("Palette").platform_window();
  ASSERT_NE(doc_window, nullptr);
  ASSERT_NE(palette_window, nullptr);
  doc_window->activate();
  (void)driver.wait_for_idle();
  const auto hidden = [&driver](const char* title) {
    bool is_hidden = true;
    on_window(driver, title,
              [&is_hidden](Window& window) { is_hidden = window.is_hidden(); });
    return is_hidden;
  };
  bool floats = false;
  on_window(driver, "Palette",
            [&floats](Window& window) { floats = window.is_floating(); });

  // When
  const bool on_top = palette_window->is_always_on_top();
  const bool shown_active = palette_window->is_shown();
  driver.platform().deactivate_all();
  (void)driver.wait_for_idle();
  const bool shown_inactive = palette_window->is_shown();
  const bool hidden_inactive = hidden("Palette");
  doc_window->activate();
  (void)driver.wait_for_idle();
  const bool shown_again = palette_window->is_shown();
  driver.platform().deactivate_all();
  (void)driver.wait_for_idle();
  on_window(driver, "Palette", [](Window& window) { window.hide(); });
  doc_window->activate();
  (void)driver.wait_for_idle();
  const bool hidden_by_program = palette_window->is_shown();
  driver.platform().deactivate_all();
  (void)driver.wait_for_idle();
  on_window(driver, "Palette", [](Window& window) { window.show(); });
  const bool shown_while_inactive = palette_window->is_shown();
  const Messenger all = show_window("All", record, WindowFeel::floating_all);
  (void)driver.wait_for_idle();
  const bool all_shown = driver.window("All").platform_window()->is_shown();
  doc_window->activate();
  (void)driver.wait_for_idle();
  const bool shown_when_active = palette_window->is_shown();
  on_window(driver, "Palette",
            [](Window& window) { window.set_feel(WindowFeel::normal); });
  const bool on_top_as_normal = palette_window->is_always_on_top();
  quit(all);
  quit(palette);
  quit(doc);

  // Then
  EXPECT_TRUE(floats);
  EXPECT_TRUE(on_top);
  EXPECT_TRUE(shown_active);
  EXPECT_FALSE(shown_inactive);
  EXPECT_FALSE(hidden_inactive);
  EXPECT_TRUE(shown_again);
  EXPECT_FALSE(hidden_by_program);
  EXPECT_FALSE(shown_while_inactive);
  EXPECT_TRUE(all_shown);
  EXPECT_TRUE(shown_when_active);
  EXPECT_FALSE(on_top_as_normal);
}

// A click at (50, 50) into the window \a title, as the platform sends it.
void click_into(Driver& driver, const char* title) {
  const HeadlessWindow* window = driver.window(title).platform_window();
  for (const std::uint32_t what : {msg_mouse_down, msg_mouse_up}) {
    Message message(what);
    (void)message.add_point("where", {50, 50});
    (void)message.add_int32("buttons", what == msg_mouse_down ? 1 : 0);
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    (void)window->send(message);
  }
  (void)driver.wait_for_idle();
}

TEST(WindowStateTest, AModalSubsetTakesOnlyItsWindows) {
  // What is tested: Windows "A" and "B" and a modal_subset window "Dialog"
  // with A in its subset; clicks into A and B. add_to_subset() of a normal
  // window, of Dialog itself and of a palette (floating_app);
  // remove_from_subset() of a window not in it; a modal_all window.
  // Success criteria: The click into A does not reach it (the dialog takes
  // the input); B hears its click. A normal window has no subset, Dialog
  // cannot hold itself or a window of another feel than the normal one:
  // invalid_argument; B is not in the subset: not_found. modal_all is modal and
  // above all windows.
  // Why it matters: Haiku's document dialogs (B_MODAL_SUBSET_WINDOW_FEEL)
  // block their document only, the application's other windows go on.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger a = show_window("A", record);
  const Messenger b = show_window("B", record);
  const Messenger palette =
      show_window("Palette", record, WindowFeel::floating_app);
  const Messenger dialog =
      show_window("Dialog", record, WindowFeel::modal_subset);
  (void)driver.wait_for_idle();
  std::expected<void, Error> added;
  std::expected<void, Error> normal_subset;
  std::expected<void, Error> itself;
  std::expected<void, Error> floating_member;
  std::expected<void, Error> not_in;

  // When
  on_window(driver, "Dialog", [&](Window& window) {
    added = window.add_to_subset(a);
    itself = window.add_to_subset(dialog);
    floating_member = window.add_to_subset(palette);
    not_in = window.remove_from_subset(b);
  });
  on_window(driver, "A",
            [&](Window& window) { normal_subset = window.add_to_subset(b); });
  click_into(driver, "A");
  click_into(driver, "B");
  std::vector<std::string> clicks;
  {
    const std::scoped_lock lock(record->lock);
    clicks = record->clicks;
  }
  const Messenger all = show_window("All", record, WindowFeel::modal_all);
  (void)driver.wait_for_idle();
  bool all_modal = false;
  on_window(driver, "All",
            [&all_modal](Window& window) { all_modal = window.is_modal(); });
  const bool all_on_top =
      driver.window("All").platform_window()->is_always_on_top();
  quit(all);
  quit(dialog);
  quit(palette);
  quit(b);
  quit(a);

  // Then
  ASSERT_TRUE(added.has_value()) << added.error().message;
  EXPECT_EQ(clicks, std::vector<std::string>{"B"});
  EXPECT_EQ(normal_subset.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(itself.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(floating_member.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(not_in.error().code, ErrorCode::not_found);
  EXPECT_TRUE(all_modal);
  EXPECT_TRUE(all_on_top);
}

TEST(WindowStateTest, AFloatingSubsetFollowsItsFront) {
  // What is tested: Windows "A" and "B" and a floating_subset window
  // "Tools" with A in its subset: A activated, then B, then A again; A
  // taken out of the subset while in front.
  // Success criteria: Tools is on the screen while A is in front, gone
  // while B is, back with A; out of the subset it goes. is_hidden() stays
  // false; it floats above (always on top).
  // Why it matters: Haiku's tool palettes of a document
  // (B_FLOATING_SUBSET_WINDOW_FEEL) show only with their document.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  const auto record = std::make_shared<StateRecord>();
  const Messenger a = show_window("A", record);
  const Messenger b = show_window("B", record);
  const Messenger tools =
      show_window("Tools", record, WindowFeel::floating_subset);
  (void)driver.wait_for_idle();
  const HeadlessWindow* tools_window = driver.window("Tools").platform_window();
  on_window(driver, "Tools",
            [&a](Window& window) { (void)window.add_to_subset(a); });
  const auto activate = [&driver](const char* title) {
    driver.window(title).platform_window()->activate();
    (void)driver.wait_for_idle();
  };

  // When
  activate("A");
  const bool with_a = tools_window->is_shown();
  activate("B");
  const bool with_b = tools_window->is_shown();
  bool hidden_with_b = true;
  on_window(driver, "Tools", [&hidden_with_b](Window& window) {
    hidden_with_b = window.is_hidden();
  });
  activate("A");
  const bool with_a_again = tools_window->is_shown();
  on_window(driver, "Tools",
            [&a](Window& window) { (void)window.remove_from_subset(a); });
  const bool out_of_subset = tools_window->is_shown();
  const bool on_top = tools_window->is_always_on_top();
  quit(tools);
  quit(b);
  quit(a);

  // Then
  EXPECT_TRUE(with_a);
  EXPECT_FALSE(with_b);
  EXPECT_FALSE(hidden_with_b);
  EXPECT_TRUE(with_a_again);
  EXPECT_FALSE(out_of_subset);
  EXPECT_TRUE(on_top);
}

TEST(WindowStateTest, AModalWindowTakesTheInputOfThePopupsItBlocks) {
  // What is tested: A window "A" with a popup of its own (open_popup())
  // whose view notes clicks; a click into the popup, then a modal_app
  // window "Dialog" shown and the popup clicked again.
  // Success criteria: Only the first click reaches the popup's view; the
  // second is blocked, as a click into A would be.
  // Why it matters: Open question Q5 of the defect analysis of
  // 2026-12-06: while a modal window is shown, the other windows take no
  // input (ADR-061); a popup is a surface of its window (ADR-057), but
  // its events went past the check, so a blocked window's popup stayed
  // usable behind the dialog.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger a = show_window("A", record);
  (void)driver.wait_for_idle();
  on_window(driver, "A", [&record](Window& window) {
    (void)window.open_popup(
        std::make_unique<ClickView>(gfx::Rect{120, 120, 200, 180}, record));
  });
  const HeadlessWindow* main = driver.window("A").platform_window();
  HeadlessWindow* popup = nullptr;
  for (HeadlessWindow* candidate : driver.platform().windows()) {
    if (candidate->is_popup() && candidate->parent() == main) {
      popup = candidate;
    }
  }
  ASSERT_NE(popup, nullptr);
  const auto click_popup = [&] {
    for (const std::uint32_t what : {msg_mouse_down, msg_mouse_up}) {
      Message message(what);
      (void)message.add_point("where", {10, 10});
      (void)message.add_int32("buttons", what == msg_mouse_down ? 1 : 0);
      if (what == msg_mouse_down) {
        (void)message.add_int32("clicks", 1);
      }
      (void)popup->send(message);
    }
    (void)driver.wait_for_idle();
  };

  // When
  click_popup();
  const Messenger dialog = show_window("Dialog", record, WindowFeel::modal_app);
  (void)driver.wait_for_idle();
  click_popup();
  std::vector<std::string> clicks;
  {
    const std::scoped_lock lock(record->lock);
    clicks = record->clicks;
  }
  quit(dialog);
  quit(a);

  // Then
  EXPECT_EQ(clicks, std::vector<std::string>{"A"});
}

}  // namespace
