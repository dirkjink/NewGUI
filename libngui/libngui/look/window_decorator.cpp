/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/window_decorator.hpp>

#include <algorithm>

namespace ngui {

WindowDecorator::WindowDecorator(const text::TextSystem& text) : fText(text) {}

WindowDecorator::~WindowDecorator() = default;

void WindowDecorator::SetWindowLook(BWindowLook look) {
  if (fWindowLook == look) {
    return;
  }
  fWindowLook = look;
  StateChanged(Change::WindowLook);
}

BWindowLook WindowDecorator::WindowLook() const { return fWindowLook; }

void WindowDecorator::SetFlags(BWindowFlags flags) {
  if (fFlags == flags) {
    return;
  }
  fFlags = flags;
  StateChanged(Change::Flags);
}

BWindowFlags WindowDecorator::WindowFlags() const { return fFlags; }

bool WindowDecorator::IsClosable() const {
  return !fFlags.Has(BWindowFlag::NotClosable);
}

bool WindowDecorator::IsZoomable() const {
  return !fFlags.Has(BWindowFlag::NotZoomable);
}

bool WindowDecorator::IsMinimizable() const {
  return !fFlags.Has(BWindowFlag::NotMinimizable);
}

bool WindowDecorator::IsResizable() const {
  return !fFlags.Has(BWindowFlag::NotResizable);
}

void WindowDecorator::SetTitle(std::string_view title) {
  if (fTitle == title) {
    return;
  }
  fTitle = title;
  StateChanged(Change::Title);
}

const std::string& WindowDecorator::Title() const { return fTitle; }

void WindowDecorator::SetFocus(bool focused) {
  if (fFocus == focused) {
    return;
  }
  fFocus = focused;
  StateChanged(Change::Focus);
}

bool WindowDecorator::IsFocus() const { return fFocus; }

void WindowDecorator::SetContentSize(gfx::Size size) {
  const gfx::Size limited{std::max(size.w, 0.0f), std::max(size.h, 0.0f)};
  if (limited == fContentSize) {
    return;
  }
  fContentSize = limited;
  StateChanged(Change::ContentSize);
}

gfx::Size WindowDecorator::ContentSize() const { return fContentSize; }

void WindowDecorator::SetPressed(Region button, bool pressed) {
  // one button at a time, as one mouse holds it
  Region next = fPressed;
  if (pressed) {
    next = button;
  } else if (fPressed == button) {
    next = Region::None;
  }
  if (next == fPressed) {
    return;
  }
  fPressed = next;
  StateChanged(Change::Pressed);
}

bool WindowDecorator::IsPressed(Region button) const {
  return button != Region::None && fPressed == button;
}

void WindowDecorator::SetHover(Region region) {
  if (fHover == region) {
    return;
  }
  fHover = region;
  StateChanged(Change::Hover);
}

WindowDecorator::Region WindowDecorator::Hover() const { return fHover; }

gfx::Rect WindowDecorator::ContentCutout() const { return {0, 0, 0, 0}; }

gfx::Rect WindowDecorator::ResizeRect() const { return {0, 0, 0, 0}; }

std::vector<WindowDecorator::ResizeArea> WindowDecorator::ResizeAreas() const {
  return {};
}

gfx::RRect WindowDecorator::ContentShape() const {
  return {{0, 0, 0, 0}, gfx::Radii::Uniform(0)};
}

bool WindowDecorator::SetTabLocation(float /* offset*/) { return false; }

float WindowDecorator::TabOffset() const { return 0; }

const text::TextSystem& WindowDecorator::Text() const { return fText; }

}  // namespace ngui
