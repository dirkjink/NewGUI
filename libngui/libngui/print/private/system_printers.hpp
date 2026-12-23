/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The print systems of the platforms behind SkiaPrintService: CUPS (Linux,
// BSD, macOS) takes the PDF; GDI (Windows) takes pages rastered by Skia. A
// build has the one of its platform (cups_printers.cpp or gdi_printers.cpp).

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/print/print_job.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::print::details {

/// The most copies of a job: what CUPS takes by default (MaxCopies) and
/// what fits GDI's DEVMODE. A number beyond it is a slip of the user or an
/// error of the program, and would be a job without end.
inline constexpr std::int32_t max_copies = 9999;

/// A page in pixels: rows of B, G, R, A from the top, opaque.
struct RasterPage {
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::vector<std::uint8_t> bgra;
};

/// Rasters a page at a resolution in dots per inch.
using PageRasterizer = std::function<std::expected<RasterPage, Error>(
    const print::PrintPage& page, float dpi)>;

#if !LIBNGUI_IS(OS_WINDOWS)
/// The destinations of CUPS loaded from \a library (the system's if empty);
/// none without it.
std::vector<print::PrinterInfo> cups_printers(const std::string& library);

/// Sends \a pdf to the CUPS destination \a printer as the job \a title, in
/// \a copies copies, at most max_copies, with the options the user saved for
/// the printer or its instance ("printer/instance"). not_supported without the
/// library, io_error if CUPS refuses it.
[[nodiscard]] std::expected<void, Error> cups_print(
    const std::string& library, std::string_view printer,
    std::string_view title, std::span<const std::byte> pdf,
    std::int32_t copies);
#else
/// The printers of Windows.
std::vector<print::PrinterInfo> gdi_printers();

/// Prints \a pages on the Windows printer \a printer through GDI, each rastered
/// by \a raster at the printer's resolution (at most 300 dpi).
[[nodiscard]] std::expected<void, Error> gdi_print(
    std::string_view printer, std::string_view title,
    std::span<const print::PrintPage> pages,
    const print::PrintSettings& settings, const PageRasterizer& raster);

/// The dots per inch of the Windows printer \a printer; 300 if unknown.
std::int32_t gdi_resolution(std::string_view printer);
#endif

}  // namespace ngui::print::details
