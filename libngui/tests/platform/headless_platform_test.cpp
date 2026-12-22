/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/bytes.hpp"
#include "support/fake_platform.hpp"
#include "support/pixel_backend.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/file_panel.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace std::chrono_literals;
using test::LooperRecord;
using test::PixelBackend;
using test::ScopedEnvironment;

// A view that records clicks, keys and activations.
class RecordView : public View {
 public:
  RecordView(gfx::Rect frame, std::shared_ptr<LooperRecord> record)
      : View(frame, "view", follow_left_top, ViewFlag::will_draw),
        record_(std::move(record)) {}

  void mouse_down(gfx::Point where) override {
    record_->add("down " + std::to_string(static_cast<int>(where.x)) + "," +
                 std::to_string(static_cast<int>(where.y)));
  }

  void window_activated(bool active) override {
    record_->add(active ? "active" : "inactive");
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

// The messages a looper gets, for the file panel.
class InboxLooper : public Looper {
 public:
  explicit InboxLooper(std::shared_ptr<LooperRecord> record)
      : Looper("inbox"), record_(std::move(record)) {}

  void message_received(Message* message) override {
    record_->add(std::to_string(message->what) + " " +
                 std::string(message->get_string("paths", "")));
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

constexpr std::uint32_t msg_gone = 0x676f6e65;  // 'gone'
constexpr std::uint32_t end = 0x656e6421;       // 'end!'

// The activations of a window and the test's marks, in the order they
// reach a looper.
class ActivationLooper : public Looper {
 public:
  explicit ActivationLooper(std::shared_ptr<LooperRecord> record)
      : Looper("activations"), record_(std::move(record)) {}

  void message_received(Message* message) override {
    if (message->what == msg_window_activated) {
      record_->add(message->get_bool("active", false) ? "active" : "inactive");
    } else if (message->what == msg_gone) {
      record_->add("gone");
    } else if (message->what == end) {
      record_->add("end");
    } else {
      Looper::message_received(message);
    }
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

// An application running on a headless platform of \a options.
class HeadlessApp {
 public:
  explicit HeadlessApp(const HeadlessPlatform::Options& options = {})
      : app_("application/x-vnd.ngui-headless-test") {
    app_.set_pulse_rate(Clock::Time::zero());
    auto platform = std::make_unique<HeadlessPlatform>(options);
    platform_ = platform.get();
    EXPECT_TRUE(app_.use_platform(std::move(platform)).has_value());
    runner_ = std::thread([this] { (void)app_.run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (extension::current() != platform_ &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
  }

  ~HeadlessApp() {
    (void)app_messenger().send_message(msg_quit_requested);
    runner_.join();
  }
  HeadlessApp(const HeadlessApp&) = delete;
  HeadlessApp& operator=(const HeadlessApp&) = delete;
  HeadlessApp(HeadlessApp&&) = delete;
  HeadlessApp& operator=(HeadlessApp&&) = delete;

  HeadlessPlatform& platform() { return *platform_; }

 private:
  Application app_;
  HeadlessPlatform* platform_ = nullptr;
  std::thread runner_;
};

// Waits until \a done holds; false after 5 s.
template <typename Done>
bool wait_until(Done done) {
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
  const std::vector<std::string> names = registry.names();
  bool from_environment = false;
  {
    const ScopedEnvironment environment("NGUI_PLATFORM", "hidden");
    from_environment = registry.create_preferred().has_value();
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
  EXPECT_TRUE(from_environment);
  EXPECT_TRUE(afterwards.has_value());
  EXPECT_EQ(registry.add("works", 1, make(true)).error().code,
            ErrorCode::already_exists);
  EXPECT_EQ(registry.add("", 1, make(true)).error().code,
            ErrorCode::invalid_argument);
  PlatformRegistry only_hidden;
  ASSERT_TRUE(only_hidden.add("hidden", -1, make(true)));
  ASSERT_FALSE(only_hidden.create_preferred().has_value());
}

TEST(HeadlessPlatformTest, TheRegistryTellsWhyNoPlatformStarted) {
  // What is tested: PlatformRegistry::add() of a name without a factory;
  // create_preferred() of a registry whose only platform cannot start,
  // without a name and with NGUI_PLATFORM set but empty.
  // Success criteria: The entry without a factory is refused and not
  // listed; create_preferred() fails with not_found and the message of the
  // platform that failed, also with the empty NGUI_PLATFORM, which names
  // none.
  // Why it matters: A program without a display must say why it cannot
  // show its windows, not just that nothing is registered.
  //
  // Given
  PlatformRegistry registry;
  const bool without_factory = registry.add("empty", 1, nullptr).has_value();
  ASSERT_TRUE(registry.add(
      "broken", 1,
      []() -> std::expected<std::unique_ptr<extension::Platform>, Error> {
        return failure(ErrorCode::not_supported, "no display here");
      }));

  // When
  const auto preferred = registry.create_preferred();
  std::expected<std::unique_ptr<extension::Platform>, Error> with_empty_name;
  {
    const ScopedEnvironment environment("NGUI_PLATFORM", "");
    with_empty_name = registry.create_preferred();
  }

  // Then
  EXPECT_FALSE(without_factory);
  EXPECT_EQ(registry.names(), (std::vector<std::string>{"broken"}));
  ASSERT_FALSE(preferred.has_value());
  EXPECT_EQ(preferred.error().code, ErrorCode::not_found);
  EXPECT_EQ(preferred.error().message, "no display here");
  ASSERT_FALSE(with_empty_name.has_value());
  EXPECT_EQ(with_empty_name.error().message, "no display here");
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
    Application by_name("application/x-vnd.ngui-headless-name");
    chosen = by_name.use_platform("headless").has_value() &&
             by_name.platform()->name() == "headless";
  }
  HeadlessApp app({.screen = {800, 600}, .scale = 2});
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<Window>(gfx::Rect{30, 40, 150, 120}, "Headless",
                                        WindowLook::titled);
  ASSERT_TRUE(owned->use_backend(std::make_unique<PixelBackend>()).has_value());
  owned->add_child(
      std::make_unique<RecordView>(gfx::Rect{0, 0, 120, 80}, record));
  owned->show();
  const Messenger messenger = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(wait_until([&] {
    const auto windows = app.platform().windows();
    return windows.size() == 1 && windows[0]->count_frames() > 0;
  }));
  HeadlessWindow* platform_window = app.platform().windows()[0];
  const std::string title = platform_window->title();
  const bool shown = platform_window->is_shown();
  const gfx::Rect frame = platform_window->frame();
  const float scale = platform_window->scale();
  const auto shown_frame = platform_window->last_frame();
  Message click(msg_mouse_down);
  (void)click.add_point("where", {10, 20});
  (void)click.add_int32("buttons", 1);
  (void)click.add_int32("clicks", 1);
  ASSERT_TRUE(platform_window->send(click).has_value());
  platform_window->activate();
  const bool clicked = record->wait_for_entry("down 10,20", 1);
  const bool activated = record->wait_for_entry("active", 1);
  ASSERT_TRUE(platform_window->request_close().has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
  const bool gone =
      wait_until([&] { return app.platform().windows().empty(); });

  // Then
  EXPECT_TRUE(chosen);
  EXPECT_EQ(title, "Headless");
  EXPECT_TRUE(shown);
  EXPECT_EQ(frame, (gfx::Rect{30, 40, 150, 120}));
  EXPECT_EQ(scale, 2.0F);
  ASSERT_NE(shown_frame, nullptr);
  EXPECT_EQ(shown_frame->width, 240);
  EXPECT_EQ(shown_frame->height, 160);
  EXPECT_TRUE(clicked);
  EXPECT_TRUE(activated);
  EXPECT_TRUE(gone);
}

TEST(HeadlessPlatformTest, ACloseRequestIsTheUsers) {
  // What is tested: A window with WindowFlag::not_closable on the headless
  // platform: a close request through its platform window, then a click
  // through it, then msg_quit_requested sent by the program.
  // Success criteria: The click still reaches the view, so the close
  // request before it did not close the window; the program's request
  // quits it.
  // Why it matters: A window that is not closable ignores the user's close
  // request, which it knows by user_close_field. A platform that left the
  // field out would close such a window, an alert without a "Cancel"
  // among them.
  //
  // Given
  HeadlessApp app({.screen = {800, 600}});
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<Window>(gfx::Rect{30, 40, 150, 120}, "Stays",
                                        WindowLook::titled, WindowFeel::normal,
                                        WindowFlag::not_closable);
  ASSERT_TRUE(owned->use_backend(std::make_unique<PixelBackend>()).has_value());
  owned->add_child(
      std::make_unique<RecordView>(gfx::Rect{0, 0, 120, 80}, record));
  owned->show();
  const Messenger messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(wait_until([&] {
    const auto windows = app.platform().windows();
    return windows.size() == 1 && windows[0]->count_frames() > 0;
  }));
  HeadlessWindow* platform_window = app.platform().windows()[0];
  Message click(msg_mouse_down);
  (void)click.add_point("where", {10, 20});
  (void)click.add_int32("buttons", 1);
  (void)click.add_int32("clicks", 1);

  // When
  ASSERT_TRUE(platform_window->request_close().has_value());
  ASSERT_TRUE(platform_window->send(click).has_value());
  const bool clicked = record->wait_for_entry("down 10,20", 1);
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  const bool quit = messenger.wait_for_looper_quit(5s).has_value();

  // Then
  EXPECT_TRUE(clicked);
  EXPECT_TRUE(quit);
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
  HeadlessApp app({.screen = {800, 600}, .scale = 2});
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
  const auto platform_clipboard = app.platform().clipboard();
  const std::string pasted = "pasted";
  const auto bytes = std::as_bytes(std::span(pasted.data(), pasted.size()));
  ASSERT_TRUE(
      app.platform()
          .set_clipboard({{"text/plain",
                           std::vector<std::byte>(bytes.begin(), bytes.end())}})
          .has_value());
  std::string read;
  if (clipboard.lock()) {
    if (auto data = clipboard.data()->find_data("text/plain", TypeCode::mime)) {
      read.assign(ngui::test::byte_pointer<char>(data->data()), data->size());
    }
    clipboard.unlock();
  }
  widgets::FilePanel panel(widgets::FilePanelMode::open, inbox);
  ASSERT_TRUE(panel.show().has_value());
  const bool canceled = record->wait_for(1);
  app.platform().set_file_dialog_answer([](const extension::FileDialogSpec&) {
    return extension::FileDialogResult(std::vector<std::string>{"/tmp/a.txt"});
  });
  ASSERT_TRUE(panel.show().has_value());
  const bool answered = record->wait_for(3);
  (void)Application::set_cursor(Cursor(StandardCursor::i_beam));
  const bool cursor = wait_until(
      [&] { return app.platform().cursor().system == StandardCursor::i_beam; });
  const std::vector<extension::DisplayInfo> displays =
      app.platform().displays();
  (void)inbox.send_message(msg_quit_requested);
  EXPECT_TRUE(inbox.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(platform_clipboard.has_value());
  ASSERT_EQ(platform_clipboard->size(), 1U);
  EXPECT_EQ(platform_clipboard->front().first, "text/plain");
  EXPECT_EQ(platform_clipboard->front().second.size(), text.size());
  EXPECT_EQ(read, "pasted");
  EXPECT_TRUE(canceled);
  EXPECT_TRUE(answered);
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{
                std::to_string(msg_cancel) + " ",
                std::to_string(msg_refs_received) + " /tmp/a.txt",
                std::to_string(msg_cancel) + " "}));
  EXPECT_EQ(app.platform().file_dialogs().size(), 2U);
  EXPECT_TRUE(cursor);
  ASSERT_EQ(displays.size(), 1U);
  EXPECT_EQ(displays[0].frame, (gfx::Rect{0, 0, 800, 600}));
  EXPECT_EQ(displays[0].scale, 2.0F);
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
  const auto started_elsewhere =
      Looper::run(std::make_unique<Looper>("elsewhere"));
  ASSERT_TRUE(started_elsewhere.has_value());
  const Messenger& elsewhere = *started_elsewhere;
  extension::WindowSpec spec;
  spec.title = "A";
  spec.frame = {0, 0, 100, 80};
  spec.target = elsewhere;
  auto a = platform.create_platform_window(spec);
  ASSERT_TRUE(a.has_value());
  constexpr int rounds = 2000;

  // When
  for (int round = 0; round < rounds; round++) {
    extension::WindowSpec b_spec = spec;
    b_spec.title = "B";
    b_spec.target = looper;
    auto b = platform.create_platform_window(b_spec);
    ASSERT_TRUE(b.has_value());
    (*b)->activate();
    std::atomic<bool> ready = false;
    std::atomic<bool> go = false;
    std::thread closing([&] {
      ready = true;
      while (!go) {
      }
      b->reset();
      (void)looper.send_message(msg_gone);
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
  (void)looper.send_message(end);
  const bool ended = record->wait_for_entry("end", 1);
  const std::vector<std::string> received = record->all_received();
  (void)looper.send_message(msg_quit_requested);
  (void)elsewhere.send_message(msg_quit_requested);
  EXPECT_TRUE(looper.wait_for_looper_quit(5s).has_value());
  EXPECT_TRUE(elsewhere.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(ended);
  int late = 0;
  for (std::size_t i = 1; i < received.size(); i++) {
    if (received[i] == "inactive" && received[i - 1] == "gone") {
      late++;
    }
  }
  EXPECT_EQ(late, 0);
  EXPECT_EQ(std::count(received.begin(), received.end(), "gone"), rounds);
}

TEST(HeadlessPlatformTest, WindowsRefuseWhatTheyCannotDo) {
  // What is tested: HeadlessWindow::send_behind() of a window of another
  // platform and of itself; HeadlessPlatform::create_platform_window() of
  // a popup without a parent; a popup's can_drag_to_system(),
  // has_system_menu_bar() and start_system_drag() on a platform that
  // offers both; choose_system_menu_item() of a window without a target;
  // show_file_dialog() without a callback; click_notification() of an
  // index past the notifications.
  // Success criteria: send_behind() and the parentless popup fail with
  // invalid_argument and leave the stacking order alone; the popup can
  // neither drag to the system nor take a menu bar and its drag fails with
  // not_supported; the menu choice fails; the dialog without a callback
  // and the click of no notification fail with invalid_argument and the
  // dialog is not kept.
  // Why it matters: Tests run on the headless platform as programs on a
  // real one; it must refuse what a real window system refuses, not act on
  // it.
  //
  // Given
  HeadlessPlatform platform({.system_drag = true, .system_menu_bar = true});
  extension::WindowSpec spec;
  spec.title = "main";
  spec.frame = {0, 0, 100, 80};
  auto window = platform.create_platform_window(spec);
  ASSERT_TRUE(window.has_value());
  (*window)->show();
  extension::WindowSpec popup_spec = spec;
  popup_spec.popup = true;
  popup_spec.parent = window->get();
  auto popup = platform.create_platform_window(popup_spec);
  ASSERT_TRUE(popup.has_value());
  test::FakeWindow foreign(spec, 1.0F);
  extension::WindowSpec orphan_spec = spec;
  orphan_spec.popup = true;
  const std::vector<HeadlessWindow*> before = platform.stacking_order();
  auto* headless_window = dynamic_cast<HeadlessWindow*>(window->get());
  ASSERT_NE(headless_window, nullptr);

  // When
  const auto behind_foreign = (*window)->send_behind(&foreign);
  const auto behind_itself = (*window)->send_behind(window->get());
  const auto orphan = platform.create_platform_window(orphan_spec);
  const bool popup_drags = (*popup)->can_drag_to_system();
  const bool popup_menu_bar = (*popup)->has_system_menu_bar();
  const auto popup_drag = (*popup)->start_system_drag(
      {{.type = "text/plain", .data = {std::byte{'x'}}}});
  const auto chosen = headless_window->choose_system_menu_item(7);
  const auto dialog = platform.show_file_dialog({}, nullptr);
  const auto clicked = platform.click_notification(3);

  // Then
  ASSERT_FALSE(behind_foreign.has_value());
  EXPECT_EQ(behind_foreign.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(behind_itself.has_value());
  EXPECT_EQ(behind_itself.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(platform.stacking_order(), before);
  ASSERT_FALSE(orphan.has_value());
  EXPECT_EQ(orphan.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE((*window)->can_drag_to_system());
  EXPECT_TRUE((*window)->has_system_menu_bar());
  EXPECT_FALSE(popup_drags);
  EXPECT_FALSE(popup_menu_bar);
  ASSERT_FALSE(popup_drag.has_value());
  EXPECT_EQ(popup_drag.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(chosen.has_value());
  ASSERT_FALSE(dialog.has_value());
  EXPECT_EQ(dialog.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(platform.file_dialogs().empty());
  ASSERT_FALSE(clicked.has_value());
  EXPECT_EQ(clicked.error().code, ErrorCode::invalid_argument);
}

TEST(HeadlessPlatformTest, WindowsKeepWhatTheyAreTold) {
  // What is tested: HeadlessWindow::set_target() of a window made without
  // a target, then send() and set_screen(); set_size_limits() read back
  // with size_limits(); HeadlessPlatform::set_cursor_visible() read back
  // with cursor_visible(); show_notification() of a notification with the
  // id of an earlier one, after one with another id; set_accent_color()
  // and set_color_scheme() to the values they have.
  // Success criteria: The message sent after set_target() and the screen
  // change reach the new target, the popup's target gets no screen change;
  // the limits are those set; the cursor is hidden; the second notification
  // of an id takes the first one's place, behind the one of the other id;
  // the colors stay as they were.
  // Why it matters: The window driver of the tests reads what the toolkit
  // asked of the window system from these; a value lost or a notification
  // doubled makes tests pass or fail for the wrong reason.
  //
  // Given
  HeadlessPlatform platform(
      {.accent_color = gfx::Color{0.25F, 0.5F, 0.75F, 1}});
  auto record = std::make_shared<LooperRecord>();
  const auto started =
      Looper::run(std::make_unique<test::RecordingLooper>(record));
  ASSERT_TRUE(started.has_value());
  const Messenger& looper = *started;
  auto popup_record = std::make_shared<LooperRecord>();
  const auto popup_started =
      Looper::run(std::make_unique<test::RecordingLooper>(popup_record));
  ASSERT_TRUE(popup_started.has_value());
  extension::WindowSpec spec;
  spec.title = "untargeted";
  spec.frame = {0, 0, 100, 80};
  auto window = platform.create_platform_window(spec);
  ASSERT_TRUE(window.has_value());
  extension::WindowSpec popup_spec = spec;
  popup_spec.popup = true;
  popup_spec.parent = window->get();
  popup_spec.target = *popup_started;
  auto popup = platform.create_platform_window(popup_spec);
  ASSERT_TRUE(popup.has_value());
  auto* headless_window = dynamic_cast<HeadlessWindow*>(window->get());
  ASSERT_NE(headless_window, nullptr);
  extension::NotificationSpec first;
  first.id = "build";
  first.title = "Building";
  extension::NotificationSpec other;
  other.id = "mail";
  other.title = "Mail";
  extension::NotificationSpec second = first;
  second.title = "Built";

  // When
  (*window)->set_target(looper);
  const auto sent = headless_window->send(Message(msg_minimize));
  platform.set_screen({640, 480}, 1);
  (*window)->set_size_limits({50, 40}, {500, 400});
  platform.set_cursor_visible(false);
  ASSERT_TRUE(platform.show_notification(first).has_value());
  ASSERT_TRUE(platform.show_notification(other).has_value());
  ASSERT_TRUE(platform.show_notification(second).has_value());
  platform.set_accent_color(gfx::Color{0.25F, 0.5F, 0.75F, 1});
  platform.set_color_scheme(extension::SystemColorScheme::light);
  const bool delivered = record->wait_for(2);
  (void)looper.send_message(msg_quit_requested);
  EXPECT_TRUE(looper.wait_for_looper_quit(5s).has_value());
  (void)popup_started->send_message(msg_quit_requested);
  EXPECT_TRUE(popup_started->wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_TRUE(sent.has_value());
  EXPECT_TRUE(delivered);
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{
                "looper:" + std::to_string(msg_minimize),
                "looper:" + std::to_string(msg_screen_changed)}));
  EXPECT_TRUE(popup_record->all_received().empty());
  EXPECT_EQ(headless_window->target(), looper);
  EXPECT_EQ(headless_window->size_limits(),
            (std::pair<gfx::Size, gfx::Size>{{50, 40}, {500, 400}}));
  EXPECT_FALSE(platform.cursor_visible());
  const std::vector<extension::NotificationSpec> shown =
      platform.notifications();
  ASSERT_EQ(shown.size(), 2U);
  EXPECT_EQ(shown[0].title, "Built");
  EXPECT_EQ(shown[1].title, "Mail");
  EXPECT_EQ(platform.accent_color(),
            (std::optional<gfx::Color>{gfx::Color{0.25F, 0.5F, 0.75F, 1}}));
  EXPECT_EQ(platform.color_scheme(), extension::SystemColorScheme::light);
}

TEST(HeadlessPlatformTest, AWindowHasTheTargetOfItsSpecAndKeepsItsScale) {
  // What is tested: A window made with a target in its WindowSpec on a
  // screen of scale 1, before any set_target(); then set_screen() to scale
  // 2, and a second window made after it.
  // Success criteria: target() is the spec's target from the start. After
  // the screen change displays() tells scale 2, the first window's scale()
  // and native().scale are still 1, and the second window has scale 2.
  // Why it matters: Tests read both accessors. The target is the Window
  // that made the platform window, not an invalid messenger; and a window
  // keeps the scale its Window draws at, since the headless platform sends
  // no resize with a new scale when the screen changes.
  //
  // Given
  HeadlessPlatform platform({.screen = {800, 600}, .scale = 1});
  const auto started = Looper::run(std::make_unique<Looper>("target"));
  ASSERT_TRUE(started.has_value());
  const Messenger& looper = *started;
  extension::WindowSpec spec;
  spec.title = "first";
  spec.frame = {0, 0, 100, 80};
  spec.target = looper;
  auto first = platform.create_platform_window(spec);
  ASSERT_TRUE(first.has_value());
  auto* first_window = dynamic_cast<HeadlessWindow*>(first->get());
  ASSERT_NE(first_window, nullptr);

  // When
  const Messenger target_as_made = first_window->target();
  platform.set_screen({1280, 720}, 2);
  const float first_scale = (*first)->scale();
  const float first_native_scale = (*first)->native().scale;
  spec.title = "second";
  auto second = platform.create_platform_window(spec);
  ASSERT_TRUE(second.has_value());
  const float second_scale = (*second)->scale();
  const std::vector<extension::DisplayInfo> displays = platform.displays();
  (void)looper.send_message(msg_quit_requested);
  EXPECT_TRUE(looper.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(target_as_made, looper);
  ASSERT_EQ(displays.size(), 1U);
  EXPECT_EQ(displays[0].scale, 2.0F);
  EXPECT_EQ(first_scale, 1.0F);
  EXPECT_EQ(first_native_scale, 1.0F);
  EXPECT_EQ(second_scale, 2.0F);
}

TEST(HeadlessPlatformTest, TheActiveWindowGoingAwayLeavesNoneActive) {
  // What is tested: Two shown windows of a headless platform without an
  // application, the second one activated and then destroyed.
  // Success criteria: After the activation the second window is the active
  // one and in front. After its destruction no window is active, and
  // windows() and stacking_order() hold only the first.
  // Why it matters: The platform keeps raw pointers to its windows; a
  // window that stayed in one of the three places after its destruction
  // would be used after it was freed by the next activation or screen
  // change.
  //
  // Given
  HeadlessPlatform platform;
  extension::WindowSpec spec;
  spec.title = "first";
  spec.frame = {0, 0, 100, 80};
  auto first = platform.create_platform_window(spec);
  ASSERT_TRUE(first.has_value());
  spec.title = "second";
  auto second = platform.create_platform_window(spec);
  ASSERT_TRUE(second.has_value());
  (*first)->show();
  (*second)->show();

  // When
  (*second)->activate();
  const HeadlessWindow* const active_before = platform.active_window();
  const std::vector<HeadlessWindow*> stacking_before =
      platform.stacking_order();
  const extension::PlatformWindow* const second_window = second->get();
  second->reset();
  const HeadlessWindow* const active_after = platform.active_window();
  const std::vector<HeadlessWindow*> windows_after = platform.windows();
  const std::vector<HeadlessWindow*> stacking_after = platform.stacking_order();

  // Then
  EXPECT_EQ(active_before, second_window);
  ASSERT_EQ(stacking_before.size(), 2U);
  EXPECT_EQ(stacking_before[0], second_window);
  EXPECT_EQ(active_after, nullptr);
  ASSERT_EQ(windows_after.size(), 1U);
  EXPECT_EQ(windows_after[0], first->get());
  ASSERT_EQ(stacking_after.size(), 1U);
  EXPECT_EQ(stacking_after[0], first->get());
}

TEST(HeadlessPlatformTest, AWakeBeforeTheWaitEndsTheWait) {
  // What is tested: HeadlessPlatform::wake() called while nobody waits and
  // no work is posted, after a process_events(); then wait_for_events() on
  // another thread.
  // Success criteria: wait_for_events() returns within 10 s on its own: the
  // wake that came before the wait was kept (the work the test posts only
  // after that time to free the thread was not needed).
  // Why it matters: The application's loop looks for its messages and then
  // waits; a message that arrives in between calls wake() before the wait.
  // A platform that forgot such a wake would leave the message lying until
  // the next event of the window system (the latch Platform::wake() asks
  // for).
  //
  // Given
  HeadlessPlatform platform;
  platform.process_events();

  // When
  platform.wake();
  std::future<void> waited = std::async(
      std::launch::async, [&platform] { platform.wait_for_events(); });
  const bool returned = waited.wait_for(10s) == std::future_status::ready;
  if (!returned) {
    platform.post([] {});
  }
  waited.get();

  // Then
  EXPECT_TRUE(returned);
}

TEST(HeadlessPlatformTest, ThePlatformIsIdleOnlyWithoutWork) {
  // What is tested: HeadlessPlatform::is_idle() and activity() before
  // work is posted, with work posted, while process_events() runs it, and
  // after.
  // Success criteria: Idle before; not idle with work waiting nor while
  // it runs; idle again afterwards; activity() grew by the post and by the
  // run.
  // Why it matters: The test driver's wait_for_idle() waits on this; a
  // platform idle too early lets a test look before the work ran.
  //
  // Given
  HeadlessPlatform platform;
  const bool idle_before = platform.is_idle();
  const std::uint64_t activity_before = platform.activity();
  bool idle_while_running = true;

  // When
  platform.post([&] { idle_while_running = platform.is_idle(); });
  const bool idle_with_work = platform.is_idle();
  platform.process_events();
  const bool idle_after = platform.is_idle();

  // Then
  EXPECT_TRUE(idle_before);
  EXPECT_FALSE(idle_with_work);
  EXPECT_FALSE(idle_while_running);
  EXPECT_TRUE(idle_after);
  EXPECT_EQ(platform.activity(), activity_before + 2);
}

}  // namespace
