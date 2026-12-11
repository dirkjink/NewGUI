/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/application.hpp>

#include <algorithm>
#include <atomic>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/window.hpp>

#include "support/recording_looper.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t kStopPulse = FourCharCode("STOP");
constexpr std::uint32_t kStopApp = FourCharCode("QUIT");
constexpr std::uint32_t kMarker = FourCharCode("MARK");

// An application that records its hooks.
class TestApp : public BApplication {
 public:
  TestApp(std::shared_ptr<LooperRecord> record, int argc = 0,
          char** argv = nullptr)
      : BApplication("application/x-vnd.ngui-test", argc, argv),
        fRecord(std::move(record)) {}

  void ArgvReceived(std::span<const std::string> arguments) override {
    std::string joined;
    for (const std::string& argument : arguments) {
      joined += argument + ",";
    }
    fRecord->Add("argv:" + joined);
  }

  void ReadyToRun() override {
    fRecord->Add(std::string("ready:") +
                 (IsLaunching() ? "launching" : "launched"));
  }

  void Pulse() override { fRecord->Add("pulse"); }

  void AboutRequested() override { fRecord->Add("about"); }

  bool QuitRequested() override {
    fRecord->Add("quit?");
    // The windows have their say as well, as in Haiku.
    return allowQuit && BApplication::QuitRequested();
  }

  void MessageReceived(BMessage* message) override {
    if (message->what == kStopPulse) {
      SetPulseRate(Clock::Time::zero());
    }
    if (message->what == kStopApp) {
      Quit();
    }
    fRecord->Add("message:" + std::to_string(message->what));
  }

  std::atomic<bool> allowQuit = true;

 private:
  std::shared_ptr<LooperRecord> fRecord;
};

TEST(ApplicationTest, RunsOnTheCallingThreadUntilItQuits) {
  // What is tested: An application with command line arguments, run on a
  // thread of the test as on a main thread, quit through AppMessenger().
  // Success criteria: ArgvReceived() gets the arguments after the program
  // name, then ReadyToRun() runs while IsLaunching(); all hooks run on the
  // thread that called Run(); a refused quit keeps it running; Run()
  // returns 0 after the accepted one; AppMessenger() is valid only while
  // the application exists.
  // Why it matters: The application loop must run on the main thread
  // (macOS, SDL) and belong to main (the decision for G4); other threads
  // reach it only through its messenger.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  std::string program = "demo";
  std::string first = "--one";
  std::string second = "two";
  std::vector<char*> argv = {program.data(), first.data(), second.data(),
                             nullptr};
  auto app = std::make_unique<TestApp>(record, 3, argv.data());
  app->allowQuit = false;
  app->SetPulseRate(Clock::Time::zero());
  ASSERT_TRUE(app->InitCheck().has_value());
  EXPECT_TRUE(AppMessenger().IsValid());
  int result = -1;
  std::thread::id mainThread;

  // When
  std::thread runner([&] {
    mainThread = std::this_thread::get_id();
    result = app->Run();
  });
  ASSERT_TRUE(record->WaitFor(2));
  BMessage reply;
  ASSERT_TRUE(
      AppMessenger().SendMessage(BMessage(kQuitRequested), &reply).has_value());
  const bool refused = !reply.GetBool("result", true);
  ASSERT_TRUE(AppMessenger().SendMessage(kAboutRequested).has_value());
  ASSERT_TRUE(record->WaitForEntry("about", 1));
  app->allowQuit = true;
  ASSERT_TRUE(AppMessenger().SendMessage(kQuitRequested).has_value());
  runner.join();
  const BMessenger during = AppMessenger();
  app.reset();

  // Then
  EXPECT_EQ(record->Received(),
            (std::vector<std::string>{"argv:--one,two,", "ready:launching",
                                      "quit?", "about", "quit?"}));
  for (const std::thread::id thread : record->threads) {
    EXPECT_EQ(thread, mainThread);
  }
  EXPECT_TRUE(refused);
  EXPECT_EQ(result, 0);
  EXPECT_FALSE(during.IsValid());
  EXPECT_FALSE(AppMessenger().IsValid());
}

