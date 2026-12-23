/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// gfx::Icon: a vector icon drawn for the scale of the window, by itself, in a
// control and in a column.

#include "support/fixed_text_system.hpp"
#include "support/look_drawing.hpp"
#include "support/scoped_default.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_types.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

// Fills every icon with opaque white and counts the calls.
class WhiteRenderer : public gfx::VectorIconRenderer {
 public:
  [[nodiscard]] std::expected<void, Error> render(
      std::span<const std::byte> /* icon*/,
      gfx::Bitmap& result) const override {
    calls_++;
    std::ranges::fill(result.bits(), std::uint8_t{255});
    return {};
  }

  [[nodiscard]] int calls() const { return calls_; }

 private:
  mutable int calls_ = 0;
};

gfx::Icon sample_icon() {
  const std::vector<std::byte> svg(1);
  return gfx::Icon::from_svg(svg, {16, 16});
}

TEST(IconTest, ItIsDrawnOncePerScale) {
  // What is tested: An icon of 16 × 16 asked for its bitmap without a
  //   renderer, then with one at the scales 1, 2, 1.5, 2 again from a copy,
  //   and at 0 and infinity; a system icon of an unknown name.
  // Success criteria: Without a renderer not_supported, which is not kept.
  //   The bitmaps have 16, 32 and 24 pixels a side and the logical size 16 ×
  //   16; the copy gives the same bitmap, no scale the one of scale 1. Three
  //   drawings in all. The unknown name is not_found.
  // Why it matters: An icon is sharp at every scale of a window, and drawing
  //   an SVG for every frame would be slow.
  //
  // Given
  const WhiteRenderer renderer;
  const gfx::Icon icon = sample_icon();
  const auto without = icon.bitmap(1);
  const ScopedDefault<gfx::VectorIconRenderer> scoped(&renderer);

  // When
  const auto one = icon.bitmap(1);
  const auto two = icon.bitmap(2);
  const auto between = icon.bitmap(1.5F);
  const auto again = gfx::Icon(icon).bitmap(2);
  const auto none = icon.bitmap(0);
  const auto infinite = icon.bitmap(std::numeric_limits<float>::infinity());
  const auto unknown = gfx::Icon::system("No such icon", {16, 16}).bitmap(1);

  // Then
  ASSERT_FALSE(without.has_value());
  EXPECT_EQ(without.error().code, ErrorCode::not_supported);
  ASSERT_TRUE(one.has_value() && two.has_value() && between.has_value());
  EXPECT_EQ((*one)->pixel_width(), 16);
  EXPECT_EQ((*two)->pixel_width(), 32);
  EXPECT_EQ((*between)->pixel_height(), 24);
  EXPECT_EQ((*two)->logical_size(), (gfx::Size{16, 16}));
  EXPECT_EQ(again.value_or(nullptr), *two);
  EXPECT_EQ(none.value_or(nullptr), *one);
  EXPECT_EQ(infinite.value_or(nullptr), *one);
  EXPECT_EQ(renderer.calls(), 3);
  ASSERT_FALSE(unknown.has_value());
  EXPECT_EQ(unknown.error().code, ErrorCode::not_found);
}

TEST(IconTest, AControlDrawsItInThePixelsOfTheScale) {
  // What is tested: Buttons without a label, one with an icon of 16 × 16 and
  //   one with a bitmap of 16 × 16 pixels: their preferred sizes, then drawn
  //   at scale 2, and the preferred size again; the button with the icon,
  //   disabled.
  // Success criteria: The sizes are equal, before and after. The icon is
  //   drawn from 32 × 32 pixels, the bitmap from its 16 × 16, both 16 wide on
  //   the screen; the disabled icon is derived for the scale too.
  // Why it matters: set_icon() took only bitmaps, so that a program had to
  //   write a button of its own for a sharp icon.
  //
  // Given
  const FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const WhiteRenderer renderer;
  const ScopedDefault<gfx::VectorIconRenderer> scoped(&renderer);
  const gfx::Icon icon = sample_icon();
  widgets::Button sharp({0, 0, 60, 40}, "sharp", "", nullptr);
  widgets::Button fixed({0, 0, 60, 40}, "fixed", "", nullptr);
  ASSERT_TRUE(sharp.set_icon(icon).has_value());
  ASSERT_TRUE(fixed.set_icon(*icon.bitmap(1)).has_value());
  const auto drawn = [](View& view) {
    LookDrawing drawing({60, 40});
    drawing.context().scale = 2;
    view.draw(drawing.context());
    return gfx::dump_text(*drawing.finish());
  };

  // When
  const gfx::Size before = sharp.preferred_size();
  const std::string from_icon = drawn(sharp);
  const std::string from_bitmap = drawn(fixed);
  const gfx::Size after = sharp.preferred_size();
  sharp.set_enabled(false);
  const std::string disabled = drawn(sharp);

  // Then
  EXPECT_EQ(before, fixed.preferred_size());
  EXPECT_EQ(after, before);
  EXPECT_NE(from_icon.find("src=[0 0 32 32]"), std::string::npos) << from_icon;
  EXPECT_NE(from_bitmap.find("src=[0 0 16 16]"), std::string::npos);
  const auto target = [](const std::string& dump) {
    const std::size_t at = dump.find("dst=[");
    return at != std::string::npos ? dump.substr(at, dump.find(']', at) - at)
                                   : std::string();
  };
  EXPECT_EQ(target(from_icon), target(from_bitmap));
  EXPECT_NE(disabled.find("src=[0 0 32 32]"), std::string::npos);
  const gfx::Bitmap* pale = sharp.icon_bitmap(IconState::inactive, true);
  ASSERT_NE(pale, nullptr);
  EXPECT_EQ(pale->logical_size(), (gfx::Size{16, 16}));
}

TEST(IconTest, AColumnDrawsItInThePixelsOfTheScale) {
  // What is tested: A bitmap column's field with an icon of 16 × 16, drawn at
  //   scale 2 into 100 × 20; its preferred width; the field given a bitmap.
  // Success criteria: Drawn from 32 × 32 pixels into 16 × 16; as wide as the
  //   16 pixels and the margins of 8. The bitmap replaces the icon.
  // Why it matters: Lists of files show icons, which were blurred on screens
  //   of a higher density.
  //
  // Given
  const WhiteRenderer renderer;
  const ScopedDefault<gfx::VectorIconRenderer> scoped(&renderer);
  widgets::BitmapColumn column("Icon", 100, 20, 200);
  widgets::BitmapField field(sample_icon());
  LookDrawing drawing({100, 20});
  drawing.context().scale = 2;

  // When
  column.draw_field(&field, nullptr, drawing.context(), {0, 0, 100, 20}, {});
  const std::string drawn = gfx::dump_text(*drawing.finish());
  const float width = column.get_preferred_width(&field, nullptr);
  field.set_bitmap(nullptr);

  // Then
  EXPECT_NE(drawn.find("src=[0 0 32 32]"), std::string::npos) << drawn;
  EXPECT_NE(drawn.find("dst=[8 2 24 18]"), std::string::npos) << drawn;
  EXPECT_EQ(width, 16 + 16);
  EXPECT_EQ(field.bitmap_for(2), nullptr);
}

}  // namespace
