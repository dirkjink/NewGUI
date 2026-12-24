/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// gfx::Icon: a vector icon drawn for the scale of the window, by itself, in a
// control, in a column and before the text of a row, and by file type.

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
#include <libngui/look/control_look.hpp>
#include <libngui/mime_type.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/string_item.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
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

TEST(IconTest, ARowAndAFieldDrawItBeforeTheirText) {
  // What is tested: With the fixed text system (7 per byte) and an icon of
  //   16 × 16, at scale 2: a string column's field "Apple" with the icon,
  //   drawn into 100 × 20, and its preferred width; the same field drawn into
  //   20 × 20; a list item "Apple" with the icon, updated and drawn into
  //   100 × 20, then without the icon, updated again.
  // Success criteria: Both draw the icon from 32 × 32 pixels, vertically
  //   centered, the field's a margin (8) from the left, and the text to its
  //   right. The field wants the icon, the text (35) and three margins; in 20
  //   pixels it draws nothing. The item is wider by the icon and the look's
  //   label spacing and at least 18 high; without the icon it is as before.
  // Why it matters: The gallery and the demo each wrote a list item and a
  //   column of their own to show names with icons.
  //
  // Given
  const FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const WhiteRenderer renderer;
  const ScopedDefault<gfx::VectorIconRenderer> scoped(&renderer);
  View owner("owner");
  widgets::StringColumn column("Name", 100, 10, 200);
  widgets::StringField field("Apple", sample_icon());
  widgets::StringItem item("Apple");
  item.update(&owner, text, nullptr);
  const gfx::Size plain{item.width(), item.height()};
  const float spacing = owner.look().default_label_spacing(text);
  const auto drawn = [](gfx::Size size, const auto& draw) {
    LookDrawing drawing(size);
    drawing.context().scale = 2;
    draw(drawing.context(), gfx::Rect::from_size({0, 0}, size));
    return gfx::dump_text(*drawing.finish());
  };
  const auto draw_field = [&](look::DrawContext& context, gfx::Rect rect) {
    column.draw_field(&field, nullptr, context, rect, {});
  };

  // When
  const std::string from_field = drawn({100, 20}, draw_field);
  const std::string from_narrow = drawn({20, 20}, draw_field);
  const float field_width = column.get_preferred_width(&field, nullptr);
  item.set_icon(sample_icon());
  item.update(&owner, text, nullptr);
  const gfx::Size with_icon{item.width(), item.height()};
  const std::string from_item =
      drawn({100, 20}, [&](look::DrawContext& context, gfx::Rect rect) {
        item.draw_item(&owner, context, rect, {}, false);
      });
  item.set_icon(std::nullopt);
  item.update(&owner, text, nullptr);

  // Then
  EXPECT_NE(from_field.find("src=[0 0 32 32]"), std::string::npos);
  EXPECT_NE(from_field.find("dst=[8 2 24 18]"), std::string::npos)
      << from_field;
  EXPECT_NE(from_field.find("origin=(32 "), std::string::npos) << from_field;
  EXPECT_EQ(field_width, 16 + 35 + (3 * 8));
  EXPECT_EQ(from_narrow.find("DrawImage"), std::string::npos) << from_narrow;
  EXPECT_EQ(from_narrow.find("DrawGlyphRun"), std::string::npos);
  EXPECT_NE(from_item.find("src=[0 0 32 32]"), std::string::npos);
  EXPECT_NE(from_item.find("DrawGlyphRun"), std::string::npos);
  EXPECT_EQ(with_icon.w, plain.w + 16 + spacing);
  EXPECT_GE(with_icon.h, 18);
  EXPECT_EQ(item.width(), plain.w);
  EXPECT_EQ(item.height(), plain.h);
}

TEST(IconTest, AFileTypeGivesItsIconOrItsSupertypes) {
  // What is tested: icon_name() of image, image/png and a type the database
  //   does not know; Icon::of_type() of the first two and of the unknown one,
  //   with a directory that has File_Image_1.svg only; of application/pdf,
  //   whose own icon is not there.
  // Success criteria: image has File_Image_1, image/png and the unknown type
  //   none. The images' icons are drawn, image/png with its supertype's; the
  //   others are not_found.
  // Why it matters: A list of files shows an icon for every type Haiku knows,
  //   sharp at every scale, as Tracker does.
  //
  // Given
  const std::filesystem::path directory =
      std::filesystem::path(::testing::TempDir()) / "ngui-icon-of-type";
  std::filesystem::create_directories(directory);
  std::ofstream(directory / "File_Image_1.svg") << "<svg/>";
  const std::filesystem::path before = gfx::IconUtils::system_icon_directory();
  gfx::IconUtils::set_system_icon_directory(directory);
  const WhiteRenderer renderer;
  const ScopedDefault<gfx::VectorIconRenderer> scoped(&renderer);
  const MimeType image("image");
  const MimeType png("image/png");
  const MimeType unknown("application/x-unknown");

  // When
  const auto own = gfx::Icon::of_type(image, {16, 16}).bitmap(1);
  const auto supers = gfx::Icon::of_type(png, {16, 16}).bitmap(1);
  const auto none = gfx::Icon::of_type(unknown, {16, 16}).bitmap(1);
  const auto missing =
      gfx::Icon::of_type(MimeType("application/pdf"), {16, 16}).bitmap(1);
  gfx::IconUtils::set_system_icon_directory(before);
  std::filesystem::remove_all(directory);

  // Then
  EXPECT_EQ(image.icon_name(), "File_Image_1");
  EXPECT_TRUE(png.icon_name().empty());
  EXPECT_TRUE(unknown.icon_name().empty());
  EXPECT_TRUE(own.has_value());
  EXPECT_TRUE(supers.has_value());
  ASSERT_FALSE(none.has_value());
  EXPECT_EQ(none.error().code, ErrorCode::not_found);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::not_found);
}

}  // namespace
