/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a window learns from and asks of the window system: minimizing
// (Haiku's B_MINIMIZE and Minimize()), whether it is in front (is_front())
// and changes of its screen (B_SCREEN_CHANGED, screen_changed()).

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/window.hpp>

#include "support/pixel_backend.hpp"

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
        fRecord(std::move(record)) {}

  void mouse_down(gfx::Point) override {
    std::scoped_lock lock(fRecord->lock);
    fRecord->clicks.emplace_back(window()->title());
  }

 private:
  std::shared_ptr<StateRecord> fRecord;
};

// A window that records its hooks minimize() and screen_changed().
class StateWindow : public Window {
 public:
  StateWindow(gfx::Rect frame, const char* title,
              std::shared_ptr<StateRecord> record,
              WindowFeel feel = WindowFeel::normal)
      : Window(frame, title, WindowLook::titled, feel),
        fRecord(std::move(record)) {
    (void)use_backend(std::make_unique<PixelBackend>());
    add_child(std::make_unique<ClickView>(bounds(), fRecord));
  }

  void minimize(bool minimize) override {
    {
      std::scoped_lock lock(fRecord->lock);
      fRecord->minimized.push_back(minimize);
    }
    Window::minimize(minimize);
  }

  void screen_changed(gfx::Rect screenFrame, float scale) override {
    std::scoped_lock lock(fRecord->lock);
    fRecord->screens.emplace_back(screenFrame, scale);
  }

 private:
  std::shared_ptr<StateRecord> fRecord;
};

// Runs \a work with the window \a title on its thread and waits until idle.
template <typename Work>
void OnWindow(Driver& driver, const char* title, Work work) {
  (void)driver.window(title).find("content").run(
      [&work](View& view) { work(*view.window()); });
  (void)driver.wait_for_idle();
}

// A shown window \a title of \a record, running.
Messenger ShowWindow(const char* title,
                     const std::shared_ptr<StateRecord>& record,
                     WindowFeel feel = WindowFeel::normal) {
  auto window = std::make_unique<StateWindow>(gfx::Rect{100, 100, 300, 200},
                                              title, record, feel);
  window->show();
  return *Looper::run(std::move(window));
}

void quit(const Messenger& window) {
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
}

