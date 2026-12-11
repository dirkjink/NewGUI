/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/file_panel.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/window.hpp>

#include <libngui/private/utf8_path.hpp>
#include "support/fake_platform.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using test::FakePlatform;

constexpr std::uint32_t kShowPanel = FourCharCode("SHOW");

// The messages a looper received, shared with the test.
struct Inbox {
  std::mutex lock;
  std::condition_variable changed;
  std::vector<BMessage> messages;

  // The messages, once there are \a count (or after 5 s).
  std::vector<BMessage> WaitFor(std::size_t count) {
    std::unique_lock guard(lock);
    changed.wait_for(guard, 5s, [&] { return messages.size() >= count; });
    return messages;
  }
};

// A looper that keeps what it receives in an Inbox.
class InboxLooper : public BLooper {
 public:
  explicit InboxLooper(std::shared_ptr<Inbox> inbox)
      : BLooper("inbox"), fInbox(std::move(inbox)) {}

  void MessageReceived(BMessage* message) override {
    {
      std::scoped_lock guard(fInbox->lock);
      fInbox->messages.push_back(*message);
    }
    fInbox->changed.notify_all();
  }

 private:
  std::shared_ptr<Inbox> fInbox;
};

// A window that shows the panel it is given when it gets kShowPanel, on
// its own thread.
class PanelWindow : public BWindow {
 public:
  explicit PanelWindow(BFilePanel* panel)
      : BWindow({0, 0, 100, 100}, "panel"), fPanel(panel) {}

  void MessageReceived(BMessage* message) override {
    if (message->what == kShowPanel) {
      (void)fPanel->Show();
      (void)message->SendReply(BMessage(kShowPanel));
      return;
    }
    BWindow::MessageReceived(message);
  }

 private:
  BFilePanel* fPanel;
};

