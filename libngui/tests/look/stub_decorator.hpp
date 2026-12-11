/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A window frame for the tests of WindowDecorator and of BWindow's frames: a
// title bar of 24 over the whole width, without borders, with the close,
// minimize and zoom buttons at its left (16 × 16 at x = 4, 24 and 44, as a
// macOS window has them). It records every StateChanged() and draws the
// title bar gray, the button under the mouse red; the hover it drew last is
// kept for the tests of windows (LastDrawnHover()).

#include <atomic>
#include <memory>
#include <vector>

#include <libngui/gfx/canvas.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/window_decorator.hpp>

#include "stub_look.hpp"

namespace ngui::test {

class StubDecorator : public WindowDecorator {
 public:
  explicit StubDecorator(const text::TextSystem& text)
      : WindowDecorator(text) {}

  static constexpr float kTitleBarHeight = 24;

  // Every change StateChanged() was told of, in order
  const std::vector<Change>& Changes() const { return fChanges; }

  // The hover of the last frame any StubDecorator drew (on a window's
  // thread; read it once the window is idle)
  static std::atomic<Region>& LastDrawnHover() {
    static std::atomic<Region> hover = Region::None;
    return hover;
  }

  gfx::Rect Bounds() const override {
    const gfx::Size size = ContentSize();
    return {0, _HasTitleBar() ? -kTitleBarHeight : 0, size.w, size.h};
  }

  std::vector<gfx::Rect> Footprint() const override {
    if (!_HasTitleBar()) {
      return {};
    }
    return {TitleBarRect()};
  }

  Region RegionAt(gfx::Point where) const override {
    for (const Region button :
         {Region::CloseButton, Region::MinimizeButton, Region::ZoomButton}) {
      if (ButtonRect(button).Contains(where)) {
        return button;
      }
    }
    if (TitleBarRect().Contains(where)) {
      return Region::TitleBar;
    }
    return Region::None;
  }

  gfx::Rect ButtonRect(Region button) const override {
    if (!_HasTitleBar()) {
      return {0, 0, 0, 0};
    }
    float x = 0;
    switch (button) {
      case Region::CloseButton:
        x = 4;
        break;
      case Region::MinimizeButton:
        if (!IsMinimizable()) {
          return {0, 0, 0, 0};
        }
        x = 24;
        break;
      case Region::ZoomButton:
        if (!IsZoomable()) {
          return {0, 0, 0, 0};
        }
        x = 44;
        break;
      default:
        return {0, 0, 0, 0};
    }
    return {x, -20, x + 16, -4};
  }

  gfx::Rect TitleBarRect() const override {
    if (!_HasTitleBar()) {
      return {0, 0, 0, 0};
    }
    return {0, -kTitleBarHeight, ContentSize().w, 0};
  }

  void Draw(DrawContext& context) override {
    LastDrawnHover() = Hover();
    if (!_HasTitleBar()) {
      return;
    }
    context.canvas.FillRect(TitleBarRect(), {.color = {0.5f, 0.5f, 0.5f, 1}});
    if (const gfx::Rect button = ButtonRect(Hover()); button.x1 > button.x0) {
      context.canvas.FillRect(button, {.color = {1, 0, 0, 1}});
    }
  }

 protected:
  void StateChanged(Change change) override { fChanges.push_back(change); }

 private:
  bool _HasTitleBar() const {
    return WindowLook() != BWindowLook::NoBorder &&
           WindowLook() != BWindowLook::Bordered &&
           WindowLook() != BWindowLook::Modal;
  }

  std::vector<Change> fChanges;
};

// The StubLook with the id "stub-frame" and the StubDecorator as its frame.
class StubFrameLook : public StubLook {
 public:
  LookInfo Info() const override {
    return {"stub-frame", "Stub with frame", 1, ConformanceLevel::C1, {}};
  }

  std::unique_ptr<WindowDecorator> CreateWindowDecorator(
      const text::TextSystem& text) const override {
    return std::make_unique<StubDecorator>(text);
  }
};

}  // namespace ngui::test
