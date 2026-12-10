/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// WindowDecorator, the window frame a look supplies (specification 18.9):
// the state it keeps for the window, and which looks supply one.

#include <libngui/look/window_decorator.hpp>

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
using Change = WindowDecorator::Change;
using Region = WindowDecorator::Region;

TEST(WindowDecoratorTest, ItKeepsTheWindowsStateAndReportsEachChangeOnce) {
  // What is tested: A new WindowDecorator; then every setter once, with
  //   a new value and again with the same value; a negative content size.
  // Success criteria: At first the frame is for a titled window, closable,
  //   zoomable, minimizable and resizable, without title, focus, size,
  //   pressed button or hover. Each setter keeps its value and calls
  //   StateChanged() once with its Change, the same value again not at
  //   all; the flags take the buttons away one by one; a negative size
  //   counts as 0.
  // Why it matters: The window sets its whole state whenever it makes or
  //   swaps a frame; a decorator lays itself out in StateChanged(), and
  //   laying out on every unchanged value would redraw the frame for
  //   nothing on each activation and mouse move.
  //
  // Given
  const FixedTextSystem text;
  StubDecorator decorator(text);
  const bool initial = decorator.WindowLook() == BWindowLook::Titled &&
                       decorator.IsClosable() && decorator.IsZoomable() &&
                       decorator.IsMinimizable() && decorator.IsResizable() &&
                       decorator.Title().empty() && !decorator.IsFocus() &&
                       decorator.ContentSize() == gfx::Size{0, 0} &&
                       !decorator.IsPressed(Region::CloseButton) &&
                       decorator.Hover() == Region::None;

  // When
  for (int twice = 0; twice < 2; twice++) {
    decorator.SetWindowLook(BWindowLook::Floating);
    decorator.SetFlags(BWindowFlag::NotMinimizable | BWindowFlag::NotResizable);
    decorator.SetTitle("Frame");
    decorator.SetFocus(true);
    decorator.SetContentSize({200, 100});
    decorator.SetPressed(Region::ZoomButton, true);
    decorator.SetHover(Region::ZoomButton);
  }
  const std::vector<Change> changes = decorator.Changes();
  decorator.SetContentSize({-5, 30});

  // Then
  EXPECT_TRUE(initial);
  EXPECT_EQ(changes,
            (std::vector<Change>{
                Change::WindowLook, Change::Flags, Change::Title, Change::Focus,
                Change::ContentSize, Change::Pressed, Change::Hover}));
  EXPECT_EQ(decorator.WindowLook(), BWindowLook::Floating);
  EXPECT_TRUE(decorator.IsClosable());
  EXPECT_TRUE(decorator.IsZoomable());
  EXPECT_FALSE(decorator.IsMinimizable());
  EXPECT_FALSE(decorator.IsResizable());
  EXPECT_EQ(decorator.Title(), "Frame");
  EXPECT_TRUE(decorator.IsFocus());
  EXPECT_TRUE(decorator.IsPressed(Region::ZoomButton));
  EXPECT_EQ(decorator.Hover(), Region::ZoomButton);
  EXPECT_EQ(decorator.ContentSize(), (gfx::Size{0, 30}));
}

TEST(WindowDecoratorTest, OneButtonIsHeldAtATime) {
  // What is tested: SetPressed(): the close button pressed, then the zoom
  //   button, then the close button released, then the zoom button
  //   released; IsPressed(Region::None).
  // Success criteria: Pressing the zoom button releases the close button;
  //   releasing the close button then changes nothing; releasing the zoom
  //   button leaves none pressed. Region::None is never pressed.
  // Why it matters: One mouse holds one button; a frame that drew two
  //   pressed buttons, or released the wrong one, would show a click that
  //   the window does not carry out.
  //
  // Given
  const FixedTextSystem text;
  StubDecorator decorator(text);

  // When
  decorator.SetPressed(Region::CloseButton, true);
  decorator.SetPressed(Region::ZoomButton, true);
  const bool closeAfterZoom = decorator.IsPressed(Region::CloseButton);
  const std::size_t changes = decorator.Changes().size();
  decorator.SetPressed(Region::CloseButton, false);
  const bool zoomKept = decorator.IsPressed(Region::ZoomButton);
  const std::size_t unchanged = decorator.Changes().size();
  decorator.SetPressed(Region::ZoomButton, false);

  // Then
  EXPECT_FALSE(closeAfterZoom);
  EXPECT_TRUE(zoomKept);
  EXPECT_EQ(unchanged, changes);
  EXPECT_FALSE(decorator.IsPressed(Region::ZoomButton));
  EXPECT_FALSE(decorator.IsPressed(Region::None));
}

TEST(WindowDecoratorTest, TheHaikuLooksSupplyHaikusFramesAndOtherLooksNone) {
  // What is tested: CreateWindowDecorator() of the looks "be", "haiku" and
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

  for (const auto& look :
       {CreateBeLook(), CreateHaikuLook(), CreateFlatLook()}) {
    // When
    std::unique_ptr<WindowDecorator> decorator =
        look->CreateWindowDecorator(text);

    // Then
    ASSERT_NE(decorator, nullptr) << look->Info().id;
    decorator->SetTitle("Frames");
    decorator->SetContentSize({200, 100});
    const gfx::Rect minimize = decorator->ButtonRect(Region::MinimizeButton);
    const gfx::Rect tab = decorator->TitleBarRect();
    EXPECT_FALSE(minimize.x1 > minimize.x0) << look->Info().id;
    EXPECT_TRUE(tab.x1 > tab.x0 && tab.y1 > tab.y0) << look->Info().id;
  }
  EXPECT_EQ(StubLook().CreateWindowDecorator(text), nullptr);
}

}  // namespace