// A running application on the fake platform, with an inbox looper.
class RunningPanels {
 public:
  RunningPanels()
      : fApp("application/x-vnd.ngui-file-panel-test"),
        fInbox(std::make_shared<Inbox>()) {
    fApp.SetPulseRate(Clock::Time::zero());
    auto fake = std::make_unique<FakePlatform>();
    fPlatform = fake.get();
    EXPECT_TRUE(fApp.UsePlatform(std::move(fake)).has_value());
    fRunner = std::thread([this] { (void)fApp.Run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    fTarget = *BLooper::Run(std::make_unique<InboxLooper>(fInbox));
  }

  ~RunningPanels() {
    (void)fTarget.SendMessage(kQuitRequested);
    (void)fTarget.WaitForLooperQuit(5s);
    (void)AppMessenger().SendMessage(kQuitRequested);
    fRunner.join();
  }

  FakePlatform& Platform() { return *fPlatform; }

  BMessenger Target() const { return fTarget; }

  Inbox& Received() { return *fInbox; }

 private:
  BApplication fApp;
  FakePlatform* fPlatform = nullptr;
  std::thread fRunner;
  std::shared_ptr<Inbox> fInbox;
  BMessenger fTarget;
};

TEST(FilePanelTest, AnOpenPanelSendsThePathsThenCancel) {
  // What is tested: An open panel for several files, starting in /home,
  // with a title, button labels and a filter, shown twice while its
  // dialog shows; the dialog answered with two paths.
  // Success criteria: One system dialog: Open, many, at /home, with the
  // title, labels and filter. While it shows, IsShowing() is true and a
  // second Show() opens no second dialog. The target gets
  // kRefsReceived with both paths in "paths" (UTF-8 kept), then kCancel
  // with "old_what" kRefsReceived and "source" the panel, as Haiku's panel
  // does when it closes; then IsShowing() is false.
  // Why it matters: Applications open documents through BFilePanel, as in
  // Haiku, now with the system's dialog.
  //
  // Given
  RunningPanels app;
  BFilePanel panel(BFilePanelMode::Open, app.Target(), "/home");
  panel.SetTitle("Open a picture");
  panel.SetButtonLabel(BFilePanelButton::Default, "Load");
  panel.SetButtonLabel(BFilePanelButton::Cancel, "Never mind");
  panel.AddFilter("Pictures", "png;jpg");

  // When
  ASSERT_TRUE(panel.Show().has_value());
  const bool showing = panel.IsShowing();
  ASSERT_TRUE(panel.Show().has_value());
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app.Platform().Dialogs();
  ASSERT_TRUE(app.Platform().AnswerDialog(
      0, std::vector<std::string>{"/home/a.png", "/home/b ä.jpg"}));
  const std::vector<BMessage> received = app.Received().WaitFor(2);

  // Then
  EXPECT_TRUE(showing);
  EXPECT_FALSE(panel.IsShowing());
  ASSERT_EQ(dialogs.size(), 1u);
  EXPECT_EQ(dialogs[0].kind, platform::extension::FileDialogSpec::Kind::open);
  EXPECT_TRUE(dialogs[0].many);
  EXPECT_EQ(dialogs[0].location, "/home");
  EXPECT_EQ(dialogs[0].title, "Open a picture");
  EXPECT_EQ(dialogs[0].accept_label, "Load");
  EXPECT_EQ(dialogs[0].cancel_label, "Never mind");
  ASSERT_EQ(dialogs[0].filters.size(), 1u);
  EXPECT_EQ(dialogs[0].filters[0].second, "png;jpg");
  EXPECT_EQ(dialogs[0].parent, nullptr);
  ASSERT_EQ(received.size(), 2u);
  EXPECT_EQ(received[0].what, kRefsReceived);
  EXPECT_EQ(received[0].GetString("paths", ""), "/home/a.png");
  EXPECT_EQ(received[0].FindString("paths", 1).value_or(""), "/home/b ä.jpg");
  EXPECT_EQ(received[1].what, kCancel);
  EXPECT_EQ(received[1].GetInt32("old_what", 0),
            static_cast<std::int32_t>(kRefsReceived));
  EXPECT_EQ(received[1].GetPointer("source", nullptr), &panel);
}

TEST(FilePanelTest, ASavePanelSendsFolderAndName) {
  // What is tested: A save panel with its own message (what 'SVME'),
  // starting in /tmp/x and suggesting "out.txt": answered with a path;
  // shown again and canceled; shown again and failing.
  // Success criteria: The dialog is Save, not many, at /tmp/x and
  // out.txt, joined with the system's separator. The choice comes in the
  // panel's message with "directory" /tmp/x/sub and "name" out.txt, then
  // kCancel with "old_what" 'SVME'. A canceled dialog sends only kCancel;
  // a failing one kCancel with "error".
  // Why it matters: Saving goes through B_SAVE_REQUESTED's fields, as in
  // Haiku; a program learns that the panel closed either way.
  //
  // Given
  RunningPanels app;
  constexpr std::uint32_t kSaveMe = FourCharCode("SVME");
  BFilePanel panel(BFilePanelMode::Save, app.Target(), "/tmp/x", {}, true,
                   std::make_unique<BMessage>(kSaveMe));
  panel.SetSaveText("out.txt");

  // When
  ASSERT_TRUE(panel.Show().has_value());
  ASSERT_TRUE(app.Platform().AnswerDialog(
      0, std::vector<std::string>{"/tmp/x/sub/out.txt"}));
  (void)app.Received().WaitFor(2);
  ASSERT_TRUE(panel.Show().has_value());
  ASSERT_TRUE(app.Platform().AnswerDialog(1, std::vector<std::string>{}));
  (void)app.Received().WaitFor(3);
  ASSERT_TRUE(panel.Show().has_value());
  ASSERT_TRUE(
      app.Platform().AnswerDialog(2, Failure(ErrorCode::IoError, "no portal")));
  const std::vector<BMessage> received = app.Received().WaitFor(4);
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app.Platform().Dialogs();

  // Then
  ASSERT_EQ(dialogs.size(), 3u);
  EXPECT_EQ(dialogs[0].kind, platform::extension::FileDialogSpec::Kind::save);
  EXPECT_FALSE(dialogs[0].many);
  // joined with the system's separator (a backslash under Windows)
  EXPECT_EQ(dialogs[0].location,
            (std::filesystem::path("/tmp/x") / "out.txt").string());
  ASSERT_EQ(received.size(), 4u);
  EXPECT_EQ(received[0].what, kSaveMe);
  EXPECT_EQ(received[0].GetString("directory", ""), "/tmp/x/sub");
  EXPECT_EQ(received[0].GetString("name", ""), "out.txt");
  EXPECT_EQ(received[1].what, kCancel);
  EXPECT_EQ(received[1].GetInt32("old_what", 0),
            static_cast<std::int32_t>(kSaveMe));
  EXPECT_EQ(received[2].what, kCancel);
  EXPECT_EQ(received[3].what, kCancel);
  EXPECT_EQ(received[3].GetString("error", ""), "no portal");
}

TEST(FilePanelTest, AFilterThatIsNoListOfExtensionsIsRefused) {
  // What is tested: Show() with filters whose patterns SDL's dialogs do
  // not take ("*.zip", "", "zip;", ";zip", "zip;;gz", "pdf ps", "*;zip"),
  // then with patterns they take ("tar.gz;7z", "*", "x-y_1").
  // Success criteria: Each of the first fails with InvalidArgument whose
  // message names the pattern, shows no dialog and leaves the panel not
  // showing. The others show one dialog with all three filters.
  // Why it matters: SDL shows no dialog for such a pattern and tells only
  // the dialog's callback, so the panel answered with a silent kCancel:
  // Beezer's "New" passed "*.zip" and did nothing. The headless platform
  // takes any pattern, so Beezer's tests did not see it.
  //
  // Given
  RunningPanels app;
  const std::vector<std::string> refused = {"*.zip",   "",       "zip;", ";zip",
                                            "zip;;gz", "pdf ps", "*;zip"};

  // When
  std::vector<std::expected<void, Error>> results;
  std::vector<bool> showing;
  for (const std::string& patterns : refused) {
    BFilePanel panel(BFilePanelMode::Save, app.Target());
    panel.AddFilter("Archives", patterns);
    results.push_back(panel.Show());
    showing.push_back(panel.IsShowing());
  }
  const std::size_t dialogsForRefused = app.Platform().Dialogs().size();
  BFilePanel panel(BFilePanelMode::Save, app.Target());
  panel.AddFilter("Archives", "tar.gz;7z");
  panel.AddFilter("Everything", "*");
  panel.AddFilter("Odd", "x-y_1");
  const auto shown = panel.Show();
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app.Platform().Dialogs();
  ASSERT_TRUE(app.Platform().AnswerDialog(0, std::vector<std::string>{}));

  // Then
  for (std::size_t i = 0; i < refused.size(); i++) {
    ASSERT_FALSE(results[i].has_value()) << refused[i];
    EXPECT_EQ(results[i].error().code, ErrorCode::InvalidArgument)
        << refused[i];
    EXPECT_NE(results[i].error().message.find("\"" + refused[i] + "\""),
              std::string::npos)
        << results[i].error().message;
    EXPECT_FALSE(showing[i]) << refused[i];
  }
  EXPECT_EQ(dialogsForRefused, 0u);
  EXPECT_TRUE(shown.has_value());
  ASSERT_EQ(dialogs.size(), 1u);
  ASSERT_EQ(dialogs[0].filters.size(), 3u);
  EXPECT_EQ(dialogs[0].filters[0].second, "tar.gz;7z");
  EXPECT_EQ(dialogs[0].filters[1].second, "*");
  EXPECT_EQ(dialogs[0].filters[2].second, "x-y_1");
}

TEST(FilePanelTest, TextThatIsNoUtf8IsNoPathOnWindowsOnly) {
  // What is tested: detail::PathFromUtf8() of "a\xFF" (a byte that is no
  // UTF-8) and of "a\xC3\xA9" (UTF-8 for "aé").
  // Success criteria: Under Windows "a\xFF" is no path (nullopt), and
  // nothing is thrown; elsewhere its bytes are the path. "aé" is a path
  // everywhere, under Windows as the UTF-16 "aé".
  // Why it matters: Open question Q1 of the defect analysis: MSVC's
  // std::filesystem::path(std::u8string) throws std::system_error for
  // bytes that are no UTF-8; file panels, icons, catalogs and printing to
  // a file took such text from programs and let the exception escape.
  //
  // When
  const auto broken = detail::PathFromUtf8("a\xFF");
  const auto accented = detail::PathFromUtf8("a\xC3\xA9");

  // Then
#ifdef _WIN32
  EXPECT_FALSE(broken.has_value());
  ASSERT_TRUE(accented.has_value());
  EXPECT_EQ(accented->native(), std::wstring(L"a\u00e9"));
#else
  ASSERT_TRUE(broken.has_value());
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access): asserted above
  EXPECT_EQ(broken->native(), "a\xFF");
  ASSERT_TRUE(accented.has_value());
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access): asserted above
  EXPECT_EQ(accented->native(), "a\xC3\xA9");
#endif
}

