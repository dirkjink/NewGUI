/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/platform/extension/platform.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace ngui::test {

class FakeWindow;

// The windows of a FakePlatform that still exist: a window takes itself out
// when it is destroyed, so a test can tell a closed popup's window from a
// live one. Shared with the windows, which may outlive the platform.
struct LiveFakeWindows {
  std::mutex lock;
  std::vector<FakeWindow*> windows;
};

// A window of FakePlatform: it records what is done to it and what is
// presented, and lets the test send it events.
class FakeWindow : public platform::extension::PlatformWindow {
 public:
  FakeWindow(const platform::extension::WindowSpec& spec, float scale)
      : frame_(spec.frame),
        scale_(scale),
        target_(spec.target),
        parent_(spec.parent),
        popup_(spec.popup),
        tool_tip_(spec.tooltip) {}

  FakeWindow(const FakeWindow&) = delete;
  FakeWindow& operator=(const FakeWindow&) = delete;
  FakeWindow(FakeWindow&&) = delete;
  FakeWindow& operator=(FakeWindow&&) = delete;

  ~FakeWindow() override {
    if (live_) {
      const std::scoped_lock lock(live_->lock);
      std::erase(live_->windows, this);
    }
  }

  // Makes the window known to \a live until it is destroyed.
  void track_in(std::shared_ptr<LiveFakeWindows> live) {
    live_ = std::move(live);
    const std::scoped_lock lock(live_->lock);
    live_->windows.push_back(this);
  }

  // The window a popup belongs to (WindowSpec::parent).
  platform::extension::PlatformWindow* parent() const { return parent_; }

  // Whether it was made as a popup.
  bool is_popup() const { return popup_; }

  // Whether it was made as a tooltip popup.
  bool is_tool_tip() const { return tool_tip_; }

  void set_title(std::string_view /*title*/) override {}

  void show() override {
    const std::scoped_lock lock(lock_);
    shown_ = true;
  }

  void hide() override {
    const std::scoped_lock lock(lock_);
    shown_ = false;
  }

  void move_to(gfx::Point where) override {
    const std::scoped_lock lock(lock_);
    frame_ = {where.x, where.y, where.x + frame_.width(),
              where.y + frame_.height()};
  }

  void resize_to(gfx::Size size) override {
    const std::scoped_lock lock(lock_);
    frame_ = {frame_.x0, frame_.y0, frame_.x0 + size.w, frame_.y0 + size.h};
  }

  void set_size_limits(gfx::Size min, gfx::Size max) override {
    const std::scoped_lock lock(lock_);
    min_size_ = min;
    max_size_ = max;
  }

  // The limits set_size_limits() got last.
  std::pair<gfx::Size, gfx::Size> size_limits() const {
    const std::scoped_lock lock(lock_);
    return {min_size_, max_size_};
  }

  gfx::Rect frame() const override {
    const std::scoped_lock lock(lock_);
    return frame_;
  }

  float scale() const override { return scale_; }

  gfx::extension::NativeWindow native() const override {
    const std::scoped_lock lock(lock_);
    gfx::extension::NativeWindow native;
    native.size = {frame_.width(), frame_.height()};
    native.scale = scale_;
    return native;
  }

  void set_target(Messenger target) override {
    const std::scoped_lock lock(lock_);
    target_ = std::move(target);
  }

  std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) override {
    {
      const std::scoped_lock lock(lock_);
      presented_.emplace_back(dirty.begin(), dirty.end());
      presented_size_ = {static_cast<float>(pixels.width),
                         static_cast<float>(pixels.height)};
    }
    changed_.notify_all();
    return {};
  }

  // Sends \a message to the window's target, as the window system would.
  void send(const Message& message) {
    Messenger target;
    {
      const std::scoped_lock lock(lock_);
      target = target_;
    }
    (void)target.send_message(message);
  }

  // Waits until \a count frames have been presented; false after 5 s.
  bool wait_for_presents(std::size_t count) {
    std::unique_lock lock(lock_);
    return changed_.wait_for(lock, std::chrono::seconds(5),
                             [&] { return presented_.size() >= count; });
  }

  std::vector<std::vector<gfx::IntRect>> presented() const {
    const std::scoped_lock lock(lock_);
    return presented_;
  }

  gfx::Size presented_size() const {
    const std::scoped_lock lock(lock_);
    return presented_size_;
  }

  bool is_shown() const {
    const std::scoped_lock lock(lock_);
    return shown_;
  }

 private:
  mutable std::mutex lock_;
  std::condition_variable changed_;
  gfx::Rect frame_;
  gfx::Size min_size_ = {0, 0};
  gfx::Size max_size_ = {0, 0};
  float scale_;
  Messenger target_;
  platform::extension::PlatformWindow* parent_ = nullptr;
  bool popup_ = false;
  bool tool_tip_ = false;
  bool shown_ = false;
  std::shared_ptr<LiveFakeWindows> live_;
  std::vector<std::vector<gfx::IntRect>> presented_;
  gfx::Size presented_size_{0, 0};
};

