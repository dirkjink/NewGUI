/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/headless_platform.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/cursor.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/file_panel.hpp>
#include <libngui/window.hpp>

#include "support/pixel_backend.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace std::chrono_literals;
using test::LooperRecord;
using test::PixelBackend;
using test::ScopedEnvironment;

// A view that records clicks, keys and activations.
class RecordView : public BView {
 public:
  RecordView(gfx::Rect frame, std::shared_ptr<LooperRecord> record)
      : BView(frame, "view", kFollowLeftTop, BViewFlag::WillDraw),
        fRecord(std::move(record)) {}

  void MouseDown(gfx::Point where) override {
    fRecord->Add("down " + std::to_string(static_cast<int>(where.x)) + "," +
                 std::to_string(static_cast<int>(where.y)));
  }

  void WindowActivated(bool active) override {
    fRecord->Add(active ? "active" : "inactive");
  }

 private:
  std::shared_ptr<LooperRecord> fRecord;
};

// The messages a looper gets, for the file panel.
class InboxLooper : public Looper {
 public:
  explicit InboxLooper(std::shared_ptr<LooperRecord> record)
      : Looper("inbox"), fRecord(std::move(record)) {}

  void message_received(Message* message) override {
    fRecord->Add(std::to_string(message->what) + " " +
                 std::string(message->get_string("paths", "")));
  }

 private:
  std::shared_ptr<LooperRecord> fRecord;
};

constexpr std::uint32_t kGone = 0x676f6e65;  // 'gone'
constexpr std::uint32_t kEnd = 0x656e6421;   // 'end!'

// The activations of a window and the test's marks, in the order they
// reach a looper.
class ActivationLooper : public Looper {
 public:
  explicit ActivationLooper(std::shared_ptr<LooperRecord> record)
      : Looper("activations"), fRecord(std::move(record)) {}

  void message_received(Message* message) override {
    if (message->what == msg_window_activated) {
      fRecord->Add(message->get_bool("active", false) ? "active" : "inactive");
    } else if (message->what == kGone) {
      fRecord->Add("gone");
    } else if (message->what == kEnd) {
      fRecord->Add("end");
    } else {
      Looper::message_received(message);
    }
  }

 private:
  std::shared_ptr<LooperRecord> fRecord;
};

