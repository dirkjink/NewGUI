/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/bytes.hpp"
#include "support/fake_platform.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

std::span<const std::byte> bytes(std::string_view text) {
  return std::as_bytes(std::span(text.data(), text.size()));
}

std::string text_event(const Message& message) {
  auto data = message.find_data("text/plain", TypeCode::mime);
  return data.has_value()
             ? std::string(ngui::test::byte_pointer<char>(data->data()),
                           data->size())
             : "";
}

TEST(ClipboardTest, ClipboardsOfANameShareTheirContent) {
  // What is tested: Two clipboards named "test": the first locked,
  // cleared, given "text/plain" "one" and committed; the second locked and
  // read; then the second commits "two" and the first, still holding the
  // old content, commits with fail_if_changed; data() and clear() while
  // unlocked; a clipboard of another name.
  // Success criteria: The second sees "one" after the first's commit;
  // the counts grow with each commit (local_count() is that of the content
  // fetched); commit(true) fails after the other's commit with conflict
  // (ADR-138), commit(true) unlocked with invalid_argument; data() is nullptr
  // and clear() fails while unlocked; another name stays empty.
  // Why it matters: TextView copies and pastes through clipboards; Haiku
  // code locks, fills and commits them this way.
  //
  // Given
  Clipboard first("test");
  Clipboard second("test");
  Clipboard other("other");

  // When / Then
  ASSERT_TRUE(first.lock());
  ASSERT_TRUE(first.clear().has_value());
  ASSERT_TRUE(first.data()
                  ->add_data("text/plain", TypeCode::mime, bytes("one"))
                  .has_value());
  ASSERT_TRUE(first.commit().has_value());
  const std::uint32_t count_after_first = first.system_count();
  first.unlock();

  ASSERT_TRUE(second.lock());
  EXPECT_EQ(text_event(*second.data()), "one");
  EXPECT_EQ(second.local_count(), count_after_first);
  ASSERT_TRUE(first.lock());
  ASSERT_TRUE(second.clear().has_value());
  ASSERT_TRUE(second.data()
                  ->add_data("text/plain", TypeCode::mime, bytes("two"))
                  .has_value());
  ASSERT_TRUE(second.commit().has_value());
  second.unlock();
  EXPECT_EQ(second.system_count(), count_after_first + 1);
  EXPECT_EQ(first.commit(true).error().code, ErrorCode::conflict);
  ASSERT_TRUE(first.revert().has_value());
  EXPECT_EQ(text_event(*first.data()), "two");
  first.unlock();

  EXPECT_EQ(first.data(), nullptr);
  EXPECT_FALSE(first.clear().has_value());
  EXPECT_EQ(first.commit(true).error().code, ErrorCode::invalid_argument);
  ASSERT_TRUE(other.lock());
  EXPECT_FALSE(other.data()->has_data("text/plain", TypeCode::mime));
  other.unlock();
  EXPECT_EQ(Clipboard::system().name(), "system");
}

TEST(ClipboardTest, OfTwoConditionalCommitsAtOnceOneSucceeds) {
  // What is tested: Two clipboards named "contest", each on a thread of
  // its own, over 2000 rounds: both lock (and so fetch the same content),
  // then both commit(true) at the same moment, then both unlock.
  // Success criteria: In every round exactly one commit succeeds and the
  // other fails with conflict; system_count() grows by one per round.
  // Why it matters: Finding 5 of the defect analysis 2026-12-19T12-40-14: the
  // count was compared in one critical section and the content published in
  // another, so both commits could pass the check and the second overwrote the
  // first without a conflict (a lost update).
  //
  // Given
  constexpr int rounds = 2000;
  Clipboard first("contest");
  Clipboard second("contest");
  const std::uint32_t before = first.system_count();
  std::atomic<int> fetched = 0;
  std::atomic<int> committed = 0;
  std::atomic<int> successes = 0;
  std::atomic<int> conflicts = 0;
  // Waits until both threads have arrived at the point \a arrived counts
  // in \a round.
  const auto meet = [](std::atomic<int>& arrived, int round) {
    arrived++;
    while (arrived < 2 * (round + 1)) {
      std::this_thread::yield();
    }
  };
  const auto contend = [&](Clipboard& clipboard, std::string_view text) {
    for (int round = 0; round < rounds; round++) {
      (void)clipboard.lock();
      (void)clipboard.clear();
      (void)clipboard.data()->add_data("text/plain", TypeCode::mime,
                                       bytes(text));
      meet(fetched, round);
      const auto result = clipboard.commit(true);
      if (result.has_value()) {
        successes++;
      } else if (result.error().code == ErrorCode::conflict) {
        conflicts++;
      }
      clipboard.unlock();
      // the next round fetches what this one left
      meet(committed, round);
    }
  };

  // When
  std::thread other([&] { contend(second, "second"); });
  contend(first, "first");
  other.join();

  // Then
  EXPECT_EQ(successes, rounds);
  EXPECT_EQ(conflicts, rounds);
  EXPECT_EQ(first.system_count(), before + rounds);
}

