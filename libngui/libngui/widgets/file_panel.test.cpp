/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/file_panel.hpp>

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/window.hpp>

#include <libngui/private/utf8_path.hpp>
#include "support/fake_platform.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using test::FakePlatform;

constexpr std::uint32_t show_panel = four_char_code("SHOW");

// The messages a looper received, shared with the test.
struct Inbox {
  std::mutex lock;
  std::condition_variable changed;
  std::vector<Message> messages;

  // The messages, once there are \a count (or after 5 s).
  std::vector<Message> wait_for(std::size_t count) {
    std::unique_lock guard(lock);
    changed.wait_for(guard, 5s, [&] { return messages.size() >= count; });
    return messages;
  }
};

// A looper that keeps what it receives in an Inbox.
class InboxLooper : public Looper {
 public:
  explicit InboxLooper(std::shared_ptr<Inbox> inbox)
      : Looper("inbox"), inbox_(std::move(inbox)) {}

  void message_received(Message* message) override {
    {
      const std::scoped_lock guard(inbox_->lock);
      inbox_->messages.push_back(*message);
    }
    inbox_->changed.notify_all();
  }

 private:
  std::shared_ptr<Inbox> inbox_;
};

// A window that shows the panel it is given when it gets show_panel, on
// its own thread.
class PanelWindow : public Window {
 public:
  explicit PanelWindow(widgets::FilePanel* panel)
      : Window({0, 0, 100, 100}, "panel"), panel_(panel) {}

  void message_received(Message* message) override {
    if (message->what == show_panel) {
      (void)panel_->show();
      (void)message->send_reply(Message(show_panel));
      return;
    }
    Window::message_received(message);
  }

 private:
  widgets::FilePanel* panel_;
};

