/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/export_options.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/private/display_list_builder.hpp>
#include <libngui/gfx/private/png_writer.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/svg_export_backend.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <ios>
#include <limits>
#include <optional>
#include <ostream>
#include <span>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::gfx;
using ngui::test::FixedTextSystem;

// The fixed metrics, and as outline of every glyph a square of 6 × 8
// pixels standing on the baseline; glyph 0 has none (unknown).
class OutlineText : public FixedTextSystem {
 public:
  [[nodiscard]] std::optional<Path> glyph_outline(
      FontId /*font*/, std::uint32_t glyph, float /*size_px*/) const override {
    if (glyph == 0) {
      return std::nullopt;
    }
    Path path;
    path.move_to({0, 0});
    path.line_to({6, 0});
    path.line_to({6, -8});
    path.line_to({0, -8});
    path.close();
    return path;
  }

  [[nodiscard]] std::vector<text::FontFamilyStyle> styles() const override {
    return {{.family = "Test Sans",
             .style = "Bold",
             .font = 1,
             .face = text::FontFace::bold,
             .fixed = false}};
  }
};

std::size_t count_of(const std::string& text, std::string_view part) {
  std::size_t count = 0;
  for (std::size_t at = text.find(part); at != std::string::npos;
       at = text.find(part, at + 1)) {
    count++;
  }
  return count;
}

// The text "Ab" as a run of font 1 at 12 px, glyphs \a glyphs, at
// \a origin.
void draw_text(Canvas& canvas, std::array<std::uint32_t, 2> glyphs,
               std::array<std::uint32_t, 2> clusters = {0, 1},
               Point origin = {10, 50}) {
  static constexpr std::string_view chars = "Ab";
  const std::array<Point, 2> positions = {Point{0, 0}, Point{7, 0}};
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = glyphs,
                         .positions = positions,
                         .text = chars,
                         .clusters = clusters},
                        origin, {.color = {0, 0, 0, 1}});
}

// A list with every operation of the core profile and a path: rectangles
// with a gradient and a translucent color, a rounded rectangle, a ring, an
// ellipse, a polygon, frames, a polyline, an arc, axis-parallel and
// diagonal lines, an image of 2 × 2 pixels drawn twice, a glyph run twice, a
// nested list under a clip, and a filled path.
DisplayListRef every_operation(ImageHandle image) {
  Canvas canvas({0, 0, 120, 80});
  const Paint black{.color = {0, 0, 0, 1}};
  const auto gradient = LinearGradient::create(
      {0, 0}, {0, 10},
      std::array<GradientStop, 2>{{{.offset = 0, .color = {1, 0, 0, 1}},
                                   {.offset = 1, .color = {0, 0, 1, 1}}}});
  canvas.fill_rect({0, 0, 20, 10}, {.gradient = *gradient});
  canvas.fill_rect({20, 0, 40, 10}, {.color = {0, 0.5F, 0, 0.5F}});
  canvas.fill_rrect(
      {.rect = {40, 0, 60, 10}, .radii = {.tl = 2, .tr = 2, .br = 4, .bl = 4}},
      black);
  canvas.fill_ring(
      {.rect = {60, 0, 80, 10}, .radii = {.tl = 3, .tr = 3, .br = 3, .bl = 3}},
      {.rect = {61, 1, 79, 9}, .radii = {.tl = 2, .tr = 2, .br = 2, .bl = 2}},
      black);
  canvas.fill_ellipse({80, 0, 100, 10}, black);
  const std::array<Point, 3> triangle = {Point{100, 10}, Point{110, 0},
                                         Point{120, 10}};
  canvas.fill_convex_polygon(triangle, black);
  canvas.stroke_rect({0, 12, 20, 22},
                     {.color = {0, 0, 0, 1}, .stroke_width = 2});
  canvas.stroke_rrect(
      {.rect = {20, 12, 40, 22}, .radii = {.tl = 3, .tr = 3, .br = 3, .bl = 3}},
      black);
  const std::array<Point, 3> zigzag = {Point{40, 22}, Point{50, 12},
                                       Point{60, 22}};
  canvas.stroke_polyline(zigzag, false,
                         {.color = {0, 0, 0, 1},
                          .stroke_width = 2,
                          .cap = Paint::Cap::round,
                          .join = Paint::Join::round});
  canvas.stroke_arc({60, 12, 80, 22}, 0, 90, black);
  const std::array<Line, 2> lines = {
      Line{.p0 = {80.5F, 12}, .p1 = {100.5F, 12}, .color = {1, 0, 0, 1}},
      Line{.p0 = {100, 12}, .p1 = {120, 22}, .color = {0, 0, 1, 1}}};
  canvas.draw_lines(lines, 1, Paint::Cap::butt);
  canvas.draw_image(image, {0, 0, 2, 2}, {0, 30, 2, 32});
  canvas.draw_image(image, {0, 0, 2, 2}, {4, 30, 8, 34}, 0.5F);
  draw_text(canvas, {65, 98});
  draw_text(canvas, {65, 98}, {0, 1}, {10, 70});
  Canvas child({0, 0, 20, 20});
  child.fill_rect({0, 0, 20, 20}, black);
  const DisplayListRef nested = child.finish();
  canvas.save();
  canvas.clip_rect({60, 30, 70, 40});
  canvas.draw_list(nested, {60, 30});
  canvas.restore();
  Path path;
  path.move_to({90, 30});
  path.cubic_to({100, 30}, {100, 40}, {90, 40});
  path.close();
  canvas.fill_path(path, black);
  return canvas.finish();
}

// A red, green, blue and half transparent white image of 2 × 2.
ImageHandle four_pixels() {
  static const std::array<std::uint8_t, 16> pixels = {
      255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 128};
  return *ImageRegistry::get_default().add(
      {.width = 2, .height = 2, .stride = 8, .bytes = pixels});
}

