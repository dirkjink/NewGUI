/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief SkiaPrintService: printing through the system's printers, and into
/// PDF files.

#include <libngui/error.hpp>
#include <libngui/export_skia.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/pdf_document.hpp>
#include <libngui/print/print_job.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::text {
class TextSystem;
}

namespace ngui::print {

/// The name of the printer of SkiaPrintService that writes PDF files.
inline constexpr std::string_view pdf_file_printer = "PDF";

/// How a SkiaPrintService finds its printers.
struct SkiaPrintOptions {
  /// Whether it offers the printers of the system (CUPS, Windows) besides the
  /// PDF printer.
  bool system_printers = true;
  /// The CUPS library to load; empty for the system's (libcups.so.2, on macOS
  /// libcups.2.dylib).
  std::string cups_library{};
  /// For the PDF it makes; the title is the job's name if empty.
  gfx::PdfOptions pdf{};
};

/// The print service of ngui_skia (specification 19.4): pages become a PDF
/// through gfx::PdfDocument, which goes
///
/// - to a file for the printer pdf_file_printer (PrintSettings::file);
/// - on Linux, BSD and macOS to CUPS, loaded with dlopen() when it is
///   needed: printers are CUPS's destinations, a job is the PDF with the
///   option copies;
/// - on Windows to GDI: the pages are rastered by Skia at the printer's
///   resolution (at most 300 dpi) and printed with StretchDIBits(); a file
///   in PrintSettings::file goes to DOCINFO::lpszOutput, so "Microsoft
///   Print to PDF" writes it without asking.
///
/// Without CUPS or printers only the PDF printer is there, and it is then the
/// default one. Thread-safe.
class LIBNGUI_SKIA_EXPORT SkiaPrintService final : public PrintService {
 public:
  /// A service drawing glyph runs in the fonts of \a text
  /// (TextSystem::get_default() if nullptr).
  /// \param text The text system whose fonts draw glyph runs; not owned, must
  /// outlive the service. nullptr for TextSystem::get_default().
  /// \param options How it finds printers and the options of the PDF it makes.
  explicit SkiaPrintService(const text::TextSystem* text = nullptr,
                            SkiaPrintOptions options = {});
  ~SkiaPrintService() override;
  SkiaPrintService(const SkiaPrintService&) = delete;
  SkiaPrintService& operator=(const SkiaPrintService&) = delete;
  SkiaPrintService(SkiaPrintService&&) = delete;
  SkiaPrintService& operator=(SkiaPrintService&&) = delete;

  /// The system's printers, then the PDF printer.
  /// \return The printers; never empty, since the PDF printer is always last.
  [[nodiscard]] std::vector<PrinterInfo> printers() const override;
  /// invalid_argument for the PDF printer without a file or for a page without
  /// a size; not_found for an unknown printer; io_error if CUPS, GDI or the
  /// file fail. Copies count for the system's printers. The PDF printer
  /// writes a new file beside the one named, which then takes its place: a job
  /// that fails leaves an earlier file as it was. Where that is not possible
  /// (a device, a directory that takes no new file) it writes the file itself.
  /// \param job_name The job's name, for the printer's queue and as the PDF's
  /// title unless SkiaPrintOptions::pdf names one.
  /// \param pages The pages, in order; must not be empty.
  /// \param settings The printer (empty for the default one), the copies and
  /// the file.
  /// \return Nothing on success; ErrorCode::invalid_argument also for no pages,
  /// otherwise the errors named above.
  [[nodiscard]] std::expected<void, Error> print(
      std::string_view job_name, std::span<const PrintPage> pages,
      const PrintSettings& settings) override;
  /// SkiaPrintOptions::pdf's resolution for PDF and CUPS (the grid of the PDF;
  /// 576 by default or if not positive), the printer's for GDI.
  /// \param printer The printer's name; empty for the default one.
  /// \return The dots per inch: SkiaPrintOptions::pdf's resolution (576 by
  /// default) for PDF and CUPS; for GDI the printer's, 300 if it cannot be
  /// asked.
  [[nodiscard]] std::int32_t resolution(
      std::string_view printer) const override;

  /// \a page rastered at \a dpi pixels per inch on white (B_RGBA32), as GDI
  /// prints it; also for a preview. invalid_argument for a page without a size
  /// or a resolution that is not positive, out_of_range if the bitmap would be
  /// too large.
  /// \param page The page to raster.
  /// \param dpi Pixels per inch; must be positive.
  /// \return The page as a bitmap, its size the page's size in points / 72 ×
  /// \a dpi, rounded; the errors named above (out_of_range beyond 16384 pixels
  /// a side), or ErrorCode::out_of_memory if no raster could be made.
  [[nodiscard]] std::expected<gfx::Bitmap, Error> render_page(
      const PrintPage& page, float dpi);

  /// Makes a service of the process (with \a text) the default one, unless
  /// there is one; false then.
  /// \param text The text system for the service, as in the constructor;
  /// nullptr for TextSystem::get_default().
  /// \return true if the service was installed, false if a default print
  /// service was there already.
  static bool install(const text::TextSystem* text = nullptr);

 private:
  struct Data;

  [[nodiscard]] std::expected<gfx::Bitmap, Error> render_page_locked(
      const PrintPage& page, float dpi);

  std::unique_ptr<Data> data_;
};

}  // namespace ngui::print
