/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// PDF documents made with Skia (specification 19.4). What a document shows
// is checked with poppler's pdftoppm (rastered) and pdftotext (its text),
// where the build found them (LIBNGUI_TEST_PDFTOPPM, LIBNGUI_TEST_PDFTOTEXT;
// the Linux CI installs poppler-utils); without them those tests are skipped.

#include "look/look_gallery.hpp"
#include "poppler.hpp"
#include "support/bytes.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/pdf_document.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <ios>
#include <limits>
#include <memory>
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
using namespace ngui::test;

std::string_view text_event(std::span<const std::byte> bytes) {
  return {ngui::test::byte_pointer<char>(bytes.data()), bytes.size()};
}

// The gallery of the Haiku look with two lines of text in the bundled fonts
// and a picture of 16 × 16 pixels below it, on white.
DisplayListRef gallery(const text::TextSystem& text, ImageHandle picture) {
  const DisplayListRef controls = look_gallery(*look::create_haiku_look());
  const Rect bounds = controls->bounds();
  Canvas canvas({0, 0, bounds.width(), bounds.height() + 60});
  canvas.fill_rect({0, 0, bounds.width(), bounds.height() + 60},
                   {.color = {1, 1, 1, 1}});
  canvas.draw_list(controls, {-bounds.x0, -bounds.y0});
  text.shape("Printed by NewGUI", text::FontRole::plain)
      .draw(canvas, {6, bounds.height() + 18}, {.color = {0, 0, 0, 1}});
  text.shape("Bold and blue", text::FontRole::bold)
      .draw(canvas, {6, bounds.height() + 38},
            {.color = {0.1F, 0.2F, 0.7F, 1}});
  canvas.draw_image(picture, {0, 0, 16, 16},
                    {150, bounds.height() + 24, 182, bounds.height() + 56});
  return canvas.finish();
}

// 16 × 16 pixels in four colored quarters, registered.
ImageHandle make_picture() {
  std::vector<std::uint8_t> rgba(std::size_t{16} * 16 * 4);
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 16; x++) {
      const std::span<std::uint8_t> p = std::span(rgba).subspan(
          static_cast<std::size_t>((y * 16) + x) * 4, 4);
      const bool right = x >= 8;
      const bool bottom = y >= 8;
      p[0] = right ? std::uint8_t{255} : std::uint8_t{0};
      p[1] = bottom ? std::uint8_t{200} : std::uint8_t{0};
      p[2] = !right && !bottom ? std::uint8_t{255} : std::uint8_t{0};
      p[3] = std::uint8_t{255};
    }
  }
  return ImageRegistry::get_default()
      .add({.width = 16, .height = 16, .stride = 64, .bytes = rgba})
      .value_or(0);
}

TEST(PdfDocumentTest, AnExportLooksAsOnTheScreen) {
  // What is tested: The gallery of the Haiku look with text in the
  // bundled Noto Sans (regular and bold) and a picture scaled up twice,
  // exported as a PDF page (export_pdf()) and rastered at 96 dpi, against
  // the same rendered by the Skia backend on the CPU at scale 1; the text
  // pdftotext reads from the page.
  // Success criteria: The page has the list's size in pixels (its bounds
  // times 0.75 points); it looks like the CPU rendering as two
  // rasterizers' images do (compare_rasterizers()); both lines are text in
  // the file, not just shapes. Skipped without pdftoppm and pdftotext.
  // Why it matters: A window exported or printed must show what the
  // screen shows: the same controls, text and pictures at the same places
  // (specification 19.4).
  //
  // Given
  if (!can_raster() || !can_read_text()) {
    GTEST_SKIP() << "no pdftoppm or pdftotext";
  }
  const auto text = text::FontTextSystem::create_bundled(12);
  ASSERT_TRUE(text.has_value());
  const ImageHandle picture = make_picture();
  const DisplayListRef list = gallery(**text, picture);
  SkiaBackend cpu;
  for (const text::FontFile& font : (*text)->fonts()) {
    (void)cpu.add_font(font.id, font.data, font.face_index);
  }

  // When
  const auto pdf = export_pdf(*list, list->bounds(), {}, text->get());
  const Image page = pdf.has_value() ? raster(*pdf, 96) : Image{};
  const std::string words = pdf.has_value() ? text_of(*pdf) : std::string();
  const auto reference = render_to_image(cpu, *list);
  (void)ImageRegistry::get_default().release(picture);

  // Then
  ASSERT_TRUE(pdf.has_value()) << pdf.error().message;
  ASSERT_TRUE(reference.has_value());
  EXPECT_EQ(page.width(), reference->width());
  EXPECT_EQ(page.height(), reference->height());
  const RasterizerComparison alike = compare_rasterizers(*reference, page);
  EXPECT_TRUE(alike.passed) << alike.describe();
  EXPECT_NE(words.find("Printed by NewGUI"), std::string::npos) << words;
  EXPECT_NE(words.find("Bold and blue"), std::string::npos) << words;
}