TEST(WindowStateTest, WindowsMinimizeAndComeBack) {
  // What is tested: minimize(true) and minimize(false) of a shown window;
  // the user minimizing it (msg_minimize from the window system), then
  // activate(); msg_minimize false for a window that is not minimized;
  // minimize() of a modal window and of a hidden one.
  // Success criteria: The window and its platform window are minimized
  // and back; the user's minimizing reaches the hook minimize(true) once
  // (the platform's answer to it is no second call); activate() brings it
  // back; "false" for a window not minimized reaches no hook; modal and
  // hidden windows do not minimize (Haiku's rule).
  // Why it matters: Haiku's applications minimize windows and hear when
  // the user does (B_MINIMIZE); an answer of the window system must not
  // loop.
  //
  // Given
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger window = ShowWindow("Doc", record);
  (void)driver.wait_for_idle();
  HeadlessWindow* platformWindow = driver.window("Doc").platform_window();
  ASSERT_NE(platformWindow, nullptr);
  bool minimized = false;
  bool platformMinimized = false;
  bool back = true;
  bool afterUser = false;
  bool afterActivate = true;

  // When
  OnWindow(driver, "Doc", [&](Window& doc) {
    doc.minimize(true);
    minimized = doc.is_minimized();
  });
  platformMinimized = platformWindow->is_minimized();
  OnWindow(driver, "Doc", [&](Window& doc) {
    doc.minimize(false);
    back = doc.is_minimized();
  });
  {
    std::scoped_lock lock(record->lock);
    record->minimized.clear();
  }
  Message user(msg_minimize);
  (void)user.add_bool("minimize", true);
  ASSERT_TRUE(platformWindow->send(user).has_value());
  (void)driver.wait_for_idle();
  OnWindow(driver, "Doc", [&](Window& doc) {
    afterUser = doc.is_minimized();
    doc.activate();
    afterActivate = doc.is_minimized();
  });
  Message notMinimized(msg_minimize);
  (void)notMinimized.add_bool("minimize", false);
  ASSERT_TRUE(platformWindow->send(notMinimized).has_value());
  (void)driver.wait_for_idle();
  std::vector<bool> hooks;
  {
    std::scoped_lock lock(record->lock);
    hooks = record->minimized;
  }
  quit(window);
  const Messenger modal = ShowWindow("Modal", record, WindowFeel::modal_app);
  (void)driver.wait_for_idle();
  bool modalMinimized = true;
  OnWindow(driver, "Modal", [&](Window& dialog) {
    dialog.minimize(true);
    modalMinimized = dialog.is_minimized();
    dialog.hide();
    dialog.set_feel(WindowFeel::normal);
    dialog.minimize(true);
    modalMinimized = modalMinimized || dialog.is_minimized();
  });
  quit(modal);

  // Then
  EXPECT_TRUE(minimized);
  EXPECT_TRUE(platformMinimized);
  EXPECT_FALSE(back);
  EXPECT_TRUE(afterUser);
  EXPECT_FALSE(afterActivate);
  // the user's minimizing, then activate() bringing it back
  EXPECT_EQ(hooks, (std::vector<bool>{true, false}));
  EXPECT_FALSE(modalMinimized);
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
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger first = ShowWindow("First", record);
  const Messenger second = ShowWindow("Second", record);
  (void)driver.wait_for_idle();
  const auto front = [&driver](const char* title) {
    bool isFront = false;
    OnWindow(driver, title,
             [&isFront](Window& window) { isFront = window.is_front(); });
    return isFront;
  };

  // When
  const bool firstAtStart = front("First");
  const bool secondAtStart = front("Second");
  OnWindow(driver, "First", [](Window& window) { window.activate(); });
  const bool firstActivated = front("First");
  const bool secondAfterActivation = front("Second");
  OnWindow(driver, "First", [](Window& window) { window.minimize(true); });
  const bool firstMinimized = front("First");
  const bool secondAfterMinimizing = front("Second");
  OnWindow(driver, "First", [](Window& window) {
    window.minimize(false);
    window.hide();
  });
  OnWindow(driver, "Second", [](Window& window) { window.hide(); });
  const bool firstHidden = front("First");
  const bool secondHidden = front("Second");
  quit(first);
  quit(second);

  // Then
  EXPECT_FALSE(firstAtStart);
  EXPECT_TRUE(secondAtStart);
  EXPECT_TRUE(firstActivated);
  EXPECT_FALSE(secondAfterActivation);
  EXPECT_FALSE(firstMinimized);
  EXPECT_TRUE(secondAfterMinimizing);
  EXPECT_FALSE(firstHidden);
  EXPECT_FALSE(secondHidden);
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
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger window = ShowWindow("Doc", record);
  (void)driver.wait_for_idle();

  // When
  driver.platform().set_screen({1280, 720}, 2);
  (void)driver.wait_for_idle();
  std::vector<std::pair<gfx::Rect, float>> screens;
  {
    std::scoped_lock lock(record->lock);
    screens = record->screens;
  }
  const std::vector<extension::DisplayInfo> displays =
      driver.platform().displays();
  quit(window);

  // Then
  ASSERT_EQ(screens.size(), 1u);
  EXPECT_EQ(screens[0].first, (gfx::Rect{0, 0, 1280, 720}));
  EXPECT_EQ(screens[0].second, 2);
  ASSERT_EQ(displays.size(), 1u);
  EXPECT_EQ(displays[0].frame, (gfx::Rect{0, 0, 1280, 720}));
  EXPECT_EQ(displays[0].scale, 2);
}