TEST(SvgExportTest, EveryOperationHasItsElement) {
  // What is tested: The SVG of a list with every operation (glyphs as
  // paths, images embedded, pretty), against the snapshot
  // SvgExportTest_EveryOperation.none.svg.1x.svg, and parts of it.
  // Success criteria: It matches the reference, checked by eye in a
  // browser. Rectangles and axis-parallel lines are crisp <rect>s (A1,
  // A3), the frame lies inside (6.1: x = 1 for a width of 2), the ring
  // is evenodd, the gradient lies in user space, the translucent fill has
  // fill-opacity 0.5 (E3); the image is one <image> used twice, the
  // second scaled by 2 at opacity 0.5; each of the two glyphs is one path
  // used by both runs; the nested list is a translated group; the viewBox
  // is the bounds (E2).
  // Why it matters: The SVG must show what the render backends show
  // (specification 19.3), for documentation and review.
  //
  // Given
  const ImageHandle image = four_pixels();
  const DisplayListRef list = every_operation(image);
  const OutlineText text;

  // When
  const auto svg = export_svg(*list, list->bounds(), {.pretty = true}, &text);
  (void)ImageRegistry::get_default().release(image);

  // Then
  ASSERT_TRUE(svg.has_value()) << svg.error().message;
  EXPECT_NE(svg->find("viewBox=\"0 0 120 80\""), std::string::npos);
  EXPECT_NE(
      svg->find(
          "<rect x=\"1\" y=\"13\" width=\"18\" height=\"8\" fill=\"none\" "
          "stroke=\"#000000\" stroke-width=\"2\" "
          "shape-rendering=\"crispEdges\"/>"),
      std::string::npos)
      << *svg;
  EXPECT_NE(svg->find("fill=\"#008000\" fill-opacity=\"0.5\""),
            std::string::npos);
  EXPECT_NE(svg->find("fill-rule=\"evenodd\""), std::string::npos);
  EXPECT_NE(svg->find("gradientUnits=\"userSpaceOnUse\""), std::string::npos);
  EXPECT_EQ(count_of(*svg, "<image "), 1U);
  EXPECT_EQ(count_of(*svg, "xlink:href=\"#i"), 2U);
  EXPECT_NE(svg->find("scale(2 2)\" opacity=\"0.5\""), std::string::npos);
  EXPECT_EQ(count_of(*svg, "<path id=\"p"), 2U);
  EXPECT_EQ(count_of(*svg, "xlink:href=\"#p"), 4U);
  EXPECT_NE(svg->find("<g transform=\"translate(60 30)\">"), std::string::npos);
  LIBNGUI_EXPECT_SVG_SNAPSHOT(*list, "EveryOperation", {}, {}, &text);
}

TEST(SvgExportTest, TheOutputIsDeterministic) {
  // What is tested: The same list exported twice, compact and pretty, and
  // at scale 2; two nested lists under the same clip region.
  // Success criteria: Both exports are byte for byte the same (E1); ids
  // are numbered in order of first use, the clip region of both nested
  // lists is one clipPath; at scale 2 width and height double while the
  // viewBox stays (E2); the compact form has no line breaks at all.
  // Why it matters: SVG snapshots in tests and documentation in a
  // repository only work if unchanged drawing gives unchanged files.
  //
  // Given
  Canvas canvas({0, 0, 40, 20});
  Canvas child({0, 0, 10, 10});
  child.fill_rect({0, 0, 10, 10}, {.color = {0, 0, 0, 1}});
  const DisplayListRef nested = child.finish();
  canvas.clip_rect({0, 0, 30, 20});
  canvas.draw_list(nested, {0, 0});
  canvas.draw_list(nested, {20, 0});
  const DisplayListRef list = canvas.finish();
  const FixedTextSystem text;

  // When
  const auto first = export_svg(*list, list->bounds(), {}, &text);
  const auto second = export_svg(*list, list->bounds(), {}, &text);
  const auto doubled = export_svg(*list, list->bounds(), {.scale = 2}, &text);

  // Then
  ASSERT_TRUE(first.has_value() && second.has_value() && doubled.has_value());
  EXPECT_EQ(*first, *second);
  EXPECT_EQ(first->find('\n'), std::string::npos);
  EXPECT_EQ(count_of(*first, "<clipPath "), 2U);
  EXPECT_NE(
      first->find("<clipPath id=\"c1\"><rect x=\"0\" y=\"0\" width=\"30\""),
      std::string::npos)
      << *first;
  EXPECT_EQ(count_of(*first, "url(#c2)"), 2U) << *first;
  EXPECT_NE(doubled->find("width=\"80\" height=\"40\" viewBox=\"0 0 40 20\""),
            std::string::npos);
}

TEST(SvgExportTest, TextIsTextWhereItMapsToCharacters) {
  // What is tested: Glyph runs exported as text: "Ab" with one glyph per
  // character; the same with clusters that do not map 1:1 (a ligature);
  // and as paths, with a glyph that has no outline.
  // Success criteria: The first run is <text> with an x per character,
  // the family "Test Sans" in bold and the escaped text. The ligature
  // falls back to paths. A glyph without an outline falls back to text.
  // Why it matters: Text in an SVG can be selectable and searchable
  // (specification 19.3, TextMode::text), but only where each glyph is a
  // character; otherwise the outlines keep the look.
  //
  // Given
  Canvas canvas({0, 0, 60, 60});
  draw_text(canvas, {65, 98});
  const DisplayListRef plain = canvas.finish();
  Canvas ligature({0, 0, 60, 60});
  draw_text(ligature, {65, 98}, {0, 0});
  const DisplayListRef joined = ligature.finish();
  Canvas unknown({0, 0, 60, 60});
  draw_text(unknown, {0, 98});
  const DisplayListRef missing = unknown.finish();
  const OutlineText text;
  const ExportOptions as_text{.text = ExportOptions::TextMode::text};

  // When
  const auto written = export_svg(*plain, plain->bounds(), as_text, &text);
  const auto outlined = export_svg(*joined, joined->bounds(), as_text, &text);
  const auto fallback = export_svg(*missing, missing->bounds(), {}, &text);

  // Then
  ASSERT_TRUE(written.has_value() && outlined.has_value() &&
              fallback.has_value());
  EXPECT_NE(
      written->find("<text x=\"10 17\" y=\"50 50\" font-family=\"Test Sans\" "
                    "font-size=\"12\" font-weight=\"bold\" fill=\"#000000\" "
                    "xml:space=\"preserve\">Ab"
                    "</text>"),
      std::string::npos)
      << *written;
  EXPECT_EQ(count_of(*outlined, "<text"), 0U);
  EXPECT_EQ(count_of(*outlined, "<use "), 2U);
  EXPECT_EQ(count_of(*fallback, "<text"), 1U) << *fallback;
}

