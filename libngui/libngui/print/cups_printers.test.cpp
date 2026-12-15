/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The print systems of SkiaPrintService outside Windows: CUPS without its
// library, and the stand-ins for GDI.

#include <libngui/print/private/system_printers.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/error.hpp>
#include <libngui/print/print_job.hpp>

namespace {

using namespace ngui;

TEST(CupsPrintersTest, WithoutTheLibraryThereIsNothingToPrintOn) {
  // What is tested: details::cups_printers() and details::cups_print() with
  // a CUPS library that does not exist.
  // Success criteria: No printers, and a job is not_supported.
  // Why it matters: A machine without CUPS must still start a program
  // that prints, with the PDF printer only; a job sent to a CUPS printer
  // must fail with a reason, not crash on a missing function.
  //
  // Given
  const std::array<std::byte, 4> pdf = {std::byte{'%'}, std::byte{'P'},
                                        std::byte{'D'}, std::byte{'F'}};

  // When
  const std::vector<print::PrinterInfo> printers =
      print::details::cups_printers("/nonexistent/libcups.so.2");
  const auto printed = print::details::cups_print("/nonexistent/libcups.so.2",
                                                  "Office", "Job", pdf, 1);

  // Then
  EXPECT_TRUE(printers.empty());
  ASSERT_FALSE(printed.has_value());
  EXPECT_EQ(printed.error().code, ErrorCode::not_supported);
}

TEST(CupsPrintersTest, GdiIsNotThereOutsideWindows) {
  // What is tested: details::gdi_printers(), details::gdi_print() and
  // details::gdi_resolution() of a build that is not for Windows.
  // Success criteria: No printers, a job is not_supported without asking
  // for a raster, and the resolution is 300 dpi.
  // Why it matters: SkiaPrintService calls the Windows print system only
  // on Windows; elsewhere the stand-ins must answer harmlessly.
  //
  // Given
  const print::PrintPage page{.size = {100, 100}, .placements = {}};
  bool rastered = false;
  const print::details::PageRasterizer raster =
      [&rastered](
          const print::PrintPage& /*page*/,
          float /*dpi*/) -> std::expected<print::details::RasterPage, Error> {
    rastered = true;
    return print::details::RasterPage{};
  };

  // When
  const std::vector<print::PrinterInfo> printers =
      print::details::gdi_printers();
  const auto printed = print::details::gdi_print(
      "Office", "Job", std::span(&page, 1), print::PrintSettings{}, raster);
  const std::int32_t dpi = print::details::gdi_resolution("Office");

  // Then
  EXPECT_TRUE(printers.empty());
  ASSERT_FALSE(printed.has_value());
  EXPECT_EQ(printed.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(rastered);
  EXPECT_EQ(dpi, 300);
}

}  // namespace