TEST(WindowStateTest, WindowsGoBehindOthers) {
  // What is tested: Three windows shown one after the other (Three in
  // front); Three sent behind One; Two sent behind all; send_behind() of a
  // window behind itself and behind a looper that is no window.
  // Success criteria: The platform's stacking order and is_front() follow:
  // Two, One, Three; then One, Three, Two. Itself and a looper are
  // invalid_argument, and the order stays.
  // Why it matters: Haiku's code sends windows behind others (a palette
  // behind its document, Tracker's windows); the application's own
  // order (is_front(), the target of drags) must agree with the screen.
  //
  // Given
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger one = ShowWindow("One", record);
  (void)driver.wait_for_idle();
  const Messenger two = ShowWindow("Two", record);
  (void)driver.wait_for_idle();
  const Messenger three = ShowWindow("Three", record);
  (void)driver.wait_for_idle();
  auto looper = std::make_unique<Looper>("not a window");
  const Messenger notWindow = *Looper::run(std::move(looper));
  const auto order = [&driver] {
    std::string titles;
    for (const HeadlessWindow* window : driver.platform().stacking_order()) {
      titles += (titles.empty() ? "" : " ") + window->title();
    }
    return titles;
  };
  const auto front = [&driver](const char* title) {
    bool isFront = false;
    OnWindow(driver, title,
             [&isFront](Window& window) { isFront = window.is_front(); });
    return isFront;
  };
  const std::string atStart = order();

  // When
  std::expected<void, Error> behindOne;
  OnWindow(driver, "Three",
           [&](Window& window) { behindOne = window.send_behind(one); });
  const std::string afterBehindOne = order();
  const bool twoInFront = front("Two");
  std::expected<void, Error> behindAll;
  OnWindow(driver, "Two", [&](Window& window) {
    behindAll = window.send_behind(Messenger());
  });
  const std::string afterBehindAll = order();
  const bool oneInFront = front("One");
  const bool twoStillInFront = front("Two");
  std::expected<void, Error> behindItself;
  std::expected<void, Error> behindLooper;
  OnWindow(driver, "One", [&](Window& window) {
    behindItself = window.send_behind(one);
    behindLooper = window.send_behind(notWindow);
  });
  const std::string afterRefused = order();
  (void)notWindow.send_message(msg_quit_requested);
  (void)notWindow.wait_for_looper_quit(5s);
  quit(one);
  quit(two);
  quit(three);

  // Then
  EXPECT_EQ(atStart, "Three Two One");
  ASSERT_TRUE(behindOne.has_value()) << behindOne.error().message;
  EXPECT_EQ(afterBehindOne, "Two One Three");
  EXPECT_TRUE(twoInFront);
  ASSERT_TRUE(behindAll.has_value()) << behindAll.error().message;
  EXPECT_EQ(afterBehindAll, "One Three Two");
  EXPECT_TRUE(oneInFront);
  EXPECT_FALSE(twoStillInFront);
  ASSERT_FALSE(behindItself.has_value());
  EXPECT_EQ(behindItself.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(behindLooper.has_value());
  EXPECT_EQ(behindLooper.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(afterRefused, "One Three Two");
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
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger doc = ShowWindow("Doc", record);
  const Messenger palette =
      ShowWindow("Palette", record, WindowFeel::floating_app);
  (void)driver.wait_for_idle();
  HeadlessWindow* docWindow = driver.window("Doc").platform_window();
  HeadlessWindow* paletteWindow = driver.window("Palette").platform_window();
  ASSERT_NE(docWindow, nullptr);
  ASSERT_NE(paletteWindow, nullptr);
  docWindow->activate();
  (void)driver.wait_for_idle();
  const auto hidden = [&driver](const char* title) {
    bool isHidden = true;
    OnWindow(driver, title,
             [&isHidden](Window& window) { isHidden = window.is_hidden(); });
    return isHidden;
  };
  bool floats = false;
  OnWindow(driver, "Palette",
           [&floats](Window& window) { floats = window.is_floating(); });

  // When
  const bool onTop = paletteWindow->is_always_on_top();
  const bool shownActive = paletteWindow->is_shown();
  driver.platform().deactivate_all();
  (void)driver.wait_for_idle();
  const bool shownInactive = paletteWindow->is_shown();
  const bool hiddenInactive = hidden("Palette");
  docWindow->activate();
  (void)driver.wait_for_idle();
  const bool shownAgain = paletteWindow->is_shown();
  driver.platform().deactivate_all();
  (void)driver.wait_for_idle();
  OnWindow(driver, "Palette", [](Window& window) { window.hide(); });
  docWindow->activate();
  (void)driver.wait_for_idle();
  const bool hiddenByProgram = paletteWindow->is_shown();
  driver.platform().deactivate_all();
  (void)driver.wait_for_idle();
  OnWindow(driver, "Palette", [](Window& window) { window.show(); });
  const bool shownWhileInactive = paletteWindow->is_shown();
  const Messenger all = ShowWindow("All", record, WindowFeel::floating_all);
  (void)driver.wait_for_idle();
  const bool allShown = driver.window("All").platform_window()->is_shown();
  docWindow->activate();
  (void)driver.wait_for_idle();
  const bool shownWhenActive = paletteWindow->is_shown();
  OnWindow(driver, "Palette",
           [](Window& window) { window.set_feel(WindowFeel::normal); });
  const bool onTopAsNormal = paletteWindow->is_always_on_top();
  quit(all);
  quit(palette);
  quit(doc);

  // Then
  EXPECT_TRUE(floats);
  EXPECT_TRUE(onTop);
  EXPECT_TRUE(shownActive);
  EXPECT_FALSE(shownInactive);
  EXPECT_FALSE(hiddenInactive);
  EXPECT_TRUE(shownAgain);
  EXPECT_FALSE(hiddenByProgram);
  EXPECT_FALSE(shownWhileInactive);
  EXPECT_TRUE(allShown);
  EXPECT_TRUE(shownWhenActive);
  EXPECT_FALSE(onTopAsNormal);
}

// A click at (50, 50) into the window \a title, as the platform sends it.
void ClickInto(Driver& driver, const char* title) {
  HeadlessWindow* window = driver.window(title).platform_window();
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
  // cannot hold itself or a window of another feel than the normal one,
  // and B is not in the subset: all invalid_argument. modal_all is modal and
  // above all windows.
  // Why it matters: Haiku's document dialogs (B_MODAL_SUBSET_WINDOW_FEEL)
  // block their document only, the application's other windows go on.
  //
  // Given
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger a = ShowWindow("A", record);
  const Messenger b = ShowWindow("B", record);
  const Messenger palette =
      ShowWindow("Palette", record, WindowFeel::floating_app);
  const Messenger dialog =
      ShowWindow("Dialog", record, WindowFeel::modal_subset);
  (void)driver.wait_for_idle();
  std::expected<void, Error> added;
  std::expected<void, Error> normalSubset;
  std::expected<void, Error> itself;
  std::expected<void, Error> floatingMember;
  std::expected<void, Error> notIn;

  // When
  OnWindow(driver, "Dialog", [&](Window& window) {
    added = window.add_to_subset(a);
    itself = window.add_to_subset(dialog);
    floatingMember = window.add_to_subset(palette);
    notIn = window.remove_from_subset(b);
  });
  OnWindow(driver, "A",
           [&](Window& window) { normalSubset = window.add_to_subset(b); });
  ClickInto(driver, "A");
  ClickInto(driver, "B");
  std::vector<std::string> clicks;
  {
    std::scoped_lock lock(record->lock);
    clicks = record->clicks;
  }
  const Messenger all = ShowWindow("All", record, WindowFeel::modal_all);
  (void)driver.wait_for_idle();
  bool allModal = false;
  OnWindow(driver, "All",
           [&allModal](Window& window) { allModal = window.is_modal(); });
  const bool allOnTop =
      driver.window("All").platform_window()->is_always_on_top();
  quit(all);
  quit(dialog);
  quit(palette);
  quit(b);
  quit(a);

  // Then
  ASSERT_TRUE(added.has_value()) << added.error().message;
  EXPECT_EQ(clicks, std::vector<std::string>{"B"});
  EXPECT_EQ(normalSubset.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(itself.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(floatingMember.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(notIn.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(allModal);
  EXPECT_TRUE(allOnTop);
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
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger a = ShowWindow("A", record);
  const Messenger b = ShowWindow("B", record);
  const Messenger tools =
      ShowWindow("Tools", record, WindowFeel::floating_subset);
  (void)driver.wait_for_idle();
  HeadlessWindow* toolsWindow = driver.window("Tools").platform_window();
  OnWindow(driver, "Tools",
           [&a](Window& window) { (void)window.add_to_subset(a); });
  const auto activate = [&driver](const char* title) {
    driver.window(title).platform_window()->activate();
    (void)driver.wait_for_idle();
  };

  // When
  activate("A");
  const bool withA = toolsWindow->is_shown();
  activate("B");
  const bool withB = toolsWindow->is_shown();
  bool hiddenWithB = true;
  OnWindow(driver, "Tools", [&hiddenWithB](Window& window) {
    hiddenWithB = window.is_hidden();
  });
  activate("A");
  const bool withAAgain = toolsWindow->is_shown();
  OnWindow(driver, "Tools",
           [&a](Window& window) { (void)window.remove_from_subset(a); });
  const bool outOfSubset = toolsWindow->is_shown();
  const bool onTop = toolsWindow->is_always_on_top();
  quit(tools);
  quit(b);
  quit(a);

  // Then
  EXPECT_TRUE(withA);
  EXPECT_FALSE(withB);
  EXPECT_FALSE(hiddenWithB);
  EXPECT_TRUE(withAAgain);
  EXPECT_FALSE(outOfSubset);
  EXPECT_TRUE(onTop);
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
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-state-test");
  Driver driver(app);
  auto record = std::make_shared<StateRecord>();
  const Messenger a = ShowWindow("A", record);
  (void)driver.wait_for_idle();
  OnWindow(driver, "A", [&record](Window& window) {
    (void)window.open_popup(
        std::make_unique<ClickView>(gfx::Rect{120, 120, 200, 180}, record));
  });
  HeadlessWindow* main = driver.window("A").platform_window();
  HeadlessWindow* popup = nullptr;
  for (HeadlessWindow* candidate : driver.platform().windows()) {
    if (candidate->is_popup() && candidate->parent() == main) {
      popup = candidate;
    }
  }
  ASSERT_NE(popup, nullptr);
  const auto clickPopup = [&] {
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
  clickPopup();
  const Messenger dialog = ShowWindow("Dialog", record, WindowFeel::modal_app);
  (void)driver.wait_for_idle();
  clickPopup();
  std::vector<std::string> clicks;
  {
    std::scoped_lock lock(record->lock);
    clicks = record->clicks;
  }
  quit(dialog);
  quit(a);

  // Then
  EXPECT_EQ(clicks, std::vector<std::string>{"A"});
}

}  // namespace
