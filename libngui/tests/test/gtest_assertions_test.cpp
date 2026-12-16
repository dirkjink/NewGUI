/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/gtest.hpp>

#include <filesystem>
#include <string>
#include <system_error>

#include <gtest/gtest.h>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/lint.hpp>
#include <libngui/test/snapshot.hpp>

namespace {

using namespace ngui;
using namespace ngui::test;

// The snapshot settings of the process pointed at empty temporary
// directories, and back as they were at the end.
class EmptySnapshots {
 public:
  EmptySnapshots()
      : saved_(snapshots()),
        root_(std::filesystem::temp_directory_path() /
              "ngui-gtest-assertions-test") {
    std::error_code ignored;
    std::filesystem::remove_all(root_, ignored);
    snapshots().reference_directory = root_ / "references";
    snapshots().report_directory = root_ / "report";
    snapshots().update = false;
  }

  ~EmptySnapshots() {
    snapshots() = saved_;
    std::error_code ignored;
    std::filesystem::remove_all(root_, ignored);
  }
  EmptySnapshots(const EmptySnapshots&) = delete;
  EmptySnapshots& operator=(const EmptySnapshots&) = delete;
  EmptySnapshots(EmptySnapshots&&) = delete;
  EmptySnapshots& operator=(EmptySnapshots&&) = delete;

 private:
  SnapshotSettings saved_;
  std::filesystem::path root_;
};

TEST(GtestAssertionsTest, MissingReferencesAndBadInputFail) {
  // What is tested: Each snapshot assertion of the GoogleTest helpers
  // without a reference: an image, a bitmap, a display list, its SVG, the
  // layout and the accessibility tree of no window; a snapshot of no
  // window; the SVG of an empty display list; the lint assertion of a
  // report with an error.
  // Success criteria: Every one fails. Without references the message
  // says "no reference"; no window has no snapshot; the empty list has
  // no SVG ("SVG export"); the lint failure lists the finding after
  // "layout lint".
  // Why it matters: These are the assertions applications test with; a
  // missing reference or a failed capture must fail the test with a
  // reason, not pass it.
  //
  // Given
  const EmptySnapshots empty;
  const Image image(2, 2, {.r = 0, .g = 0, .b = 0, .a = 255});
  const gfx::Bitmap bitmap(gfx::Rect{0, 0, 2, 2}, gfx::ColorSpace::rgba32);
  gfx::Canvas canvas({0, 0, 10, 10});
  canvas.fill_rect({0, 0, 10, 10}, gfx::Paint{.color = {0, 0, 0, 1}});
  const gfx::DisplayListRef list = canvas.finish();
  const gfx::DisplayListRef nothing = gfx::Canvas({0, 0, 0, 0}).finish();
  LintReport report;
  report.findings.push_back({.check = LintCheck::outside,
                             .severity = LintSeverity::error,
                             .configuration = "",
                             .window = "Main",
                             .path = "box",
                             .message = "it reaches out"});

  // When
  const auto image_result = matches_image_snapshot(image, "Image");
  const auto bitmap_result = matches_image_snapshot(bitmap, "Bitmap");
  const auto window_result = matches_image_snapshot(WindowRef(), "Window");
  const auto list_result = matches_list_snapshot(*list, "List");
  const auto svg_result = matches_svg_snapshot(*list, "Svg");
  const auto empty_svg = matches_svg_snapshot(*nothing, "EmptySvg");
  const auto layout_result = matches_layout_snapshot(WindowRef(), "Layout");
  const auto tree_result =
      matches_accessibility_snapshot(WindowRef(), "Accessibility");
  const auto lint_result = has_no_lint_errors(report);

  // Then
  for (const ::testing::AssertionResult* result :
       {&image_result, &bitmap_result, &list_result, &svg_result,
        &layout_result, &tree_result}) {
    EXPECT_FALSE(*result);
    EXPECT_NE(std::string(result->message()).find("no reference"),
              std::string::npos)
        << result->message();
  }
  EXPECT_FALSE(window_result);
  EXPECT_NE(std::string(window_result.message()).find("no snapshot"),
            std::string::npos)
      << window_result.message();
  EXPECT_FALSE(empty_svg);
  EXPECT_NE(std::string(empty_svg.message()).find("SVG export"),
            std::string::npos)
      << empty_svg.message();
  EXPECT_FALSE(lint_result);
  EXPECT_NE(std::string(lint_result.message())
                .find("layout lint:\nerror: Main: box (outside)"),
            std::string::npos)
      << lint_result.message();
}

}  // namespace
