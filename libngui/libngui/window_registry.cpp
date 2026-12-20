/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the windows of the process: the registry the
// other threads see, stacking, minimizing, subsets and the modal state, and the
// access functions of details. The other parts are in window.cpp and the other
// window_*.cpp files.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/drag_data.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_internal.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// Whether what \a receiver hears of the keyboard is kept out of recordings:
// it, or a view it is in, is View::is_input_private(), or a text view that
// hides typing.
bool keeps_typing_private(const View* receiver) {
  for (const View* view = receiver; view != nullptr; view = view->parent()) {
    if (view->is_input_private()) {
      return true;
    }
    if (const auto* text = dynamic_cast<const widgets::TextView*>(view);
        text != nullptr && text->is_typing_hidden()) {
      return true;
    }
  }
  return false;
}

}  // namespace

bool Window::is_front() const {
  const Messenger self(this);
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  const details::WindowRecord* own = registry.find(self);
  if (own == nullptr || !own->shown) {
    return false;
  }
  return std::ranges::none_of(
      registry.windows, [own](const details::WindowRecord& record) {
        return record.shown && record.front > own->front;
      });
}

std::expected<void, Error> Window::send_behind(const Messenger& window) {
  const Messenger self(this);
  details::WindowRegistry& registry = details::window_registry();
  std::unique_lock lock(registry.lock);
  details::WindowRecord* const own = registry.find(self);
  if (own == nullptr) {
    return failure(ErrorCode::invalid_argument, "the window is not registered");
  }
  details::WindowRecord* const behind =
      window.is_valid() ? registry.find(window) : nullptr;
  // NewGUI: a messenger that is no window is not_found, as for snapshot()
  // and record() (ADR-138); itself is a wrong argument
  if (window.is_valid() && behind == nullptr) {
    return failure(ErrorCode::not_found, "no window of the application");
  }
  if (behind == own) {
    return failure(ErrorCode::invalid_argument, "the window itself");
  }
  // Invariant: called with the registry's lock held. The other window's
  // destructor takes its record out under this lock before it destroys its
  // platform window, so `behind->platform_window` lives during the call. The
  // platform must not wait for another thread in it: it copies its state
  // and works on the main thread afterwards (ADR-073); the main thread takes
  // this lock when it makes a window.
  if (platform_window_ != nullptr) {
    const std::expected<void, Error> sent = platform_window_->send_behind(
        behind != nullptr ? behind->platform_window : nullptr);
    if (!sent.has_value()) {
      return sent;
    }
  }
  // the order of the application's windows: right behind, or behind all
  if (behind == nullptr) {
    std::uint64_t lowest = own->front;
    for (const details::WindowRecord& each : registry.windows) {
      lowest = std::min(lowest, each.front);
    }
    for (details::WindowRecord& each : registry.windows) {
      if (&each != own) {
        each.front++;
      }
    }
    own->front = lowest;
    registry.next_front++;
    lock.unlock();
    tell_floating_subsets();
    return {};
  }
  const std::uint64_t target = behind->front;
  for (details::WindowRecord& each : registry.windows) {
    if (&each != own && each.front >= target) {
      each.front++;
    }
  }
  own->front = target;
  registry.next_front++;
  lock.unlock();
  tell_floating_subsets();
  return {};
}

void Window::minimize(bool minimize) {
  // as Haiku's
  if (is_modal() || is_floating() || is_hidden() || minimized_ == minimize) {
    return;
  }
  minimized_ = minimize;
  if (platform_window_ != nullptr) {
    platform_window_->minimize(minimize);
  }
  // brought back, it comes to the front
  publish_place(!minimize);
  tell_floating_subsets();
}

bool Window::is_minimized() const { return minimized_; }

void Window::screen_changed(gfx::Rect /*unused*/, float /*unused*/) {}

bool Window::is_modal() const {
  return feel_ == WindowFeel::modal_app || feel_ == WindowFeel::modal_subset ||
         feel_ == WindowFeel::modal_all;
}

std::expected<void, Error> Window::add_to_subset(const Messenger& window) {
  // as Haiku's: a subset feel takes windows of the normal feel
  if (feel_ != WindowFeel::modal_subset &&
      feel_ != WindowFeel::floating_subset) {
    return failure(ErrorCode::invalid_argument,
                   "the window has no subset feel");
  }
  {
    details::WindowRegistry& registry = details::window_registry();
    const std::scoped_lock lock(registry.lock);
    const details::WindowRecord* const found = registry.find(window);
    if (found == nullptr) {
      return failure(ErrorCode::not_found, "no window of the application");
    }
    if (window == Messenger(this)) {
      return failure(ErrorCode::invalid_argument, "the window itself");
    }
    if (found->feel != WindowFeel::normal) {
      return failure(ErrorCode::invalid_argument,
                     "the window has not the normal feel");
    }
  }
  if (std::ranges::find(subset_, window) == subset_.end()) {
    subset_.push_back(window);
  }
  update_modal();
  apply_feel();
  return {};
}