TEST(ClipboardTest, LocalCountMayBeReadWhileAnotherThreadCommits) {
  // What is tested: One clipboard object named "race": a second thread
  // locks it, fills and commits it 200 times while this thread reads
  // local_count() all along.
  // Success criteria: The counts read never go down and never exceed the
  // last commit's; afterwards local_count() is system_count(). The reads do
  // not race with the writes (only a race detector shows that:
  // ThreadSanitizer or valgrind --tool=helgrind --fair-sched=yes).
  // Why it matters: Clipboard::system() is one object for the whole
  // process, used by the threads of all windows.
  //
  // Given
  Clipboard clipboard("race");
  const std::uint32_t before = clipboard.system_count();
  std::atomic<bool> reading = false;
  std::atomic<bool> done = false;
  std::thread committer([&clipboard, &reading, &done] {
    // the commits overlap the reads
    while (!reading) {
      std::this_thread::yield();
    }
    for (int i = 0; i < 200; i++) {
      if (!clipboard.lock()) {
        break;
      }
      (void)clipboard.clear();
      (void)clipboard.data()->add_data("text/plain", TypeCode::mime,
                                       bytes("x"));
      (void)clipboard.commit();
      clipboard.unlock();
    }
    done = true;
  });

  // When
  std::uint32_t last = before;
  bool monotonic = true;
  while (!done) {
    const std::uint32_t count = clipboard.local_count();
    monotonic = monotonic && count >= last && count <= before + 200;
    last = count;
    reading = true;
  }
  committer.join();

  // Then
  EXPECT_TRUE(monotonic);
  EXPECT_EQ(clipboard.local_count(), clipboard.system_count());
  EXPECT_EQ(clipboard.system_count(), before + 200);
}

