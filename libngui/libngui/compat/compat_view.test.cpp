/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/compat/private/compat_view.hpp>

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/shape.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::compat;
using ngui::test::FixedTextSystem;

// The dump of what \a draw records through a CompatView on a 20 × 20 Canvas.
template <typename Draw>
std::string recorded(Draw draw) {
  gfx::Canvas canvas({0, 0, 20, 20});
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  look::DrawContext context = {.canvas = canvas,
                               .caps = caps,
                               .palette = look::Palette::get_default(),
                               .text = text,
                               .scale = 1};
  {
    CompatView view(context);
    draw(view);
  }
  return gfx::dump_text(*canvas.finish());
}

TEST(CompatViewTest, RectanglesAndLinesBecomeHalfOpen) {
  // What is tested: fill_rect, stroke_line and a line array with Haiku's
  // inclusive coordinates, recorded through the compatibility layer.
  // Success criteria: Rect(0, 0, 9, 9) becomes [0, 10) × [0, 10); lines go
  // through the pixel centers with square caps and width 1, each line of an
  // array in its own color, the array as one DrawLines.
  // Why it matters: These are the conversions of specification 17.1 and
  // 17.2; the bevels of the BeOS look are made of exactly these calls
  // (270 AddLine calls in Haiku's BeControlLook).
  //
  // When
  const std::string dump = recorded([](CompatView& view) {
    view.set_high_color(255, 0, 0);
    view.fill_rect(Rect(0, 0, 9, 9));
    view.stroke_line(Point(0, 12), Point(9, 12));
    view.begin_line_array(2);
    view.add_line(Point(0, 14), Point(9, 14), make_color(0, 0, 255));
    view.add_line(Point(0, 15), Point(0, 19), make_color(0, 255, 0));
    view.end_line_array();
  });

  // Then
  EXPECT_EQ(
      dump,
      "DisplayList bounds=[0 0 20 20] ops=3\n"
      "clip [0 0 20 20]\n"
      "FillRect rect=[0 0 10 10] color=(1 0 0 1) width=1 cap=Butt join=Miter "
      "aa=1\n"
      "DrawLines width=1 cap=Square line=(0.5 12.5)->(9.5 12.5):(1 0 0 1)\n"
      "DrawLines width=1 cap=Square line=(0.5 14.5)->(9.5 14.5):(0 0 1 1)"
      " line=(0.5 15.5)->(0.5 19.5):(0 1 0 1)\n");
}

TEST(CompatViewTest, StateIsPushedAndPopped) {
  // What is tested: push_state(), clip_to_rect() and set_high_color() inside,
  // pop_state(), and stroke_arc() after it.
  // Success criteria: Inside, the clip is Rect(0, 0, 4, 4) as [0, 5) and
  // the color is blue; after pop_state() the full clip and red are back; the
  // arc's angles are negated, as Haiku's run counterclockwise.
  // Why it matters: The looks bracket every part with push_state() and
  // pop_state() (21 times in BeControlLook); state must not leak out.
  //
  // When
  const std::string dump = recorded([](CompatView& view) {
    view.set_high_color(255, 0, 0);
    view.push_state();
    view.clip_to_rect(Rect(0, 0, 4, 4));
    view.set_high_color(0, 0, 255);
    view.fill_ellipse(Rect(0, 0, 9, 9));
    view.pop_state();
    view.stroke_arc(Rect(0, 0, 9, 9), 0, 90);
  });

  // Then
  EXPECT_EQ(dump,
            "DisplayList bounds=[0 0 20 20] ops=2\n"
            "clip [0 0 5 5]\n"
            "FillEllipse rect=[0 0 10 10] color=(0 0 1 1) width=1 cap=Butt "
            "join=Miter aa=1\n"
            "clip [0 0 20 20]\n"
            "StrokeArc oval=[0 0 10 10] start=0 sweep=-90 color=(1 0 0 1) "
            "width=1 cap=Butt"
            " join=Miter aa=1\n");
}

