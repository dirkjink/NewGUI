/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/layout_utils.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/shape.hpp>
#include <libngui/compat/private/size.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <string>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::compat;
using ngui::test::FixedTextSystem;

TEST(CompatRectTest, CornersInsetsAndOffsetsMoveTheInclusiveEdges) {
  // What is tested: Rect::set_left_top(), set_right_bottom(),
  // set_left_bottom(), set_right_top(), the inset_by(), offset_by() and
  // offset_to() families with a Point and with two floats, in place, as
  // _self and as _copy.
  // Success criteria: Each moves exactly the edges Haiku's BRect moves; the
  // _copy variants leave the original alone, the _self variants return it.
  // Why it matters: The ported ControlLooks compute every bevel and frame
  // with these calls; one wrong edge shifts a whole control by a pixel.
  //
  // Given
  Rect rect(10, 20, 30, 40);

  // When
  rect.set_left_top(Point(1, 2));
  rect.set_right_bottom(Point(11, 12));
  const Rect corners = rect;
  rect.set_left_bottom(Point(3, 14));
  rect.set_right_top(Point(13, 4));

  // Then
  EXPECT_EQ(corners, Rect(1, 2, 11, 12));
  EXPECT_EQ(rect, Rect(3, 4, 13, 14));
  EXPECT_EQ(rect.left_top(), Point(3, 4));
  EXPECT_EQ(rect.right_bottom(), Point(13, 14));
  EXPECT_EQ(rect.left_bottom(), Point(3, 14));
  EXPECT_EQ(rect.right_top(), Point(13, 4));

  // When
  const Rect base(0, 0, 10, 10);
  Rect inset_point = base;
  inset_point.inset_by(Point(1, 2));
  Rect inset_floats = base;
  inset_floats.inset_by(2, 1);
  Rect self_point = base;
  const Rect& self_point_result = self_point.inset_by_self(Point(3, 3));
  Rect self_floats = base;
  const Rect& self_floats_result = self_floats.inset_by_self(-1, -1);

  // Then
  EXPECT_EQ(inset_point, Rect(1, 2, 9, 8));
  EXPECT_EQ(inset_floats, Rect(2, 1, 8, 9));
  EXPECT_EQ(&self_point_result, &self_point);
  EXPECT_EQ(self_point, Rect(3, 3, 7, 7));
  EXPECT_EQ(&self_floats_result, &self_floats);
  EXPECT_EQ(self_floats, Rect(-1, -1, 11, 11));
  EXPECT_EQ(base.inset_by_copy(Point(1, 1)), Rect(1, 1, 9, 9));
  EXPECT_EQ(base.inset_by_copy(4, 0), Rect(4, 0, 6, 10));
  EXPECT_EQ(base, Rect(0, 0, 10, 10));

  // When
  Rect offset_point = base;
  offset_point.offset_by(Point(5, -5));
  Rect offset_floats = base;
  offset_floats.offset_by(-2, 3);
  Rect offset_self_point = base;
  const Rect& offset_self_point_result =
      offset_self_point.offset_by_self(Point(1, 1));
  Rect offset_self_floats = base;
  const Rect& offset_self_floats_result =
      offset_self_floats.offset_by_self(2, 2);

  // Then
  EXPECT_EQ(offset_point, Rect(5, -5, 15, 5));
  EXPECT_EQ(offset_floats, Rect(-2, 3, 8, 13));
  EXPECT_EQ(&offset_self_point_result, &offset_self_point);
  EXPECT_EQ(offset_self_point, Rect(1, 1, 11, 11));
  EXPECT_EQ(&offset_self_floats_result, &offset_self_floats);
  EXPECT_EQ(offset_self_floats, Rect(2, 2, 12, 12));
  EXPECT_EQ(base.offset_by_copy(Point(1, 2)), Rect(1, 2, 11, 12));
  EXPECT_EQ(base.offset_by_copy(3, 4), Rect(3, 4, 13, 14));

  // When
  const Rect wide(5, 6, 25, 16);
  Rect to_point = wide;
  to_point.offset_to(Point(0, 0));
  Rect to_floats = wide;
  to_floats.offset_to(1, 2);
  Rect to_self_point = wide;
  const Rect& to_self_point_result =
      to_self_point.offset_to_self(Point(10, 10));
  Rect to_self_floats = wide;
  const Rect& to_self_floats_result = to_self_floats.offset_to_self(-5, -6);

  // Then
  EXPECT_EQ(to_point, Rect(0, 0, 20, 10));
  EXPECT_EQ(to_floats, Rect(1, 2, 21, 12));
  EXPECT_EQ(&to_self_point_result, &to_self_point);
  EXPECT_EQ(to_self_point, Rect(10, 10, 30, 20));
  EXPECT_EQ(&to_self_floats_result, &to_self_floats);
  EXPECT_EQ(to_self_floats, Rect(-5, -6, 15, 4));
  EXPECT_EQ(wide.offset_to_copy(Point(2, 2)), Rect(2, 2, 22, 12));
  EXPECT_EQ(wide.offset_to_copy(0, 1), Rect(0, 1, 20, 11));
}

