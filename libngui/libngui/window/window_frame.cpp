/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the frame of a window: the control and
// frame looks, the decorator settings, and the window's look, type and feel.
// What draws the frame and its geometry are in look_frame.cpp, the other parts
// in window.cpp and the other window_*.cpp files.

#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>
#include <libngui/window/private/look_frame.hpp>
#include <libngui/window/private/window_internal.hpp>

#include <cassert>
#include <cmath>
#include <cstdio>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ngui {

void Window::take_look() {
  look_ = own_look_ != nullptr ? own_look_ : look::LookRegistry::default_look();
  // the colors too: one palette for the whole frame
  palette_ = look::Palette::current();
}

// The look whose frame the window gets: the application's choice
// (Application::set_window_frames() with a look), if it is registered, fits
// the backend and has a frame; otherwise the window's own look.
std::shared_ptr<const look::ControlLook> Window::frame_look() const {
  const std::string id = Application::window_frames_look();
  if (id.empty()) {
    return look_;
  }
  const gfx::extension::Caps caps =
      backend_ != nullptr ? backend_->capabilities()
                          : look::LookRegistry::get_default().backend_caps();
  auto found = look::LookRegistry::get_default().find(id, caps);
  if (!found.has_value() || *found == nullptr ||
      (*found)->create_window_decorator(text::TextSystem::get_default()) ==
          nullptr) {
    return look_;
  }
  return *found;
}

const look::Palette& Window::frame_palette() const { return palette_; }

std::expected<void, Error> Window::set_control_look(std::string_view id) {
  std::shared_ptr<const look::ControlLook> look;
  if (!id.empty()) {
    const gfx::extension::Caps caps =
        backend_ != nullptr ? backend_->capabilities()
                            : look::LookRegistry::get_default().backend_caps();
    auto found = look::LookRegistry::get_default().find(id, caps);
    if (!found.has_value()) {
      return std::unexpected(found.error());
    }
    look = std::move(*found);
  }
  if (look == own_look_) {
    return {};
  }
  own_look_ = std::move(look);
  look_changed();
  return {};
}

std::unique_ptr<look::WindowDecorator> Window::make_decorator(
    const look::ControlLook& frame_look) const {
  std::unique_ptr<look::WindowDecorator> made =
      frame_look.create_window_decorator(text::TextSystem::get_default());
  if (made != nullptr) {
    made->set_window_look(window_look_);
    made->set_flags(flags_);
    made->set_title(title_);
    made->set_focus(active_);
    made->set_content_size({frame_.width(), frame_.height()});
  }
  return made;
}

// Rule L11: the metrics may have changed, so the layout is redone, and every
// view records its DisplayList anew with the new look, popups included.
void Window::look_changed() {
  take_look();
  // NewGUI's frame follows the look, if the new one has a decorator; a
  // frame of the application's chosen look stays (set_window_frames())
  const std::shared_ptr<const look::ControlLook> frame_look =
      this->frame_look();
  if (look::WindowDecorator* const decorator = look_frame_->decorator();
      decorator != nullptr && frame_look != look_frame_->look()) {
    std::unique_ptr<look::WindowDecorator> next = make_decorator(*frame_look);
    if (next != nullptr) {
      // the tab stays where the user or set_decorator_settings() put it, as
      // far as the new frame has room; a pressed button does not go along
      (void)next->set_tab_offset(decorator->tab_offset());
      look_frame_->set(frame_look, std::move(next));
      // the content stays where it is; the window around it changes
      if (platform_window_ != nullptr) {
        const gfx::Rect outer = look_frame_->outer(frame_);
        platform_window_->move_to({outer.x0, outer.y0});
        platform_window_->resize_to({outer.width(), outer.height()});
        set_size_limits(min_size_.w, max_size_.w, min_size_.h, max_size_.h);
      }
      surface_.reset();
      frame_changed();
    }
  }
  invalidate_all_views();
}

std::expected<void, Error> Window::set_decorator_settings(
    const Message& settings) {
  look::WindowDecorator* const decorator = look_frame_->decorator();
  if (decorator == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the window system draws the frame");
  }
  if (const std::expected<float, Error> location =
          settings.find_float("tab location")) {
    if (decorator->set_tab_offset(*location)) {
      frame_changed();
    }
  }
  return {};
}

std::expected<void, Error> Window::get_decorator_settings(
    Message* settings) const {
  const look::WindowDecorator* const decorator = look_frame_->decorator();
  if (decorator == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the window system draws the frame");
  }
  if (settings == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message");
  }
  // the tab on the desktop, as Haiku's decorators give it
  const gfx::Rect tab = decorator->title_bar_rect();
  (void)settings->add_rect(
      "tab frame", {frame_.x0 + tab.x0, frame_.y0 + tab.y0, frame_.x0 + tab.x1,
                    frame_.y0 + tab.y1});
  // the frame's left side, which is the border's width in Haiku's frames
  (void)settings->add_float("border width", -decorator->bounds().x0);
  (void)settings->add_float("tab location", decorator->tab_offset());
  return {};
}