TEST(SvgExportTest, TurnedTextIsRotatedAroundItsOrigin) {
  // What is tested: The glyph run "Ab" at (10, 50) turned
  // counterclockwise around its origin, exported as text and as paths.
  // Success criteria: Both times the run is in a group rotated by 270
  // degrees around (10, 50), the text or glyphs inside at their upright
  // places.
  // Why it matters: The labels of side tabs are turned glyph runs
  // (specification 16); an exported window must show them as drawn.
  //
  // Given
  Canvas canvas({0, 0, 60, 60});
  canvas.set_text_turn(QuarterTurn::counterclockwise, {10, 50});
  draw_text(canvas, {65, 98});
  const DisplayListRef list = canvas.finish();
  const OutlineText text;

  // When
  const auto written = export_svg(
      *list, list->bounds(), {.text = ExportOptions::TextMode::text}, &text);
  const auto outlined = export_svg(*list, list->bounds(), {}, &text);

  // Then
  ASSERT_TRUE(written.has_value() && outlined.has_value());
  EXPECT_NE(written->find("<g transform=\"rotate(270 10 50)\">"),
            std::string::npos)
      << *written;
  EXPECT_NE(written->find("<text x=\"10 17\" y=\"50 50\""), std::string::npos);
  EXPECT_NE(outlined->find("<g transform=\"rotate(270 10 50)\">"),
            std::string::npos)
      << *outlined;
  EXPECT_EQ(count_of(*outlined, "<use "), 2U);
}

TEST(SvgExportTest, FalseBoldIsAStroke) {
  // What is tested: The glyph run "Ab" with a false bold width of 0.5
  // pixels, exported as text and as paths.
  // Success criteria: Both carry a stroke in the text's color of twice
  // the width (1), as Haiku's contour.
  // Why it matters: An exported window must show false bold text
  // (specification 16) as drawn.
  //
  // Given
  Canvas canvas({0, 0, 60, 60});
  static constexpr std::string_view chars = "Ab";
  const std::array<std::uint32_t, 2> glyphs = {65, 98};
  const std::array<std::uint32_t, 2> clusters = {0, 1};
  const std::array<Point, 2> positions = {Point{0, 0}, Point{7, 0}};
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = glyphs,
                         .positions = positions,
                         .text = chars,
                         .clusters = clusters,
                         .false_bold_width = 0.5F},
                        {10, 50}, {.color = {0, 0, 0, 1}});
  const DisplayListRef list = canvas.finish();
  const OutlineText text;

  // When
  const auto written = export_svg(
      *list, list->bounds(), {.text = ExportOptions::TextMode::text}, &text);
  const auto outlined = export_svg(*list, list->bounds(), {}, &text);

  // Then
  ASSERT_TRUE(written.has_value() && outlined.has_value());
  EXPECT_NE(written->find(" stroke=\"#000000\" stroke-width=\"1\""),
            std::string::npos)
      << *written;
  EXPECT_NE(outlined->find(
                "<g fill=\"#000000\" stroke=\"#000000\" stroke-width=\"1\">"),
            std::string::npos)
      << *outlined;
}

