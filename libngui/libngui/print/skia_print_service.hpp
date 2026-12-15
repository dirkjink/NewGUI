/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief SkiaPrintService: printing through the system's printers, and into
/// PDF files.

#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export_skia.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/pdf_document.hpp>
#include <libngui/print/print_job.hpp>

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
  explicit SkiaPrintService(const text::TextSystem* text = nullptr,
                            SkiaPrintOptions options = {});
  ~SkiaPrintService() override;
  SkiaPrintService(const SkiaPrintService&) = delete;
  SkiaPrintService& operator=(const SkiaPrintService&) = delete;
  SkiaPrintService(SkiaPrintService&&) = delete;
  SkiaPrintService& operator=(SkiaPrintService&&) = delete;

  /// The system's printers, then the PDF printer.
  [[nodiscard]] std::vector<PrinterInfo> printers() const override;
  /// invalid_argument for the PDF printer without a file or for a page without
  /// a size; not_found for an unknown printer; io_error if CUPS, GDI or the
  /// file fail. Copies count for the system's printers.
  std::expected<void, Error> print(std::string_view job_name,
                                   std::span<const PrintPage> pages,
                                   const PrintSettings& settings) override;
  /// 576 for PDF and CUPS (the grid of the PDF), the printer's for GDI.
  [[nodiscard]] std::int32_t resolution(
      std::string_view printer) const override;

  /// \a page rastered at \a dpi pixels per inch on white (B_RGBA32), as GDI
  /// prints it; also for a preview. invalid_argument for a page without a size
  /// or a resolution that is not positive, out_of_range if the bitmap would be
  /// too large.
  std::expected<gfx::Bitmap, Error> render_page(const PrintPage& page,
                                                float dpi);

  /// Makes a service of the process (with \a text) the default one, unless
  /// there is one; false then.
  static bool install(const text::TextSystem* text = nullptr);

 private:
  struct Data;

  std::expected<gfx::Bitmap, Error> render_page_locked(const PrintPage& page,
                                                       float dpi);

  std::unique_ptr<Data> data_;
};

}  // namespace ngui::print
