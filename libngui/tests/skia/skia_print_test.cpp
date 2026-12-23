/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The print service of ngui_skia: the PDF printer, CUPS (a stand-in library,
// tests/print/fake_cups.cpp, where there is CUPS), the raster pages of GDI,
// and on Windows the printer "Microsoft Print to PDF" where it is installed.

#include "look/look_gallery.hpp"
#include "poppler.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/print/skia_print_service.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#if !LIBNGUI_IS(OS_WINDOWS)
#  include <signal.h>  // NOLINT(modernize-deprecated-headers): SIGXFSZ
#  include <sys/resource.h>
#endif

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
  // "Squares" with copies=3 and the instance's saved option sides, not its
  // copies, in application/pdf, the same bytes the PDF printer writes; Broken
  // is io_error with CUPS's message. Why it matters: On Linux, BSD and macOS
  // printing goes through CUPS; a job must reach the printer chosen, with its
  // copies, as the document a user would preview, and an instance is nothing
  // but its options.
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
            "printer=Lab\ntitle=Squares\nformat=application/pdf\ncopies=3\n"
            "sides=two-sided-long-edge\n");
  const std::string sent = read_file(directory / "job.pdf");
  EXPECT_TRUE(sent.starts_with("%PDF-"));
  EXPECT_EQ(sent, read_file(directory / "file.pdf"));
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::io_error);
  EXPECT_NE(refused.error().message.find("the printer is broken"),
            std::string::npos);
}

TEST(SkiaPrintTest, CupsGetsNoMoreCopiesThanItTakes) {
  // What is tested: A service with a stand-in for libcups; print() called
  // on the service itself (no PrintJob before it) for the printer Lab with
  // 2,000,000,000 copies.
  // Success criteria: CUPS gets the job with copies=9999.
  // Why it matters: A program may hand a job to the service directly, so
  // the settings are normalized by no one. CUPS refuses a job beyond its
  // MaxCopies (9999 by default), and a printer that took the number would
  // print without end.
  //
  // Given
  const std::filesystem::path directory =
      std::filesystem::path(testing::TempDir()) / "fakecups-copies";
  std::filesystem::create_directories(directory);
  const std::string directory_name = directory.string();
  const ScopedEnvironment fake_directory("FAKE_CUPS_DIR",
                                         directory_name.c_str());
  print::SkiaPrintService service(nullptr,
                                  {.cups_library = LIBNGUI_TEST_FAKE_CUPS});
  print::PrintSettings settings;
  settings.printer = "Lab";
  settings.copies = 2'000'000'000;
  const print::PrintPage page{.size = {100, 100},
                              .placements = {{.list = make_square(),
                                              .area = {0, 0, 10, 10},
                                              .at = {0, 0},
                                              .points_per_pixel = 1}}};

  // When
  const auto printed = service.print("Many", std::span(&page, 1), settings);

  // Then
  ASSERT_TRUE(printed.has_value()) << printed.error().message;
  EXPECT_EQ(read_file(directory / "job.txt"),
            "printer=Lab\ntitle=Many\nformat=application/pdf\ncopies=9999\n");
}
#endif