// A running application on the fake platform, with an inbox looper.
class RunningPanels {
 public:
  RunningPanels()
      : app_("application/x-vnd.ngui-file-panel-test"),
        inbox_(std::make_shared<Inbox>()) {
    app_.set_pulse_rate(Clock::Time::zero());
    auto fake = std::make_unique<FakePlatform>();
    platform_ = fake.get();
    EXPECT_TRUE(app_.use_platform(std::move(fake)).has_value());
    runner_ = std::thread([this] { (void)app_.run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    target_ = *Looper::run(std::make_unique<InboxLooper>(inbox_));
  }

  ~RunningPanels() {
    (void)target_.send_message(msg_quit_requested);
    (void)target_.wait_for_looper_quit(5s);
    (void)app_messenger().send_message(msg_quit_requested);
    runner_.join();
  }
  RunningPanels(const RunningPanels&) = delete;
  RunningPanels& operator=(const RunningPanels&) = delete;
  RunningPanels(RunningPanels&&) = delete;
  RunningPanels& operator=(RunningPanels&&) = delete;

  FakePlatform& platform() { return *platform_; }

  Messenger target() const { return target_; }

  Inbox& received() { return *inbox_; }

 private:
  Application app_;
  FakePlatform* platform_ = nullptr;
  std::thread runner_;
  std::shared_ptr<Inbox> inbox_;
  Messenger target_;
};

TEST(FilePanelTest, AnOpenPanelSendsThePathsThenCancel) {
  // What is tested: An open panel for several files, starting in /home,
  // with a title, button labels and a filter, shown twice while its
  // dialog shows; the dialog answered with two paths.
  // Success criteria: One system dialog: Open, many, at /home, with the
  // title, labels and filter. While it shows, is_showing() is true and a
  // second show() opens no second dialog. The target gets
  // msg_refs_received with both paths in "paths" (UTF-8 kept), then msg_cancel
  // with "old_what" msg_refs_received and "source" the panel, as Haiku's panel
  // does when it closes; then is_showing() is false.
  // Why it matters: Applications open documents through FilePanel, as in
  // Haiku, now with the system's dialog.
  //
  // Given
  RunningPanels app;
  widgets::FilePanel panel(widgets::FilePanelMode::open, app.target(), "/home");
  panel.set_title("Open a picture");
  panel.set_button_label(widgets::FilePanelButton::default_button, "Load");
  panel.set_button_label(widgets::FilePanelButton::cancel, "Never mind");
  panel.add_filter("Pictures", "png;jpg");

  // When
  ASSERT_TRUE(panel.show().has_value());
  const bool showing = panel.is_showing();
  ASSERT_TRUE(panel.show().has_value());
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app.platform().dialogs();
  ASSERT_TRUE(app.platform().answer_dialog(
      0, std::vector<std::string>{"/home/a.png", "/home/b ä.jpg"}));
  const std::vector<Message> received = app.received().wait_for(2);

  // Then
  EXPECT_TRUE(showing);
  EXPECT_FALSE(panel.is_showing());
  ASSERT_EQ(dialogs.size(), 1U);
  EXPECT_EQ(dialogs[0].kind, platform::extension::FileDialogSpec::Kind::open);
  EXPECT_TRUE(dialogs[0].many);
  EXPECT_EQ(dialogs[0].location, "/home");
  EXPECT_EQ(dialogs[0].title, "Open a picture");
  EXPECT_EQ(dialogs[0].accept_label, "Load");
  EXPECT_EQ(dialogs[0].cancel_label, "Never mind");
  ASSERT_EQ(dialogs[0].filters.size(), 1U);
  EXPECT_EQ(dialogs[0].filters[0].second, "png;jpg");
  EXPECT_EQ(dialogs[0].parent, nullptr);
  ASSERT_EQ(received.size(), 2U);
  EXPECT_EQ(received[0].what, msg_refs_received);
  EXPECT_EQ(received[0].get_string("paths", ""), "/home/a.png");
  EXPECT_EQ(received[0].find_string("paths", 1).value_or(""), "/home/b ä.jpg");
  EXPECT_EQ(received[1].what, msg_cancel);
  EXPECT_EQ(received[1].get_int32("old_what", 0),
            static_cast<std::int32_t>(msg_refs_received));
  EXPECT_EQ(received[1].get_pointer("source", nullptr), &panel);
}

TEST(FilePanelTest, ASavePanelSendsFolderAndName) {
  // What is tested: A save panel with its own message (what 'SVME'),
  // starting in /tmp/x and suggesting "out.txt": answered with a path;
  // shown again and canceled; shown again and failing.
  // Success criteria: The dialog is Save, not many, at /tmp/x and
  // out.txt, joined with the system's separator. The choice comes in the
  // panel's message with "directory" /tmp/x/sub and "name" out.txt, then
  // msg_cancel with "old_what" 'SVME'. A canceled dialog sends only msg_cancel;
  // a failing one msg_cancel with "error".
  // Why it matters: Saving goes through B_SAVE_REQUESTED's fields, as in
  // Haiku; a program learns that the panel closed either way.
  //
  // Given
  RunningPanels app;
  constexpr std::uint32_t save_me = four_char_code("SVME");
  widgets::FilePanel panel(widgets::FilePanelMode::save, app.target(), "/tmp/x",
                           {}, true, std::make_unique<Message>(save_me));
  panel.set_save_text("out.txt");

  // When
  ASSERT_TRUE(panel.show().has_value());
  ASSERT_TRUE(app.platform().answer_dialog(
      0, std::vector<std::string>{"/tmp/x/sub/out.txt"}));
  (void)app.received().wait_for(2);
  ASSERT_TRUE(panel.show().has_value());
  ASSERT_TRUE(app.platform().answer_dialog(1, std::vector<std::string>{}));
  (void)app.received().wait_for(3);
  ASSERT_TRUE(panel.show().has_value());
  ASSERT_TRUE(app.platform().answer_dialog(
      2, failure(ErrorCode::io_error, "no portal")));
  const std::vector<Message> received = app.received().wait_for(4);
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app.platform().dialogs();

  // Then
  ASSERT_EQ(dialogs.size(), 3U);
  EXPECT_EQ(dialogs[0].kind, platform::extension::FileDialogSpec::Kind::save);
  EXPECT_FALSE(dialogs[0].many);
  // joined with the system's separator (a backslash under Windows)
  EXPECT_EQ(dialogs[0].location,
            (std::filesystem::path("/tmp/x") / "out.txt").string());
  ASSERT_EQ(received.size(), 4U);
  EXPECT_EQ(received[0].what, save_me);
  EXPECT_EQ(received[0].get_string("directory", ""), "/tmp/x/sub");
  EXPECT_EQ(received[0].get_string("name", ""), "out.txt");
  EXPECT_EQ(received[1].what, msg_cancel);
  EXPECT_EQ(received[1].get_int32("old_what", 0),
            static_cast<std::int32_t>(save_me));
  EXPECT_EQ(received[2].what, msg_cancel);
  EXPECT_EQ(received[3].what, msg_cancel);
  EXPECT_EQ(received[3].get_string("error", ""), "no portal");
}

TEST(FilePanelTest, AFilterThatIsNoListOfExtensionsIsRefused) {
  // What is tested: show() with filters whose patterns SDL's dialogs do
  // not take ("*.zip", "", "zip;", ";zip", "zip;;gz", "pdf ps", "*;zip"),
  // then with patterns they take ("tar.gz;7z", "*", "x-y_1").
  // Success criteria: Each of the first fails with invalid_argument whose
  // message names the pattern, shows no dialog and leaves the panel not
  // showing. The others show one dialog with all three filters.
  // Why it matters: SDL shows no dialog for such a pattern and tells only
  // the dialog's callback, so the panel answered with a silent msg_cancel:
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
    widgets::FilePanel panel(widgets::FilePanelMode::save, app.target());
    panel.add_filter("Archives", patterns);
    results.push_back(panel.show());
    showing.push_back(panel.is_showing());
  }
  const std::size_t dialogs_for_refused = app.platform().dialogs().size();
  widgets::FilePanel panel(widgets::FilePanelMode::save, app.target());
  panel.add_filter("Archives", "tar.gz;7z");
  panel.add_filter("Everything", "*");
  panel.add_filter("Odd", "x-y_1");
  const auto shown = panel.show();
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app.platform().dialogs();
  ASSERT_TRUE(app.platform().answer_dialog(0, std::vector<std::string>{}));

  // Then
  for (std::size_t i = 0; i < refused.size(); i++) {
    ASSERT_FALSE(results[i].has_value()) << refused[i];
    EXPECT_EQ(results[i].error().code, ErrorCode::invalid_argument)
        << refused[i];
    EXPECT_NE(results[i].error().message.find("\"" + refused[i] + "\""),
              std::string::npos)
        << results[i].error().message;
    EXPECT_FALSE(showing[i]) << refused[i];
  }
  EXPECT_EQ(dialogs_for_refused, 0U);
  EXPECT_TRUE(shown.has_value());
  ASSERT_EQ(dialogs.size(), 1U);
  ASSERT_EQ(dialogs[0].filters.size(), 3U);
  EXPECT_EQ(dialogs[0].filters[0].second, "tar.gz;7z");
  EXPECT_EQ(dialogs[0].filters[1].second, "*");
  EXPECT_EQ(dialogs[0].filters[2].second, "x-y_1");
}

TEST(FilePanelTest, TextThatIsNoUtf8IsNoPathOnWindowsOnly) {
  // What is tested: details::path_from_utf8() of "a\xFF" (a byte that is no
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
  const auto broken = ngui::details::path_from_utf8("a\xFF");
  const auto accented = ngui::details::path_from_utf8("a\xC3\xA9");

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
  // Success criteria: show() succeeds and throws nothing. The dialog
  // starts at /tmp/x/a\xFF.txt, or under Windows, where the name is no
  // path, at /tmp/x.
  // Why it matters: Open question Q1 of the defect analysis: the name
  // came from the program and reached std::filesystem::path, which MSVC
  // lets throw.
  //
  // Given
  RunningPanels app;
  widgets::FilePanel panel(widgets::FilePanelMode::save, app.target(),
                           "/tmp/x");
  panel.set_save_text("a\xFF.txt");

  // When
  ASSERT_TRUE(panel.show().has_value());
  ASSERT_TRUE(app.platform().answer_dialog(0, std::vector<std::string>{}));
  (void)app.received().wait_for(1);
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app.platform().dialogs();

  // Then
  ASSERT_EQ(dialogs.size(), 1U);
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
  // the window that showed it. Without a platform show() is not_supported.
  // Why it matters: Panels live in windows and may go away before the
  // user answers; the system's dialog must not outlive them unsafely.
  //
  // Given
  auto app = std::make_unique<RunningPanels>();
  widgets::FilePanel folders(widgets::FilePanelMode::open, app->target(), {},
                             widgets::NodeFlavor::directory);
  widgets::FilePanel hidden(widgets::FilePanelMode::open, app->target());
  auto destroyed = std::make_unique<widgets::FilePanel>(
      widgets::FilePanelMode::open, app->target());
  widgets::FilePanel modal(widgets::FilePanelMode::open, app->target(), {}, {},
                           true, nullptr, true);
  const Messenger window = *Looper::run(std::make_unique<PanelWindow>(&modal));

  // When
  ASSERT_TRUE(folders.show().has_value());
  ASSERT_TRUE(hidden.show().has_value());
  hidden.hide();
  ASSERT_TRUE(
      app->platform().answer_dialog(1, std::vector<std::string>{"/hidden"}));
  ASSERT_TRUE(destroyed->show().has_value());
  destroyed.reset();
  ASSERT_TRUE(
      app->platform().answer_dialog(2, std::vector<std::string>{"/kept"}));
  const std::vector<Message> received = app->received().wait_for(2);
  Message reply;
  ASSERT_TRUE(window.send_message(Message(show_panel), &reply).has_value());
  const std::vector<platform::extension::FileDialogSpec> dialogs =
      app->platform().dialogs();
  const std::vector<test::FakeWindow*> windows = app->platform().windows();
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  app.reset();
  widgets::FilePanel orphan;
  const auto without_platform = orphan.show();

  // Then
  ASSERT_EQ(dialogs.size(), 4U);
  EXPECT_EQ(dialogs[0].kind, platform::extension::FileDialogSpec::Kind::folder);
  ASSERT_EQ(received.size(), 2U);
  EXPECT_EQ(received[0].get_string("paths", ""), "/kept");
  EXPECT_EQ(received[1].what, msg_cancel);
  ASSERT_FALSE(windows.empty());
  EXPECT_EQ(dialogs[3].parent, windows.back());
  ASSERT_FALSE(without_platform.has_value());
  EXPECT_EQ(without_platform.error().code, ErrorCode::not_supported);
}

}  // namespace