TEST(PdfDocumentTest, PagesHaveTheirSizesAndPlaces) {
  // What is tested: A document (PdfDocument) with a title and three pages:
  // US Letter with a square of 100 × 100 logical pixels at one inch from
  // the top left corner, red, its right half painted over in blue under a
  // clip; 300 × 200 points with the square at 2 points per pixel; and
  // 100 × 50 points left empty; rastered at 72 dpi.
  // Success criteria: Three pages; they are 612 × 792, 300 × 200 and
  // 100 × 50 pixels; the square covers 75 × 75 points from (72, 72) on the
  // first page and 200 × 200 points from (10, 0) on the second, red on the
  // left, blue on the right, white just outside; the document says its
  // title. Skipped without pdftoppm, except the counts.
  // Why it matters: Printing places views on paper: the page size, the
  // position and the scale given must be the ones on paper.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});
  canvas.fill_rect({0, 0, 100, 100}, {.color = {1, 0, 0, 1}});
  canvas.save();
  canvas.clip_rect({50, 0, 100, 100});
  canvas.fill_rect({0, 0, 100, 100}, {.color = {0, 0, 1, 1}});
  canvas.restore();
  const DisplayListRef square = canvas.finish();
  SkiaBackend backend;
  std::ostringstream out(std::ios::binary);

  // When
  {
    PdfDocument document(backend, out, {.title = "Three pages"});
    ASSERT_TRUE(document.begin_page({612, 792}).has_value());
    ASSERT_TRUE(document.draw(*square, {0, 0, 100, 100}, {72, 72}).has_value());
    ASSERT_TRUE(document.begin_page({300, 200}).has_value());
    ASSERT_TRUE(
        document.draw(*square, {0, 0, 100, 100}, {10, 0}, 2).has_value());
    ASSERT_TRUE(document.begin_page({100, 50}).has_value());
    EXPECT_EQ(document.page_count(), 3);
    ASSERT_TRUE(document.close().has_value());
  }
  const std::string bytes = out.str();
  const std::span<const std::byte> pdf(
      ngui::test::byte_pointer<std::byte>(bytes.data()), bytes.size());

  // Then
  EXPECT_TRUE(bytes.starts_with("%PDF-"));
  EXPECT_NE(bytes.find("Three pages"), std::string::npos);
  if (!can_raster()) {
    GTEST_SKIP() << "no pdftoppm";
  }
  const Image letter = raster(pdf, 72, 1);
  const Image wide = raster(pdf, 72, 2);
  const Image small = raster(pdf, 72, 3);
  EXPECT_EQ(letter.width(), 612);
  EXPECT_EQ(letter.height(), 792);
  EXPECT_EQ(wide.width(), 300);
  EXPECT_EQ(wide.height(), 200);
  EXPECT_EQ(small.width(), 100);
  EXPECT_EQ(small.height(), 50);
  const Rgba8 red{.r = 255, .g = 0, .b = 0, .a = 255};
  const Rgba8 blue{.r = 0, .g = 0, .b = 255, .a = 255};
  const Rgba8 white{.r = 255, .g = 255, .b = 255, .a = 255};
  EXPECT_EQ(letter.at(73, 73), red);
  EXPECT_EQ(letter.at(108, 145), red);
  EXPECT_EQ(letter.at(111, 73), blue);
  EXPECT_EQ(letter.at(145, 145), blue);
  EXPECT_EQ(letter.at(70, 100), white);
  EXPECT_EQ(letter.at(148, 100), white);
  EXPECT_EQ(wide.at(11, 1), red);
  EXPECT_EQ(wide.at(108, 198), red);
  EXPECT_EQ(wide.at(112, 1), blue);
  EXPECT_EQ(wide.at(208, 198), blue);
  EXPECT_EQ(wide.at(8, 100), white);
  EXPECT_EQ(wide.at(212, 100), white);
  EXPECT_EQ(small.at(50, 25), white);
}