std::expected<void, Error> Window::remove_from_subset(const Messenger& window) {
  if (std::erase(subset_, window) == 0) {
    return failure(ErrorCode::not_found, "the window is not in the subset");
  }
  update_modal();
  apply_feel();
  return {};
}

bool Window::front_in_subset() const {
  // the application's front window of the normal feel is in the subset
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  std::uint64_t front = 0;
  Messenger front_window;
  for (const details::WindowRecord& record : registry.windows) {
    if (record.shown && record.feel == WindowFeel::normal &&
        record.front >= front) {
      front = record.front;
      front_window = record.messenger;
    }
  }
  return front_window.is_valid() &&
         std::ranges::find(subset_, front_window) != subset_.end();
}

void Window::tell_floating_subsets() const {
  // the front window may have changed: the floating_subset windows look
  if (feel_ != WindowFeel::normal) {
    return;
  }
  std::vector<Messenger> floating;
  {
    details::WindowRegistry& registry = details::window_registry();
    const std::scoped_lock lock(registry.lock);
    for (const details::WindowRecord& record : registry.windows) {
      if (record.feel == WindowFeel::floating_subset) {
        floating.push_back(record.messenger);
      }
    }
  }
  for (const Messenger& window : floating) {
    (void)window.send_message(details::app_active_changed);
  }
}

bool Window::is_floating() const {
  return feel_ == WindowFeel::floating_app ||
         feel_ == WindowFeel::floating_all ||
         feel_ == WindowFeel::floating_subset;
}

View* Window::last_mouse_moved_view() const { return mouse_view_; }

void Window::update_modal() {
  // registered while shown with a modal feel
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  std::erase_if(registry.modal, [this](const details::ModalWindow& modal) {
    return modal.window == this;
  });
  if (is_modal() && !is_hidden()) {
    registry.modal.push_back({this, Messenger(this), feel_, subset_});
  }
}

bool Window::blocked_by_modal(Messenger* modal) const {
  // The modal window shown last takes the input; the others, earlier
  // modal ones too, are blocked. A modal_subset window only those of its
  // subset.
  const Messenger self(this);
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  for (auto& modal_window : std::ranges::reverse_view(registry.modal)) {
    if (modal_window.window == this) {
      return false;
    }
    if (modal_window.feel == WindowFeel::modal_subset &&
        std::ranges::find(modal_window.subset, self) ==
            modal_window.subset.end()) {
      continue;
    }
    if (modal != nullptr) {
      *modal = modal_window.messenger;
    }
    return true;
  }
  return false;
}

std::vector<Messenger> Window::windows() {
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  std::vector<Messenger> windows;
  windows.reserve(registry.windows.size());
  for (const details::WindowRecord& record : registry.windows) {
    windows.push_back(record.messenger);
  }
  return windows;
}

std::vector<details::WindowEntry> details::window_entries() {
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  std::vector<details::WindowEntry> entries;
  entries.reserve(registry.windows.size());
  for (const details::WindowRecord& record : registry.windows) {
    entries.push_back({record.messenger, record.title, record.serial});
  }
  return entries;
}

std::uint64_t details::next_window_serial() {
  details::WindowRegistry& registry = details::window_registry();
  const std::scoped_lock lock(registry.lock);
  return registry.next_serial;
}

std::uint64_t details::WindowAccess::serial(const Window& window) {
  return window.serial_;
}

float details::WindowAccess::scale(const Window& window) {
  return window.scale_;
}

std::int32_t details::WindowAccess::popup_index(const Window& window,
                                                const Handler* handler) {
  for (std::size_t i = 0; i < window.popups_.size(); i++) {
    if (window.popups_[i].get() == handler) {
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

bool details::WindowAccess::masks_input(const Window& window) {
  // Every view that hears a key counts (key_to_views()), not the focus
  // alone: a private view gets the same characters through
  // set_event_mask() or set_mouse_event_mask() with EventMask::keyboard.
  return keeps_typing_private(window.current_focus()) ||
         keeps_typing_private(window.key_capture_) ||
         std::ranges::any_of(window.key_listeners_, keeps_typing_private);
}

void details::post_to_windows(std::uint32_t what) {
  std::vector<Messenger> windows;
  {
    details::WindowRegistry& registry = details::window_registry();
    const std::scoped_lock lock(registry.lock);
    windows.reserve(registry.windows.size());
    for (const details::WindowRecord& record : registry.windows) {
      windows.push_back(record.messenger);
    }
  }
  for (const Messenger& window : windows) {
    (void)window.send_message(what);
  }
}

}  // namespace ngui