TEST(CompatViewTest, ColorsComeFromThePalette) {
  // What is tested: ui_color() for the panel background, tint_color() of it,
  // and B_SOLID_LOW with a low color.
  // Success criteria: The panel color is 216, B_DARKEN_1_TINT makes it 184
  // exactly as Haiku; B_SOLID_LOW fills with the low color.
  // Why it matters: The looks take every color from ui_color() and
  // tint_color() (specification 18.1, L3); through the layer they come
  // from the palette of the DrawContext.
  //
  // Given
  RgbColor panel{};
  RgbColor darker{};

  // When
  const std::string dump = recorded([&](CompatView& view) {
    panel = view.ui_color(look::ColorRole::panel_background);
    darker = tint_color(panel, look::darken1_tint);
    view.set_low_color(darker);
    view.fill_rect(Rect(0, 0, 0, 0), Pattern::solid_low);
  });

  // Then
  EXPECT_EQ(panel, make_color(216, 216, 216));
  EXPECT_EQ(darker, make_color(184, 184, 184));
  EXPECT_NE(dump.find("FillRect rect=[0 0 1 1] color=(0.722 0.722 0.722 1)"),
            std::string::npos)
      << dump;
}

TEST(CompatViewTest, TextGoesThroughTheTextSystem) {
  // What is tested: string_width() and draw_string() with the plain font and
  // with the font enlarged to 24, and truncate_string().
  // Success criteria: Widths and glyph positions scale with the font size;
  // the run is drawn at the baseline point; truncation keeps what fits.
  // Why it matters: Labels are drawn and measured through the text
  // subsystem (specification 17.2); a look must not compute metrics of its
  // own.
  //
  // When
  float plain_width = 0;
  float large_width = 0;
  std::string truncated = "Label";
  const std::string dump = recorded([&](CompatView& view) {
    plain_width = view.string_width("OK");
    // Any Font to copy the view's font into; get_font() overwrites it.
    static const FixedTextSystem other;
    compat::Font large(other);
    view.get_font(&large);
    large.set_size(24);
    view.set_font(&large);
    large_width = view.string_width("OK");
    large.truncate_string(&truncated, text::TruncationMode::end, 3 * 14.0F);
    view.draw_string("OK", Point(2, 15));
  });

  // Then
  EXPECT_EQ(plain_width, 14);
  EXPECT_EQ(large_width, 28);
  EXPECT_EQ(truncated, "Lab");
  EXPECT_NE(
      dump.find("DrawGlyphRun font=1 size=24 origin=(2 15) color=(0 0 0 1)"
                " glyphs=79@(0 0),75@(14 0)"),
      std::string::npos)
      << dump;
}

TEST(CompatViewTest, CoordinatesAreRoundedLikeHaikus) {
  // What is tested: fill_rect() and fill_triangle() with fractional
  // coordinates, without and with B_SUBPIXEL_PRECISE.
  // Success criteria: Without the flag, the coordinates are rounded down
  // to whole pixels first: Rect(0.6, 0.6, 9.4, 9.4) fills [0, 10) and a
  // triangle point (2.5, 0.5) goes through the center of pixel (2, 0); with
  // the flag they are taken as they are.
  // Why it matters: Haiku's app_server rounds this way unless a view asks
  // for subpixel precision (Painter::_Align()); the BeOS look relies on
  // both, e.g. for the pop-up marker.
  //
  // When
  const std::string dump = recorded([](CompatView& view) {
    view.fill_rect(Rect(0.6F, 0.6F, 9.4F, 9.4F));
    view.fill_triangle(Point(2.5F, 0.5F), Point(4, 0), Point(3, 2));
    view.set_flags(CompatViewFlag::subpixel_precise);
    view.fill_rect(Rect(0.5F, 0.5F, 9.5F, 9.5F));
    view.fill_triangle(Point(2.5F, 0.5F), Point(4, 0), Point(3, 2));
  });

  // Then
  EXPECT_EQ(
      dump,
      "DisplayList bounds=[0 0 20 20] ops=4\n"
      "clip [0 0 20 20]\n"
      "FillRect rect=[0 0 10 10] color=(0 0 0 1) width=1 cap=Butt join=Miter "
      "aa=1\n"
      "FillConvexPolygon points=(2.5 0.5)(4.5 0.5)(3.5 2.5) color=(0 0 0 1) "
      "width=1"
      " cap=Butt join=Miter aa=1\n"
      "FillRect rect=[0.5 0.5 10.5 10.5] color=(0 0 0 1) width=1 cap=Butt "
      "join=Miter"
      " aa=1\n"
      "FillConvexPolygon points=(3 1)(4.5 0.5)(3.5 2.5) color=(0 0 0 1) width=1"
      " cap=Butt join=Miter aa=1\n");
}