TEST(SvgExportTest, BadArgumentsAndAFailingStreamAreErrors) {
  // What is tested: write() with empty bounds, a scale of 0, and a
  // stream that fails.
  // Success criteria: invalid_argument, invalid_argument and io_error;
  // capabilities() reports the core profile with Bézier paths and
  // concave polygons, nothing else.
  // Why it matters: An export to a full disk must say so instead of
  // leaving a broken file behind unnoticed.
  //
  // Given
  Canvas canvas({0, 0, 10, 10});
  canvas.fill_rect({0, 0, 10, 10}, {.color = {0, 0, 0, 1}});
  const DisplayListRef list = canvas.finish();
  SvgExportBackend backend;
  std::ostringstream fine;
  std::ostringstream broken;
  broken.setstate(std::ios::badbit);

  // When
  const auto empty = backend.write(*list, {0, 0, 0, 10}, fine, {});
  const auto unscaled =
      backend.write(*list, list->bounds(), fine, {.scale = 0});
  const auto failed = backend.write(*list, list->bounds(), broken, {});

  // Then
  ASSERT_FALSE(empty.has_value());
  EXPECT_EQ(empty.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(unscaled.has_value());
  EXPECT_EQ(unscaled.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(failed.has_value());
  EXPECT_EQ(failed.error().code, ErrorCode::io_error);
  extension::Caps expected;
  expected.bezier_paths = true;
  expected.concave_polygons = true;
  EXPECT_EQ(SvgExportBackend::capabilities(), expected);
}

// A stream buffer that fails every write.
class FailingBuffer : public std::streambuf {
 protected:
  int_type overflow(int_type /* c*/) override { return traits_type::eof(); }
};

TEST(SvgExportTest, AStreamThatThrowsIsAnErrorOfWrite) {
  // What is tested: write() to a stream that fails and throws for it
  // (exceptions() with badbit and failbit).
  // Success criteria: write() gives io_error and throws nothing.
  // Why it matters: The API reports errors as values (the PDF document
  // does the same for its stream); the stream's exception left write()
  // before its check and would end a looper thread, which catches nothing.
  //
  // Given
  Canvas canvas({0, 0, 10, 10});
  canvas.fill_rect({0, 0, 10, 10}, {.color = {0, 0, 0, 1}});
  const DisplayListRef list = canvas.finish();
  SvgExportBackend backend;
  FailingBuffer failing;
  std::ostream throwing(&failing);
  throwing.exceptions(std::ios::badbit | std::ios::failbit);
  std::expected<void, Error> written = {};

  // When
  EXPECT_NO_THROW(written = backend.write(*list, list->bounds(), throwing, {}));

  // Then
  ASSERT_FALSE(written.has_value());
  EXPECT_EQ(written.error().code, ErrorCode::io_error);
}

TEST(SvgExportTest, EmbeddedImagesArePngs) {
  // What is tested: The PNG writer of the export with an image of 300 ×
  // 300 (more than one stored deflate block), decoded with libpng; and
  // base64 of 1, 2 and 3 bytes.
  // Success criteria: The PNG decodes to the same pixels; base64 of "M",
  // "Ma" and "Man" is "TQ==", "TWE=" and "TWFu" (RFC 4648).
  // Why it matters: Images in the SVG are data: URIs of PNGs; the writer
  // has no zlib, so its blocks, checksums and padding must be right.
  //
  // Given
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(300 * 300 * 4));
  for (std::size_t i = 0; i < pixels.size(); i++) {
    pixels[i] = static_cast<std::uint8_t>(i * 7 % 251);
  }

  // When
  const std::vector<std::uint8_t> png =
      gfx::details::encode_stored_png(300, 300, pixels);
  const auto decoded = test::decode_png(std::as_bytes(std::span(png)));
  const std::array<std::uint8_t, 3> man = {'M', 'a', 'n'};

  // Then
  ASSERT_TRUE(decoded.has_value()) << decoded.error().message;
  ASSERT_EQ(decoded->width(), 300);
  ASSERT_EQ(decoded->height(), 300);
  EXPECT_TRUE(std::ranges::equal(decoded->bytes(), pixels));
  EXPECT_EQ(gfx::details::base64(std::span(man).first(1)), "TQ==");
  EXPECT_EQ(gfx::details::base64(std::span(man).first(2)), "TWE=");
  EXPECT_EQ(gfx::details::base64(man), "TWFu");
}

// The fixed metrics, the outlines of OutlineText, and two fonts: font 2
// "Other" and font 3 "Serif & <Co>" in italic.
class ItalicText : public OutlineText {
 public:
  [[nodiscard]] std::vector<text::FontFamilyStyle> styles() const override {
    return {{.family = "Other",
             .style = "Regular",
             .font = 2,
             .face = text::FontFace::regular,
             .fixed = false},
            {.family = "Serif & <Co>",
             .style = "Italic",
             .font = 3,
             .face = text::FontFace::italic,
             .fixed = false}};
  }
};

// The run \a glyphs of \a font at 12 px with \a chars and \a clusters, at
// (10, 50) in \a color, widened by \a bold.
void draw_run(Canvas& canvas, FontId font,
              std::span<const std::uint32_t> glyphs, std::string_view chars,
              std::span<const std::uint32_t> clusters, const Color& color,
              float bold = 0) {
  std::vector<Point> positions(glyphs.size(), Point{0, 0});
  for (std::size_t i = 0; i < positions.size(); i++) {
    positions[i].x = 7.0F * static_cast<float>(i);
  }
  canvas.draw_glyph_run({.font = font,
                         .size_px = 12,
                         .glyphs = glyphs,
                         .positions = positions,
                         .text = chars,
                         .clusters = clusters,
                         .false_bold_width = bold},
                        {10, 50}, {.color = color});
}

TEST(SvgExportTest, StrokesCarryTheirCapsJoinsAndPaints) {
  // What is tested: Strokes of every kind with every cap and join: a
  // path with square caps and bevel joins, a closed polyline with miter
  // joins, a frame with a gradient, a translucent rounded frame with a
  // square corner, full, negative and large arcs, frames too thick for
  // their rectangle, an even-odd path and a ring without antialiasing,
  // and a gradient with a translucent stop used twice.
  // Success criteria: Each element carries its stroke-linecap,
  // stroke-linejoin, stroke-opacity, gradient and fill-rule; the square
  // corner is a line ("L"); a full circle is two arcs, a sweep of -270 a
  // large arc counterclockwise; the frames too thick are left out; the
  // gradient is defined once with its stop-opacity; crispEdges without
  // antialiasing.
  // Why it matters: The SVG must show what the render backends show
  // (specification 19.3): a dropped cap, join or opacity changes the
  // drawing.
  //
  // Given
  const std::array<GradientStop, 2> stops = {
      {{.offset = 0, .color = {1, 0, 0, 0.5F}},
       {.offset = 1, .color = {0, 0, 1, 1}}}};
  const LinearGradient gradient =
      *LinearGradient::create({0, 0}, {0, 10}, stops);
  Canvas canvas({0, 0, 200, 100});
  Path open;
  open.move_to({0, 0});
  open.line_to({10, 0});
  open.line_to({10, 10});
  canvas.stroke_path(open, {.color = {0, 0, 0, 1},
                            .cap = Paint::Cap::square,
                            .join = Paint::Join::bevel});
  const std::array<Point, 3> triangle = {Point{20, 0}, Point{30, 0},
                                         Point{25, 8}};
  canvas.stroke_polyline(triangle, true, {.color = {0, 0, 0, 1}});
  canvas.stroke_rect({40, 0, 60, 10}, {.gradient = gradient});
  canvas.stroke_rrect(
      {.rect = {60, 0, 80, 10}, .radii = {.tl = 0, .tr = 3, .br = 3, .bl = 3}},
      {.color = {0, 0, 0, 0.25F}});
  canvas.stroke_arc({0, 20, 20, 40}, 0, 360, {.color = {0, 0, 0, 1}});
  canvas.stroke_arc({20, 20, 40, 40}, 0, -270,
                    {.color = {0, 0, 0, 1}, .cap = Paint::Cap::square});
  canvas.stroke_rect({80, 0, 84, 4},
                     {.color = {0, 1, 0, 1}, .stroke_width = 6});
  canvas.stroke_rrect({.rect = {84, 0, 88, 4}, .radii = Radii::uniform(1)},
                      {.color = {0, 1, 0, 1}, .stroke_width = 6});
  Path odd;
  odd.move_to({100, 0});
  odd.line_to({110, 0});
  odd.line_to({110, 10});
  odd.close();
  odd.set_fill_rule(FillRule::even_odd);
  canvas.fill_path(odd, {.gradient = gradient});
  canvas.fill_ring({.rect = {120, 0, 140, 20}, .radii = Radii::uniform(4)},
                   {.rect = {124, 4, 136, 16}, .radii = Radii::uniform(2)},
                   {.color = {0, 0, 0, 1}, .antialias = false});
  const DisplayListRef list = canvas.finish();
  const FixedTextSystem text;

  // When
  const auto svg = export_svg(*list, list->bounds(), {}, &text);

  // Then
  ASSERT_TRUE(svg.has_value()) << svg.error().message;
  EXPECT_NE(svg->find("stroke-linecap=\"square\" stroke-linejoin=\"bevel\""),
            std::string::npos)
      << *svg;
  EXPECT_NE(svg->find("<polygon points=\"20,0 30,0 25,8\" fill=\"none\""),
            std::string::npos);
  EXPECT_NE(svg->find("stroke-linecap=\"butt\" stroke-linejoin=\"miter\""),
            std::string::npos);
  EXPECT_NE(svg->find("<rect x=\"40.5\" y=\"0.5\" width=\"19\" height=\"9\" "
                      "fill=\"none\" stroke=\"url(#g"),
            std::string::npos);
  EXPECT_NE(svg->find("A2.5 2.5 0 0 1 60.5 7L60.5 0.5L60.5 0.5Z\" "
                      "fill=\"none\" stroke=\"#000000\" "
                      "stroke-opacity=\"0.25\""),
            std::string::npos)
      << *svg;
  EXPECT_NE(svg->find("<path d=\"M20 30A10 10 0 0 1 0 30A10 10 0 0 1 20 30\""),
            std::string::npos);
  EXPECT_NE(svg->find("A10 10 0 1 0 30 40\""), std::string::npos);
  EXPECT_EQ(count_of(*svg, "#00ff00"), 0U);
  EXPECT_NE(svg->find("fill-rule=\"evenodd\" fill=\"url(#g"),
            std::string::npos);
  EXPECT_EQ(count_of(*svg, "<linearGradient "), 1U);
  EXPECT_NE(svg->find("stop-color=\"#ff0000\" stop-opacity=\"0.5\""),
            std::string::npos);
  EXPECT_NE(svg->find("fill=\"#000000\" shape-rendering=\"crispEdges\"/>"),
            std::string::npos);
}

TEST(SvgExportTest, LinesBecomeRectanglesUnlessRoundOrDiagonal) {
  // What is tested: draw_lines with a vertical line, a horizontal line
  // with square caps, a horizontal line with round caps, a translucent
  // diagonal, a translucent vertical line, and lines of no length with
  // butt and square caps.
  // Success criteria: The vertical line is a <rect> one pixel wide, the
  // square caps lengthen the horizontal one by half the width on each
  // side; the round caps and the diagonal are <line>s with their cap and
  // stroke-opacity, the translucent vertical line a <rect> with
  // fill-opacity; the line of no length is left out with butt caps and a
  // square of the width with square caps.
  // Why it matters: Rule A3: axis-parallel lines are crisp rectangles in
  // all backends; the SVG must match them.
  //
  // Given
  Canvas canvas({0, 0, 100, 40});
  const std::array<Line, 3> butt = {
      Line{.p0 = {10.5F, 0}, .p1 = {10.5F, 20}, .color = {1, 0, 0, 1}},
      Line{.p0 = {20, 5}, .p1 = {20, 5}, .color = {0, 0, 1, 1}},
      Line{.p0 = {30.5F, 0}, .p1 = {30.5F, 20}, .color = {1, 0, 0, 0.5F}}};
  canvas.draw_lines(butt, 1, Paint::Cap::butt);
  const std::array<Line, 2> square = {
      Line{.p0 = {40, 10.5F}, .p1 = {60, 10.5F}, .color = {0, 1, 0, 1}},
      Line{.p0 = {70, 5}, .p1 = {70, 5}, .color = {0, 0, 1, 1}}};
  canvas.draw_lines(square, 2, Paint::Cap::square);
  const std::array<Line, 2> round = {
      Line{.p0 = {40, 30}, .p1 = {60, 30}, .color = {0, 0, 0, 1}},
      Line{.p0 = {60, 0}, .p1 = {80, 20}, .color = {0, 0, 0, 0.5F}}};
  canvas.draw_lines(round, 1, Paint::Cap::round);
  const DisplayListRef list = canvas.finish();
  const FixedTextSystem text;

  // When
  const auto svg = export_svg(*list, list->bounds(), {}, &text);

  // Then
  ASSERT_TRUE(svg.has_value()) << svg.error().message;
  EXPECT_NE(svg->find("<rect x=\"10\" y=\"0\" width=\"1\" height=\"20\" "
                      "fill=\"#ff0000\" shape-rendering=\"crispEdges\"/>"),
            std::string::npos)
      << *svg;
  EXPECT_NE(svg->find("<rect x=\"30\" y=\"0\" width=\"1\" height=\"20\" "
                      "fill=\"#ff0000\" fill-opacity=\"0.5\""),
            std::string::npos);
  EXPECT_NE(svg->find("<rect x=\"39\" y=\"9.5\" width=\"22\" height=\"2\" "
                      "fill=\"#00ff00\""),
            std::string::npos);
  EXPECT_NE(svg->find("<rect x=\"69\" y=\"4\" width=\"2\" height=\"2\" "
                      "fill=\"#0000ff\""),
            std::string::npos);
  EXPECT_EQ(count_of(*svg, "fill=\"#0000ff\""), 1U);
  EXPECT_NE(svg->find("<line x1=\"40\" y1=\"30\" x2=\"60\" y2=\"30\" "
                      "stroke=\"#000000\" stroke-width=\"1\" "
                      "stroke-linecap=\"round\"/>"),
            std::string::npos);
  EXPECT_NE(svg->find("<line x1=\"60\" y1=\"0\" x2=\"80\" y2=\"20\" "
                      "stroke=\"#000000\" stroke-opacity=\"0.5\""),
            std::string::npos);
}

TEST(SvgExportTest, TextKeepsItsFontAndEscapesItsCharacters) {
  // What is tested: Glyph runs exported as text: "<a&b>\"" in the italic
  // font "Serif & <Co>"; "Äb" (a character of two bytes) in a translucent
  // color with a translucent false bold; a run of a font without a style;
  // runs whose text does not map to their glyphs (no clusters, more
  // characters than glyphs, no text at all); and as paths a translucent
  // run.
  // Success criteria: The family and the text are escaped as XML, the
  // italic font has font-style; the run of two-byte characters is text
  // with fill-opacity and stroke-opacity; the unknown font is
  // "sans-serif"; the runs that do not map are drawn as paths; the
  // translucent group of paths has fill-opacity.
  // Why it matters: Text in an SVG must be well-formed XML whatever the
  // characters and font names are (specification 19.3), and must not
  // lose its look.
  //
  // Given
  const std::array<std::uint32_t, 5> five = {65, 66, 67, 68, 69};
  const std::array<std::uint32_t, 5> five_clusters = {0, 1, 2, 3, 4};
  const std::array<std::uint32_t, 2> two = {65, 66};
  const std::array<std::uint32_t, 2> umlaut_clusters = {0, 2};
  const std::array<std::uint32_t, 2> two_clusters = {0, 1};
  const auto canvas_with = [](const auto& draw) {
    Canvas canvas({0, 0, 100, 60});
    draw(canvas);
    return canvas.finish();
  };
  const DisplayListRef escaped = canvas_with([&](Canvas& canvas) {
    draw_run(canvas, 3, five, "<a&b>\"", {}, {0, 0, 0, 1});
    draw_run(canvas, 3, five, "<&b>\"", five_clusters, {0, 0, 0, 1});
  });
  const DisplayListRef translucent = canvas_with([&](Canvas& canvas) {
    draw_run(canvas, 2, two, "Äb", umlaut_clusters, {0, 0, 0, 0.5F}, 0.5F);
    draw_run(canvas, 9, two, "Ab", two_clusters, {0, 0, 0, 1});
  });
  const DisplayListRef unmapped = canvas_with([&](Canvas& canvas) {
    draw_run(canvas, 2, two, "Abc", two_clusters, {0, 0, 0, 1});
    draw_run(canvas, 2, two, {}, {}, {0, 0, 0, 0.5F});
  });
  const ItalicText text;
  const ExportOptions as_text{.text = ExportOptions::TextMode::text};

  // When
  const auto first = export_svg(*escaped, escaped->bounds(), as_text, &text);
  const auto second =
      export_svg(*translucent, translucent->bounds(), as_text, &text);
  const auto third = export_svg(*unmapped, unmapped->bounds(), as_text, &text);

  // Then
  ASSERT_TRUE(first.has_value() && second.has_value() && third.has_value());
  EXPECT_NE(first->find("font-family=\"Serif &amp; &lt;Co&gt;\" "
                        "font-size=\"12\" font-style=\"italic\""),
            std::string::npos)
      << *first;
  EXPECT_NE(first->find(">&lt;&amp;b&gt;&quot;</text>"), std::string::npos);
  EXPECT_EQ(count_of(*first, "<text"), 1U);
  EXPECT_NE(second->find("font-family=\"Other\" font-size=\"12\" "
                         "fill=\"#000000\" fill-opacity=\"0.5\" "
                         "stroke=\"#000000\" stroke-width=\"1\" "
                         "stroke-opacity=\"0.5\" xml:space=\"preserve\">"
                         "\xc3\x84"
                         "b</text>"),
            std::string::npos)
      << *second;
  EXPECT_NE(second->find("font-family=\"sans-serif\""), std::string::npos);
  EXPECT_EQ(count_of(*third, "<text"), 0U) << *third;
  EXPECT_EQ(count_of(*third, "<use "), 4U);
  EXPECT_NE(third->find("<g fill=\"#000000\" fill-opacity=\"0.5\">"),
            std::string::npos);
}

// The fixed metrics, the outlines of OutlineText, and font 2 with a control
// character in its family name, which ends in half a character.
class UnprintableFamilyText : public OutlineText {
 public:
  [[nodiscard]] std::vector<text::FontFamilyStyle> styles() const override {
    return {{.family = "Odd\x01"
                       "Name\xc3",
             .style = "Regular",
             .font = 2,
             .face = text::FontFace::regular,
             .fixed = false}};
  }
};

// Whether \a document holds only characters XML 1.0 allows, as valid UTF-8:
// tab, line feed, carriage return, U+0020 to U+D7FF, U+E000 to U+FFFD and
// U+10000 to U+10FFFF.
bool has_only_xml_characters(std::string_view document) {
  for (std::size_t i = 0; i < document.size();) {
    const auto lead = static_cast<unsigned char>(document[i]);
    std::size_t length = 1;
    std::uint32_t code_point = lead;
    if (lead >= 0xf0) {
      length = 4;
      code_point = lead & 0x07U;
    } else if (lead >= 0xe0) {
      length = 3;
      code_point = lead & 0x0fU;
    } else if (lead >= 0xc0) {
      length = 2;
      code_point = lead & 0x1fU;
    } else if (lead >= 0x80) {
      return false;
    }
    if (i + length > document.size()) {
      return false;
    }
    for (std::size_t k = 1; k < length; k++) {
      const auto next = static_cast<unsigned char>(document[i + k]);
      if ((next & 0xc0U) != 0x80U) {
        return false;
      }
      code_point = (code_point << 6U) | (next & 0x3fU);
    }
    const bool allowed = code_point == '\t' || code_point == '\n' ||
                         code_point == '\r' ||
                         (code_point >= 0x20 && code_point <= 0xd7ff) ||
                         (code_point >= 0xe000 && code_point <= 0xfffd) ||
                         (code_point >= 0x10000 && code_point <= 0x10ffff);
    if (!allowed) {
      return false;
    }
    i += length;
  }
  return true;
}

TEST(SvgExportTest, TextThatXmlCannotHoldStaysWellFormed) {
  // What is tested: Glyph runs exported as text whose characters XML 1.0
  // does not allow: "a", U+0001 and "b"; "A" after a lead byte without its
  // continuation byte. Then a run with a tab, a line feed and a carriage
  // return between letters, and a run in a font whose family name has a
  // control character and ends in half a character.
  // Success criteria: The first two runs are drawn as paths, not as text,
  // and their document has only characters XML allows. The third run is
  // text with the three characters as character references, which a
  // parser does not turn into spaces or line feeds. In the family name
  // U+FFFD stands for each offending byte.
  // Why it matters: A control character or broken UTF-8 makes an SVG
  // file that is not well-formed, and parsers refuse all of it.
  //
  // Given
  const std::array<std::uint32_t, 3> three = {65, 66, 67};
  const std::array<std::uint32_t, 3> three_clusters = {0, 1, 2};
  const std::array<std::uint32_t, 2> two = {65, 66};
  const std::array<std::uint32_t, 2> two_clusters = {0, 1};
  const std::array<std::uint32_t, 5> five = {65, 66, 67, 68, 69};
  const std::array<std::uint32_t, 5> five_clusters = {0, 1, 2, 3, 4};
  const auto canvas_with = [](const auto& draw) {
    Canvas canvas({0, 0, 100, 60});
    draw(canvas);
    return canvas.finish();
  };
  const DisplayListRef unprintable = canvas_with([&](Canvas& canvas) {
    draw_run(canvas, 9, three,
             "a\x01"
             "b",
             three_clusters, {0, 0, 0, 1});
    draw_run(canvas, 9, two,
             "\xc3"
             "A",
             two_clusters, {0, 0, 0, 1});
  });
  const DisplayListRef spaced = canvas_with([&](Canvas& canvas) {
    draw_run(canvas, 9, five, "a\tb\n\r", five_clusters, {0, 0, 0, 1});
  });
  const DisplayListRef named = canvas_with([&](Canvas& canvas) {
    draw_run(canvas, 2, two, "Ab", two_clusters, {0, 0, 0, 1});
  });
  const UnprintableFamilyText text;
  const ExportOptions as_text{.text = ExportOptions::TextMode::text};

  // When
  const auto first =
      export_svg(*unprintable, unprintable->bounds(), as_text, &text);
  const auto second = export_svg(*spaced, spaced->bounds(), as_text, &text);
  const auto third = export_svg(*named, named->bounds(), as_text, &text);

  // Then
  ASSERT_TRUE(first.has_value() && second.has_value() && third.has_value());
  EXPECT_EQ(count_of(*first, "<text"), 0U) << *first;
  EXPECT_EQ(count_of(*first, "<use "), 5U) << *first;
  EXPECT_TRUE(has_only_xml_characters(*first));
  EXPECT_NE(second->find(">a&#9;b&#10;&#13;</text>"), std::string::npos)
      << *second;
  EXPECT_NE(third->find("font-family=\"Odd\xef\xbf\xbd"
                        "Name\xef\xbf\xbd\""),
            std::string::npos)
      << *third;
  EXPECT_TRUE(has_only_xml_characters(*third));
}

TEST(SvgExportTest, ImagesWithoutPixelsAreLeftOutOrEmpty) {
  // What is tested: draw_image of a handle the registry does not know, of
  // a source rectangle outside the image, and of an image drawn 1:1
  // without embedding.
  // Success criteria: The first two are left out; the third is an <image>
  // of 2 × 2 without pixels (no data: URI), used without a scale.
  // Why it matters: An export must not fail or write broken references
  // for images that are gone; without embedding (ExportOptions::
  // embed_images false) the file stays small.
  //
  // Given
  const ImageHandle image = four_pixels();
  Canvas canvas({0, 0, 20, 20});
  canvas.draw_image(0x7fffffff, {0, 0, 2, 2}, {0, 0, 2, 2});
  canvas.draw_image(image, {4, 4, 6, 6}, {0, 0, 2, 2});
  canvas.draw_image(image, {0, 0, 2, 2}, {10, 10, 12, 12});
  const DisplayListRef list = canvas.finish();
  const FixedTextSystem text;

  // When
  const auto svg =
      export_svg(*list, list->bounds(), {.embed_images = false}, &text);
  (void)ImageRegistry::get_default().release(image);

  // Then
  ASSERT_TRUE(svg.has_value()) << svg.error().message;
  EXPECT_EQ(count_of(*svg, "<image "), 1U) << *svg;
  EXPECT_NE(
      svg->find("width=\"2\" height=\"2\" preserveAspectRatio=\"none\"/>"),
      std::string::npos);
  EXPECT_EQ(count_of(*svg, "data:"), 0U);
  EXPECT_NE(svg->find("transform=\"translate(10 10)\"/>"), std::string::npos);
  EXPECT_EQ(count_of(*svg, "<use "), 1U);
}

TEST(SvgExportTest, RoundedClipsDeepNestingAndUnknownOperations) {
  // What is tested: Two runs of operations under the same rounded clip
  // with a clip in between, lists nested with the Canvas
  // DisplayList::max_depth levels deep and with the builder 6 levels
  // deeper, an operation of an opcode this version does not know, a list
  // without operations, and export_svg() with bounds that are not finite
  // and a scale that is not a number.
  // Success criteria: The rounded clip is one clipPath used twice; the
  // deepest list the Canvas records is written down to its innermost
  // level; of the list beyond it max_depth levels are written and the
  // deeper ones left out; the unknown operation is skipped; the empty
  // list has no <defs>; the bad arguments are invalid_argument errors.
  // Why it matters: The export takes the same lists as the render
  // backends, which skip unknown opcodes (specification 12), and recurses
  // per level as they do: whatever the Canvas records has to be exported
  // completely, and a list that broke the limit must not overflow the
  // stack.
  //
  // Given
  Canvas clipped({0, 0, 40, 40});
  clipped.save();
  clipped.clip_rrect({.rect = {0, 0, 30, 30}, .radii = Radii::uniform(5)});
  clipped.fill_rect({0, 0, 40, 40}, {.color = {0, 0, 0, 1}});
  clipped.save();
  clipped.clip_rect({0, 0, 20, 20});
  clipped.fill_rect({0, 0, 40, 40}, {.color = {0, 0, 0, 1}});
  clipped.restore();
  clipped.fill_ellipse({0, 0, 40, 40}, {.color = {0, 0, 0, 1}});
  clipped.restore();
  const DisplayListRef rounded = clipped.finish();

  Canvas leaf({0, 0, 4, 4});
  leaf.fill_rect({0, 0, 4, 4}, {.color = {1, 0, 0, 1}});
  DisplayListRef deep = leaf.finish();
  for (int level = 0; level < DisplayList::max_depth; level++) {
    Canvas canvas({0, 0, 4, 4});
    canvas.draw_list(deep, {0, 0});
    deep = canvas.finish();
  }
  DisplayListRef too_deep = deep;
  for (int level = 0; level < 6; level++) {
    gfx::details::DisplayListBuilder builder({0, 0, 4, 4});
    const std::uint32_t clip = builder.add_clip(
        gfx::Region(gfx::IntRect{.x0 = 0, .y0 = 0, .x1 = 4, .y1 = 4}));
    builder.draw_list(clip, too_deep, {0, 0});
    too_deep = builder.finish();
  }

  Canvas arc({0, 0, 10, 10});
  arc.stroke_arc({0, 0, 10, 10}, 0, 90, {.color = {0, 0, 0, 1}});
  std::vector<std::byte> bytes = arc.finish()->serialize();
  // the operation behind the header and the clip (one rectangle, no
  // rounded rectangles), as in DisplayListDeserializeTest.UnknownOpcodesAreKept
  const std::uint16_t unknown = 999;
  std::memcpy(&bytes.at(48 + 24), &unknown, sizeof(unknown));
  const auto strange = DisplayList::deserialize(bytes);
  ASSERT_TRUE(strange.has_value()) << strange.error().message;
  Canvas nothing({0, 0, 10, 10});
  const DisplayListRef empty = nothing.finish();
  const FixedTextSystem text;
  const float inf = std::numeric_limits<float>::infinity();

  // When
  const auto with_shape = export_svg(*rounded, rounded->bounds(), {}, &text);
  const auto nested = export_svg(*deep, deep->bounds(), {}, &text);
  const auto cut = export_svg(*too_deep, too_deep->bounds(), {}, &text);
  const auto skipped = export_svg(**strange, (*strange)->bounds(), {}, &text);
  const auto bare = export_svg(*empty, empty->bounds(), {}, &text);
  const auto unbounded = export_svg(*empty, {0, 0, inf, 10}, {}, &text);
  const auto unscaled =
      export_svg(*empty, empty->bounds(),
                 {.scale = std::numeric_limits<float>::quiet_NaN()}, &text);

  // Then
  ASSERT_TRUE(with_shape.has_value() && nested.has_value() && cut.has_value() &&
              skipped.has_value() && bare.has_value());
  EXPECT_EQ(count_of(*with_shape, "<clipPath "), 3U) << *with_shape;
  EXPECT_EQ(count_of(*with_shape, "url(#c2)"), 3U) << *with_shape;
  const auto depth = static_cast<std::size_t>(DisplayList::max_depth);
  EXPECT_EQ(count_of(*nested, "<g transform=\"translate(0 0)\">"), depth);
  EXPECT_EQ(count_of(*nested, "#ff0000"), 1U);
  EXPECT_EQ(count_of(*cut, "<g transform=\"translate(0 0)\">"), depth);
  EXPECT_EQ(count_of(*cut, "#ff0000"), 0U);
  EXPECT_EQ(count_of(*skipped, "<path"), 0U) << *skipped;
  EXPECT_EQ(count_of(*bare, "<defs>"), 0U);
  EXPECT_EQ(*bare,
            "<svg xmlns=\"http://www.w3.org/2000/svg\" "
            "xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"10\" "
            "height=\"10\" viewBox=\"0 0 10 10\"></svg>");
  ASSERT_FALSE(unbounded.has_value());
  EXPECT_EQ(unbounded.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(unscaled.has_value());
  EXPECT_EQ(unscaled.error().code, ErrorCode::invalid_argument);
}

TEST(SvgExportTest, APartThatBeginsBeforeTheImageKeepsItsPlace) {
  // What is tested: draw_image of the part from (-1, -1) to (1, 1) of an image
  // of 2 × 2, twice as large, to (10, 20).
  // Success criteria: The image's first pixel is at (12, 22), and only one
  // pixel is used: the part's upper left quarter stays empty.
  // Why it matters: The canvas draws it so. The export cut the part at the
  // image and stretched what was left over the whole place (defect analysis
  // 2026-12-23T20-33-14, finding 16).
  //
  // Given
  const ImageHandle image = four_pixels();
  Canvas canvas({0, 0, 40, 40});
  canvas.draw_image(image, {-1, -1, 1, 1}, {10, 20, 14, 24});
  const DisplayListRef list = canvas.finish();
  const FixedTextSystem text;

  // When
  const auto svg =
      export_svg(*list, list->bounds(), {.embed_images = false}, &text);
  (void)ImageRegistry::get_default().release(image);

  // Then
  ASSERT_TRUE(svg.has_value()) << svg.error().message;
  EXPECT_NE(svg->find("translate(12 22) scale(2 2)"), std::string::npos)
      << *svg;
  EXPECT_NE(svg->find("width=\"1\" height=\"1\""), std::string::npos) << *svg;
}

}  // namespace
