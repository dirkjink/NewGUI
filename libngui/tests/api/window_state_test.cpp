/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a window learns from and asks of the window system: minimizing
// (Haiku's B_MINIMIZE and Minimize()), whether it is in front (IsFront())
// and changes of its screen (B_SCREEN_CHANGED, ScreenChanged()).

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
class ClickView : public BView {
 public:
  ClickView(gfx::Rect frame, std::shared_ptr<StateRecord> record)
      : BView(frame, "content", kFollowAll, BViewFlags()),
        fRecord(std::move(record)) {}

  void MouseDown(gfx::Point) override {
    std::scoped_lock lock(fRecord->lock);
    fRecord->clicks.emplace_back(Window()->Title());
  }

 private:
  std::shared_ptr<StateRecord> fRecord;
};

// A window that records its hooks Minimize() and ScreenChanged().
class StateWindow : public BWindow {
 public:
  StateWindow(gfx::Rect frame, const char* title,
              std::shared_ptr<StateRecord> record,
              BWindowFeel feel = BWindowFeel::Normal)
      : BWindow(frame, title, BWindowLook::Titled, feel),
        fRecord(std::move(record)) {
    (void)UseBackend(std::make_unique<PixelBackend>());
    AddChild(std::make_unique<ClickView>(Bounds(), fRecord));
  }

  void Minimize(bool minimize) override {
    {
      std::scoped_lock lock(fRecord->lock);
      fRecord->minimized.push_back(minimize);
    }
    BWindow::Minimize(minimize);
  }

  void ScreenChanged(gfx::Rect screenFrame, float scale) override {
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
      [&work](BView& view) { work(*view.Window()); });
  (void)driver.wait_for_idle();
}

// A shown window \a title of \a record, running.
Messenger ShowWindow(const char* title,
                     const std::shared_ptr<StateRecord>& record,
                     BWindowFeel feel = BWindowFeel::Normal) {
  auto window = std::make_unique<StateWindow>(gfx::Rect{100, 100, 300, 200},
                                              title, record, feel);
  window->Show();
  return *Looper::run(std::move(window));
}

void quit(const Messenger& window) {
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
}

