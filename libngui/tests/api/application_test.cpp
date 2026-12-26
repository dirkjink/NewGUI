// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/recording_looper.hpp"
#include "support/scoped_default.hpp"
#include "support/scoped_environment.hpp"
#include "support/scratch_directory.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/handler.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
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
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_stop_pulse = four_char_code("STOP");
constexpr std::uint32_t msg_stop_app = four_char_code("QUIT");
constexpr std::uint32_t msg_marker = four_char_code("MARK");

// An application that records its hooks.
class TestApp : public Application {
 public:
  explicit TestApp(std::shared_ptr<LooperRecord> record, int argc = 0,
                   char** argv = nullptr)
      : Application("application/x-vnd.ngui-test", argc, argv),
        record_(std::move(record)) {}

  void argv_received(std::span<const std::string> arguments) override {
    std::string joined;
    for (const std::string& argument : arguments) {
      joined += argument + ",";
    }
    record_->add("argv:" + joined);
  }

  void ready_to_run() override {
    record_->add(std::string("ready:") +
                 (is_launching() ? "launching" : "launched"));
  }

  void pulse() override { record_->add("pulse"); }

  void about_requested() override { record_->add("about"); }

  bool quit_requested() override {
    record_->add("quit?");
    // The windows have their say as well, as in Haiku.
    return allow_quit && Application::quit_requested();
  }

  void message_received(Message* message) override {
    if (message->what == msg_stop_pulse) {
      set_pulse_rate(Clock::Time::zero());
    }
    if (message->what == msg_stop_app) {
      quit();
    }
    record_->add("message:" + std::to_string(message->what));
  }

  std::atomic<bool> allow_quit = true;

 private:
  std::shared_ptr<LooperRecord> record_;
};

TEST(ApplicationTest, RunsOnTheCallingThreadUntilItQuits) {
  // What is tested: An application with command line arguments, run on a
  // thread of the test as on a main thread, quit through app_messenger().
  // Success criteria: argv_received() gets the arguments after the program
  // name, then ready_to_run() runs while is_launching(); all hooks run on the
  // thread that called run(); a refused quit keeps it running; run()
  // returns 0 after the accepted one; app_messenger() is valid only while
  // the application exists.
  // Why it matters: The application loop must run on the main thread
  // (macOS, SDL) and belong to main (ADR-020); other threads
  // reach it only through its messenger.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  std::string program = "demo";
  std::string first = "--one";
  std::string second = "two";
  std::vector<char*> argv = {program.data(), first.data(), second.data(),
                             nullptr};
  auto app = std::make_unique<TestApp>(record, 3, argv.data());
  app->allow_quit = false;
  app->set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(app->init_check().has_value());
  EXPECT_TRUE(app_messenger().is_valid());
  int result = -1;
  std::thread::id main_thread;

  // When
  std::thread runner([&] {
    main_thread = std::this_thread::get_id();
    result = app->run();
  });
  ASSERT_TRUE(record->wait_for(2));
  Message reply;
  ASSERT_TRUE(app_messenger()
                  .send_message(Message(msg_quit_requested), &reply)
                  .has_value());
  const bool refused = !reply.get_bool("result", true);
  ASSERT_TRUE(app_messenger().send_message(msg_about_requested).has_value());
  ASSERT_TRUE(record->wait_for_entry("about", 1));
  app->allow_quit = true;
  ASSERT_TRUE(app_messenger().send_message(msg_quit_requested).has_value());
  runner.join();
  const Messenger during = app_messenger();
  app.reset();

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"argv:--one,two,", "ready:launching",
                                      "quit?", "about", "quit?"}));
  for (const std::thread::id thread : record->threads) {
    EXPECT_EQ(thread, main_thread);
  }
  EXPECT_TRUE(refused);
  EXPECT_EQ(result, 0);
  EXPECT_FALSE(during.is_valid());
  EXPECT_FALSE(app_messenger().is_valid());
}