// A stream buffer that fails every write.
class FailingBuffer : public std::streambuf {
 protected:
  int_type overflow(int_type /* c*/) override { return traits_type::eof(); }
};

TEST(PdfDocumentTest, AFactorBeyondFloatIsRefused) {
  // What is tested: draw() with 1e38 points per pixel, which times the
  // resolution's 8 dots per point is beyond float, and with
  // FLT_MAX / 4; then with the default factor.
  // Success criteria: Both huge factors are invalid_argument and leave the
  // page usable: the default factor draws afterwards.
  // Why it matters: The infinite scale made NaN device coordinates, which
  // std::clamp() passed on to a cast to int: undefined, and a blank page.
  //
  // Given
  Canvas canvas({0, 0, 40, 30});
  canvas.fill_rect({5, 5, 35, 25}, {.color = {0, 0.5F, 0, 1}});
  const DisplayListRef list = canvas.finish();
  SkiaBackend backend;
  std::ostringstream out(std::ios::binary);
  PdfDocument document(backend, out);
  ASSERT_TRUE(document.begin_page({100, 100}).has_value());

  // When
  const auto huge = document.draw(*list, list->bounds(), {0, 0}, 1e38F);
  const auto near_max = document.draw(*list, list->bounds(), {0, 0},
                                      std::numeric_limits<float>::max() / 4);
  const auto plain = document.draw(*list, list->bounds(), {0, 0});

  // Then
  ASSERT_FALSE(huge.has_value());
  EXPECT_EQ(huge.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(near_max.has_value());
  EXPECT_EQ(near_max.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(plain.has_value());
  EXPECT_TRUE(document.close().has_value());
}

TEST(PdfDocumentTest, ItIsTheSameEveryTimeAndSaysWhatIsWrong) {
  // What is tested: The same list exported twice; a document closed
  // without pages; wrong uses: bounds that are empty or not finite, a scale
  // of 0, a page of 0 points or of more than pdf_max_page_size, drawing
  // without a page or with an empty area, beginning a page after close(),
  // a stream that fails.
  // Success criteria: Both exports are the same bytes; the document
  // without pages is a PDF with one page; the wrong uses are
  // invalid_argument, the failing stream io_error, a second close() does
  // nothing.
  // Why it matters: Documents are compared and archived: the same content
  // must give the same file, without dates or random IDs; and a program
  // must learn why nothing was printed.
  //
  // Given
  Canvas canvas({0, 0, 40, 30});
  canvas.fill_rect({5, 5, 35, 25}, {.color = {0, 0.5F, 0, 1}});
  const DisplayListRef list = canvas.finish();
  SkiaBackend backend;
  std::ostringstream empty(std::ios::binary);
  FailingBuffer failing;
  std::ostream broken(&failing);

  // When
  const auto first = export_pdf(*list, list->bounds());
  const auto second = export_pdf(*list, list->bounds());
  {
    PdfDocument document(backend, empty);
    ASSERT_TRUE(document.close().has_value());
    EXPECT_TRUE(document.close().has_value());
    const auto after_close = document.begin_page({10, 10});
    ASSERT_FALSE(after_close.has_value());
    EXPECT_EQ(after_close.error().code, ErrorCode::invalid_argument);
  }
  std::ostringstream unused(std::ios::binary);
  PdfDocument document(backend, unused);
  const auto without_page = document.draw(*list, list->bounds(), {0, 0});
  const auto zero_page = document.begin_page({0, 10});
  const auto huge_page = document.begin_page({10, pdf_max_page_size + 1});
  ASSERT_TRUE(document.begin_page({10, 10}).has_value());
  const auto empty_area = document.draw(*list, {0, 0, 0, 10}, {0, 0});
  const auto zero_scale = document.draw(*list, list->bounds(), {0, 0}, 0);
  const auto empty_bounds = export_pdf(*list, {0, 0, 0, 0});
  const auto infinite =
      export_pdf(*list, {0, 0, std::numeric_limits<float>::infinity(), 1});
  const auto no_scale = export_pdf(*list, list->bounds(), {.scale = 0});
  PdfExportBackend exporter;
  const auto failed = exporter.write(*list, list->bounds(), broken, {});

  // Then
  ASSERT_TRUE(first.has_value()) << first.error().message;
  ASSERT_TRUE(second.has_value());
  EXPECT_EQ(*first, *second);
  EXPECT_TRUE(text_event(*first).starts_with("%PDF-"));
  EXPECT_TRUE(empty.str().starts_with("%PDF-"));
  EXPECT_NE(empty.str().find("%%EOF"), std::string::npos);
  for (const auto* wrong :
       {&without_page, &zero_page, &huge_page, &empty_area, &zero_scale}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::invalid_argument);
  }
  for (const auto* wrong : {&empty_bounds, &infinite, &no_scale}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::invalid_argument);
  }
  ASSERT_FALSE(failed.has_value());
  EXPECT_EQ(failed.error().code, ErrorCode::io_error);
}