TEST(ApplicationTest, ThereIsOneApplicationWithAProperSignature) {
  // What is tested: A second application while one exists, an application
  // with the signature "text/plain", and a new one after the first is
  // gone.
  // Success criteria: The second and the badly signed one fail InitCheck()
  // with InvalidArgument and Run() returns 1 at once; AppMessenger() stays
  // with the first; after it is destroyed a new one can be made.
  // Why it matters: Haiku has one be_app per team; two would fight over
  // AppMessenger() and the main thread.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto first = std::make_unique<TestApp>(record);
  const BMessenger firstMessenger = AppMessenger();

  // When / Then
  {
    TestApp second(record);
    EXPECT_EQ(second.InitCheck().error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(second.Run(), 1);
    EXPECT_TRUE(AppMessenger() == firstMessenger);
  }
  first.reset();
  {
    BApplication badlySigned("text/plain");
    EXPECT_EQ(badlySigned.InitCheck().error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(badlySigned.Run(), 1);
  }
  BApplication third("application/x-vnd.ngui-third");
  EXPECT_TRUE(third.InitCheck().has_value());
  EXPECT_EQ(third.Signature(), "application/x-vnd.ngui-third");
  EXPECT_TRUE(third.IsLaunching());
}

TEST(ApplicationTest, PulseFollowsTheClock) {
  // What is tested: An application with a pulse rate of 100 ms on a
  // ManualClock set as the default clock; the clock advanced by 250 ms,
  // the pulse stopped with SetPulseRate(0), the clock advanced again.
  // Success criteria: No pulse while launching; two pulses after 250 ms;
  // none after the pulse was stopped.
  // Why it matters: Pulse() drives periodic work of an application; with
  // the test clock it is exact and needs no waiting (rule T1).
  //
  // Given
  ManualClock clock;
  Clock::SetDefault(&clock);
  auto record = std::make_shared<LooperRecord>();
  TestApp app(record);
  app.SetPulseRate(Clock::Time(100ms));
  EXPECT_EQ(app.PulseRate(), Clock::Time(100ms));
  std::thread runner([&] { (void)app.Run(); });
  ASSERT_TRUE(record->WaitForEntry("ready:launching", 1));
  const auto marked = [&](std::size_t times) {
    EXPECT_TRUE(AppMessenger().SendMessage(kMarker).has_value());
    EXPECT_TRUE(
        record->WaitForEntry("message:" + std::to_string(kMarker), times));
    const std::vector<std::string> received = record->Received();
    return std::count(received.begin(), received.end(), "pulse");
  };
  // The pulse runner is made after ReadyToRun(); the marker makes sure
  // that it exists before the clock moves.
  EXPECT_EQ(marked(1), 0);

  // When / Then
  clock.Advance(250ms);
  EXPECT_EQ(marked(2), 2);
  ASSERT_TRUE(AppMessenger().SendMessage(kStopPulse).has_value());
  EXPECT_EQ(marked(3), 2);
  clock.Advance(1000ms);
  EXPECT_EQ(marked(4), 2);
  ASSERT_TRUE(AppMessenger().SendMessage(kQuitRequested).has_value());
  runner.join();
  Clock::SetDefault(nullptr);
}

// A window that refuses to quit as often as asked to.
class StubbornWindow : public BWindow {
 public:
  StubbornWindow(std::string_view title, std::shared_ptr<LooperRecord> record,
                 int refusals)
      : BWindow(gfx::Rect{0, 0, 10, 10}, title),
        fRecord(std::move(record)),
        fRefusals(refusals) {}

  bool QuitRequested() override {
    fRecord->Add(Title() + " asked");
    return fRefusals-- <= 0;
  }

 private:
  std::shared_ptr<LooperRecord> fRecord;
  int fRefusals;
};

TEST(ApplicationTest, QuittingAsksTheWindows) {
  // What is tested: An application with the windows "first" (agrees),
  // "second" (refuses once) and "third" (always refuses), asked to quit
  // twice; then ended by a Quit() of its own.
  // Success criteria: The first request asks first and second: first
  // quits, second refuses, so third is not asked and the application
  // runs on; the second request asks second (it quits now) and third,
  // which refuses again; when the application ends anyway, third is quit
  // without being asked and Run() returns only after it is gone.
  // Why it matters: Haiku's BApplication::QuitRequested() and
  // _QuitAllWindows(): a window with unsaved work may stop the quit, and
  // no window outlives the application and its platform.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  TestApp app(record);
  app.SetPulseRate(Clock::Time::zero());
  const BMessenger first =
      *BLooper::Run(std::make_unique<StubbornWindow>("first", record, 0));
  const BMessenger second =
      *BLooper::Run(std::make_unique<StubbornWindow>("second", record, 1));
  const BMessenger third =
      *BLooper::Run(std::make_unique<StubbornWindow>("third", record, 100));
  EXPECT_EQ(app.CountWindows(), 3);
  std::thread runner([&] { (void)app.Run(); });
  ASSERT_TRUE(record->WaitForEntry("ready:launching", 1));

  // When
  BMessage firstReply;
  ASSERT_TRUE(AppMessenger()
                  .SendMessage(BMessage(kQuitRequested), &firstReply)
                  .has_value());
  const bool firstGone = first.WaitForLooperQuit(5s).has_value();
  BMessage secondReply;
  ASSERT_TRUE(AppMessenger()
                  .SendMessage(BMessage(kQuitRequested), &secondReply)
                  .has_value());
  const bool secondGone = second.WaitForLooperQuit(5s).has_value();
  const bool thirdStayed = third.IsValid();
  ASSERT_TRUE(AppMessenger().SendMessage(kStopApp).has_value());
  runner.join();

  // Then
  EXPECT_FALSE(firstReply.GetBool("result", true));
  EXPECT_FALSE(secondReply.GetBool("result", true));
  EXPECT_TRUE(firstGone);
  EXPECT_TRUE(secondGone);
  EXPECT_TRUE(thirdStayed);
  EXPECT_FALSE(third.IsValid());
  EXPECT_EQ(app.CountWindows(), 0);
  std::vector<std::string> asked;
  for (const std::string& entry : record->Received()) {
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
  // without asking the panel; Run() returns within 5 s; destroying the
  // panel after the application is harmless.
  // Why it matters: A window that never ran has no thread to answer or
  // to end: the application waited for ever for its answer and for its
  // end, so quitting, logging out or SIGTERM hung the process.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto app = std::make_unique<TestApp>(record);
  ASSERT_TRUE(app->UsePlatform(std::make_unique<platform::HeadlessPlatform>())
                  .has_value());
  app->SetPulseRate(Clock::Time::zero());
  auto panel = std::make_unique<StubbornWindow>("panel", record, 0);
  std::promise<void> ended;
  std::thread runner([&] {
    (void)app->Run();
    ended.set_value();
  });
  ASSERT_TRUE(record->WaitForEntry("ready:launching", 1));

  // When
  BMessage reply;
  const bool answered = AppMessenger()
                            .SendMessage(BMessage(kQuitRequested), &reply, 5s)
                            .has_value();
  const bool runEnded =
      ended.get_future().wait_for(5s) == std::future_status::ready;
  // without the fix: the panel's end lets the application go on, so that
  // the test does not hang
  if (!runEnded) {
    panel.reset();
  }
  runner.join();
  app.reset();
  panel.reset();

  // Then
  EXPECT_TRUE(answered)
      << "the application waited for the window that never ran";
  EXPECT_TRUE(reply.GetBool("result", false));
  EXPECT_TRUE(runEnded) << "Run() waited for the window that never ran";
  const std::vector<std::string> received = record->Received();
  EXPECT_EQ(std::ranges::count(received, std::string("panel asked")), 0);
}

TEST(ApplicationTest, TheEnvironmentChoosesTheCommandKey) {
  // What is tested: An application started with NGUI_COMMAND_KEY=ctrl,
  // then SetCommandKey(Alt) and SetCommandKey(Control).
  // Success criteria: CommandKey() is Control after the start, then Alt,
  // then Control again.
  // Why it matters: Users of Windows and Linux expect Ctrl+C to copy;
  // the variable lets them choose that without a change to the program,
  // SetCommandKey() lets a program offer it as a setting.
  //
  // Given
  const ScopedEnvironment variable("NGUI_COMMAND_KEY", "ctrl");
  BApplication app("application/x-vnd.ngui-command-key-test");

  // When
  const BCommandKey started = BApplication::CommandKey();
  BApplication::SetCommandKey(BCommandKey::Alt);
  const BCommandKey alt = BApplication::CommandKey();
  BApplication::SetCommandKey(BCommandKey::Control);
  const BCommandKey control = BApplication::CommandKey();
  BApplication::SetCommandKey(BCommandKey::Alt);

  // Then
  EXPECT_EQ(started, BCommandKey::Control);
  EXPECT_EQ(alt, BCommandKey::Alt);
  EXPECT_EQ(control, BCommandKey::Control);
}

// How many threads have destroyed their LateFarewell.
std::atomic<int> sFarewells = 0;

// A thread_local object whose destructor takes its time, as a thread's
// cleanup may: it counts in sFarewells only after a pause.
struct LateFarewell {
  ~LateFarewell() {
    std::this_thread::sleep_for(200ms);
    sFarewells++;
  }
};

// Gives the calling thread its LateFarewell.
void SayLateFarewell() {
  thread_local LateFarewell farewell;
  (void)farewell;
}

TEST(ApplicationTest, ItsEndWaitsForTheThreadsOfLoopers) {
  // What is tested: Two loopers whose threads have a thread_local object
  // with a slow destructor (200 ms); "quit" is quit before the
  // application ends, "left" is never quit by the program; then the
  // application ends.
  // Success criteria: When Run() returns, both destructors have run, and
  // "left" has been quit.
  // Why it matters: A looper thread is detached; one that ran on past
  // Run() and main() would destroy its thread_local objects (e.g. the
  // views' control look) while the process destroys its statics and
  // unloads look plugins. In Haiku the loopers end with the team.
  //
  // Given
  sFarewells = 0;
  auto record = std::make_shared<LooperRecord>();
  auto app = std::make_unique<TestApp>(record);
  app->SetPulseRate(Clock::Time::zero());
  auto quitLooper = std::make_unique<RecordingLooper>(record);
  quitLooper->action = [](BMessage&) { SayLateFarewell(); };
  auto leftLooper = std::make_unique<RecordingLooper>(record);
  leftLooper->action = [](BMessage&) { SayLateFarewell(); };
  const BMessenger quit = *BLooper::Run(std::move(quitLooper));
  const BMessenger left = *BLooper::Run(std::move(leftLooper));
  ASSERT_TRUE(quit.SendMessage(kMarker).has_value());
  ASSERT_TRUE(left.SendMessage(kMarker).has_value());
  ASSERT_TRUE(record->WaitForEntry("looper:" + std::to_string(kMarker), 2));
  std::thread runner([&] { (void)app->Run(); });
  ASSERT_TRUE(record->WaitForEntry("ready:launching", 1));

  // When
  ASSERT_TRUE(quit.SendMessage(kQuitRequested).has_value());
  const bool quitGone = quit.WaitForLooperQuit(5s).has_value();
  ASSERT_TRUE(AppMessenger().SendMessage(kStopApp).has_value());
  runner.join();
  const int farewells = sFarewells;
  const bool leftRuns = left.IsValid();
  app.reset();

  // Then
  EXPECT_TRUE(quitGone);
  EXPECT_EQ(farewells, 2);
  EXPECT_FALSE(leftRuns);
}

TEST(ApplicationTest, TheAppMetadataGoesToThePlatform) {
  // What is tested: BApplication::SetAppMetadata() with "Example", "1.2" and
  // "org.example.App" before UsePlatform() of a headless platform, with
  // "1.3" and "org.example.App-2_b" after it, and with IDs that are no
  // reverse DNS ("beezer", "org", ".org.example", "org..example",
  // "org.example.", "org.1example", "org.exa mple", "org.exämple", one of
  // 256 characters); then with an empty ID.
  // Success criteria: The platform has the first metadata right after
  // UsePlatform() and the second after the second call; each ID that is no
  // reverse DNS fails with InvalidArgument and leaves the second in place,
  // in the application (AppMetadata()) and the platform; an empty ID is
  // taken.
  // Why it matters: The desktop finds an application's desktop file, its
  // name and icon, by this ID (Wayland's app_id, X11's WM_CLASS); an ID
  // the desktop cannot take would leave the windows apart from their
  // launcher without a word.
  //
  // Given
  BApplication app("application/x-vnd.ngui-metadata");
  auto owned = std::make_unique<platform::HeadlessPlatform>();
  platform::HeadlessPlatform* headless = owned.get();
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
  const auto before = app.SetAppMetadata("Example", "1.2", "org.example.App");
  const auto used = app.UsePlatform(std::move(owned));
  const platform::extension::AppMetadata first = headless->app_metadata();
  const auto after =
      app.SetAppMetadata("Example", "1.3", "org.example.App-2_b");
  const platform::extension::AppMetadata second = headless->app_metadata();
  std::vector<std::optional<ErrorCode>> errors;
  for (const std::string& id : refused) {
    const auto result = app.SetAppMetadata("Example", "1.4", id);
    errors.push_back(result.has_value()
                         ? std::nullopt
                         : std::optional<ErrorCode>(result.error().code));
  }
  const platform::extension::AppMetadata kept = headless->app_metadata();
  const std::string keptInApp = app.AppMetadata().version;
  const auto empty = app.SetAppMetadata("Example", "", "");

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
    EXPECT_EQ(errors[i], std::optional<ErrorCode>(ErrorCode::InvalidArgument))
        << refused[i];
  }
  EXPECT_EQ(kept.version, "1.3");
  EXPECT_EQ(kept.id, "org.example.App-2_b");
  EXPECT_EQ(keptInApp, "1.3");
  EXPECT_TRUE(empty.has_value());
  EXPECT_EQ(headless->app_metadata().id, "");
}

}  // namespace
