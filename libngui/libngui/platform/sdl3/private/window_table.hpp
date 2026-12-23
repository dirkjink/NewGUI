/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The windows of SdlPlatform by SDL's id.

#include <libngui/platform/sdl3/private/sdl_window_state.hpp>

#include <SDL3/SDL.h>

#include <map>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace ngui::platform::details {

// From any thread.
class WindowTable {
 public:
  void add(const std::shared_ptr<WindowState>& state) {
    const std::scoped_lock guard(lock_);
    windows_[state->fixed.id] = state;
  }

  void remove(SDL_WindowID id) {
    const std::scoped_lock guard(lock_);
    windows_.erase(id);
  }

  // The window with SDL's \a id; null when it is gone.
  std::shared_ptr<WindowState> find(SDL_WindowID id) {
    const std::scoped_lock guard(lock_);
    const auto found = windows_.find(id);
    return found != windows_.end() ? found->second.lock() : nullptr;
  }

  // The windows there are now. The caller locks each without this table's
  // lock.
  std::vector<std::shared_ptr<WindowState>> all() {
    std::vector<std::shared_ptr<WindowState>> states;
    const std::scoped_lock guard(lock_);
    for (const auto& [id, weak] : windows_) {
      if (std::shared_ptr<WindowState> state = weak.lock()) {
        states.push_back(std::move(state));
      }
    }
    return states;
  }

 private:
  // Invariant: a leaf, as the order of the locks at WindowState says.
  std::mutex lock_;
  std::map<SDL_WindowID, std::weak_ptr<WindowState>> windows_;
};

}  // namespace ngui::platform::details