TEST(CompatViewTest, BRectKeepsHaikusSemantics) {
  // What is tested: The ported Rect: width, integer width, inset, and the
  // conversions from_rect() and Region::to_int_rect(), also of the largest
  // Rect.
  // Success criteria: Rect(0, 0, 9, 9) has width() 9 and integer_width() 9
  // as in Haiku, covers 10 pixels after from_rect(), and the region of it
  // is IntRect{0, 0, 10, 10}; an invalid Rect gives an empty region; the
  // largest Rect of floats (the looks' update rectangle) is kept within
  // ±2^30 instead of overflowing int (undefined behavior).
  // Why it matters: The ported look code computes with these semantics on
  // every line; the layer converts only when drawing (specification 17.1).
  //
  // Given
  const Rect rect(0, 0, 9, 9);

  // When / Then
  EXPECT_EQ(rect.width(), 9);
  EXPECT_EQ(rect.integer_width(), 9);
  EXPECT_EQ(rect.inset_by_copy(1, 1), Rect(1, 1, 8, 8));
  EXPECT_EQ(from_rect(rect), (gfx::Rect{0, 0, 10, 10}));
  EXPECT_EQ(Region::to_int_rect(rect), (gfx::IntRect{0, 0, 10, 10}));
  EXPECT_EQ(Region::to_int_rect(Rect()), (gfx::IntRect{0, 0, 0, 0}));
  const float largest = std::numeric_limits<float>::max();
  EXPECT_EQ(
      Region::to_int_rect(Rect(-largest, -largest, largest, largest)),
      (gfx::IntRect{-(1 << 30), -(1 << 30), (1 << 30) + 1, (1 << 30) + 1}));
  EXPECT_EQ(Region(rect).frame(), rect);
  EXPECT_EQ(pixel_center(Point(3, 4)), (gfx::Point{3.5F, 4.5F}));
}

TEST(CompatViewTest, GradientsAreSampledLikeHaikus) {
  // What is tested: BGradientLinear (stops added out of order, one
  // recolored, one out of range) and fill_rect(), fill_ellipse() with it: a
  // vertical gradient from row 2 to row 11, a horizontal one, an empty one
  // and one with a single stop.
  // Success criteria: The stops are sorted by offset (AddColor returns
  // index 0 for the second, smaller offset) and an offset beyond 255 is
  // refused (-1). The vertical rectangle runs from half a pixel above row
  // 2 to half a pixel below row 11; the ellipse takes the points as they
  // are; offsets become 0 to 1. Without stops nothing is drawn, with one
  // its color fills.
  // Why it matters: Haiku's app_server fills a vertical gradient with one
  // color per row from the start row to the end row
  // (Painter::FillRectVerticalGradient()); a gradient sampled at pixel
  // centers hits those colors only with these points. Every bevel of the
  // Haiku look is such a gradient.
  //
  // Given
  GradientLinear gradient;
  const std::int32_t second = gradient.add_color(make_color(0, 0, 255), 255);
  const std::int32_t first = gradient.add_color(make_color(255, 0, 0), 0);
  const std::int32_t refused = gradient.add_color(make_color(0, 255, 0), 256);
  const bool recolored = gradient.set_color(1, make_color(0, 255, 0));
  gradient.set_start(Point(2, 2));
  gradient.set_end(Point(2, 11));
  GradientLinear horizontal = gradient;
  horizontal.set_end(Point(11, 2));
  GradientLinear empty;
  GradientLinear single;
  single.add_color(make_color(0, 0, 255), 128);

  // When
  const std::string dump = recorded([&](CompatView& view) {
    view.fill_rect(Rect(2, 2, 11, 11), gradient);
    view.fill_ellipse(Rect(2, 2, 11, 11), horizontal);
    view.fill_rect(Rect(0, 0, 1, 1), empty);
    view.fill_rect(Rect(0, 0, 1, 1), single);
  });

  // Then
  EXPECT_EQ(second, 0);
  EXPECT_EQ(first, 0);
  EXPECT_EQ(refused, -1);
  EXPECT_TRUE(recolored);
  EXPECT_EQ(gradient.count_color_stops(), 2);
  EXPECT_EQ(dump,
            "DisplayList bounds=[0 0 20 20] ops=3\n"
            "clip [0 0 20 20]\n"
            "FillRect rect=[2 2 12 12] color=(0 0 0 1) width=1 cap=Butt "
            "join=Miter aa=1"
            " gradient=(2 1.5)->(2 11.5) stop=0:(1 0 0 1) stop=1:(0 1 0 1)\n"
            "FillEllipse rect=[2 2 12 12] color=(0 0 0 1) width=1 cap=Butt "
            "join=Miter aa=1"
            " gradient=(2 2)->(11 2) stop=0:(1 0 0 1) stop=1:(0 1 0 1)\n"
            "FillRect rect=[0 0 2 2] color=(0 0 1 1) width=1 cap=Butt "
            "join=Miter aa=1\n");
}

