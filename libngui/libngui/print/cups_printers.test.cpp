/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The print system of SkiaPrintService outside Windows: CUPS without its
// library.

#include <libngui/error.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/print/private/system_printers.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <expected>
#include <vector>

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

}  // namespace