TEST(ApplicationTest, ThereIsOneApplicationWithAProperSignature) {
  // What is tested: A second application while one exists, an application
  // with the signature "text/plain", and a new one after the first is
  // gone.
  // Success criteria: The second and the badly signed one fail init_check()
  // with invalid_argument and run() returns 1 at once; app_messenger() stays
  // with the first; after it is destroyed a new one can be made.
  // Why it matters: Haiku has one be_app per team; two would fight over
  // app_messenger() and the main thread.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto first = std::make_unique<TestApp>(record);
  const Messenger first_messenger = app_messenger();

  // When / Then
  {
    TestApp second(record);
    EXPECT_EQ(second.init_check().error().code, ErrorCode::invalid_argument);
    EXPECT_EQ(second.run(), 1);
    EXPECT_EQ(app_messenger(), first_messenger);
  }
  first.reset();
  {
    Application badly_signed("text/plain");
    EXPECT_EQ(badly_signed.init_check().error().code,
              ErrorCode::invalid_argument);
    EXPECT_EQ(badly_signed.run(), 1);
  }
  const Application third("application/x-vnd.ngui-third");
  EXPECT_TRUE(third.init_check().has_value());
  EXPECT_EQ(third.signature(), "application/x-vnd.ngui-third");
  EXPECT_TRUE(third.is_launching());
}

TEST(ApplicationTest, SettersFromAnotherThreadAreIgnored) {
  // What is tested: On an application that does not run yet, from a thread
  // that did not make it: use_platform(), set_app_metadata(),
  // enable_remote_control(), start_recording(), stop_recording(),
  // set_pulse_rate() and disable_remote_control(); in a debug build
  // set_pulse_rate() alone.
  // Success criteria: In a release build those with a result return
  // invalid_argument, there is no platform, no metadata, no remote control and
  // no recording afterwards, and the recording's file does not exist. In a
  // debug build the assertion fails.
  // Why it matters: These change what the application's thread reads. They
  // were not checked, a data race in a release build that nothing reported;
  // every other member that changes a looper is ignored there (ADR-138).
  //
  // Given
  Application app("application/x-vnd.ngui-thread-test");
#ifdef NDEBUG
  const ScratchDirectory scratch("ngui-setter-thread-test");
  const std::filesystem::path file = scratch.path() / "recording";
  std::vector<std::expected<void, Error>> results;

  // When
  std::thread([&] {
    results.push_back(app.use_platform("headless"));
    results.push_back(app.set_app_metadata("Name", "1.0", {}));
    const auto endpoint = app.enable_remote_control();
    results.push_back(endpoint.has_value() ? std::expected<void, Error>()
                                           : std::unexpected(endpoint.error()));
    results.push_back(app.start_recording(file));
    results.push_back(app.stop_recording());
    app.set_pulse_rate(Clock::Time::zero());
    app.disable_remote_control();
  }).join();

  // Then
  for (const auto& result : results) {
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, ErrorCode::invalid_argument);
  }
  EXPECT_EQ(app.platform(), nullptr);
  EXPECT_EQ(app.app_metadata().name, "");
  EXPECT_TRUE(app.remote_control_path().empty());
  EXPECT_FALSE(app.is_recording());
  EXPECT_FALSE(std::filesystem::exists(file));
#else
  // When / Then
  EXPECT_DEATH(
      std::thread([&app] { app.set_pulse_rate(Clock::Time::zero()); }).join(),
      "from another thread");
#endif
}

TEST(ApplicationTest, PulseFollowsTheClock) {
  // What is tested: An application with a pulse rate of 100 ms on a
  // ManualClock set as the default clock; the clock advanced by 250 ms,
  // the pulse stopped with set_pulse_rate(0), the clock advanced again.
  // Success criteria: No pulse while launching; two pulses after 250 ms;
  // none after the pulse was stopped.
  // Why it matters: pulse() drives periodic work of an application; with
  // the test clock it is exact and needs no waiting (rule T1).
  //
  // Given
  ManualClock clock;
  const ScopedDefault<Clock> scoped_clock(&clock);
  auto record = std::make_shared<LooperRecord>();
  TestApp app(record);
  app.set_pulse_rate(Clock::Time(100ms));
  EXPECT_EQ(app.pulse_rate(), Clock::Time(100ms));
  std::thread runner([&] { (void)app.run(); });
  ASSERT_TRUE(record->wait_for_entry("ready:launching", 1));
  const auto marked = [&](std::size_t times) {
    EXPECT_TRUE(app_messenger().send_message(msg_marker).has_value());
    EXPECT_TRUE(
        record->wait_for_entry("message:" + std::to_string(msg_marker), times));
    const std::vector<std::string> received = record->all_received();
    return std::count(received.begin(), received.end(), "pulse");
  };
  // The pulse runner is made after ready_to_run(); the marker makes sure
  // that it exists before the clock moves.
  EXPECT_EQ(marked(1), 0);

  // When / Then
  clock.advance(250ms);
  EXPECT_EQ(marked(2), 2);
  ASSERT_TRUE(app_messenger().send_message(msg_stop_pulse).has_value());
  EXPECT_EQ(marked(3), 2);
  clock.advance(1000ms);
  EXPECT_EQ(marked(4), 2);
  ASSERT_TRUE(app_messenger().send_message(msg_quit_requested).has_value());
  runner.join();
}

