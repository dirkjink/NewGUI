/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The print service of ngui_skia: the PDF printer, CUPS (a stand-in library,
// tests/print/fake_cups.cpp, where there is CUPS), the raster pages of GDI,
// and on Windows the printer "Microsoft Print to PDF" where it is installed.

#include <libngui/error.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/print/skia_print_service.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/text/font_text_system.hpp>

#include "look/look_gallery.hpp"
#include "poppler.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::span<const std::byte> bytes(const std::string& text) {
  return std::as_bytes(std::span(text));
}

// A square of 100 × 100 logical pixels, red with a blue right half.
gfx::DisplayListRef make_square() {
  gfx::Canvas canvas({0, 0, 100, 100});
  canvas.fill_rect({0, 0, 100, 100}, {.color = {1, 0, 0, 1}});
  canvas.fill_rect({50, 0, 100, 100}, {.color = {0, 0, 1, 1}});
  return canvas.finish();
}

// Installs \a service as the default one while it lives.
class ScopedService {
 public:
  explicit ScopedService(print::PrintService* service) {
    print::PrintService::set_default(service);
  }

  ~ScopedService() { print::PrintService::set_default(nullptr); }
  ScopedService(const ScopedService&) = delete;
  ScopedService& operator=(const ScopedService&) = delete;
  ScopedService(ScopedService&&) = delete;
  ScopedService& operator=(ScopedService&&) = delete;
};

// A job "Squares" on US Letter: the square at the printable rectangle's
// corner on page 1, at (100, 0) at 200 % on page 2.
std::expected<void, Error> print_squares(const print::PrintSettings& base) {
  print::PrintJob job("Squares");
  print::PrintSettings settings = base;
  settings.paper = print::Paper::letter();
  job.set_settings(settings);
  if (auto begun = job.begin_job(); !begun.has_value()) {
    return begun;
  }
  (void)job.draw_list(make_square(), {0, 0, 100, 100}, {0, 0});
  job.spool_page();
  settings.scale = 200;
  job.set_settings(settings);
  (void)job.draw_list(make_square(), {0, 0, 100, 100}, {100, 0});
  return job.commit_job();
}

TEST(SkiaPrintTest, ThePdfPrinterWritesTheJob) {
  // What is tested: A service without the system's printers, installed as
  // the default; the job "Squares" (two pages of US Letter, the square of
  // 100 logical pixels at the corner of the printable rectangle, then at
  // 200 % at (100, 0) of it) printed on the PDF printer into a file,
  // rastered at 72 dpi.
  // Success criteria: The service has only the PDF printer, as default;
  // the file is a PDF titled "Squares" with two pages of 612 × 792; the
  // square covers 75 × 75 points from (36, 36), red then blue, on page 1
  // and 150 × 150 points from (136, 36) on page 2. Skipped without
  // pdftoppm, except the file and its title.
  // Why it matters: Printing to a PDF file works everywhere, also without
  // a printer, and is what a print preview and an archive need.
  //
  // Given
  print::SkiaPrintService service(nullptr, {.system_printers = false});
  const ScopedService installed(&service);
  const std::filesystem::path file =
      std::filesystem::path(testing::TempDir()) / "squares.pdf";
  std::filesystem::remove(file);
  print::PrintSettings settings;
  settings.printer = std::string(print::pdf_file_printer);
  settings.file = file.string();

  // When
  const std::vector<print::PrinterInfo> printers = service.printers();
  const auto printed = print_squares(settings);
  const std::string pdf = read_file(file);

  // Then
  ASSERT_TRUE(printed.has_value()) << printed.error().message;
  ASSERT_EQ(printers.size(), 1U);
  EXPECT_EQ(printers[0].name, print::pdf_file_printer);
  EXPECT_TRUE(printers[0].is_default);
  EXPECT_TRUE(printers[0].writes_file);
  EXPECT_TRUE(pdf.starts_with("%PDF-"));
  EXPECT_NE(pdf.find("Squares"), std::string::npos);
  if (!can_raster()) {
    GTEST_SKIP() << "no pdftoppm";
  }
  const Image first = raster(bytes(pdf), 72, 1);
  const Image second = raster(bytes(pdf), 72, 2);
  EXPECT_EQ(first.width(), 612);
  EXPECT_EQ(first.height(), 792);
  EXPECT_EQ(second.width(), 612);
  const Rgba8 red{.r = 255, .g = 0, .b = 0, .a = 255};
  const Rgba8 blue{.r = 0, .g = 0, .b = 255, .a = 255};
  const Rgba8 white{.r = 255, .g = 255, .b = 255, .a = 255};
  EXPECT_EQ(first.at(37, 37), red);
  EXPECT_EQ(first.at(110, 110), blue);
  EXPECT_EQ(first.at(34, 37), white);
  EXPECT_EQ(first.at(112, 37), white);
  EXPECT_EQ(second.at(137, 37), red);
  EXPECT_EQ(second.at(284, 184), blue);
  EXPECT_EQ(second.at(288, 100), white);
}