TEST(CompatRectTest, ComparisonIntersectionAndContainmentFollowHaiku) {
  // What is tested: Rect::operator==, operator!=, operator& and operator|,
  // intersects() and both contains(), the constructors and the size
  // accessors.
  // Success criteria: Each edge counts for equality; & and | take the
  // inner and outer edges; an invalid rectangle intersects nothing;
  // contains() is inclusive on all four edges; Rect(side) is side pixels
  // wide, Rect(width, height) is width + 1.
  // Why it matters: Haiku's BRect is inclusive, the rest of NewGUI is
  // half-open; the looks rely on Haiku's exact semantics for clipping and
  // hit tests.
  //
  // Given
  const Rect rect(0, 0, 10, 10);

  // Then: equality looks at every edge
  EXPECT_TRUE(rect == Rect(0, 0, 10, 10));
  EXPECT_FALSE(rect != Rect(0, 0, 10, 10));
  EXPECT_TRUE(rect != Rect(1, 0, 10, 10));
  EXPECT_TRUE(rect != Rect(0, 0, 11, 10));
  EXPECT_TRUE(rect != Rect(0, 1, 10, 10));
  EXPECT_TRUE(rect != Rect(0, 0, 10, 11));

  // Then: intersection and union
  EXPECT_EQ(rect & Rect(5, -5, 20, 5), Rect(5, 0, 10, 5));
  EXPECT_EQ(rect | Rect(5, -5, 20, 5), Rect(0, -5, 20, 10));

  // Then: intersects() is inclusive and false for invalid rectangles
  EXPECT_TRUE(rect.intersects(Rect(10, 10, 20, 20)));
  EXPECT_FALSE(rect.intersects(Rect(11, 0, 20, 10)));
  EXPECT_FALSE(rect.intersects(Rect(-10, 0, -1, 10)));
  EXPECT_FALSE(rect.intersects(Rect(0, 11, 10, 20)));
  EXPECT_FALSE(rect.intersects(Rect(0, -10, 10, -1)));
  EXPECT_FALSE(rect.intersects(Rect()));
  EXPECT_FALSE(Rect().intersects(rect));

  // Then: contains() on all four edges
  EXPECT_TRUE(rect.contains(Point(0, 0)));
  EXPECT_TRUE(rect.contains(Point(10, 10)));
  EXPECT_FALSE(rect.contains(Point(-1, 5)));
  EXPECT_FALSE(rect.contains(Point(11, 5)));
  EXPECT_FALSE(rect.contains(Point(5, -1)));
  EXPECT_FALSE(rect.contains(Point(5, 11)));
  EXPECT_TRUE(rect.contains(Rect(0, 0, 10, 10)));
  EXPECT_FALSE(rect.contains(Rect(-1, 0, 10, 10)));
  EXPECT_FALSE(rect.contains(Rect(0, 0, 11, 10)));
  EXPECT_FALSE(rect.contains(Rect(0, -1, 10, 10)));
  EXPECT_FALSE(rect.contains(Rect(0, 0, 10, 11)));

  // Then: constructors and sizes
  EXPECT_FALSE(Rect().is_valid());
  EXPECT_EQ(Rect(5), Rect(0, 0, 4, 4));
  EXPECT_EQ(Rect(5.0F, 3.0F), Rect(0, 0, 5, 3));
  EXPECT_EQ(Rect(Point(1, 2), Point(3, 4)), Rect(1, 2, 3, 4));
  EXPECT_EQ(Rect(Point(1, 2), Size(3, 4)), Rect(1, 2, 4, 6));
  EXPECT_EQ(Rect(0, 0, 2.5F, 1.5F).integer_width(), 3);
  EXPECT_EQ(Rect(0, 0, 2.5F, 1.5F).integer_height(), 2);
  EXPECT_EQ(Rect(0, 0, 4, 2).size(), Size(4, 2));
  Rect set_rect;
  set_rect.set(1, 2, 3, 4);
  EXPECT_EQ(set_rect, Rect(1, 2, 3, 4));
}