// A window that refuses to quit as often as asked to.
class StubbornWindow : public Window {
 public:
  StubbornWindow(std::string_view title, std::shared_ptr<LooperRecord> record,
                 int refusals)
      : Window(gfx::Rect{0, 0, 10, 10}, title),
        record_(std::move(record)),
        refusals_(refusals) {}

  bool quit_requested() override {
    record_->add(title() + " asked");
    return refusals_-- <= 0;
  }

 private:
  std::shared_ptr<LooperRecord> record_;
  int refusals_;
};

TEST(ApplicationTest, QuittingAsksTheWindows) {
  // What is tested: An application with the windows "first" (agrees),
  // "second" (refuses once) and "third" (always refuses), asked to quit
  // twice; then ended by a quit() of its own.
  // Success criteria: The first request asks first and second: first
  // quits, second refuses, so third is not asked and the application
  // runs on; the second request asks second (it quits now) and third,
  // which refuses again; when the application ends anyway, third is quit
  // without being asked and run() returns only after it is gone.
  // Why it matters: Haiku's BApplication::QuitRequested() and
  // _QuitAllWindows(): a window with unsaved work may stop the quit, and
  // no window outlives the application and its platform.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  TestApp app(record);
  app.set_pulse_rate(Clock::Time::zero());
  const Messenger first =
      *Looper::run(std::make_unique<StubbornWindow>("first", record, 0));
  const Messenger second =
      *Looper::run(std::make_unique<StubbornWindow>("second", record, 1));
  const Messenger third =
      *Looper::run(std::make_unique<StubbornWindow>("third", record, 100));
  EXPECT_EQ(app.count_windows(), 3);
  std::thread runner([&] { (void)app.run(); });
  ASSERT_TRUE(record->wait_for_entry("ready:launching", 1));

  // When
  Message first_reply;
  ASSERT_TRUE(app_messenger()
                  .send_message(Message(msg_quit_requested), &first_reply)
                  .has_value());
  const bool first_gone = first.wait_for_looper_quit(5s).has_value();
  Message second_reply;
  ASSERT_TRUE(app_messenger()
                  .send_message(Message(msg_quit_requested), &second_reply)
                  .has_value());
  const bool second_gone = second.wait_for_looper_quit(5s).has_value();
  const bool third_stayed = third.is_valid();
  ASSERT_TRUE(app_messenger().send_message(msg_stop_app).has_value());
  runner.join();

  // Then
  EXPECT_FALSE(first_reply.get_bool("result", true));
  EXPECT_FALSE(second_reply.get_bool("result", true));
  EXPECT_TRUE(first_gone);
  EXPECT_TRUE(second_gone);
  EXPECT_TRUE(third_stayed);
  EXPECT_FALSE(third.is_valid());
  EXPECT_EQ(app.count_windows(), 0);
  std::vector<std::string> asked;
  for (const std::string& entry : record->all_received()) {
    if (entry.ends_with(" asked")) {
      asked.push_back(entry);
    }
  }
  EXPECT_EQ(asked, (std::vector<std::string>{"first asked", "second asked",
                                             "second asked", "third asked"}));
}

