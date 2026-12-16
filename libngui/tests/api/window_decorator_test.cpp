/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// WindowDecorator, the window frame a look supplies (specification 18.9):
// the state it keeps for the window, and which looks supply one.

#include <libngui/gfx/rect.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window.hpp>

#include <cstddef>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/look/be_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>

#include "look/stub_decorator.hpp"
#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using Change = look::WindowDecorator::Change;
using Region = look::WindowDecorator::Region;

TEST(WindowDecoratorTest, ItKeepsTheWindowsStateAndReportsEachChangeOnce) {
  // What is tested: A new WindowDecorator; then every setter once, with
  //   a new value and again with the same value; a negative content size.
  // Success criteria: At first the frame is for a titled window, closable,
  //   zoomable, minimizable and resizable, without title, focus, size,
  //   pressed button or hover. Each setter keeps its value and calls
  //   state_changed() once with its Change, the same value again not at
  //   all; the flags take the buttons away one by one; a negative size
  //   counts as 0.
  // Why it matters: The window sets its whole state whenever it makes or
  //   swaps a frame; a decorator lays itself out in state_changed(), and
  //   laying out on every unchanged value would redraw the frame for
  //   nothing on each activation and mouse move.
  //
  // Given
  const FixedTextSystem text;
  StubDecorator decorator(text);
  const bool initial = decorator.window_look() == WindowLook::titled &&
                       decorator.is_closable() && decorator.is_zoomable() &&
                       decorator.is_minimizable() && decorator.is_resizable() &&
                       decorator.title().empty() && !decorator.is_focus() &&
                       decorator.content_size() == gfx::Size{0, 0} &&
                       !decorator.is_pressed(Region::close_button) &&
                       decorator.hover() == Region::none;

  // When
  for (int twice = 0; twice < 2; twice++) {
    decorator.set_window_look(WindowLook::floating);
    decorator.set_flags(WindowFlag::not_minimizable |
                        WindowFlag::not_resizable);
    decorator.set_title("Frame");
    decorator.set_focus(true);
    decorator.set_content_size({200, 100});
    decorator.set_pressed(Region::zoom_button, true);
    decorator.set_hover(Region::zoom_button);
  }
  const std::vector<Change> changes = decorator.changes();
  decorator.set_content_size({-5, 30});

  // Then
  EXPECT_TRUE(initial);
  EXPECT_EQ(changes, (std::vector<Change>{Change::window_look, Change::flags,
                                          Change::title, Change::focus,
                                          Change::content_size, Change::pressed,
                                          Change::hover}));
  EXPECT_EQ(decorator.window_look(), WindowLook::floating);
  EXPECT_TRUE(decorator.is_closable());
  EXPECT_TRUE(decorator.is_zoomable());
  EXPECT_FALSE(decorator.is_minimizable());
  EXPECT_FALSE(decorator.is_resizable());
  EXPECT_EQ(decorator.title(), "Frame");
  EXPECT_TRUE(decorator.is_focus());
  EXPECT_TRUE(decorator.is_pressed(Region::zoom_button));
  EXPECT_EQ(decorator.hover(), Region::zoom_button);
  EXPECT_EQ(decorator.content_size(), (gfx::Size{0, 30}));
}