TEST(CompatRectTest, PrintToStreamWritesHaikusFormat) {
  // What is tested: Rect::print_to_stream() and Point::print_to_stream().
  // Success criteria: Both write the line Haiku's PrintToStream() writes to
  // standard output.
  // Why it matters: Ported code prints geometry while debugging; the
  // output must read like Haiku's so that it can be compared with it.
  //
  // When
  testing::internal::CaptureStdout();
  Rect(1, 2, 3.5F, 4).print_to_stream();
  Point(1.5F, -2).print_to_stream();
  const std::string output = testing::internal::GetCapturedStdout();

  // Then
  EXPECT_EQ(output,
            "BRect(l:1.0, t:2.0, r:3.5, b:4.0)\n"
            "BPoint(x:1.500000, y:-2.000000)\n");
}

TEST(CompatPointTest, ArithmeticAndConstraintWorkPerAxis) {
  // What is tested: Point's unary minus, +, -, +=, -=, == and !=,
  // constrain_to(), set() and the origin constant.
  // Success criteria: Every operation works on x and y separately;
  // constrain_to() clamps each axis into the inclusive rectangle; points
  // differing in one axis only are unequal.
  // Why it matters: The ported looks move pen positions and arrow tips with
  // these operators.
  //
  // Given
  const Point point(3, -4);

  // Then
  EXPECT_EQ(-point, Point(-3, 4));
  EXPECT_EQ(point + Point(1, 1), Point(4, -3));
  EXPECT_EQ(point - Point(1, 1), Point(2, -5));
  Point sum = point;
  sum += Point(2, 2);
  EXPECT_EQ(sum, Point(5, -2));
  Point difference = point;
  difference -= Point(2, 2);
  EXPECT_EQ(difference, Point(1, -6));
  EXPECT_TRUE(point != Point(3, 4));
  EXPECT_TRUE(point != Point(2, -4));
  EXPECT_FALSE(point != Point(3, -4));
  EXPECT_FALSE(point == Point(3, 4));
  EXPECT_EQ(origin, Point());

  // When
  Point below = Point(-5, 20);
  below.constrain_to(Rect(0, 0, 10, 10));
  Point inside = Point(4, 6);
  inside.constrain_to(Rect(0, 0, 10, 10));
  Point above = Point(15, -3);
  above.constrain_to(Rect(0, 0, 10, 10));
  Point set_point;
  set_point.set(7, 8);

  // Then
  EXPECT_EQ(below, Point(0, 10));
  EXPECT_EQ(inside, Point(4, 6));
  EXPECT_EQ(above, Point(10, 0));
  EXPECT_EQ(set_point, Point(7, 8));
}