TEST(ApplicationTest, AWindowThatNeverRanDoesNotHoldUpTheQuit) {
  // What is tested: An application on a headless platform with the
  // window "panel", made but never run (its owner keeps it, as a panel
  // shown on demand), asked to quit; the window is destroyed after the
  // application.
  // Success criteria: The request is answered within 5 s and agrees,
  // without asking the panel; run() returns within 5 s; destroying the
  // panel after the application is harmless.
  // Why it matters: A window that never ran has no thread to answer or
  // to end: the application waited for ever for its answer and for its
  // end, so quitting, logging out or SIGTERM hung the process.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto app = std::make_unique<TestApp>(record);
  ASSERT_TRUE(app->use_platform(std::make_unique<platform::HeadlessPlatform>())
                  .has_value());
  app->set_pulse_rate(Clock::Time::zero());
  auto panel = std::make_unique<StubbornWindow>("panel", record, 0);
  std::promise<void> ended;
  std::thread runner([&] {
    (void)app->run();
    ended.set_value();
  });
  ASSERT_TRUE(record->wait_for_entry("ready:launching", 1));

  // When
  Message reply;
  const bool answered =
      app_messenger()
          .send_message(Message(msg_quit_requested), &reply, 5s)
          .has_value();
  const bool run_ended =
      ended.get_future().wait_for(5s) == std::future_status::ready;
  // without the fix: the panel's end lets the application go on, so that
  // the test does not hang
  if (!run_ended) {
    panel.reset();
  }
  runner.join();
  app.reset();
  panel.reset();

  // Then
  EXPECT_TRUE(answered)
      << "the application waited for the window that never ran";
  EXPECT_TRUE(reply.get_bool("result", false));
  EXPECT_TRUE(run_ended) << "Run() waited for the window that never ran";
  const std::vector<std::string> received = record->all_received();
  EXPECT_EQ(std::ranges::count(received, std::string("panel asked")), 0);
}

TEST(ApplicationTest, TheEnvironmentChoosesTheCommandKey) {
  // What is tested: An application started with NGUI_COMMAND_KEY=ctrl,
  // then set_command_key(Alt) and set_command_key(Control).
  // Success criteria: command_key() is Control after the start, then Alt,
  // then Control again.
  // Why it matters: Users of Windows and Linux expect Ctrl+C to copy;
  // the variable lets them choose that without a change to the program,
  // set_command_key() lets a program offer it as a setting.
  //
  // Given
  const ScopedEnvironment variable("NGUI_COMMAND_KEY", "ctrl");
  const Application app("application/x-vnd.ngui-command-key-test");

  // When
  const CommandKey started = Application::command_key();
  Application::set_command_key(CommandKey::alt);
  const CommandKey alt = Application::command_key();
  Application::set_command_key(CommandKey::control);
  const CommandKey control = Application::command_key();
  Application::set_command_key(CommandKey::alt);

  // Then
  EXPECT_EQ(started, CommandKey::control);
  EXPECT_EQ(alt, CommandKey::alt);
  EXPECT_EQ(control, CommandKey::control);
}

// A window that counts msg_command_key_changed and answers msg_marker with
// the count in "changes".
class CommandKeyWindow : public Window {
 public:
  CommandKeyWindow() : Window({0, 0, 100, 100}, "keys") {}

  void dispatch_message(Message* message, Handler* handler) override {
    if (message->what == msg_command_key_changed) {
      changes_++;
    }
    if (message->what == msg_marker) {
      Message reply(msg_marker);
      (void)reply.add_int32("changes", changes_);
      (void)message->send_reply(reply);
      return;
    }
    Window::dispatch_message(message, handler);
  }

 private:
  std::int32_t changes_ = 0;
};

TEST(ApplicationTest, ANewCommandKeyReachesTheWindows) {
  // What is tested: A running window while the command key is set to Alt
  //   (as it is), Control twice, then Alt.
  // Success criteria: The window hears msg_command_key_changed twice:
  //   for each change, not for the same key again.
  // Why it matters: Menus show the key's symbol beside their shortcuts and
  //   must be measured and drawn anew; set_command_key() told nobody, and a
  //   process-wide setting notifies on a change only (ADR-140).
  //
  // Given
  Application::set_command_key(CommandKey::alt);
  const Messenger window = *Looper::run(std::make_unique<CommandKeyWindow>());

  // When
  Application::set_command_key(CommandKey::alt);
  Application::set_command_key(CommandKey::control);
  Application::set_command_key(CommandKey::control);
  Application::set_command_key(CommandKey::alt);
  Message reply;
  const bool answered =
      window.send_message(Message(msg_marker), &reply).has_value();
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_TRUE(answered);
  EXPECT_EQ(reply.get_int32("changes", -1), 2);
  EXPECT_EQ(Application::command_key(), CommandKey::alt);
}

