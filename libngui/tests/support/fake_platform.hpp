/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <libngui/platform/extension/platform.hpp>

namespace ngui::test {

// A window of FakePlatform: it records what is done to it and what is
// presented, and lets the test send it events.
class FakeWindow : public platform::extension::PlatformWindow {
 public:
  FakeWindow(const platform::extension::WindowSpec& spec, float scale)
      : fFrame(spec.frame),
        scale_(scale),
        fTarget(spec.target),
        parent_(spec.parent),
        fPopup(spec.popup),
        fToolTip(spec.tooltip) {}

  // The window a popup belongs to (WindowSpec::parent).
  platform::extension::PlatformWindow* parent() const { return parent_; }

  // Whether it was made as a popup.
  bool is_popup() const { return fPopup; }

  // Whether it was made as a tooltip popup.
  bool IsToolTip() const { return fToolTip; }

  void set_title(std::string_view) override {}

  void show() override {
    std::scoped_lock lock(fLock);
    shown_ = true;
  }

  void hide() override {
    std::scoped_lock lock(fLock);
    shown_ = false;
  }

  void move_to(gfx::Point where) override {
    std::scoped_lock lock(fLock);
    fFrame = {where.x, where.y, where.x + fFrame.width(),
              where.y + fFrame.height()};
  }

  void resize_to(gfx::Size size) override {
    std::scoped_lock lock(fLock);
    fFrame = {fFrame.x0, fFrame.y0, fFrame.x0 + size.w, fFrame.y0 + size.h};
  }

  void set_size_limits(gfx::Size min, gfx::Size max) override {
    std::scoped_lock lock(fLock);
    fMinSize = min;
    fMaxSize = max;
  }

  // The limits set_size_limits() got last.
  std::pair<gfx::Size, gfx::Size> size_limits() const {
    std::scoped_lock lock(fLock);
    return {fMinSize, fMaxSize};
  }

  gfx::Rect frame() const override {
    std::scoped_lock lock(fLock);
    return fFrame;
  }

  float scale() const override { return scale_; }

  gfx::extension::NativeWindow native() const override {
    std::scoped_lock lock(fLock);
    gfx::extension::NativeWindow native;
    native.size = {fFrame.width(), fFrame.height()};
    native.scale = scale_;
    return native;
  }

  void set_target(Messenger target) override {
    std::scoped_lock lock(fLock);
    fTarget = std::move(target);
  }

  std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) override {
    {
      std::scoped_lock lock(fLock);
      fPresented.emplace_back(dirty.begin(), dirty.end());
      fPresentedSize = {static_cast<float>(pixels.width),
                        static_cast<float>(pixels.height)};
    }
    changed_.notify_all();
    return {};
  }

  // Sends \a message to the window's target, as the window system would.
  void send(const Message& message) {
    Messenger target;
    {
      std::scoped_lock lock(fLock);
      target = fTarget;
    }
    (void)target.send_message(message);
  }

  // Waits until \a count frames have been presented; false after 5 s.
  bool WaitForPresents(std::size_t count) {
    std::unique_lock lock(fLock);
    return changed_.wait_for(lock, std::chrono::seconds(5),
                             [&] { return fPresented.size() >= count; });
  }

  std::vector<std::vector<gfx::IntRect>> Presented() const {
    std::scoped_lock lock(fLock);
    return fPresented;
  }

  gfx::Size PresentedSize() const {
    std::scoped_lock lock(fLock);
    return fPresentedSize;
  }

  bool is_shown() const {
    std::scoped_lock lock(fLock);
    return shown_;
  }

 private:
  mutable std::mutex fLock;
  std::condition_variable changed_;
  gfx::Rect fFrame;
  gfx::Size fMinSize = {0, 0};
  gfx::Size fMaxSize = {0, 0};
  float scale_;
  Messenger fTarget;
  platform::extension::PlatformWindow* parent_ = nullptr;
  bool fPopup = false;
  bool fToolTip = false;
  bool shown_ = false;
  std::vector<std::vector<gfx::IntRect>> fPresented;
  gfx::Size fPresentedSize{0, 0};
};

// A platform without a window system, for tests of the loop integration:
// "events" are functions injected from any thread and run by
// process_events() on the main thread. Its windows are FakeWindows.
class FakePlatform : public platform::extension::Platform {
 public:
  std::string_view name() const override { return "fake"; }