TEST(SkiaPrintTest, ThePdfFileNameIsUtf8) {
  // What is tested: The job "Squares" printed on the PDF printer into a
  // file whose name has letters beyond ASCII ("Übersicht-ñ.pdf"), given
  // in UTF-8 as PrintSettings::file is.
  // Success criteria: The job succeeds and the file of that name (made
  // from the UTF-8 bytes) is a PDF.
  // Why it matters: Paths are UTF-8 throughout the API; under MSVC a
  // narrow std::string path is taken in the system's code page, which
  // gives another name or fails while the job reports success.
  //
  // Given
  print::SkiaPrintService service(nullptr, {.system_printers = false});
  const ScopedService installed(&service);
  const std::u8string name = u8"Übersicht-ñ.pdf";
  const std::filesystem::path file =
      std::filesystem::path(testing::TempDir()) / name;
  std::filesystem::remove(file);
  const std::u8string utf8 = file.u8string();
  print::PrintSettings settings;
  settings.printer = std::string(print::pdf_file_printer);
  settings.file = std::string(utf8.begin(), utf8.end());

  // When
  const auto printed = print_squares(settings);
  const std::string pdf = read_file(file);
  std::filesystem::remove(file);

  // Then
  ASSERT_TRUE(printed.has_value()) << printed.error().message;
  EXPECT_TRUE(pdf.starts_with("%PDF-"));
}

#if defined(LIBNGUI_TEST_FAKE_CUPS)
TEST(SkiaPrintTest, CupsGetsTheDocument) {
  // What is tested: A service with a stand-in for libcups (destinations
  // Office as default with a description, Lab, Lab/duplex, Broken); the job
  // "Squares" printed on Lab/duplex in 3 copies and on the PDF printer;
  // then on Broken.
  // Success criteria: The printers are the four destinations, then the
  // PDF printer, which is not the default; CUPS gets a job on Lab titled
  // "Squares" with copies=3 in application/pdf, the same bytes the PDF
  // printer writes; Broken is io_error with CUPS's message.
  // Why it matters: On Linux, BSD and macOS printing goes through CUPS; a
  // job must reach the printer chosen, with its copies, as the document a
  // user would preview.
  //
  // Given
  const std::filesystem::path directory =
      std::filesystem::path(testing::TempDir()) / "fakecups";
  std::filesystem::create_directories(directory);
  std::filesystem::remove(directory / "job.pdf");
  const std::string directory_name = directory.string();
  const ScopedEnvironment fake_directory("FAKE_CUPS_DIR",
                                         directory_name.c_str());
  print::SkiaPrintService service(nullptr,
                                  {.cups_library = LIBNGUI_TEST_FAKE_CUPS});
  const ScopedService installed(&service);
  print::PrintSettings settings;
  settings.printer = "Lab/duplex";
  settings.copies = 3;
  print::PrintSettings to_file;
  to_file.printer = std::string(print::pdf_file_printer);
  to_file.file = (directory / "file.pdf").string();
  print::PrintSettings broken;
  broken.printer = "Broken";

  // When
  const std::vector<print::PrinterInfo> printers = service.printers();
  const auto printed = print_squares(settings);
  const auto filed = print_squares(to_file);
  const auto refused = print_squares(broken);

  // Then
  ASSERT_EQ(printers.size(), 5U);
  EXPECT_EQ(printers[0].name, "Office");
  EXPECT_EQ(printers[0].description, "Office printer");
  EXPECT_TRUE(printers[0].is_default);
  EXPECT_EQ(printers[2].name, "Lab/duplex");
  EXPECT_EQ(printers[4].name, print::pdf_file_printer);
  EXPECT_FALSE(printers[4].is_default);
  ASSERT_TRUE(printed.has_value()) << printed.error().message;
  ASSERT_TRUE(filed.has_value()) << filed.error().message;
  EXPECT_EQ(read_file(directory / "job.txt"),
            "printer=Lab\ntitle=Squares\nformat=application/pdf\ncopies=3\n");
  const std::string sent = read_file(directory / "job.pdf");
  EXPECT_TRUE(sent.starts_with("%PDF-"));
  EXPECT_EQ(sent, read_file(directory / "file.pdf"));
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::io_error);
  EXPECT_NE(refused.error().message.find("the printer is broken"),
            std::string::npos);
}
#endif