// A platform without a window system, for tests of the loop integration:
// "events" are functions injected from any thread and run by
// process_events() on the main thread. Its windows are FakeWindows.
class FakePlatform : public platform::extension::Platform {
 public:
  [[nodiscard]] std::string_view name() const override { return "fake"; }

  std::expected<std::unique_ptr<platform::extension::PlatformWindow>, Error>
  create_platform_window(const platform::extension::WindowSpec& spec) override {
    auto window = std::make_unique<FakeWindow>(spec, window_scale);
    window->track_in(live_);
    const std::scoped_lock lock(lock_);
    windows_.push_back(window.get());
    return window;
  }

  // The windows made so far, in order; they belong to whoever made them,
  // and the ones already destroyed are dangling (see live_windows()).
  std::vector<FakeWindow*> windows() {
    const std::scoped_lock lock(lock_);
    return windows_;
  }

  // The windows made so far that still exist, in order.
  std::vector<FakeWindow*> live_windows() {
    const std::scoped_lock lock(live_->lock);
    return live_->windows;
  }

  float window_scale = 1;
  // The screens it reports; set before the application runs.
  std::vector<platform::extension::DisplayInfo> screens = {
      {.frame = {0, 0, 800, 600}, .scale = 1, .primary = true}};

  [[nodiscard]] std::vector<platform::extension::DisplayInfo> displays()
      const override {
    return screens;
  }

  void set_cursor(const platform::extension::CursorSpec& cursor) override {
    const std::scoped_lock lock(lock_);
    cursors_.push_back(cursor);
  }

  void set_cursor_visible(bool visible) override {
    const std::scoped_lock lock(lock_);
    cursor_visible_.push_back(visible);
  }

  std::expected<void, Error> show_file_dialog(
      const platform::extension::FileDialogSpec& spec,
      std::function<void(platform::extension::FileDialogResult)> done)
      override {
    const std::scoped_lock lock(lock_);
    dialogs_.push_back(spec);
    dialog_answers_.push_back(std::move(done));
    return {};
  }

  // The file dialogs shown so far, in order.
  std::vector<platform::extension::FileDialogSpec> dialogs() {
    const std::scoped_lock lock(lock_);
    return dialogs_;
  }

  // Answers file dialog \a index with \a result, as the system would
  // (from the calling thread); false if there is none or it was answered.
  bool answer_dialog(std::size_t index,
                     platform::extension::FileDialogResult result) {
    std::function<void(platform::extension::FileDialogResult)> done;
    {
      const std::scoped_lock lock(lock_);
      if (index >= dialog_answers_.size() || !dialog_answers_[index]) {
        return false;
      }
      done = std::move(dialog_answers_[index]);
      dialog_answers_[index] = nullptr;
    }
    done(std::move(result));
    return true;
  }

  // The cursors shown so far, in order.
  std::vector<platform::extension::CursorSpec> cursors() {
    const std::scoped_lock lock(lock_);
    return cursors_;
  }

  // The visibility changes so far, in order.
  std::vector<bool> cursor_visibility() {
    const std::scoped_lock lock(lock_);
    return cursor_visible_;
  }

  void process_events() override {
    std::deque<std::function<void()>> events;
    {
      const std::scoped_lock lock(lock_);
      events.swap(events_);
      process_threads_.push_back(std::this_thread::get_id());
    }
    for (std::function<void()> const& event : events) {
      event();
    }
  }

  void wait_for_events() override {
    std::unique_lock lock(lock_);
    waits_++;
    blocked_ = true;
    changed_.wait(lock, [this] { return woken_ || !events_.empty(); });
    blocked_ = false;
    woken_ = false;
  }

  void wake() override {
    {
      const std::scoped_lock lock(lock_);
      woken_ = true;
      wakes_++;
    }
    changed_.notify_all();
  }

  // Queues \a event for the main thread, as a window system would.
  void inject(std::function<void()> event) {
    {
      const std::scoped_lock lock(lock_);
      events_.push_back(std::move(event));
    }
    changed_.notify_all();
  }

  // Whether the main thread is blocked in wait_for_events() right now.
  bool is_blocked() {
    const std::scoped_lock lock(lock_);
    return blocked_;
  }

  int waits() {
    const std::scoped_lock lock(lock_);
    return waits_;
  }

  std::vector<std::thread::id> process_threads() {
    const std::scoped_lock lock(lock_);
    return process_threads_;
  }

 private:
  std::mutex lock_;
  std::condition_variable changed_;
  std::deque<std::function<void()>> events_;
  std::vector<std::thread::id> process_threads_;
  std::vector<FakeWindow*> windows_;
  std::shared_ptr<LiveFakeWindows> live_ = std::make_shared<LiveFakeWindows>();
  std::vector<platform::extension::CursorSpec> cursors_;
  std::vector<bool> cursor_visible_;
  std::vector<platform::extension::FileDialogSpec> dialogs_;
  std::vector<std::function<void(platform::extension::FileDialogResult)>>
      dialog_answers_;
  bool woken_ = false;
  bool blocked_ = false;
  int waits_ = 0;
  int wakes_ = 0;
};

}  // namespace ngui::test
