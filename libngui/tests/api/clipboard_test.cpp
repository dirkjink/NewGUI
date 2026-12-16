/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/clipboard.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <thread>

#include <gtest/gtest.h>

#include "support/bytes.hpp"

namespace {

using namespace ngui;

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
  // fetched); commit(true) fails after the other's commit; data() is
  // nullptr and clear() fails while unlocked; another name stays empty.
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
  EXPECT_FALSE(first.commit(true).has_value());
  ASSERT_TRUE(first.revert().has_value());
  EXPECT_EQ(text_event(*first.data()), "two");
  first.unlock();

  EXPECT_EQ(first.data(), nullptr);
  EXPECT_FALSE(first.clear().has_value());
  ASSERT_TRUE(other.lock());
  EXPECT_FALSE(other.data()->has_data("text/plain", TypeCode::mime));
  other.unlock();
  EXPECT_EQ(Clipboard::system().name(), "system");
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

}  // namespace