TEST(SkiaPrintTest, WithoutCupsThereIsOnlyThePdfPrinter) {
  // What is tested: A service whose CUPS library does not exist (without
  // the system's printers on Windows); a job for a printer "Office" and
  // one on the PDF printer without a file.
  // Success criteria: Only the PDF printer, as default; "Office" is
  // not_found at begin_job(), the PDF printer without a file
  // invalid_argument.
  // Why it matters: A machine without CUPS still prints to PDF, and a
  // program learns why its printer is not there.
  //
  // Given
#if defined(_WIN32)
  print::SkiaPrintService service(nullptr, {.system_printers = false});
#else
  print::SkiaPrintService service(
      nullptr, {.cups_library = "/nonexistent/libcups.so.2"});
#endif
  const ScopedService installed(&service);
  print::PrintSettings office;
  office.printer = "Office";
  print::PrintSettings no_file;
  no_file.printer = std::string(print::pdf_file_printer);

  // When
  const std::vector<print::PrinterInfo> printers = service.printers();
  const auto unknown = print_squares(office);
  const auto without_file = print_squares(no_file);

  // Then
  ASSERT_EQ(printers.size(), 1U);
  EXPECT_TRUE(printers[0].is_default);
  ASSERT_FALSE(unknown.has_value());
  EXPECT_EQ(unknown.error().code, ErrorCode::not_found);
  ASSERT_FALSE(without_file.has_value());
  EXPECT_EQ(without_file.error().code, ErrorCode::invalid_argument);
}