TEST(CompatSizeTest, UnsetSizesAndComparisonFollowBSize) {
  // What is tested: Size's default constructor, set(), set_width(),
  // set_height(), the integer accessors, is_width_set(), is_height_set(),
  // == and !=.
  // Success criteria: A default Size is unset in both axes; setting one axis
  // sets only that one; the integer accessors truncate.
  // Why it matters: The ported layout code tells unset sizes from real ones
  // by these accessors, as Haiku's BSize does.
  //
  // Given
  Size size;

  // Then
  EXPECT_FALSE(size.is_width_set());
  EXPECT_FALSE(size.is_height_set());

  // When
  size.set_width(4.7F);

  // Then
  EXPECT_TRUE(size.is_width_set());
  EXPECT_FALSE(size.is_height_set());
  EXPECT_EQ(size.integer_width(), 4);

  // When
  size.set_height(2.2F);

  // Then
  EXPECT_TRUE(size.is_height_set());
  EXPECT_EQ(size.integer_height(), 2);

  // When
  size.set(1, 2);

  // Then
  EXPECT_TRUE(size == Size(1, 2));
  EXPECT_FALSE(size != Size(1, 2));
  EXPECT_TRUE(size != Size(1, 3));
  EXPECT_TRUE(size != Size(2, 2));
}

TEST(CompatShapeTest, FiguresFollowAggsPathSemantics) {
  // What is tested: Shape::move_to(), line_to(), close() and clear().
  // Success criteria: A move after a move replaces its point; a line
  // without a figure starts at the origin; a line after close() starts a
  // new figure at the start of the closed one; close() without figures and
  // clear() leave no figures.
  // Why it matters: The looks draw arrows and check marks as shapes; a
  // wrong start point draws a stray line across the control.
  //
  // Given
  Shape shape;

  // When
  shape.close();

  // Then
  EXPECT_TRUE(shape.figures().empty());

  // When
  shape.line_to(Point(5, 5));

  // Then
  ASSERT_EQ(shape.figures().size(), 1U);
  EXPECT_EQ(shape.figures()[0].points.front(), Point(0, 0));

  // When
  shape.move_to(Point(1, 1));
  shape.move_to(Point(2, 2));
  shape.line_to(Point(4, 2));
  shape.close();
  shape.line_to(Point(2, 6));
  shape.move_to(Point(9, 9));
  shape.close();
  shape.move_to(Point(8, 8));

  // Then
  ASSERT_EQ(shape.figures().size(), 5U);
  EXPECT_EQ(shape.figures()[1].points.size(), 2U);
  EXPECT_EQ(shape.figures()[1].points.front(), Point(2, 2));
  EXPECT_TRUE(shape.figures()[1].closed);
  EXPECT_EQ(shape.figures()[2].points.front(), Point(2, 2));
  EXPECT_EQ(shape.figures()[2].points.back(), Point(2, 6));
  EXPECT_TRUE(shape.figures()[3].closed);
  EXPECT_EQ(shape.figures()[4].points.front(), Point(8, 8));

  // When
  shape.clear();

  // Then
  EXPECT_TRUE(shape.figures().empty());
}

TEST(CompatRegionTest, InclusiveRectanglesRoundTripThroughTheRegion) {
  // What is tested: Region's constructor, set(), include(), exclude(),
  // make_empty(), count_rects(), rect_at(), frame() and to_int_rect().
  // Success criteria: An inclusive rectangle goes in and comes out the same;
  // fractional edges round outward; invalid rectangles and indices out of
  // range give empty results; huge rectangles are clamped, not undefined.
  // Why it matters: The looks clip with regions built from inclusive
  // BRects; an off-by-one leaves or erases a pixel line.
  //
  // Given
  Region region(Rect(0, 0, 9, 9));

  // Then
  EXPECT_EQ(region.count_rects(), 1);
  EXPECT_EQ(region.rect_at(0), Rect(0, 0, 9, 9));
  EXPECT_EQ(region.frame(), Rect(0, 0, 9, 9));
  EXPECT_FALSE(region.rect_at(-1).is_valid());
  EXPECT_FALSE(region.rect_at(1).is_valid());

  // When
  region.include(Rect(20, 0, 29, 9));
  region.exclude(Rect(0, 0, 9, 4));

  // Then
  EXPECT_EQ(region.frame(), Rect(0, 0, 29, 9));
  EXPECT_FALSE(region.region().contains(gfx::Point{5, 2}));
  EXPECT_TRUE(region.region().contains(gfx::Point{5, 7}));

  // When
  region.make_empty();

  // Then
  EXPECT_EQ(region.count_rects(), 0);
  EXPECT_FALSE(region.frame().is_valid());

  // When
  region.set(Rect(0.5F, 0.5F, 2.5F, 2.5F));

  // Then
  EXPECT_EQ(region.frame(), Rect(0, 0, 3, 3));
  const gfx::IntRect none = Region::to_int_rect(Rect());
  EXPECT_EQ(none.x1 - none.x0, 0);
  const gfx::IntRect huge =
      Region::to_int_rect(Rect(-1e20F, -1e20F, 1e20F, 1e20F));
  EXPECT_EQ(huge.x0, -(1 << 30));
  EXPECT_EQ(huge.y1, (1 << 30) + 1);
}