TEST(FilePanelTest, ASaveNameThatIsNoUtf8IsLeftOutOnWindows) {
  // What is tested: A save panel in /tmp/x suggesting "a\xFF.txt" (no
  // UTF-8), shown and canceled.
  // Success criteria: Show() succeeds and throws nothing. The dialog
  // starts at /tmp/x/a\xFF.txt, or under Windows, where the name is no
  // path, at /tmp/x.
  // Why it matters: Open question Q1 of the defect analysis: the name
  // came from the program and reached std::filesystem::path, which MSVC
  // lets throw.
  //
  // Given
  RunningPanels app;
  BFilePanel panel(BFilePanelMode::Save, app.Target(), "/tmp/x");
  panel.SetSaveText("a\xFF.txt");

  // When
  ASSERT_TRUE(panel.Show().has_value());
  ASSERT_TRUE(app.Platform().AnswerDialog(0, std::vector<std::string>{}));
  (void)app.Received().WaitFor(1);
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app.Platform().Dialogs();

  // Then
  ASSERT_EQ(dialogs.size(), 1u);
#ifdef _WIN32
  EXPECT_EQ(dialogs[0].location, "/tmp/x");
#else
  EXPECT_EQ(dialogs[0].location, "/tmp/x/a\xFF.txt");
#endif
}