TEST(PdfDocumentTest, AStreamThatThrowsIsAnErrorOfClose) {
  // What is tested: Documents written to a stream that fails and throws
  // for it (exceptions() with badbit and failbit): one closed with
  // close(), one destroyed unclosed.
  // Success criteria: close() gives io_error and throws nothing; the
  // destructor throws nothing either (the test would end in
  // std::terminate).
  // Why it matters: Finding 7 of the defect analysis 2026-12-19T12-40-14: the
  // stream's exception left close() before its check, against the API's rule of
  // errors as values, and out of the destructor it ended the process.
  //
  // Given
  SkiaBackend backend;
  FailingBuffer failing;
  std::ostream throwing(&failing);
  throwing.exceptions(std::ios::badbit | std::ios::failbit);
  std::expected<void, Error> closed = {};

  // When
  {
    PdfDocument document(backend, throwing);
    EXPECT_NO_THROW(closed = document.close());
  }
  throwing.clear();
  {
    const PdfDocument unclosed(backend, throwing);
  }

  // Then
  ASSERT_FALSE(closed.has_value());
  EXPECT_EQ(closed.error().code, ErrorCode::io_error);
}

TEST(PdfDocumentTest, ARefusedExportWritesNothing) {
  // What is tested: PdfExportBackend::write() into a stream that already
  // holds "before", with bounds that make a page larger than PDF allows
  // and with a resolution so high that the page's factor overflows; then
  // with bounds it can export.
  // Success criteria: Both refused exports are invalid_argument and leave
  // the stream holding "before" alone; the export that succeeds appends a
  // PDF to it.
  // Why it matters: The caller's stream is often a file. A document that
  // is given up still writes what it has (an empty page), so a refused
  // export would otherwise leave a valid PDF without the drawing behind,
  // which reads as a success.
  //
  // Given
  Canvas canvas({0, 0, 40, 30});
  canvas.fill_rect({5, 5, 35, 25}, {.color = {0, 0.5F, 0, 1}});
  const DisplayListRef list = canvas.finish();
  PdfExportBackend exporter(nullptr);
  PdfExportBackend overflowing_exporter(nullptr, {.resolution = 3e38F});
  std::ostringstream out(std::ios::binary);
  out << "before";

  // When
  const auto too_large = exporter.write(*list, {0, 0, 100000, 10}, out, {});
  const auto overflowing = overflowing_exporter.write(
      *list, {0, 0, 0.001F, 0.001F}, out, {.scale = 1e6F});
  const std::string after_refusals = out.str();
  const auto exported = exporter.write(*list, list->bounds(), out, {});
  const std::string after_export = out.str();

  // Then
  ASSERT_FALSE(too_large.has_value());
  EXPECT_EQ(too_large.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(overflowing.has_value());
  EXPECT_EQ(overflowing.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(after_refusals, "before");
  EXPECT_TRUE(exported.has_value());
  EXPECT_TRUE(after_export.starts_with("before%PDF-")) << after_export.size();
}

TEST(PdfDocumentTest, EveryArgumentIsChecked) {
  // What is tested: begin_page() with a height of 0, a width beyond
  // pdf_max_page_size and a width that is not a number; draw() with an
  // area of no height or not finite, a place that is not finite and a
  // factor that is not a number; export_pdf() with bounds of no height,
  // bounds that make a page larger than PDF allows, and a resolution so
  // high that the page's factor overflows; a resolution of 0; the export
  // backend's capabilities and two exports through one backend.
  // Success criteria: The wrong uses are invalid_argument; a resolution
  // of 0 gives the same bytes as the default 576 it falls back to; the
  // export backend reports Bézier paths and concave polygons, nothing
  // else; both exports through one backend succeed with the same bytes.
  // Why it matters: Printing passes sizes and factors from the user's
  // settings (specification 19.4); a wrong one must be refused with a
  // reason instead of giving a broken document.
  //
  // Given
  Canvas canvas({0, 0, 40, 30});
  canvas.fill_rect({5, 5, 35, 25}, {.color = {0, 0.5F, 0, 1}});
  const DisplayListRef list = canvas.finish();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  SkiaBackend backend;
  std::ostringstream unused(std::ios::binary);
  PdfDocument document(backend, unused);
  const auto text = text::FontTextSystem::create_bundled(12);
  ASSERT_TRUE(text.has_value());
  PdfExportBackend exporter(text->get());
  std::ostringstream once(std::ios::binary);
  std::ostringstream twice(std::ios::binary);

  // When
  const auto flat_page = document.begin_page({10, 0});
  const auto wide_page = document.begin_page({pdf_max_page_size + 1, 10});
  const auto unknown_page = document.begin_page({nan, 10});
  ASSERT_TRUE(document.begin_page({10, 10}).has_value());
  const auto flat_area = document.draw(*list, {0, 0, 10, 0}, {0, 0});
  const auto unknown_area = document.draw(*list, {0, 0, nan, 10}, {0, 0});
  const auto unknown_place = document.draw(*list, list->bounds(), {nan, 0});
  const auto unknown_factor = document.draw(*list, list->bounds(), {0, 0}, nan);
  const auto flat_bounds = export_pdf(*list, {0, 0, 10, 0});
  const auto too_large = export_pdf(*list, {0, 0, 100000, 10});
  const auto overflowing =
      export_pdf(*list, {0, 0, 0.001F, 0.001F}, {.scale = 1e6F}, nullptr,
                 {.resolution = 3e38F});
  const auto unresolved =
      export_pdf(*list, list->bounds(), {}, nullptr, {.resolution = 0});
  const auto resolved = export_pdf(*list, list->bounds(), {}, nullptr, {});
  const auto first = exporter.write(*list, list->bounds(), once, {});
  const auto second = exporter.write(*list, list->bounds(), twice, {});

  // Then
  for (const auto* wrong : {&flat_page, &wide_page, &unknown_page, &flat_area,
                            &unknown_area, &unknown_place, &unknown_factor}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::invalid_argument);
  }
  for (const auto* wrong : {&flat_bounds, &too_large, &overflowing}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::invalid_argument);
  }
  ASSERT_TRUE(unresolved.has_value() && resolved.has_value());
  EXPECT_EQ(*unresolved, *resolved);
  extension::Caps caps;
  caps.bezier_paths = true;
  caps.concave_polygons = true;
  EXPECT_EQ(PdfExportBackend::capabilities(), caps);
  EXPECT_TRUE(first.has_value());
  EXPECT_TRUE(second.has_value());
  EXPECT_EQ(once.str(), twice.str());
}

}  // namespace