// How many threads have destroyed their LateFarewell.
std::atomic<int>& farewell_count() {
  static std::atomic<int> value = 0;
  return value;
}

// A thread_local object whose destructor takes its time, as a thread's
// cleanup may: it counts in farewell_count only after a pause.
struct LateFarewell {
  LateFarewell() = default;
  ~LateFarewell() {
    std::this_thread::sleep_for(200ms);
    farewell_count()++;
  }
  LateFarewell(const LateFarewell&) = delete;
  LateFarewell& operator=(const LateFarewell&) = delete;
  LateFarewell(LateFarewell&&) = delete;
  LateFarewell& operator=(LateFarewell&&) = delete;
};

// Gives the calling thread its LateFarewell.
void say_late_farewell() {
  const thread_local LateFarewell farewell;
  (void)farewell;
}

TEST(ApplicationTest, ItsEndWaitsForTheThreadsOfLoopers) {
  // What is tested: Two loopers whose threads have a thread_local object
  // with a slow destructor (200 ms); "quit" is quit before the
  // application ends, "left" is never quit by the program; then the
  // application ends.
  // Success criteria: When run() returns, both destructors have run, and
  // "left" has been quit.
  // Why it matters: A looper thread is detached; one that ran on past
  // run() and main() would destroy its thread_local objects (e.g. the
  // views' control look) while the process destroys its statics and
  // unloads look plugins. In Haiku the loopers end with the team.
  //
  // Given
  farewell_count() = 0;
  const auto record = std::make_shared<LooperRecord>();
  auto app = std::make_unique<TestApp>(record);
  app->set_pulse_rate(Clock::Time::zero());
  auto quit_looper = std::make_unique<RecordingLooper>(record);
  quit_looper->action = [](Message&) { say_late_farewell(); };
  auto left_looper = std::make_unique<RecordingLooper>(record);
  left_looper->action = [](Message&) { say_late_farewell(); };
  const Messenger quit = *Looper::run(std::move(quit_looper));
  const Messenger left = *Looper::run(std::move(left_looper));
  ASSERT_TRUE(quit.send_message(msg_marker).has_value());
  ASSERT_TRUE(left.send_message(msg_marker).has_value());
  ASSERT_TRUE(
      record->wait_for_entry("looper:" + std::to_string(msg_marker), 2));
  std::thread runner([&] { (void)app->run(); });
  ASSERT_TRUE(record->wait_for_entry("ready:launching", 1));

  // When
  ASSERT_TRUE(quit.send_message(msg_quit_requested).has_value());
  const bool quit_gone = quit.wait_for_looper_quit(5s).has_value();
  ASSERT_TRUE(app_messenger().send_message(msg_stop_app).has_value());
  runner.join();
  const int farewells = farewell_count();
  const bool left_runs = left.is_valid();
  app.reset();

  // Then
  EXPECT_TRUE(quit_gone);
  EXPECT_EQ(farewells, 2);
  EXPECT_FALSE(left_runs);
}