TEST(CompatViewTest, ShapesAndRoundRectsAreDrawnLikeHaikus) {
  // What is tested: A closed triangle shape stroked and filled at pen
  // location (1, 1), filled with a gradient, an open shape whose second
  // move_to replaces the first, and stroke_round_rect() of Rect(2, 2, 11, 11)
  // with radius 3 at pen size 1 and 2.
  // Success criteria: The shape's points move with the pen and are not
  // rounded; stroked it is a closed polyline, filled a convex polygon;
  // the gradient of a shape does not move. The open shape starts at the
  // replaced point. The round rectangle at pen size 1 lies on the pixel
  // edges [2, 12) with radius 3.5 at its outer edge; at pen size 2 its
  // stroke is centered on the corners 2 and 11, [1, 12) with radius 4.
  // Why it matters: Haiku offsets shapes by the pen location and strokes
  // round rectangles on the pixel centers (ServerWindow, Painter); the
  // Haiku look draws its slider triangles and arrows as shapes and the
  // default button's ring as a round rectangle.
  //
  // Given
  Shape triangle;
  triangle.move_to(Point(0.5F, 8.5F));
  triangle.line_to(Point(8.5F, 8.5F));
  triangle.line_to(Point(4.5F, 0.5F));
  triangle.close();
  Shape open;
  open.move_to(Point(9, 9));
  open.move_to(Point(0, 0));
  open.line_to(Point(5, 0));
  GradientLinear gradient;
  gradient.add_color(make_color(255, 0, 0), 0);
  gradient.add_color(make_color(0, 0, 255), 255);
  gradient.set_start(Point(0, 0));
  gradient.set_end(Point(0, 8));

  // When
  const std::string dump = recorded([&](CompatView& view) {
    view.move_pen_to(Point(1, 1));
    view.stroke_shape(&triangle);
    view.fill_shape(&triangle);
    view.fill_shape(&triangle, gradient);
    view.move_pen_to(origin);
    view.stroke_shape(&open);
    view.stroke_round_rect(Rect(2, 2, 11, 11), 3, 3);
    view.set_pen_size(2);
    view.stroke_round_rect(Rect(2, 2, 11, 11), 3, 3);
  });

  // Then
  EXPECT_EQ(
      dump,
      "DisplayList bounds=[0 0 20 20] ops=6\n"
      "clip [0 0 20 20]\n"
      "StrokePolyline points=(1.5 9.5)(9.5 9.5)(5.5 1.5) closed=1 color=(0 0 0 "
      "1)"
      " width=1 cap=Butt join=Miter aa=1\n"
      "FillConvexPolygon points=(1.5 9.5)(9.5 9.5)(5.5 1.5) color=(0 0 0 1) "
      "width=1"
      " cap=Butt join=Miter aa=1\n"
      "FillConvexPolygon points=(1.5 9.5)(9.5 9.5)(5.5 1.5) color=(0 0 0 1) "
      "width=1"
      " cap=Butt join=Miter aa=1 gradient=(0 0)->(0 8) stop=0:(1 0 0 1)"
      " stop=1:(0 0 1 1)\n"
      "StrokePolyline points=(0 0)(5 0) closed=0 color=(0 0 0 1) width=1 "
      "cap=Butt"
      " join=Miter aa=1\n"
      "StrokeRRect rrect=[2 2 12 12] radii=(3.5 3.5 3.5 3.5) color=(0 0 0 1) "
      "width=1"
      " cap=Butt join=Miter aa=1\n"
      "StrokeRRect rrect=[1 1 12 12] radii=(4 4 4 4) color=(0 0 0 1) width=2"
      " cap=Butt join=Miter aa=1\n");
}