TEST(FilePanelTest, FoldersHidingModalityAndNoPlatform) {
  // What is tested: An open panel for directories only; a panel hidden
  // while its dialog shows, then answered; a panel destroyed while its
  // dialog shows, then answered; a modal panel shown from a window's
  // thread; a panel shown without a platform.
  // Success criteria: Directories alone make a folder dialog. A hidden
  // panel's answer is dropped (nothing arrives). A destroyed panel's
  // answer still reaches the target. The modal panel's dialog is modal to
  // the window that showed it. Without a platform Show() is NotSupported.
  // Why it matters: Panels live in windows and may go away before the
  // user answers; the system's dialog must not outlive them unsafely.
  //
  // Given
  auto app = std::make_unique<RunningPanels>();
  BFilePanel folders(BFilePanelMode::Open, app->Target(), {},
                     BNodeFlavor::Directory);
  BFilePanel hidden(BFilePanelMode::Open, app->Target());
  auto destroyed =
      std::make_unique<BFilePanel>(BFilePanelMode::Open, app->Target());
  BFilePanel modal(BFilePanelMode::Open, app->Target(), {}, {}, true, nullptr,
                   true);
  const BMessenger window =
      *BLooper::Run(std::make_unique<PanelWindow>(&modal));

  // When
  ASSERT_TRUE(folders.Show().has_value());
  ASSERT_TRUE(hidden.Show().has_value());
  hidden.Hide();
  ASSERT_TRUE(
      app->Platform().AnswerDialog(1, std::vector<std::string>{"/hidden"}));
  ASSERT_TRUE(destroyed->Show().has_value());
  destroyed.reset();
  ASSERT_TRUE(
      app->Platform().AnswerDialog(2, std::vector<std::string>{"/kept"}));
  const std::vector<BMessage> received = app->Received().WaitFor(2);
  BMessage reply;
  ASSERT_TRUE(window.SendMessage(BMessage(kShowPanel), &reply).has_value());
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app->Platform().Dialogs();
  const std::vector<test::FakeWindow*> windows = app->Platform().Windows();
  (void)window.SendMessage(kQuitRequested);
  (void)window.WaitForLooperQuit(5s);
  app.reset();
  BFilePanel orphan;
  const auto withoutPlatform = orphan.Show();

  // Then
  ASSERT_EQ(dialogs.size(), 4u);
  EXPECT_EQ(dialogs[0].kind, platform::extension::FileDialogSpec::Kind::folder);
  ASSERT_EQ(received.size(), 2u);
  EXPECT_EQ(received[0].GetString("paths", ""), "/kept");
  EXPECT_EQ(received[1].what, kCancel);
  ASSERT_FALSE(windows.empty());
  EXPECT_EQ(dialogs[3].parent, windows.back());
  ASSERT_FALSE(withoutPlatform.has_value());
  EXPECT_EQ(withoutPlatform.error().code, ErrorCode::NotSupported);
}

}  // namespace