TEST(ApplicationTest, TheAppMetadataGoesToThePlatform) {
  // What is tested: Application::set_app_metadata() with "Example", "1.2" and
  // "org.example.App" before use_platform() of a headless platform, with
  // "1.3" and "org.example.App-2_b" after it, and with IDs that are no
  // reverse DNS ("beezer", "org", ".org.example", "org..example",
  // "org.example.", "org.1example", "org.exa mple", "org.exämple", one of
  // 256 characters); then with an empty ID.
  // Success criteria: The platform has the first metadata right after
  // use_platform() and the second after the second call; each ID that is no
  // reverse DNS fails with invalid_argument and leaves the second in place,
  // in the application (app_metadata()) and the platform; an empty ID is
  // taken.
  // Why it matters: The desktop finds an application's desktop file, its
  // name and icon, by this ID (Wayland's app_id, X11's WM_CLASS); an ID
  // the desktop cannot take would leave the windows apart from their
  // launcher without a word.
  //
  // Given
  Application app("application/x-vnd.ngui-metadata");
  auto owned = std::make_unique<platform::HeadlessPlatform>();
  const platform::HeadlessPlatform* headless = owned.get();
  const std::vector<std::string> refused = {"beezer",
                                            "org",
                                            ".org.example",
                                            "org..example",
                                            "org.example.",
                                            "org.1example",
                                            "org.exa mple",
                                            "org.ex\xc3\xa4mple",
                                            "a." + std::string(254, 'b')};

  // When
  const auto before = app.set_app_metadata("Example", "1.2", "org.example.App");
  const auto used = app.use_platform(std::move(owned));
  const platform::extension::AppMetadata first = headless->app_metadata();
  const auto after =
      app.set_app_metadata("Example", "1.3", "org.example.App-2_b");
  const platform::extension::AppMetadata second = headless->app_metadata();
  std::vector<std::optional<ErrorCode>> errors;
  for (const std::string& id : refused) {
    const auto result = app.set_app_metadata("Example", "1.4", id);
    errors.push_back(result.has_value()
                         ? std::nullopt
                         : std::optional<ErrorCode>(result.error().code));
  }
  const platform::extension::AppMetadata kept = headless->app_metadata();
  const std::string kept_in_app = app.app_metadata().version;
  const auto empty = app.set_app_metadata("Example", "", "");

  // Then
  EXPECT_TRUE(before.has_value());
  ASSERT_TRUE(used.has_value());
  EXPECT_EQ(first.name, "Example");
  EXPECT_EQ(first.version, "1.2");
  EXPECT_EQ(first.id, "org.example.App");
  EXPECT_TRUE(after.has_value());
  EXPECT_EQ(second.version, "1.3");
  EXPECT_EQ(second.id, "org.example.App-2_b");
  for (std::size_t i = 0; i < refused.size(); i++) {
    EXPECT_EQ(errors[i], std::optional<ErrorCode>(ErrorCode::invalid_argument))
        << refused[i];
  }
  EXPECT_EQ(kept.version, "1.3");
  EXPECT_EQ(kept.id, "org.example.App-2_b");
  EXPECT_EQ(kept_in_app, "1.3");
  EXPECT_TRUE(empty.has_value());
  EXPECT_EQ(headless->app_metadata().id, "");
}

TEST(ApplicationTest, RemoteControlAndRecordingNeedTheirLibrary) {
  // What is tested: enable_remote_control(), start_recording(),
  // stop_recording() and disable_remote_control() in a program that does not
  // call remote::install(), started with NGUI_REMOTE_CONTROL=1 and
  // NGUI_RECORD naming a file.
  // Success criteria: The application starts, and neither remote control nor a
  // recording runs. The first two are not_supported and name the call that is
  // missing, the others do nothing. The file does not exist.
  // Why it matters: The library ngui::remote is optional (ADR-154): a program
  // without it must not crash, and who sets the variables has to learn why
  // nothing happens.
  //
  // Given
  const ScratchDirectory scratch("ngui-no-remote-library-test");
  const std::filesystem::path file = scratch.path() / "recording";
  const ScopedEnvironment control("NGUI_REMOTE_CONTROL", "1");
  const ScopedEnvironment record("NGUI_RECORD", file.string().c_str());

  // When
  testing::internal::CaptureStderr();
  Application app("application/x-vnd.ngui-no-remote-test");
  const std::string printed = testing::internal::GetCapturedStderr();
  const auto endpoint = app.enable_remote_control();
  const auto started = app.start_recording(file);
  const auto stopped = app.stop_recording();
  app.disable_remote_control();

  // Then
  ASSERT_FALSE(endpoint.has_value());
  ASSERT_FALSE(started.has_value());
  EXPECT_EQ(endpoint.error().code, ErrorCode::not_supported);
  EXPECT_EQ(started.error().code, ErrorCode::not_supported);
  EXPECT_TRUE(started.error().message.contains("ngui::remote::install()"));
  EXPECT_TRUE(printed.contains("ngui: remote control: "));
  EXPECT_TRUE(printed.contains("ngui: recording: "));
  EXPECT_TRUE(stopped.has_value());
  EXPECT_TRUE(app.remote_control_path().empty());
  EXPECT_FALSE(app.is_recording());
  EXPECT_FALSE(std::filesystem::exists(file));
}

}  // namespace
