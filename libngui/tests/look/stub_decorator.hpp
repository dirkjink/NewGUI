/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A window frame for the tests of WindowDecorator and of Window's frames: a
// title bar of 24 over the whole width, without borders, with the close,
// minimize and zoom buttons at its left (16 × 16 at x = 4, 24 and 44, as a
// macOS window has them). It records every state_changed() and draws the
// title bar gray, the button under the mouse red; the hover it drew last is
// kept for the tests of windows (last_drawn_hover()).

#include "stub_look.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/window_decorator.hpp>

#include <atomic>
#include <memory>
#include <vector>

namespace ngui::test {

class StubDecorator : public look::WindowDecorator {
 public:
  explicit StubDecorator(const text::TextSystem& text)
      : look::WindowDecorator(text) {}

  static constexpr float title_bar_height = 24;

  // Every change state_changed() was told of, in order
  [[nodiscard]] const std::vector<Change>& changes() const { return changes_; }

  // The hover of the last frame any StubDecorator drew (on a window's
  // thread; read it once the window is idle)
  static std::atomic<Region>& last_drawn_hover() {
    static std::atomic<Region> hover = Region::none;
    return hover;
  }

  [[nodiscard]] gfx::Rect bounds() const override {
    const gfx::Size size = content_size();
    return {0, has_title_bar() ? -title_bar_height : 0, size.w, size.h};
  }

  [[nodiscard]] std::vector<gfx::Rect> footprint() const override {
    if (!has_title_bar()) {
      return {};
    }
    return {title_bar_rect()};
  }

  [[nodiscard]] Region region_at(gfx::Point where) const override {
    for (const Region button :
         {Region::close_button, Region::minimize_button, Region::zoom_button}) {
      if (button_rect(button).contains(where)) {
        return button;
      }
    }
    if (title_bar_rect().contains(where)) {
      return Region::title_bar;
    }
    return Region::none;
  }

  [[nodiscard]] gfx::Rect button_rect(Region button) const override {
    if (!has_title_bar()) {
      return {0, 0, 0, 0};
    }
    float x = 0;
    switch (button) {
      case Region::close_button:
        x = 4;
        break;
      case Region::minimize_button:
        if (!is_minimizable()) {
          return {0, 0, 0, 0};
        }
        x = 24;
        break;
      case Region::zoom_button:
        if (!is_zoomable()) {
          return {0, 0, 0, 0};
        }
        x = 44;
        break;
      default:
        return {0, 0, 0, 0};
    }
    return {x, -20, x + 16, -4};
  }

  [[nodiscard]] gfx::Rect title_bar_rect() const override {
    if (!has_title_bar()) {
      return {0, 0, 0, 0};
    }
    return {0, -title_bar_height, content_size().w, 0};
  }

  void draw(look::DrawContext& context) override {
    last_drawn_hover() = hover();
    if (!has_title_bar()) {
      return;
    }
    context.canvas.fill_rect(title_bar_rect(),
                             {.color = {0.5F, 0.5F, 0.5F, 1}});
    if (const gfx::Rect button = button_rect(hover()); button.x1 > button.x0) {
      context.canvas.fill_rect(button, {.color = {1, 0, 0, 1}});
    }
  }

 protected:
  void state_changed(Change change) override { changes_.push_back(change); }

 private:
  [[nodiscard]] bool has_title_bar() const {
    return window_look() != WindowLook::no_border &&
           window_look() != WindowLook::bordered &&
           window_look() != WindowLook::modal;
  }

  std::vector<Change> changes_;
};

// The StubLook with the id "stub-frame" and the StubDecorator as its frame.
class StubFrameLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "stub-frame",
            .display_name = "Stub with frame",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::unique_ptr<look::WindowDecorator> create_window_decorator(
      const text::TextSystem& text) const override {
    return std::make_unique<StubDecorator>(text);
  }
};

}  // namespace ngui::test
