/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/looper.hpp>
#include <libngui/message.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace ngui::test {

// What a RecordingLooper saw. Shared, because the looper is destroyed on
// its own thread and the test reads the record afterwards.
struct LooperRecord {
  std::mutex lock;
  std::condition_variable changed;
  std::vector<std::string> received;  // "<handler>:<what as number>"
  std::vector<std::thread::id> threads;
  std::thread::id destroyed_on;
  bool destroyed = false;

  void add(const std::string& entry) {
    {
      const std::scoped_lock guard(lock);
      received.push_back(entry);
      threads.push_back(std::this_thread::get_id());
    }
    changed.notify_all();
  }

  // Waits until \a count entries are there; false after 5 s.
  bool wait_for(std::size_t count) {
    std::unique_lock guard(lock);
    return changed.wait_for(guard, std::chrono::seconds(5),
                            [&] { return received.size() >= count; });
  }

  // Waits until \a entry has been received \a times times; false after 5 s.
  bool wait_for_entry(const std::string& entry, std::size_t times) {
    std::unique_lock guard(lock);
    return changed.wait_for(guard, std::chrono::seconds(5), [&] {
      return std::cmp_greater_equal(
          std::count(received.begin(), received.end(), entry), times);
    });
  }

  std::vector<std::string> all_received() {
    const std::scoped_lock guard(lock);
    return received;
  }
};

// A handler that records what it receives and then runs an optional
// action, e.g. to reply.
class RecordingHandler : public Handler {
 public:
  RecordingHandler(std::string_view name, std::shared_ptr<LooperRecord> record)
      : Handler(name), record_(std::move(record)) {}

  void message_received(Message* message) override {
    record_->add(name() + ":" + std::to_string(message->what));
    if (action) {
      action(*message);
    } else if (pass_on) {
      Handler::message_received(message);
    }
  }

  std::function<void(Message&)> action;
  bool pass_on = false;

 private:
  std::shared_ptr<LooperRecord> record_;
};

// A looper that records what reaches it and where it is destroyed.
class RecordingLooper : public Looper {
 public:
  explicit RecordingLooper(std::shared_ptr<LooperRecord> record)
      : Looper("recording"), record_(std::move(record)) {}

  ~RecordingLooper() override {
    const std::scoped_lock guard(record_->lock);
    record_->destroyed = true;
    record_->destroyed_on = std::this_thread::get_id();
  }

  RecordingLooper(const RecordingLooper&) = delete;
  RecordingLooper& operator=(const RecordingLooper&) = delete;
  RecordingLooper(RecordingLooper&&) = delete;
  RecordingLooper& operator=(RecordingLooper&&) = delete;

  void message_received(Message* message) override {
    record_->add("looper:" + std::to_string(message->what));
    if (action) {
      action(*message);
    }
  }

  bool quit_requested() override {
    return on_quit_requested ? on_quit_requested() : true;
  }

  std::function<void(Message&)> action;
  std::function<bool()> on_quit_requested;

 private:
  std::shared_ptr<LooperRecord> record_;
};

}  // namespace ngui::test