TEST(WindowStateTest, WindowsMinimizeAndComeBack) {
  // What is tested: Minimize(true) and Minimize(false) of a shown window;
  // the user minimizing it (msg_minimize from the window system), then
  // Activate(); msg_minimize false for a window that is not minimized;
  // Minimize() of a modal window and of a hidden one.
  // Success criteria: The window and its platform window are minimized
  // and back; the user's minimizing reaches the hook Minimize(true) once
  // (the platform's answer to it is no second call); Activate() brings it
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
  OnWindow(driver, "Doc", [&](BWindow& doc) {
    doc.Minimize(true);
    minimized = doc.IsMinimized();
  });
  platformMinimized = platformWindow->is_minimized();
  OnWindow(driver, "Doc", [&](BWindow& doc) {
    doc.Minimize(false);
    back = doc.IsMinimized();
  });
  {
    std::scoped_lock lock(record->lock);
    record->minimized.clear();
  }
  Message user(msg_minimize);
  (void)user.add_bool("minimize", true);
  ASSERT_TRUE(platformWindow->send(user).has_value());
  (void)driver.wait_for_idle();
  OnWindow(driver, "Doc", [&](BWindow& doc) {
    afterUser = doc.IsMinimized();
    doc.Activate();
    afterActivate = doc.IsMinimized();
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
  const Messenger modal = ShowWindow("Modal", record, BWindowFeel::ModalApp);
  (void)driver.wait_for_idle();
  bool modalMinimized = true;
  OnWindow(driver, "Modal", [&](BWindow& dialog) {
    dialog.Minimize(true);
    modalMinimized = dialog.IsMinimized();
    dialog.Hide();
    dialog.SetFeel(BWindowFeel::Normal);
    dialog.Minimize(true);
    modalMinimized = modalMinimized || dialog.IsMinimized();
  });
  quit(modal);

  // Then
  EXPECT_TRUE(minimized);
  EXPECT_TRUE(platformMinimized);
  EXPECT_FALSE(back);
  EXPECT_TRUE(afterUser);
  EXPECT_FALSE(afterActivate);
  // the user's minimizing, then Activate() bringing it back
  EXPECT_EQ(hooks, (std::vector<bool>{true, false}));
  EXPECT_FALSE(modalMinimized);
}

TEST(WindowStateTest, TheWindowShownOrActivatedLastIsInFront) {
  // What is tested: IsFront() of two shown windows, after the first was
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
             [&isFront](BWindow& window) { isFront = window.IsFront(); });
    return isFront;
  };

  // When
  const bool firstAtStart = front("First");
  const bool secondAtStart = front("Second");
  OnWindow(driver, "First", [](BWindow& window) { window.Activate(); });
  const bool firstActivated = front("First");
  const bool secondAfterActivation = front("Second");
  OnWindow(driver, "First", [](BWindow& window) { window.Minimize(true); });
  const bool firstMinimized = front("First");
  const bool secondAfterMinimizing = front("Second");
  OnWindow(driver, "First", [](BWindow& window) {
    window.Minimize(false);
    window.Hide();
  });
  OnWindow(driver, "Second", [](BWindow& window) { window.Hide(); });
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
  // Success criteria: The window's ScreenChanged() hears the new screen's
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
  // front); Three sent behind One; Two sent behind all; SendBehind() of a
  // window behind itself and behind a looper that is no window.
  // Success criteria: The platform's stacking order and IsFront() follow:
  // Two, One, Three; then One, Three, Two. Itself and a looper are
  // invalid_argument, and the order stays.
  // Why it matters: Haiku's code sends windows behind others (a palette
  // behind its document, Tracker's windows); the application's own
  // order (IsFront(), the target of drags) must agree with the screen.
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
             [&isFront](BWindow& window) { isFront = window.IsFront(); });
    return isFront;
  };
  const std::string atStart = order();

  // When
  std::expected<void, Error> behindOne;
  OnWindow(driver, "Three",
           [&](BWindow& window) { behindOne = window.SendBehind(one); });
  const std::string afterBehindOne = order();
  const bool twoInFront = front("Two");
  std::expected<void, Error> behindAll;
  OnWindow(driver, "Two", [&](BWindow& window) {
    behindAll = window.SendBehind(Messenger());
  });
  const std::string afterBehindAll = order();
  const bool oneInFront = front("One");
  const bool twoStillInFront = front("Two");
  std::expected<void, Error> behindItself;
  std::expected<void, Error> behindLooper;
  OnWindow(driver, "One", [&](BWindow& window) {
    behindItself = window.SendBehind(one);
    behindLooper = window.SendBehind(notWindow);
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
  // What is tested: A document window and a palette (FloatingApp) shown;
  // the user switching to another application (deactivate_all()); the
  // document activated again; the palette hidden while the application is
  // inactive, then the application active again; the palette shown while
  // inactive; a FloatingAll window while inactive; the palette made
  // normal (SetFeel()).
  // Success criteria: The palette floats (IsFloating(), always on top). It
  // leaves the screen while the application is inactive and comes back
  // with it, IsHidden() false all the while; hidden by the program it
  // stays hidden; shown while inactive it waits for the application.
  // FloatingAll stays. Made normal it is no longer on top.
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
      ShowWindow("Palette", record, BWindowFeel::FloatingApp);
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
             [&isHidden](BWindow& window) { isHidden = window.IsHidden(); });
    return isHidden;
  };
  bool floats = false;
  OnWindow(driver, "Palette",
           [&floats](BWindow& window) { floats = window.IsFloating(); });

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
  OnWindow(driver, "Palette", [](BWindow& window) { window.Hide(); });
  docWindow->activate();
  (void)driver.wait_for_idle();
  const bool hiddenByProgram = paletteWindow->is_shown();
  driver.platform().deactivate_all();
  (void)driver.wait_for_idle();
  OnWindow(driver, "Palette", [](BWindow& window) { window.Show(); });
  const bool shownWhileInactive = paletteWindow->is_shown();
  const Messenger all = ShowWindow("All", record, BWindowFeel::FloatingAll);
  (void)driver.wait_for_idle();
  const bool allShown = driver.window("All").platform_window()->is_shown();
  docWindow->activate();
  (void)driver.wait_for_idle();
  const bool shownWhenActive = paletteWindow->is_shown();
  OnWindow(driver, "Palette",
           [](BWindow& window) { window.SetFeel(BWindowFeel::Normal); });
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
  // What is tested: Windows "A" and "B" and a ModalSubset window "Dialog"
  // with A in its subset; clicks into A and B. AddToSubset() of a normal
  // window, of Dialog itself and of a palette (FloatingApp);
  // RemoveFromSubset() of a window not in it; a ModalAll window.
  // Success criteria: The click into A does not reach it (the dialog takes
  // the input); B hears its click. A normal window has no subset, Dialog
  // cannot hold itself or a window of another feel than the normal one,
  // and B is not in the subset: all invalid_argument. ModalAll is modal and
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
      ShowWindow("Palette", record, BWindowFeel::FloatingApp);
  const Messenger dialog =
      ShowWindow("Dialog", record, BWindowFeel::ModalSubset);
  (void)driver.wait_for_idle();
  std::expected<void, Error> added;
  std::expected<void, Error> normalSubset;
  std::expected<void, Error> itself;
  std::expected<void, Error> floatingMember;
  std::expected<void, Error> notIn;

  // When
  OnWindow(driver, "Dialog", [&](BWindow& window) {
    added = window.AddToSubset(a);
    itself = window.AddToSubset(dialog);
    floatingMember = window.AddToSubset(palette);
    notIn = window.RemoveFromSubset(b);
  });
  OnWindow(driver, "A",
           [&](BWindow& window) { normalSubset = window.AddToSubset(b); });
  ClickInto(driver, "A");
  ClickInto(driver, "B");
  std::vector<std::string> clicks;
  {
    std::scoped_lock lock(record->lock);
    clicks = record->clicks;
  }
  const Messenger all = ShowWindow("All", record, BWindowFeel::ModalAll);
  (void)driver.wait_for_idle();
  bool allModal = false;
  OnWindow(driver, "All",
           [&allModal](BWindow& window) { allModal = window.IsModal(); });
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
  // What is tested: Windows "A" and "B" and a FloatingSubset window
  // "Tools" with A in its subset: A activated, then B, then A again; A
  // taken out of the subset while in front.
  // Success criteria: Tools is on the screen while A is in front, gone
  // while B is, back with A; out of the subset it goes. IsHidden() stays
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
      ShowWindow("Tools", record, BWindowFeel::FloatingSubset);
  (void)driver.wait_for_idle();
  HeadlessWindow* toolsWindow = driver.window("Tools").platform_window();
  OnWindow(driver, "Tools",
           [&a](BWindow& window) { (void)window.AddToSubset(a); });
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
  OnWindow(driver, "Tools", [&hiddenWithB](BWindow& window) {
    hiddenWithB = window.IsHidden();
  });
  activate("A");
  const bool withAAgain = toolsWindow->is_shown();
  OnWindow(driver, "Tools",
           [&a](BWindow& window) { (void)window.RemoveFromSubset(a); });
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
  // What is tested: A window "A" with a popup of its own (OpenPopup())
  // whose view notes clicks; a click into the popup, then a ModalApp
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
  OnWindow(driver, "A", [&record](BWindow& window) {
    (void)window.OpenPopup(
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
  const Messenger dialog = ShowWindow("Dialog", record, BWindowFeel::ModalApp);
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
