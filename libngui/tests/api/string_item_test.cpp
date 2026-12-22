/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// StringItem drawn by itself: no text, a complete row and the baseline.

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/string_item.hpp>

#include <gtest/gtest.h>

#include <string>

namespace {

using namespace ngui;
using namespace ngui::test;

// A string item whose baseline can be read.
class OpenItem : public widgets::StringItem {
 public:
  using StringItem::baseline_offset;
  using StringItem::StringItem;
};

TEST(StringItemTest, AnEmptyItemDrawsNothingAndACompleteRowItsOwnersColor) {
  // What is tested: Items drawn by themselves into a row 100 × 20 of a
  //   plain view whose view color is red: an empty item, complete; the
  //   item "Apple", complete and not selected, after update(); its
  //   baseline.
  // Success criteria: The empty item draws nothing, not even its row. The
  //   complete row of "Apple" is filled in the owner's red and its text
  //   drawn; the baseline lies 2 below the top plus the ascent and half
  //   the leading (2 + ceil(9 + 0.5) = 12).
  // Why it matters: Lists redraw whole rows (complete) in the list's own
  //   background; an empty row must not paint over its neighbors.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  View owner("owner");
  const gfx::Color red{1, 0, 0, 1};
  owner.set_view_color(red);
  widgets::StringItem empty("");
  OpenItem apple("Apple");
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  const auto draw = [&](widgets::StringItem& item) {
    gfx::Canvas canvas({0, 0, 100, 20});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = palette,
                              .text = text,
                              .scale = 1};
    item.draw_item(&owner, context, {0, 0, 100, 20}, {0, 0, 0, 1}, true);
    return gfx::dump_text(*canvas.finish());
  };

  // When
  const std::string empty_drawn = draw(empty);
  apple.update(&owner, text, nullptr);
  const std::string apple_drawn = draw(apple);
  const float baseline = apple.baseline_offset();

  // Then
  EXPECT_EQ(empty_drawn.find("Fill"), std::string::npos);
  EXPECT_EQ(empty_drawn.find("DrawGlyphRun"), std::string::npos);
  EXPECT_NE(apple_drawn.find("FillRect rect=[0 0 100 20] color=(1 0 0 1)"),
            std::string::npos);
  EXPECT_NE(apple_drawn.find("DrawGlyphRun"), std::string::npos);
  EXPECT_EQ(baseline, 12);
}

}  // namespace