void Window::set_look(WindowLook look) {
  if (look == window_look_) {
    return;
  }
  window_look_ = look;
  if (!look_frame_->is_changeable()) {
    // the window system's frame
    if (platform_window_ != nullptr) {
      platform_window_->set_decorated(look != WindowLook::no_border);
    }
    return;
  }
  // NewGUI's frame, made, changed or taken away (the window is
  // transparent, so it can go without)
  if (look == WindowLook::no_border) {
    // its drag and its cursor go with it (finding 30 of the defect
    // analysis of 2026-12-06): the views' cursor at once
    const bool had_cursor = look_frame_->cursor().has_value();
    look_frame_->remove();
    if (had_cursor) {
      update_cursor(cursor_view_);
    }
  } else {
    if (look_frame_->decorator() == nullptr) {
      const std::shared_ptr<const look::ControlLook> frame_look =
          this->frame_look();
      std::unique_ptr<look::WindowDecorator> made = make_decorator(*frame_look);
      if (made == nullptr) {
        return;
      }
      look_frame_->set(frame_look, std::move(made));
    }
    look_frame_->decorator()->set_window_look(look);
  }
  // the content stays where it is; the window around it changes
  if (platform_window_ != nullptr) {
    const gfx::Rect outer = look_frame_->outer(frame_);
    platform_window_->move_to({outer.x0, outer.y0});
    platform_window_->resize_to({outer.width(), outer.height()});
    set_size_limits(min_size_.w, max_size_.w, min_size_.h, max_size_.h);
    if (look_frame_->decorator() == nullptr) {
      platform_window_->set_frame_layout({});
    }
  }
  surface_.reset();
  main_update_wanted_ = true;
  frame_changed();
  schedule_update();
}

WindowLook Window::window_look() const { return window_look_; }

void Window::set_type(WindowType type) {
  switch (type) {
    case WindowType::titled:
      set_look(WindowLook::titled);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::document:
      set_look(WindowLook::document);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::modal:
      set_look(WindowLook::modal);
      set_feel(WindowFeel::modal_app);
      break;
    case WindowType::bordered:
      set_look(WindowLook::bordered);
      set_feel(WindowFeel::normal);
      break;
    case WindowType::untyped:
      break;
  }
}

WindowType Window::type() const {
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::titled) {
    return WindowType::titled;
  }
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::document) {
    return WindowType::document;
  }
  if (feel_ == WindowFeel::modal_app && window_look_ == WindowLook::modal) {
    return WindowType::modal;
  }
  if (feel_ == WindowFeel::normal && window_look_ == WindowLook::bordered) {
    return WindowType::bordered;
  }
  return WindowType::untyped;
}

void Window::set_feel(WindowFeel feel) {
  feel_ = feel;
  update_modal();
  apply_feel();
}

void Window::apply_feel() {
  // floating and modal_all windows lie above the others; floating_app and
  // floating_subset windows hide while they are away, as show() says
  // (Haiku's app_server), is_hidden() unchanged
  const bool on_top =
      feel_ == WindowFeel::floating_app || feel_ == WindowFeel::floating_all ||
      feel_ == WindowFeel::floating_subset || feel_ == WindowFeel::modal_all;
  if (on_top != on_top_ && platform_window_ != nullptr) {
    platform_window_->set_always_on_top(on_top);
  }
  on_top_ = on_top;
  publish_place(false);
  const bool away = is_away_by_feel();
  if (is_hidden() || away == hidden_by_feel_) {
    return;
  }
  hidden_by_feel_ = away;
  if (platform_window_ != nullptr) {
    if (away) {
      platform_window_->hide();
    } else {
      platform_window_->show();
    }
  }
  publish_place(!away);
}

// Whether its feel keeps the window off the screen now, though it is not
// hidden: a floating_app window while the application is inactive, a
// floating_subset one also while no window of its subset is in front.
bool Window::is_away_by_feel() const {
  return (feel_ == WindowFeel::floating_app && !details::app_is_active()) ||
         (feel_ == WindowFeel::floating_subset &&
          (!details::app_is_active() || !front_in_subset()));
}

WindowFeel Window::feel() const { return feel_; }

void Window::resized(float width, float height, float scale) {
  const bool sized = width != frame_.width() || height != frame_.height();
  const bool scaled = scale != scale_;
  if (!sized && !scaled) {
    return;
  }
  frame_ = {frame_.x0, frame_.y0, frame_.x0 + width, frame_.y0 + height};
  publish_place(false);
  scale_ = details::usable_scale(scale);
  surface_.reset();
  if (sized) {
    root_->resize_to(width, height);
    frame_resized(width, height);
  }
  if (scaled) {
    details::for_each_view(root_.get(), [](View* view) { view->invalidate(); });
  }
  add_dirty(bounds());
}

// The frame changed (its size, title, focus or a button): it is drawn
// anew, and the window system hears where the content lies.
void Window::frame_changed() {
  if (look_frame_->decorator() == nullptr) {
    return;
  }
  look_frame_->set_dirty(true);
  main_update_wanted_ = true;
  if (platform_window_ != nullptr) {
    platform_window_->set_frame_layout(
        look_frame_->layout({frame_.width(), frame_.height()}));
  }
  schedule_update();
}

}  // namespace ngui