TEST(WindowDecoratorTest, OneButtonIsHeldAtATime) {
  // What is tested: set_pressed(): the close button pressed, then the zoom
  //   button, then the close button released, then the zoom button
  //   released; is_pressed(Region::none).
  // Success criteria: Pressing the zoom button releases the close button;
  //   releasing the close button then changes nothing; releasing the zoom
  //   button leaves none pressed. Region::none is never pressed.
  // Why it matters: One mouse holds one button; a frame that drew two
  //   pressed buttons, or released the wrong one, would show a click that
  //   the window does not carry out.
  //
  // Given
  const FixedTextSystem text;
  StubDecorator decorator(text);

  // When
  decorator.set_pressed(Region::close_button, true);
  decorator.set_pressed(Region::zoom_button, true);
  const bool close_after_zoom = decorator.is_pressed(Region::close_button);
  const std::size_t changes = decorator.changes().size();
  decorator.set_pressed(Region::close_button, false);
  const bool zoom_kept = decorator.is_pressed(Region::zoom_button);
  const std::size_t unchanged = decorator.changes().size();
  decorator.set_pressed(Region::zoom_button, false);

  // Then
  EXPECT_FALSE(close_after_zoom);
  EXPECT_TRUE(zoom_kept);
  EXPECT_EQ(unchanged, changes);
  EXPECT_FALSE(decorator.is_pressed(Region::zoom_button));
  EXPECT_FALSE(decorator.is_pressed(Region::none));
}

TEST(WindowDecoratorTest, TheHaikuLooksSupplyHaikusFramesAndOtherLooksNone) {
  // What is tested: create_window_decorator() of the looks "be", "haiku" and
  //   "flat", and of a look that does not override it (StubLook); the
  //   minimize button and the title bar of a Haiku frame.
  // Success criteria: The three Haiku looks supply a frame each, which has
  //   a title bar (the tab) but no minimize button; the stub look supplies
  //   none.
  // Why it matters: A look without a frame keeps the window system's
  //   (ADR-053); a frame that claimed a minimize button where Haiku's draw
  //   none would give the window system a button area to click that shows
  //   nothing.
  //
  // Given
  const FixedTextSystem text;

  for (const auto& look : {look::create_be_look(), look::create_haiku_look(),
                           look::create_flat_look()}) {
    // When
    std::unique_ptr<look::WindowDecorator> decorator =
        look->create_window_decorator(text);

    // Then
    ASSERT_NE(decorator, nullptr) << look->info().id;
    decorator->set_title("Frames");
    decorator->set_content_size({200, 100});
    const gfx::Rect minimize = decorator->button_rect(Region::minimize_button);
    const gfx::Rect tab = decorator->title_bar_rect();
    EXPECT_FALSE(minimize.x1 > minimize.x0) << look->info().id;
    EXPECT_TRUE(tab.x1 > tab.x0 && tab.y1 > tab.y0) << look->info().id;
  }
  EXPECT_EQ(StubLook().create_window_decorator(text), nullptr);
}

TEST(WindowDecoratorTest, AFrameWithoutASlidingTabKeepsItsDefaults) {
  // What is tested: A decorator that overrides only what it must
  //   (StubDecorator): set_tab_location(), tab_offset(), content_cutout(),
  //   resize_rect(), resize_areas(), content_shape() and the protected
  //   text() of WindowDecorator.
  // Success criteria: set_tab_location() refuses (false) and the tab
  //   offset stays 0; there is no cutout, resize rectangle, resize area or
  //   rounded content; text() is the text system the decorator was made
  //   with.
  // Why it matters: Frames of other looks need not implement Haiku's
  //   sliding tab or resizing; the window asks every frame and must get
  //   "none" rather than garbage (specification 18.9).
  //
  // Given
  class TextDecorator : public StubDecorator {
   public:
    using StubDecorator::StubDecorator;
    [[nodiscard]] const text::TextSystem& its_text() const { return text(); }
  };
  const FixedTextSystem text;
  TextDecorator decorator(text);
  decorator.set_content_size({200, 100});

  // When
  const bool moved = decorator.set_tab_location(30);

  // Then
  EXPECT_FALSE(moved);
  EXPECT_EQ(decorator.tab_offset(), 0);
  EXPECT_EQ(decorator.content_cutout(), (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(decorator.resize_rect(), (gfx::Rect{0, 0, 0, 0}));
  EXPECT_TRUE(decorator.resize_areas().empty());
  EXPECT_EQ(decorator.content_shape().rect, (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(&decorator.its_text(), &text);
}

}  // namespace