TEST(CompatLayoutUtilsTest, AlignmentPlacesTheSizeInTheFrame) {
  // What is tested: relative_horizontal(), relative_vertical(),
  // LayoutUtils::align_in_frame() and LayoutUtils::align_on_rect().
  // Success criteria: Each alignment maps to Haiku's relative value; a
  // frame larger than the size shrinks to it at the aligned position unless
  // the alignment uses the full width or height; a smaller frame stays.
  // Why it matters: The looks place labels and icons in their frames with
  // these helpers.
  //
  // Given
  using layout::Alignment;
  using layout::HorizontalAlignment;
  using layout::VerticalAlignment;
  const Rect frame(0, 0, 100, 50);

  // Then: the relative values
  EXPECT_EQ(relative_horizontal({.horizontal = HorizontalAlignment::left}), 0);
  EXPECT_EQ(relative_horizontal({.horizontal = HorizontalAlignment::right}), 1);
  EXPECT_EQ(relative_horizontal({.horizontal = HorizontalAlignment::center}),
            0.5F);
  EXPECT_EQ(relative_horizontal({.horizontal = HorizontalAlignment::unset}),
            -1);
  EXPECT_EQ(
      relative_horizontal({.horizontal = HorizontalAlignment::use_full_width}),
      -2);
  EXPECT_EQ(relative_vertical({.vertical = VerticalAlignment::top}), 0);
  EXPECT_EQ(relative_vertical({.vertical = VerticalAlignment::bottom}), 1);
  EXPECT_EQ(relative_vertical({.vertical = VerticalAlignment::middle}), 0.5F);
  EXPECT_EQ(relative_vertical({.vertical = VerticalAlignment::unset}), -1);
  EXPECT_EQ(relative_vertical({.vertical = VerticalAlignment::use_full_height}),
            -2);

  // Then: align_in_frame()
  EXPECT_EQ(
      LayoutUtils::align_in_frame(frame, Size(20, 10),
                                  {.horizontal = HorizontalAlignment::right,
                                   .vertical = VerticalAlignment::middle}),
      Rect(80, 20, 100, 30));
  EXPECT_EQ(LayoutUtils::align_in_frame(
                frame, Size(20, 10),
                {.horizontal = HorizontalAlignment::use_full_width,
                 .vertical = VerticalAlignment::use_full_height}),
            frame);
  EXPECT_EQ(
      LayoutUtils::align_in_frame(frame, Size(200, 100),
                                  {.horizontal = HorizontalAlignment::center,
                                   .vertical = VerticalAlignment::bottom}),
      frame);

  // Then: align_on_rect()
  EXPECT_EQ(
      LayoutUtils::align_on_rect(frame, Size(20, 10),
                                 {.horizontal = HorizontalAlignment::center,
                                  .vertical = VerticalAlignment::bottom}),
      Rect(40, 40, 60, 50));
}