#if defined(LIBNGUI_TEST_FAKE_CUPS)
TEST(SkiaPrintTest, CupsListsWhatItHasAndSaysWhyItFails) {
  // What is tested: The stand-in for libcups with no destinations and no
  // list, with an empty list, with a destination without a name; a job
  // on Lab without the stand-in's directory (it cannot finish the
  // document), on Lab when it refuses the document (but finishes it), on
  // Broken when CUPS has no message; a CUPS library without CUPS's functions
  // (Linux only). Success criteria: Without destinations there is only the PDF
  // printer, the default; the nameless destination is left out (four printers
  // and the PDF printer); every failed job is io_error with CUPS's
  // message, "unknown error" when it has none; a library without CUPS's
  // functions gives only the PDF printer.
  // Why it matters: A print system without printers or with a printer
  // that fails must leave the program a working PDF printer and a reason
  // it can show.
  //
  // Given
  print::SkiaPrintService service(nullptr,
                                  {.cups_library = LIBNGUI_TEST_FAKE_CUPS});
  const ScopedService installed(&service);
  print::PrintSettings lab;
  lab.printer = "Lab";
  print::PrintSettings broken;
  broken.printer = "Broken";
  const auto printers_in = [&](const char* mode) {
    const ScopedEnvironment variable("FAKE_CUPS_MODE", mode);
    return service.printers();
  };

  // When
  const std::vector<print::PrinterInfo> none = printers_in("none");
  const std::vector<print::PrinterInfo> empty = printers_in("empty");
  const std::vector<print::PrinterInfo> nameless = printers_in("nameless");
  const auto unfinished = print_squares(lab);
  const std::string directory = testing::TempDir();
  const auto in_mode = [&directory](const char* mode,
                                    const print::PrintSettings& settings) {
    const ScopedEnvironment variable("FAKE_CUPS_MODE", mode);
    const ScopedEnvironment fake_directory("FAKE_CUPS_DIR", directory.c_str());
    return print_squares(settings);
  };
  const auto stalled = in_mode("stalled", lab);
  const auto silent = in_mode("silent", broken);

  // Then
  ASSERT_EQ(none.size(), 1U);
  EXPECT_EQ(none[0].name, print::pdf_file_printer);
  EXPECT_TRUE(none[0].is_default);
  ASSERT_EQ(empty.size(), 1U);
  ASSERT_EQ(nameless.size(), 5U);
  EXPECT_EQ(nameless[0].name, "Office");
  EXPECT_FALSE(nameless[4].is_default);
  for (const auto* failed : {&unfinished, &stalled, &silent}) {
    ASSERT_FALSE(failed->has_value());
    EXPECT_EQ(failed->error().code, ErrorCode::io_error);
  }
  EXPECT_EQ(unfinished.error().message, "CUPS: FAKE_CUPS_DIR is not set");
  EXPECT_EQ(stalled.error().message, "CUPS: the printer stalled");
  EXPECT_EQ(silent.error().message, "CUPS: unknown error");
#  if LIBNGUI_IS(OS_LINUX)
  const print::SkiaPrintService not_cups(nullptr,
                                         {.cups_library = "libm.so.6"});
  const std::vector<print::PrinterInfo> without = not_cups.printers();
  ASSERT_EQ(without.size(), 1U);
  EXPECT_EQ(without[0].name, print::pdf_file_printer);
#  endif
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
#if LIBNGUI_IS(OS_WINDOWS)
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

TEST(SkiaPrintTest, PrintRefusesWhatItCannotPrint) {
  // What is tested: print() of the PDF printer without pages; with a page
  // whose width or height is not a number, zero or larger than PDF allows;
  // for a printer it does not have; into a file in a folder that does not
  // exist; with a placement of an empty area; without a printer named
  // (the default, the PDF printer); on Linux into /dev/full, which takes
  // the file but no bytes.
  // Success criteria: No pages and every bad page are invalid_argument,
  // the unknown printer not_found, the missing folder and the full device
  // io_error, the empty area invalid_argument; no file is left in the
  // missing folder. The job without a printer name goes to the PDF file.
  // Why it matters: Jobs come from programs, sizes from their settings;
  // a page PDF cannot hold or a file that cannot be written must be an
  // error the program can report, not a broken or missing document.
  //
  // Given
  print::SkiaPrintService service(nullptr, {.system_printers = false});
  const std::filesystem::path folder =
      std::filesystem::path(testing::TempDir()) / "no-such-folder";
  std::filesystem::remove_all(folder);
  print::PrintSettings settings;
  settings.printer = std::string(print::pdf_file_printer);
  settings.file =
      (std::filesystem::path(testing::TempDir()) / "refused.pdf").string();
  constexpr float nan = std::numeric_limits<float>::quiet_NaN();
  constexpr float too_large = 20000;
  const std::vector<gfx::Size> bad_sizes = {{nan, 100},       {100, nan},
                                            {0, 100},         {100, 0},
                                            {too_large, 100}, {100, too_large}};
  const auto page_of = [](gfx::Size size, gfx::Rect area) {
    return print::PrintPage{.size = size,
                            .placements = {{.list = make_square(),
                                            .area = area,
                                            .at = {0, 0},
                                            .points_per_pixel = 1}}};
  };
  const auto print_page = [&](const print::PrintPage& page,
                              const print::PrintSettings& chosen) {
    return service.print("Refused", std::span(&page, 1), chosen);
  };

  // When
  const auto no_pages = service.print("Refused", {}, settings);
  std::vector<std::expected<void, Error>> bad_pages;
  bad_pages.reserve(bad_sizes.size());
  for (const gfx::Size size : bad_sizes) {
    bad_pages.push_back(print_page(page_of(size, {0, 0, 10, 10}), settings));
  }
  print::PrintSettings nowhere = settings;
  nowhere.printer = "Nowhere";
  const auto unknown = print_page(page_of({100, 100}, {0, 0, 10, 10}), nowhere);
  print::PrintSettings missing_folder = settings;
  missing_folder.file = (folder / "out.pdf").string();
  const auto unwritable =
      print_page(page_of({100, 100}, {0, 0, 10, 10}), missing_folder);
  const auto empty_area =
      print_page(page_of({100, 100}, {0, 0, 0, 10}), settings);
  print::PrintSettings default_printer = settings;
  default_printer.printer.clear();
  const auto by_default =
      print_page(page_of({100, 100}, {0, 0, 10, 10}), default_printer);

  // Then
  ASSERT_FALSE(no_pages.has_value());
  EXPECT_EQ(no_pages.error().code, ErrorCode::invalid_argument);
  for (const auto& bad : bad_pages) {
    ASSERT_FALSE(bad.has_value());
    EXPECT_EQ(bad.error().code, ErrorCode::invalid_argument);
  }
  ASSERT_FALSE(unknown.has_value());
  EXPECT_EQ(unknown.error().code, ErrorCode::not_found);
  ASSERT_FALSE(unwritable.has_value());
  EXPECT_EQ(unwritable.error().code, ErrorCode::io_error);
  EXPECT_FALSE(std::filesystem::exists(folder));
  ASSERT_FALSE(empty_area.has_value());
  EXPECT_EQ(empty_area.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(by_default.has_value());
#if LIBNGUI_IS(OS_LINUX)
  if (std::filesystem::exists("/dev/full")) {
    print::PrintSettings full = settings;
    full.file = "/dev/full";
    const auto not_written =
        print_page(page_of({100, 100}, {0, 0, 10, 10}), full);
    ASSERT_FALSE(not_written.has_value());
    EXPECT_EQ(not_written.error().code, ErrorCode::io_error);
  }
#endif
}

TEST(SkiaPrintTest, ARefusedJobLeavesTheFileAsItWas) {
  // What is tested: A file "kept.pdf" that holds "an earlier document";
  // print() of the PDF printer into it with a second page whose placement
  // has an empty area, which is refused while the pages are drawn; then
  // print() of a page that can be printed.
  // Success criteria: The refused job is invalid_argument and the file
  // still holds "an earlier document"; the job that succeeds replaces it
  // by a PDF.
  // Why it matters: "Print to file" over an existing document is how a
  // user saves a new version. A job that fails must not have emptied the
  // file or put a blank document in its place: the earlier version would
  // be lost although the call reported an error.
  //
  // Given
  print::SkiaPrintService service(nullptr, {.system_printers = false});
  const std::filesystem::path file =
      std::filesystem::path(testing::TempDir()) / "kept.pdf";
  {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << "an earlier document";
  }
  print::PrintSettings settings;
  settings.printer = std::string(print::pdf_file_printer);
  settings.file = file.string();
  const auto page_of = [](gfx::Rect area) {
    return print::PrintPage{.size = {100, 100},
                            .placements = {{.list = make_square(),
                                            .area = area,
                                            .at = {0, 0},
                                            .points_per_pixel = 1}}};
  };
  const std::vector<print::PrintPage> refused_pages = {page_of({0, 0, 10, 10}),
                                                       page_of({0, 0, 0, 10})};
  const std::vector<print::PrintPage> good_pages = {page_of({0, 0, 10, 10})};

  // When
  const auto refused = service.print("Refused", refused_pages, settings);
  const std::string after_refusal = read_file(file);
  const auto printed = service.print("Printed", good_pages, settings);
  const std::string after_print = read_file(file);
  std::error_code ignored;
  std::filesystem::remove(file, ignored);

  // Then
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(after_refusal, "an earlier document");
  EXPECT_TRUE(printed.has_value());
  EXPECT_TRUE(after_print.starts_with("%PDF-")) << after_print.size();
}

#if !LIBNGUI_IS(OS_WINDOWS)
TEST(SkiaPrintTest, AWriteThatFailsLeavesTheFileAsItWas) {
  // What is tested: print() of the PDF printer to a link to "kept.pdf", which
  // holds "an earlier document" and is only for its owner, while no file may
  // grow beyond 100 bytes (as on a full disk); then without that limit.
  // Success criteria: The first job is io_error, the file is as it was, and
  // no other file lies beside it; the second replaces it by a PDF, the link
  // is still one, and the file still is only for its owner.
  // Why it matters: Printing over an existing document is how a user saves a
  // new version. A full disk must not cost the earlier one.
  //
  // Given
  print::SkiaPrintService service(nullptr, {.system_printers = false});
  const std::filesystem::path directory =
      std::filesystem::path(testing::TempDir()) / "print-fails";
  std::filesystem::remove_all(directory);
  std::filesystem::create_directories(directory);
  const std::filesystem::path file = directory / "kept.pdf";
  const std::filesystem::path link = directory / "link.pdf";
  std::ofstream(file) << "an earlier document";
  constexpr auto owner_only =
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;
  std::filesystem::permissions(file, owner_only);
  std::filesystem::create_symlink(file, link);
  print::PrintSettings settings;
  settings.printer = std::string(print::pdf_file_printer);
  settings.file = link.string();
  const print::PrintPage page{.size = {100, 100},
                              .placements = {{.list = make_square(),
                                              .area = {0, 0, 10, 10},
                                              .at = {0, 0},
                                              .points_per_pixel = 1}}};
  rlimit before{};
  ASSERT_EQ(getrlimit(RLIMIT_FSIZE, &before), 0);
  rlimit small = before;
  small.rlim_cur = 100;

  // When
  const auto handler = signal(SIGXFSZ, SIG_IGN);
  const bool limited = setrlimit(RLIMIT_FSIZE, &small) == 0;
  const auto failed = service.print("Failed", std::span(&page, 1), settings);
  (void)setrlimit(RLIMIT_FSIZE, &before);
  (void)signal(SIGXFSZ, handler);
  const std::string after_failure = read_file(file);
  const auto files =
      std::distance(std::filesystem::directory_iterator(directory),
                    std::filesystem::directory_iterator());
  const auto printed = service.print("Printed", std::span(&page, 1), settings);

  // Then
  ASSERT_TRUE(limited);
  ASSERT_FALSE(failed.has_value());
  EXPECT_EQ(failed.error().code, ErrorCode::io_error);
  EXPECT_EQ(after_failure, "an earlier document");
  EXPECT_EQ(files, 2);
  EXPECT_TRUE(printed.has_value());
  EXPECT_TRUE(read_file(file).starts_with("%PDF-"));
  EXPECT_TRUE(std::filesystem::is_symlink(link));
  EXPECT_EQ(std::filesystem::status(file).permissions(), owner_only);
}
#endif

TEST(SkiaPrintTest, PlacementsWithoutAListAreLeftOut) {
  // What is tested: A page with a placement without a list and one with
  // the square, printed on the PDF printer with the title "Archive" in the
  // service's PDF options, and rastered at 72 dpi with a third placement
  // of zero points per pixel.
  // Success criteria: The PDF is written and has the title "Archive", not
  // the job's name; the raster shows the square where it is placed and
  // white elsewhere.
  // Why it matters: A view that drew nothing leaves an empty placement; it
  // must not cost the page, and a program's own document title wins over
  // the job name.
  //
  // Given
  print::SkiaPrintOptions options{.system_printers = false};
  options.pdf.title = "Archive";
  print::SkiaPrintService service(nullptr, options);
  const std::filesystem::path file =
      std::filesystem::path(testing::TempDir()) / "archive.pdf";
  std::filesystem::remove(file);
  print::PrintSettings settings;
  settings.printer = std::string(print::pdf_file_printer);
  settings.file = file.string();
  print::PrintPage page{.size = {200, 200},
                        .placements = {{.list = nullptr,
                                        .area = {0, 0, 100, 100},
                                        .at = {0, 0},
                                        .points_per_pixel = 1},
                                       {.list = make_square(),
                                        .area = {0, 0, 100, 100},
                                        .at = {50, 50},
                                        .points_per_pixel = 1}}};

  // When
  const auto printed = service.print("Job name", std::span(&page, 1), settings);
  const std::string pdf = read_file(file);
  page.placements.push_back({.list = make_square(),
                             .area = {0, 0, 100, 100},
                             .at = {0, 0},
                             .points_per_pixel = 0});
  const auto rastered = service.render_page(page, 72);

  // Then
  ASSERT_TRUE(printed.has_value()) << printed.error().message;
  EXPECT_TRUE(pdf.starts_with("%PDF-"));
  EXPECT_NE(pdf.find("Archive"), std::string::npos);
  EXPECT_EQ(pdf.find("Job name"), std::string::npos);
  ASSERT_TRUE(rastered.has_value()) << rastered.error().message;
  const Image image = Image::from_bitmap(*rastered);
  EXPECT_EQ(image.at(60, 60), (Rgba8{255, 0, 0, 255}));
  EXPECT_EQ(image.at(10, 10), (Rgba8{255, 255, 255, 255}));
}

TEST(SkiaPrintTest, RasterPagesHaveLimits) {
  // What is tested: render_page() of a page of 100 × 100 points at a
  // resolution that is not a number, at 400 dpi (556 pixels, fine), of a
  // page of 1000 points at 2000 dpi (27,778 pixels), and of a page of 0.4
  // points at 72 dpi (no whole pixel).
  // Success criteria: The resolution that is not a number is
  // invalid_argument; 400 dpi gives 556 × 556 pixels; the page too large
  // and the page too small at their resolutions are out_of_range.
  // Why it matters: A printer driver reports its resolution; one that is
  // nonsense must not allocate gigabytes or a bitmap without pixels.
  //
  // Given
  print::SkiaPrintService service(nullptr, {.system_printers = false});
  const print::PrintPage page{.size = {100, 100}, .placements = {}};
  const print::PrintPage large{.size = {1000, 1000}, .placements = {}};
  const print::PrintPage tiny{.size = {0.4F, 0.4F}, .placements = {}};
  const print::PrintPage tall{.size = {100, 1000}, .placements = {}};
  const print::PrintPage flat{.size = {100, 0.4F}, .placements = {}};

  // When
  const auto no_dpi =
      service.render_page(page, std::numeric_limits<float>::quiet_NaN());
  const auto fine = service.render_page(page, 400);
  const auto too_large = service.render_page(large, 2000);
  const auto too_small = service.render_page(tiny, 72);
  const auto too_tall = service.render_page(tall, 2000);
  const auto too_flat = service.render_page(flat, 72);

  // Then
  ASSERT_FALSE(no_dpi.has_value());
  EXPECT_EQ(no_dpi.error().code, ErrorCode::invalid_argument);
  ASSERT_TRUE(fine.has_value());
  EXPECT_EQ(fine->pixel_width(), 556);
  EXPECT_EQ(fine->pixel_height(), 556);
  for (const auto* wrong : {&too_large, &too_small, &too_tall, &too_flat}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::out_of_range);
  }
}

TEST(SkiaPrintTest, TheResolutionIsThePdfs) {
  // What is tested: resolution() of the PDF printer with the default PDF
  // options, with a resolution of 300 and of 0 in them.
  // Success criteria: 576 (the PDF options' default), 300, and 576 again
  // for 0, which is no resolution.
  // Why it matters: Programs size their bitmaps by the printer's
  // resolution (PrintJob::resolution()); the PDF's images are made at
  // that resolution.
  //
  // Given
  const print::SkiaPrintService standard(nullptr, {.system_printers = false});
  print::SkiaPrintOptions lower{.system_printers = false};
  lower.pdf.resolution = 300;
  const print::SkiaPrintService lowered(nullptr, lower);
  print::SkiaPrintOptions none{.system_printers = false};
  none.pdf.resolution = 0;
  const print::SkiaPrintService without(nullptr, none);

  // When / Then
  EXPECT_EQ(standard.resolution(print::pdf_file_printer), 576);
  EXPECT_EQ(lowered.resolution(print::pdf_file_printer), 300);
  EXPECT_EQ(without.resolution(print::pdf_file_printer), 576);
}

TEST(SkiaPrintTest, InstallSetsTheDefaultServiceOnce) {
  // What is tested: SkiaPrintService::install() while another service is
  // the default, then without a default, then again.
  // Success criteria: With another default it returns false and leaves
  // that one; without one it returns true and a service of its own, at
  // the PDF's 576 dpi, becomes the default; the second time it returns
  // false.
  // Why it matters: A program calls install() once at start; it must not
  // replace a service the program chose itself.
  //
  // Given
  print::SkiaPrintService own(nullptr, {.system_printers = false});

  // When
  bool over_own = true;
  {
    const ScopedService installed(&own);
    over_own = print::SkiaPrintService::install();
  }
  const bool first = print::SkiaPrintService::install();
  print::PrintService* installed = print::PrintService::get_default();
  const bool second = print::SkiaPrintService::install();
  print::PrintService::set_default(nullptr);

  // Then
  EXPECT_FALSE(over_own);
  EXPECT_TRUE(first);
  ASSERT_NE(installed, nullptr);
  EXPECT_NE(installed, &own);
  EXPECT_EQ(installed->resolution(print::pdf_file_printer), 576);
  EXPECT_FALSE(second);
}

}  // namespace