TEST(ClipboardTest, CommitAndRevertNeedTheLock) {
  // What is tested: commit(), commit(true) and revert() of a clipboard
  // that is not locked, and is_locked() before, while and after it is
  // locked.
  // Success criteria: All three fail with invalid_argument and change
  // nothing (the count stays); is_locked() is true only while locked.
  // Why it matters: Haiku's BClipboard refuses these without Lock(); a
  // commit without the lock would publish content another thread is still
  // writing.
  //
  // Given
  Clipboard clipboard("unlocked");
  const std::uint32_t count = clipboard.system_count();
  const bool before = clipboard.is_locked();

  // When
  const auto committed = clipboard.commit();
  const auto committed_if_unchanged = clipboard.commit(true);
  const auto reverted = clipboard.revert();
  ASSERT_TRUE(clipboard.lock());
  const bool while_locked = clipboard.is_locked();
  clipboard.unlock();

  // Then
  EXPECT_EQ(committed.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(committed_if_unchanged.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(reverted.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(clipboard.system_count(), count);
  EXPECT_FALSE(before);
  EXPECT_TRUE(while_locked);
  EXPECT_FALSE(clipboard.is_locked());
}

// A platform whose window system refuses the clipboard.
class RefusingPlatform : public test::FakePlatform {
 public:
  std::expected<void, Error> set_clipboard(
      const platform::extension::ClipboardData& /*data*/) override {
    return failure(ErrorCode::io_error, "the window system refused");
  }
  [[nodiscard]] std::expected<platform::extension::ClipboardData, Error>
  clipboard() const override {
    return platform::extension::ClipboardData{};
  }
};

TEST(ClipboardTest, ARefusedCommitChangesNothingInTheProcess) {
  // What is tested: On a platform whose window system refuses the
  //   clipboard, a commit() of the system clipboard; then, on a clipboard
  //   of another name, a nested lock() while the outer holder has filled
  //   data() but not committed it.
  // Success criteria: The refused commit returns the platform's io_error,
  //   the count stays and another clipboard "system" does not see the
  //   content. The nested lock() keeps the outer holder's uncommitted
  //   content.
  // Why it matters: The commit changed the process's clipboard first and
  //   reported the platform's failure afterwards, and a nested lock()
  //   fetched the content again and dropped the outer holder's (API
  //   consistency analysis 2026-12-16T15-02-14, finding 9).
  //
  // Given
  Application app("application/x-vnd.ngui-clipboard-test");
  app.set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(app.use_platform(std::make_unique<RefusingPlatform>()));
  std::thread runner([&app] { (void)app.run(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  Clipboard& system = Clipboard::system();
  const std::uint32_t count = system.system_count();
  Clipboard nested("nested");

  // When
  ASSERT_TRUE(system.lock());
  ASSERT_TRUE(system.clear());
  ASSERT_TRUE(
      system.data()->add_data("text/plain", TypeCode::mime, bytes("refused")));
  const auto committed = system.commit();
  system.unlock();
  Clipboard reader("system");
  ASSERT_TRUE(reader.lock());
  const bool seen = reader.data()->has_data("text/plain", TypeCode::mime);
  reader.unlock();
  ASSERT_TRUE(nested.lock());
  ASSERT_TRUE(nested.clear());
  ASSERT_TRUE(
      nested.data()->add_data("text/plain", TypeCode::mime, bytes("pending")));
  ASSERT_TRUE(nested.lock());
  const bool kept = nested.data()->has_data("text/plain", TypeCode::mime);
  nested.unlock();
  nested.unlock();

  (void)app_messenger().send_message(msg_quit_requested);
  runner.join();

  // Then
  ASSERT_FALSE(committed.has_value());
  EXPECT_EQ(committed.error().code, ErrorCode::io_error);
  EXPECT_EQ(system.system_count(), count);
  EXPECT_FALSE(seen);
  EXPECT_TRUE(kept);
}

// A platform that keeps the clipboard it is given. Once, when after_fetch
// is set, clipboard() runs it between copying the content and returning the
// copy: the moment in which another clipboard of the process commits.
class PausingPlatform : public test::FakePlatform {
 public:
  std::expected<void, Error> set_clipboard(
      const platform::extension::ClipboardData& data) override {
    const std::scoped_lock guard(lock_);
    content_ = data;
    return {};
  }
  [[nodiscard]] std::expected<platform::extension::ClipboardData, Error>
  clipboard() const override {
    platform::extension::ClipboardData copy;
    std::function<void()> pause;
    {
      const std::scoped_lock guard(lock_);
      copy = content_;
      pause = std::exchange(after_fetch, nullptr);
    }
    if (pause != nullptr) {
      pause();
    }
    return copy;
  }

  mutable std::function<void()> after_fetch;

 private:
  mutable std::mutex lock_;
  platform::extension::ClipboardData content_;
};

// The text/plain content of the locked \a clipboard.
std::string text_of(const Clipboard& clipboard) {
  const auto found = clipboard.data()->find_data("text/plain", TypeCode::mime);
  if (!found.has_value()) {
    return "";
  }
  std::string text;
  for (const std::byte unit : *found) {
    text.push_back(static_cast<char>(unit));
  }
  return text;
}

TEST(ClipboardTest, AFetchThatACommitPassedIsMadeAgain) {
  // What is tested: Two clipboards "system" on a platform that keeps the
  // content: the second has fetched "old" and holds "new"; the first locks,
  // and while its fetch has the platform's "old" in hand, the second
  // commits "new" conditionally. Then a third clipboard "system" locks.
  // Success criteria: The second's commit succeeds. The first holds "new"
  // with the count of that commit, and so does the third: the content each
  // has is the one its count belongs to.
  // Why it matters: local_count() is the count of the content fetched, and
  // commit(true) fails when another commit came since. The fetch read the
  // platform first and the count afterwards, so a commit in between left
  // it with the old content under the new count, put back into the process
  // for every clipboard of the name: a conditional commit made from that
  // replaced the new content without a conflict (a lost update).
  //
  // Given
  Application app("application/x-vnd.ngui-clipboard-test");
  app.set_pulse_rate(Clock::Time::zero());
  auto owned = std::make_unique<PausingPlatform>();
  PausingPlatform* const platform = owned.get();
  ASSERT_TRUE(app.use_platform(std::move(owned)));
  std::thread runner([&app] { (void)app.run(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  Clipboard first("system");
  Clipboard second("system");
  ASSERT_TRUE(second.lock());
  ASSERT_TRUE(second.clear());
  ASSERT_TRUE(
      second.data()->add_data("text/plain", TypeCode::mime, bytes("old")));
  ASSERT_TRUE(second.commit());
  second.unlock();
  ASSERT_TRUE(second.lock());
  ASSERT_TRUE(second.clear());
  ASSERT_TRUE(
      second.data()->add_data("text/plain", TypeCode::mime, bytes("new")));
  bool committed = false;
  platform->after_fetch = [&second, &committed] {
    committed = second.commit(true).has_value();
    second.unlock();
  };

  // When
  ASSERT_TRUE(first.lock());
  const std::string fetched = text_of(first);
  const std::uint32_t fetched_count = first.local_count();
  first.unlock();
  Clipboard third("system");
  ASSERT_TRUE(third.lock());
  const std::string in_the_process = text_of(third);
  third.unlock();
  const std::uint32_t count = first.system_count();

  (void)app_messenger().send_message(msg_quit_requested);
  runner.join();

  // Then
  EXPECT_TRUE(committed);
  EXPECT_EQ(fetched, "new");
  EXPECT_EQ(fetched_count, count);
  EXPECT_EQ(in_the_process, "new");
}

}  // namespace