  std::expected<std::unique_ptr<platform::extension::PlatformWindow>, Error>
  create_platform_window(const platform::extension::WindowSpec& spec) override {
    auto window = std::make_unique<FakeWindow>(spec, windowScale);
    std::scoped_lock lock(fLock);
    fWindows.push_back(window.get());
    return window;
  }

  // The windows made so far, in order; they belong to whoever made them.
  std::vector<FakeWindow*> windows() {
    std::scoped_lock lock(fLock);
    return fWindows;
  }

  float windowScale = 1;
  // The screens it reports; set before the application runs.
  std::vector<platform::extension::DisplayInfo> screens = {
      {{0, 0, 800, 600}, 1, true}};

  std::vector<platform::extension::DisplayInfo> displays() const override {
    return screens;
  }

  void set_cursor(const platform::extension::CursorSpec& cursor) override {
    std::scoped_lock lock(fLock);
    fCursors.push_back(cursor);
  }

  void set_cursor_visible(bool visible) override {
    std::scoped_lock lock(fLock);
    fCursorVisible.push_back(visible);
  }

  std::expected<void, Error> show_file_dialog(
      const platform::extension::FileDialogSpec& spec,
      std::function<void(platform::extension::FileDialogResult)> done)
      override {
    std::scoped_lock lock(fLock);
    fDialogs.push_back(spec);
    fDialogAnswers.push_back(std::move(done));
    return {};
  }

  // The file dialogs shown so far, in order.
  std::vector<platform::extension::FileDialogSpec> Dialogs() {
    std::scoped_lock lock(fLock);
    return fDialogs;
  }

  // Answers file dialog \a index with \a result, as the system would
  // (from the calling thread); false if there is none or it was answered.
  bool AnswerDialog(std::size_t index,
                    platform::extension::FileDialogResult result) {
    std::function<void(platform::extension::FileDialogResult)> done;
    {
      std::scoped_lock lock(fLock);
      if (index >= fDialogAnswers.size() || !fDialogAnswers[index]) {
        return false;
      }
      done = std::move(fDialogAnswers[index]);
      fDialogAnswers[index] = nullptr;
    }
    done(std::move(result));
    return true;
  }

  // The cursors shown so far, in order.
  std::vector<platform::extension::CursorSpec> Cursors() {
    std::scoped_lock lock(fLock);
    return fCursors;
  }

  // The visibility changes so far, in order.
  std::vector<bool> CursorVisibility() {
    std::scoped_lock lock(fLock);
    return fCursorVisible;
  }

  void process_events() override {
    std::deque<std::function<void()>> events;
    {
      std::scoped_lock lock(fLock);
      events.swap(fEvents);
      fProcessThreads.push_back(std::this_thread::get_id());
    }
    for (std::function<void()>& event : events) {
      event();
    }
  }

  void wait_for_events() override {
    std::unique_lock lock(fLock);
    fWaits++;
    fBlocked = true;
    changed_.wait(lock, [this] { return fWoken || !fEvents.empty(); });
    fBlocked = false;
    fWoken = false;
  }

  void wake() override {
    {
      std::scoped_lock lock(fLock);
      fWoken = true;
      fWakes++;
    }
    changed_.notify_all();
  }

  // Queues \a event for the main thread, as a window system would.
  void Inject(std::function<void()> event) {
    {
      std::scoped_lock lock(fLock);
      fEvents.push_back(std::move(event));
    }
    changed_.notify_all();
  }

  // Whether the main thread is blocked in wait_for_events() right now.
  bool IsBlocked() {
    std::scoped_lock lock(fLock);
    return fBlocked;
  }

  int Waits() {
    std::scoped_lock lock(fLock);
    return fWaits;
  }

  std::vector<std::thread::id> ProcessThreads() {
    std::scoped_lock lock(fLock);
    return fProcessThreads;
  }

 private:
  std::mutex fLock;
  std::condition_variable changed_;
  std::deque<std::function<void()>> fEvents;
  std::vector<std::thread::id> fProcessThreads;
  std::vector<FakeWindow*> fWindows;
  std::vector<platform::extension::CursorSpec> fCursors;
  std::vector<bool> fCursorVisible;
  std::vector<platform::extension::FileDialogSpec> fDialogs;
  std::vector<std::function<void(platform::extension::FileDialogResult)>>
      fDialogAnswers;
  bool fWoken = false;
  bool fBlocked = false;
  int fWaits = 0;
  int fWakes = 0;
};

}  // namespace ngui::test