// An application running on a headless platform of \a options.
class HeadlessApp {
 public:
  explicit HeadlessApp(const HeadlessPlatform::Options& options = {})
      : app_("application/x-vnd.ngui-headless-test") {
    app_.set_pulse_rate(Clock::Time::zero());
    auto platform = std::make_unique<HeadlessPlatform>(options);
    fPlatform = platform.get();
    EXPECT_TRUE(app_.use_platform(std::move(platform)).has_value());
    fRunner = std::thread([this] { (void)app_.run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (extension::current() != fPlatform &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
  }

  ~HeadlessApp() {
    (void)app_messenger().send_message(msg_quit_requested);
    fRunner.join();
  }

  HeadlessPlatform& Platform() { return *fPlatform; }

 private:
  Application app_;
  HeadlessPlatform* fPlatform = nullptr;
  std::thread fRunner;
};

// Waits until \a done holds; false after 5 s.
template <typename Done>
bool WaitUntil(Done done) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!done()) {
    if (std::chrono::steady_clock::now() > deadline) {
      return false;
    }
    std::this_thread::sleep_for(1ms);
  }
  return true;
}

TEST(HeadlessPlatformTest, PlatformsAreChosenByName) {
  // What is tested: The default registry; a registry with a platform
  // that cannot start (priority 10), one that can (5) and one by name
  // only (-1): create_preferred() without a name, with a name, and with
  // NGUI_PLATFORM set; registering a name twice or an empty one.
  // Success criteria: The default registry has "headless", which
  // creates a platform of that name; an unknown name is not_found.
  // create_preferred() skips the one that cannot start and never takes the
  // one by name only on its own; a name or NGUI_PLATFORM chooses it.
  // Taken and empty names are refused.
  // Why it matters: Programs choose their window system by name, tests
  // run headless (specification 20.2) — but a program without a display
  // must not run unseen.
  //
  // Given
  PlatformRegistry registry;
  const auto make = [](bool works) {
    return [works]()
               -> std::expected<std::unique_ptr<extension::Platform>, Error> {
      if (!works) {
        return failure(ErrorCode::not_supported, "no display");
      }
      return std::make_unique<HeadlessPlatform>();
    };
  };
  ASSERT_TRUE(registry.add("broken", 10, make(false)));
  ASSERT_TRUE(registry.add("works", 5, make(true)));
  ASSERT_TRUE(registry.add("hidden", -1, make(true)));

  // When
  const auto headless = PlatformRegistry::get_default().create("headless");
  const auto unknown = PlatformRegistry::get_default().create("nonexistent");
  const auto preferred = registry.create_preferred();
  const auto named = registry.create_preferred("hidden");
  std::vector<std::string> names = registry.names();
  bool fromEnvironment = false;
  {
    const ScopedEnvironment environment("NGUI_PLATFORM", "hidden");
    fromEnvironment = registry.create_preferred().has_value();
  }
  const auto afterwards = registry.create_preferred();

  // Then
  ASSERT_TRUE(headless.has_value());
  EXPECT_EQ((*headless)->name(), "headless");
  ASSERT_FALSE(unknown.has_value());
  EXPECT_EQ(unknown.error().code, ErrorCode::not_found);
  EXPECT_TRUE(preferred.has_value());
  EXPECT_TRUE(named.has_value());
  EXPECT_EQ(names, (std::vector<std::string>{"broken", "works", "hidden"}));
  EXPECT_TRUE(fromEnvironment);
  EXPECT_TRUE(afterwards.has_value());
  EXPECT_FALSE(registry.add("works", 1, make(true)));
  EXPECT_FALSE(registry.add("", 1, make(true)));
  PlatformRegistry onlyHidden;
  ASSERT_TRUE(onlyHidden.add("hidden", -1, make(true)));
  ASSERT_FALSE(onlyHidden.create_preferred().has_value());
}

TEST(HeadlessPlatformTest, WindowsGetEventsAndKeepTheirFrames) {
  // What is tested: A window of 120 × 80 with a view, on a headless
  // screen at scale 2, chosen by Application::use_platform("headless"):
  // its platform window, its first frame, a click sent through it, two
  // activations, and a close request.
  // Success criteria: The platform has one shown window with the title,
  // frame and scale; the frame shown is 240 × 160 device pixels; the
  // click reaches the view at (10, 20) in its coordinates; activating the
  // window tells its views; the close request closes the window, and the
  // platform's list is empty afterwards.
  // Why it matters: Applications and the toolkit run in CI without a
  // window system, events taking the way of real ones (specification
  // 20.2, rule T2).
  //
  // Given
  bool chosen = false;
  {
    // an application chooses it by its name
    Application byName("application/x-vnd.ngui-headless-name");
    chosen = byName.use_platform("headless").has_value() &&
             byName.platform()->name() == "headless";
  }
  HeadlessApp app({{800, 600}, 2});
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<BWindow>(gfx::Rect{30, 40, 150, 120},
                                         "Headless", BWindowLook::Titled);
  ASSERT_TRUE(owned->UseBackend(std::make_unique<PixelBackend>()).has_value());
  owned->AddChild(
      std::make_unique<RecordView>(gfx::Rect{0, 0, 120, 80}, record));
  owned->Show();
  const Messenger messenger = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(WaitUntil([&] {
    const auto windows = app.Platform().windows();
    return windows.size() == 1 && windows[0]->count_frames() > 0;
  }));
  HeadlessWindow* platformWindow = app.Platform().windows()[0];
  const std::string title = platformWindow->title();
  const bool shown = platformWindow->is_shown();
  const gfx::Rect frame = platformWindow->frame();
  const float scale = platformWindow->scale();
  const auto shownFrame = platformWindow->last_frame();
  Message click(msg_mouse_down);
  (void)click.add_point("where", {10, 20});
  (void)click.add_int32("buttons", 1);
  (void)click.add_int32("clicks", 1);
  ASSERT_TRUE(platformWindow->send(click).has_value());
  platformWindow->activate();
  const bool clicked = record->WaitForEntry("down 10,20", 1);
  const bool activated = record->WaitForEntry("active", 1);
  ASSERT_TRUE(platformWindow->request_close().has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
  const bool gone = WaitUntil([&] { return app.Platform().windows().empty(); });

  // Then
  EXPECT_TRUE(chosen);
  EXPECT_EQ(title, "Headless");
  EXPECT_TRUE(shown);
  EXPECT_EQ(frame, (gfx::Rect{30, 40, 150, 120}));
  EXPECT_EQ(scale, 2.0f);
  ASSERT_NE(shownFrame, nullptr);
  EXPECT_EQ(shownFrame->width, 240);
  EXPECT_EQ(shownFrame->height, 160);
  EXPECT_TRUE(clicked);
  EXPECT_TRUE(activated);
  EXPECT_TRUE(gone);
}

TEST(HeadlessPlatformTest, ClipboardDialogsCursorAndScreenAreVirtual) {
  // What is tested: The system clipboard written by Clipboard and by the
  // platform; a FilePanel shown without an answer and with one; the
  // application's cursor; the screen of the options.
  // Success criteria: What Clipboard commits is the platform's
  // clipboard, and what the platform holds Clipboard reads. The panel
  // without an answer only sends msg_cancel; with an answer of
  // "/tmp/a.txt" msg_refs_received with that path, then msg_cancel; the
  // platform kept both dialogs. The I-beam cursor is the platform's. The screen
  // is 800 × 600 at scale 2, primary. Why it matters: Tests must not touch the
  // user's clipboard or wait for a dialog nobody answers (specification 20.2
  // and 20.10).
  //
  // Given
  HeadlessApp app({{800, 600}, 2});
  auto record = std::make_shared<LooperRecord>();
  const Messenger inbox = *Looper::run(std::make_unique<InboxLooper>(record));
  Clipboard& clipboard = Clipboard::system();

  // When
  ASSERT_TRUE(clipboard.lock());
  ASSERT_TRUE(clipboard.clear().has_value());
  const std::string text = "copied";
  ASSERT_TRUE(clipboard.data()
                  ->add_data("text/plain", TypeCode::mime,
                             std::as_bytes(std::span(text.data(), text.size())))
                  .has_value());
  ASSERT_TRUE(clipboard.commit().has_value());
  clipboard.unlock();
  const auto platformClipboard = app.Platform().clipboard();
  const std::string pasted = "pasted";
  const auto bytes = std::as_bytes(std::span(pasted.data(), pasted.size()));
  ASSERT_TRUE(
      app.Platform()
          .set_clipboard({{"text/plain",
                           std::vector<std::byte>(bytes.begin(), bytes.end())}})
          .has_value());
  std::string read;
  if (clipboard.lock()) {
    if (auto data = clipboard.data()->find_data("text/plain", TypeCode::mime)) {
      read.assign(reinterpret_cast<const char*>(data->data()), data->size());
    }
    clipboard.unlock();
  }
  widgets::FilePanel panel(widgets::FilePanelMode::open, inbox);
  ASSERT_TRUE(panel.show().has_value());
  const bool canceled = record->WaitFor(1);
  app.Platform().set_file_dialog_answer([](const extension::FileDialogSpec&) {
    return extension::FileDialogResult(std::vector<std::string>{"/tmp/a.txt"});
  });
  ASSERT_TRUE(panel.show().has_value());
  const bool answered = record->WaitFor(3);
  Application::set_cursor(Cursor(StandardCursor::i_beam));
  const bool cursor = WaitUntil([&] {
    return app.Platform().cursor().system ==
           static_cast<std::uint8_t>(StandardCursor::i_beam);
  });
  const std::vector<extension::DisplayInfo> displays =
      app.Platform().displays();
  (void)inbox.send_message(msg_quit_requested);
  (void)inbox.wait_for_looper_quit(5s);

  // Then
  ASSERT_TRUE(platformClipboard.has_value());
  ASSERT_EQ(platformClipboard->size(), 1u);
  EXPECT_EQ(platformClipboard->front().first, "text/plain");
  EXPECT_EQ(platformClipboard->front().second.size(), text.size());
  EXPECT_EQ(read, "pasted");
  EXPECT_TRUE(canceled);
  EXPECT_TRUE(answered);
  EXPECT_EQ(record->Received(),
            (std::vector<std::string>{
                std::to_string(msg_cancel) + " ",
                std::to_string(msg_refs_received) + " /tmp/a.txt",
                std::to_string(msg_cancel) + " "}));
  EXPECT_EQ(app.Platform().file_dialogs().size(), 2u);
  EXPECT_TRUE(cursor);
  ASSERT_EQ(displays.size(), 1u);
  EXPECT_EQ(displays[0].frame, (gfx::Rect{0, 0, 800, 600}));
  EXPECT_EQ(displays[0].scale, 2.0f);
  EXPECT_TRUE(displays[0].primary);
}

TEST(HeadlessPlatformTest, AWindowGoingAwayWaitsForItsDeactivation) {
  // What is tested: Two windows A and B of a headless platform without an
  // application, B's events going to a looper of the test, B the active
  // window. 2000 times a thread destroys B and then sends a mark to B's
  // looper while the test thread, at the same moment, activates A (even
  // rounds) or deactivates all windows (odd rounds); each round has a new
  // B.
  // Success criteria: B's looper gets all 2000 marks and never B's
  // deactivation after the mark of its round: what is sent to the window
  // that was active is sent before that window's destruction returns.
  // Why it matters: The deactivation went to the window found active only
  // after the platform's lock was released, so a window closing on its own
  // thread at that moment was used after it was freed (flaky tests on the
  // headless platform).
  //
  // Given
  HeadlessPlatform platform;
  auto record = std::make_shared<LooperRecord>();
  const auto started = Looper::run(std::make_unique<ActivationLooper>(record));
  ASSERT_TRUE(started.has_value());
  const Messenger& looper = *started;
  const auto startedElsewhere =
      Looper::run(std::make_unique<Looper>("elsewhere"));
  ASSERT_TRUE(startedElsewhere.has_value());
  const Messenger& elsewhere = *startedElsewhere;
  extension::WindowSpec spec;
  spec.title = "A";
  spec.frame = {0, 0, 100, 80};
  spec.target = elsewhere;
  auto a = platform.create_platform_window(spec);
  ASSERT_TRUE(a.has_value());
  constexpr int kRounds = 2000;

  // When
  for (int round = 0; round < kRounds; round++) {
    extension::WindowSpec bSpec = spec;
    bSpec.title = "B";
    bSpec.target = looper;
    auto b = platform.create_platform_window(bSpec);
    ASSERT_TRUE(b.has_value());
    (*b)->activate();
    std::atomic<bool> ready = false;
    std::atomic<bool> go = false;
    std::thread closing([&] {
      ready = true;
      while (!go) {
      }
      b->reset();
      (void)looper.send_message(kGone);
    });
    while (!ready) {
    }
    go = true;
    if (round % 2 == 0) {
      (*a)->activate();
    } else {
      platform.deactivate_all();
    }
    closing.join();
  }
  (void)looper.send_message(kEnd);
  const bool ended = record->WaitForEntry("end", 1);
  const std::vector<std::string> received = record->Received();
  (void)looper.send_message(msg_quit_requested);
  (void)elsewhere.send_message(msg_quit_requested);
  (void)looper.wait_for_looper_quit(5s);
  (void)elsewhere.wait_for_looper_quit(5s);

  // Then
  ASSERT_TRUE(ended);
  int late = 0;
  for (std::size_t i = 1; i < received.size(); i++) {
    if (received[i] == "inactive" && received[i - 1] == "gone") {
      late++;
    }
  }
  EXPECT_EQ(late, 0);
  EXPECT_EQ(std::count(received.begin(), received.end(), "gone"), kRounds);
}

}  // namespace
