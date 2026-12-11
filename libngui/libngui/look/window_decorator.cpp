/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/window_decorator.hpp>

#include <algorithm>

namespace ngui::look {

WindowDecorator::WindowDecorator(const text::TextSystem& text) : text_(text) {}

WindowDecorator::~WindowDecorator() = default;

void WindowDecorator::set_window_look(BWindowLook look) {
  if (window_look_ == look) {
    return;
  }
  window_look_ = look;
  state_changed(Change::window_look);
}

BWindowLook WindowDecorator::window_look() const { return window_look_; }

void WindowDecorator::set_flags(BWindowFlags flags) {
  if (flags_ == flags) {
    return;
  }
  flags_ = flags;
  state_changed(Change::flags);
}

BWindowFlags WindowDecorator::window_flags() const { return flags_; }

bool WindowDecorator::is_closable() const {
  return !flags_.Has(BWindowFlag::NotClosable);
}

bool WindowDecorator::is_zoomable() const {
  return !flags_.Has(BWindowFlag::NotZoomable);
}

bool WindowDecorator::is_minimizable() const {
  return !flags_.Has(BWindowFlag::NotMinimizable);
}

bool WindowDecorator::is_resizable() const {
  return !flags_.Has(BWindowFlag::NotResizable);
}

void WindowDecorator::set_title(std::string_view title) {
  if (title_ == title) {
    return;
  }
  title_ = title;
  state_changed(Change::title);
}

const std::string& WindowDecorator::title() const { return title_; }

void WindowDecorator::set_focus(bool focused) {
  if (focus_ == focused) {
    return;
  }
  focus_ = focused;
  state_changed(Change::focus);
}

bool WindowDecorator::is_focus() const { return focus_; }

void WindowDecorator::set_content_size(gfx::Size size) {
  const gfx::Size limited{std::max(size.w, 0.0f), std::max(size.h, 0.0f)};
  if (limited == content_size_) {
    return;
  }
  content_size_ = limited;
  state_changed(Change::content_size);
}

gfx::Size WindowDecorator::content_size() const { return content_size_; }

void WindowDecorator::set_pressed(Region button, bool pressed) {
  // one button at a time, as one mouse holds it
  Region next = pressed_;
  if (pressed) {
    next = button;
  } else if (pressed_ == button) {
    next = Region::none;
  }
  if (next == pressed_) {
    return;
  }
  pressed_ = next;
  state_changed(Change::pressed);
}

bool WindowDecorator::is_pressed(Region button) const {
  return button != Region::none && pressed_ == button;
}

void WindowDecorator::set_hover(Region region) {
  if (hover_ == region) {
    return;
  }
  hover_ = region;
  state_changed(Change::hover);
}

WindowDecorator::Region WindowDecorator::hover() const { return hover_; }

gfx::Rect WindowDecorator::content_cutout() const { return {0, 0, 0, 0}; }

gfx::Rect WindowDecorator::resize_rect() const { return {0, 0, 0, 0}; }

std::vector<WindowDecorator::ResizeArea> WindowDecorator::resize_areas() const {
  return {};
}

gfx::RRect WindowDecorator::content_shape() const {
  return {{0, 0, 0, 0}, gfx::Radii::Uniform(0)};
}

bool WindowDecorator::set_tab_location(float /* offset*/) { return false; }

float WindowDecorator::tab_offset() const { return 0; }

const text::TextSystem& WindowDecorator::text() const { return text_; }

}  // namespace ngui::look