TEST(CompatViewTest, EmptyAndMissingArgumentsDrawNothing) {
  // What is tested: The CompatView calls with what the ported looks may
  // pass at the edges: pop_state() without push_state(), push_state() without
  // pop_state() before the view ends, set_font() and get_font() with nullptr,
  // add_line() outside a line array, an empty line array, a gradient with
  // six stops and one with an infinite end, shapes with too few points,
  // nullptr shapes, regions, strings, bitmaps and an unknown bitmap, the
  // low color, the pen location, stroke_line() from the pen and
  // B_OP_INVERT.
  // Success criteria: Nothing is drawn for what is missing or too short;
  // the gradient keeps its first four stops, the infinite one draws
  // nothing; stroke_line(end) starts at the pen; the canvas saves of an
  // open push_state() are restored (the clip after the view is the full
  // one); the drawing mode reads back as set.
  // Why it matters: Haiku's BView ignores these calls the same way; a look
  // that hits one must neither crash nor draw garbage, and an unbalanced
  // push_state() must not leave its clip on the window's canvas.
  //
  // Given
  GradientLinear six;
  for (int i = 0; i < 6; i++) {
    six.add_color(make_color(static_cast<std::uint8_t>(40 * i), 0, 0),
                  static_cast<float>(50 * i));
  }
  six.set_start(Point(0, 0));
  six.set_end(Point(8, 0));
  GradientLinear endless;
  endless.add_color(make_color(255, 0, 0), 0);
  endless.add_color(make_color(0, 0, 255), 255);
  endless.set_end(Point(std::numeric_limits<float>::infinity(), 0));
  Shape two_points;
  two_points.move_to(Point(0, 0));
  two_points.line_to(Point(5, 5));
  Shape one_point;
  one_point.move_to(Point(3, 3));
  const Region region(Rect(1, 1, 2, 2));
  const Bitmap unknown(0);
  RgbColor low{};
  Point pen;
  DrawingMode mode = DrawingMode::copy;

  // When
  const std::string dump = recorded([&](CompatView& view) {
    view.pop_state();
    view.set_font(nullptr);
    view.get_font(nullptr);
    view.add_line(Point(0, 0), Point(5, 0), make_color(255, 0, 0));
    view.begin_line_array(0);
    view.end_line_array();
    view.fill_rect(Rect(0, 0, 9, 0), six);
    view.fill_rect(Rect(0, 0, 9, 0), endless);
    view.fill_ellipse(Rect(0, 0, 9, 9), endless);
    view.fill_shape(&two_points, endless);
    view.fill_shape(&two_points);
    view.stroke_shape(&one_point);
    view.fill_shape(nullptr);
    view.fill_region(nullptr);
    view.fill_region(&region);
    view.draw_string(nullptr, Point(0, 10));
    view.draw_string("", Point(0, 10));
    view.draw_bitmap(static_cast<const Bitmap*>(nullptr), Point(0, 0));
    view.draw_bitmap(&unknown, Point(0, 0));
    view.set_low_color(1, 2, 3, 4);
    low = view.low_color();
    view.move_pen_to(Point(2, 18));
    view.stroke_line(Point(6, 18));
    pen = view.pen_location();
    view.set_drawing_mode(DrawingMode::invert);
    mode = view.drawing_mode();
    view.push_state();
    view.clip_to_rect(Rect(0, 0, 1, 1));
    view.push_state();
  });

  // Then
  EXPECT_EQ(low, make_color(1, 2, 3, 4));
  EXPECT_EQ(pen, Point(6, 18));
  EXPECT_EQ(mode, DrawingMode::invert);
  EXPECT_TRUE(unknown.bounds() == Rect());
  EXPECT_EQ(
      dump,
      "DisplayList bounds=[0 0 20 20] ops=3\n"
      "clip [0 0 20 20]\n"
      "FillRect rect=[0 0 10 1] color=(0 0 0 1) width=1 cap=Butt join=Miter "
      "aa=1 gradient=(0 0)->(8 0) stop=0:(0 0 0 1) stop=0.196:(0.157 0 0 1) "
      "stop=0.392:(0.314 0 0 1) stop=0.588:(0.471 0 0 1)\n"
      "FillRect rect=[1 1 3 3] color=(0 0 0 1) width=1 cap=Butt join=Miter "
      "aa=1\n"
      "DrawLines width=1 cap=Square line=(2.5 18.5)->(6.5 18.5):(0 0 0 1)\n");
}

}  // namespace