TEST(SkiaPrintTest, RasterPagesLookAsThePdf) {
  // What is tested: A page of 300 × 200 points with the gallery of the
  // Haiku look and a line of text at the corner and the square at (200,
  // 20) at 0.5 points per pixel, rastered for GDI (render_page()) at 72 and
  // at 96 dpi, and printed as PDF and rastered by pdftoppm at 96 dpi;
  // pages without a size or resolution.
  // Success criteria: 300 × 200 pixels at 72 dpi with the square's red at
  // (201, 21) and blue at (248, 68), white around; 400 × 267 at 96 dpi,
  // looking like the PDF (compare_rasterizers()); invalid_argument for the
  // wrong pages. The PDF comparison is skipped without pdftoppm.
  // Why it matters: On Windows pages reach the printer as these rasters;
  // they must show what the PDF shows.
  //
  // Given
  const auto text = text::FontTextSystem::create_bundled(12);
  ASSERT_TRUE(text.has_value());
  print::SkiaPrintService service(text->get(), {.system_printers = false});
  gfx::Canvas canvas({0, 0, 240, 160});
  canvas.fill_rect({0, 0, 240, 160}, {.color = {0.9F, 0.9F, 0.9F, 1}});
  canvas.draw_list(look_gallery(*look::create_haiku_look()), {0, 0});
  (*text)
      ->shape("Printed", text::FontRole::plain)
      .draw(canvas, {8, 150}, {.color = {0, 0, 0, 1}});
  const print::PrintPage page{.size = {300, 200},
                              .placements = {{.list = canvas.finish(),
                                              .area = {0, 0, 240, 160},
                                              .at = {0, 0},
                                              .points_per_pixel = 0.75F},
                                             {.list = make_square(),
                                              .area = {0, 0, 100, 100},
                                              .at = {200, 20},
                                              .points_per_pixel = 0.5F}}};
  const std::filesystem::path file =
      std::filesystem::path(testing::TempDir()) / "page.pdf";
  print::PrintSettings settings;
  settings.printer = std::string(print::pdf_file_printer);
  settings.file = file.string();

  // When
  const auto small = service.render_page(page, 72);
  const auto screen = service.render_page(page, 96);
  const auto printed = service.print("Page", std::span(&page, 1), settings);
  const auto no_size =
      service.render_page({.size = {0, 200}, .placements = {}}, 72);
  const auto no_dpi = service.render_page(page, 0);

  // Then
  ASSERT_TRUE(small.has_value()) << small.error().message;
  ASSERT_TRUE(screen.has_value());
  ASSERT_TRUE(printed.has_value());
  const Image at72 = Image::from_bitmap(*small);
  const Image at96 = Image::from_bitmap(*screen);
  EXPECT_EQ(at72.width(), 300);
  EXPECT_EQ(at72.height(), 200);
  EXPECT_EQ(at72.at(201, 21), (Rgba8{255, 0, 0, 255}));
  EXPECT_EQ(at72.at(248, 68), (Rgba8{0, 0, 255, 255}));
  EXPECT_EQ(at72.at(251, 21), (Rgba8{255, 255, 255, 255}));
  EXPECT_EQ(at96.width(), 400);
  EXPECT_EQ(at96.height(), 267);
  for (const auto* wrong : {&no_size, &no_dpi}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::invalid_argument);
  }
  if (!can_raster()) {
    GTEST_SKIP() << "no pdftoppm";
  }
  const Image pdf = raster(bytes(read_file(file)), 96);
  const RasterizerComparison alike = compare_rasterizers(pdf, at96);
  EXPECT_TRUE(alike.passed) << alike.describe();
}

TEST(SkiaPrintTest, WindowsPrintsThroughGdi) {
  // What is tested: On Windows, the job "Squares" on the printer
  // "Microsoft Print to PDF" with a file (DOCINFO::lpszOutput), where that
  // printer is installed.
  // Success criteria: The service lists the printer; the job succeeds and
  // the file is a PDF. Skipped elsewhere and without that printer.
  // Why it matters: GDI is how Windows prints; this printer is the one a
  // machine without paper has, and it writes what GDI got.
  //
  // Given
  print::SkiaPrintService service;
  const std::vector<print::PrinterInfo> printers = service.printers();
  const bool has_printer =
      std::ranges::any_of(printers, [](const print::PrinterInfo& printer) {
        return printer.name == "Microsoft Print to PDF";
      });
  if (!has_printer) {
    GTEST_SKIP() << "no printer Microsoft Print to PDF";
  }
  const ScopedService installed(&service);
  const std::filesystem::path file =
      std::filesystem::path(testing::TempDir()) / "gdi.pdf";
  std::filesystem::remove(file);
  print::PrintSettings settings;
  settings.printer = "Microsoft Print to PDF";
  settings.file = file.string();

  // When
  const auto printed = print_squares(settings);

  // Then
  ASSERT_TRUE(printed.has_value()) << printed.error().message;
  EXPECT_TRUE(read_file(file).starts_with("%PDF-"));
}

}  // namespace