TEST(CompatFontTest, MetricsScaleFromTheRoleOrComeFromTheSpec) {
  // What is tested: Font's constructors, size(), set_size(),
  // false_bold_width(), set_false_bold_width(), role(), text(), scale(),
  // string_width(), get_height(), truncate_string() and shape().
  // Success criteria: A role font at twice the role's size measures twice
  // as wide and high; a FontSpec font measures at its own size with scale
  // 1; sizes of 0 and negative bold widths are ignored or clamped; a
  // default Font measures nothing; null strings count as empty.
  // Why it matters: The looks size labels with BFont; a wrong scale cuts
  // or overlaps text in every ported control.
  //
  // Given
  const FixedTextSystem text;
  Font role_font(text, text::FontRole::plain);

  // When
  role_font.set_size(24);
  role_font.set_size(0);
  role_font.set_false_bold_width(-1);

  // Then
  EXPECT_EQ(role_font.size(), 24);
  EXPECT_EQ(role_font.false_bold_width(), 0);
  EXPECT_EQ(role_font.role(), text::FontRole::plain);
  EXPECT_EQ(&role_font.text(), &text);
  EXPECT_EQ(role_font.scale(), 2);
  EXPECT_EQ(role_font.string_width("abc"), 42);
  EXPECT_EQ(role_font.string_width(nullptr), 0);
  FontHeight height{.ascent = 0, .descent = 0, .leading = 0};
  role_font.get_height(&height);
  EXPECT_EQ(height.ascent, 18);
  EXPECT_EQ(height.descent, 6);
  EXPECT_EQ(height.leading, 2);
  const text::ShapedText shaped = role_font.shape("ab");
  EXPECT_EQ(shaped.advance, 28);
  ASSERT_EQ(shaped.positions.size(), 2U);
  EXPECT_EQ(shaped.positions[1].x, 14);
  EXPECT_TRUE(role_font.shape(nullptr).glyphs.empty());
  std::string truncated = "abcdef";
  role_font.truncate_string(&truncated, text::TruncationMode::end, 28);
  EXPECT_EQ(truncated, "ab");

  // Given
  Font spec_font(text,
                 text::FontSpec{.font = {}, .size = 12, .false_bold_width = 1});

  // When
  spec_font.set_size(12);
  spec_font.set_false_bold_width(0.5F);

  // Then
  EXPECT_EQ(spec_font.scale(), 1);
  EXPECT_EQ(spec_font.false_bold_width(), 0.5F);
  EXPECT_EQ(spec_font.string_width("abc"), 21);
  EXPECT_EQ(spec_font.string_width(nullptr), 0);
  spec_font.get_height(&height);
  EXPECT_EQ(height.ascent, 9);
  EXPECT_EQ(spec_font.shape("abc").glyphs.size(), 3U);
  std::string spec_truncated = "abcdef";
  spec_font.truncate_string(&spec_truncated, text::TruncationMode::end, 14);
  EXPECT_EQ(spec_truncated, "ab");

  // Given
  const Font no_font;

  // Then
  EXPECT_EQ(no_font.size(), 0);
  EXPECT_EQ(no_font.scale(), 1);
  EXPECT_EQ(no_font.string_width("abc"), 0);
  no_font.get_height(&height);
  EXPECT_EQ(height.ascent, 0);
  EXPECT_TRUE(no_font.shape("abc").glyphs.empty());
  std::string untouched = "abc";
  no_font.truncate_string(&untouched, text::TruncationMode::end, 1);
  EXPECT_EQ(untouched, "abc");
}

TEST(CompatColorTest, RgbColorsAreSetAndCompareByEveryComponent) {
  // What is tested: An RgbColor set with set_to() to 10, 20, 30 and the
  // default alpha, compared with make_color() of the same components and
  // with colors that differ in one component at a time.
  // Success criteria: set_to() returns the color itself with alpha 255;
  // it equals make_color(10, 20, 30); a change of any one component makes
  // it unequal.
  // Why it matters: Ported Haiku code compares rgb_color values to skip
  // redrawing what did not change; a component left out would keep an old
  // color on screen.
  //
  // Given
  compat::RgbColor color{};

  // When
  const compat::RgbColor& set = color.set_to(10, 20, 30);

  // Then
  EXPECT_EQ(&set, &color);
  EXPECT_EQ(color.alpha, 255);
  EXPECT_TRUE(color == compat::make_color(10, 20, 30));
  EXPECT_FALSE(color == compat::make_color(11, 20, 30));
  EXPECT_FALSE(color == compat::make_color(10, 21, 30));
  EXPECT_FALSE(color == compat::make_color(10, 20, 31));
  EXPECT_FALSE(color == compat::make_color(10, 20, 30, 254));
}

}  // namespace
