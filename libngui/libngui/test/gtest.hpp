/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The snapshot macros for GoogleTest (specification 20.5, 20.9).
///
/// A snapshot is named `<test suite>_<name>`; its directories and the update
/// mode come from snapshots(). Link `ngui::testkit_main` for a main that
/// understands `--update-snapshots`, `--snapshot-dir=` and
/// `--snapshot-report-dir=`.
///
/// \code
/// LIBNGUI_EXPECT_LIST_SNAPSHOT(*list, "pressed",
///     {.look = "be", .scheme = "light"});
/// LIBNGUI_EXPECT_IMAGE_SNAPSHOT(image, "pressed",
///     {.look = "be", .scheme = "dark", .backend = "skia", .scale = 2});
/// \endcode

#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/svg_export_backend.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/lint.hpp>
#include <libngui/test/snapshot.hpp>

#include <gtest/gtest.h>

#include <expected>
#include <string>
#include <string_view>

namespace ngui::test {

/// What a snapshot macro compares under.
struct SnapshotOptions {
  std::string look = "none";     ///< Look id for the file name.
  std::string scheme = "none";   ///< "light" or "dark" with a look.
  std::string backend = "none";  ///< Backend id; "dump" for lists.
  float scale = 1;               ///< Scale for the file name.
  /// For images (specification 21.2).
  Tolerance tolerance = Tolerance::exact();
};

/// The key of snapshot \a name in the running test.
/// \param name The snapshot's name; the running test's suite name is put in
/// front of it in the file name.
/// \param options Look, scheme, backend and scale for the key.
/// \return The key: the test suite's name and \a name, with the options' look,
/// scheme, backend and scale.
[[nodiscard]] inline SnapshotKey current_snapshot_key(
    std::string_view name, const SnapshotOptions& options) {
  const ::testing::TestInfo* test =
      ::testing::UnitTest::GetInstance()->current_test_info();
  const std::string prefix =
      test != nullptr ? std::string(test->test_suite_name()) + "_" : "";
  return {.name = prefix + std::string(name),
          .look = options.look,
          .scheme = options.scheme,
          .backend = options.backend,
          .scale = options.scale};
}

/// \a image against its reference, for LIBNGUI_EXPECT_IMAGE_SNAPSHOT.
/// \param image The image to compare.
/// \param name The snapshot's name; the running test's suite name is put in
/// front of it in the file name.
/// \param options Look, scheme, backend and scale for the file name; for images
/// also the tolerance.
/// \return Success if it matches (or update mode wrote the reference), failure
/// with the message of the comparison otherwise.
[[nodiscard]] inline ::testing::AssertionResult matches_image_snapshot(
    const Image& image, std::string_view name,
    const SnapshotOptions& options = {}) {
  const SnapshotResult result =
      check_image_snapshot(snapshots(), current_snapshot_key(name, options),
                           image, options.tolerance);
  if (result.passed()) {
    return ::testing::AssertionSuccess() << result.message;
  }
  return ::testing::AssertionFailure() << result.message;
}

/// \a bitmap (a snapshot) against its reference, for
/// LIBNGUI_EXPECT_IMAGE_SNAPSHOT.
/// \param bitmap The bitmap to compare.
/// \param name The snapshot's name; the running test's suite name is put in
/// front of it in the file name.
/// \param options Look, scheme, backend and scale for the file name; for images
/// also the tolerance.
/// \return Success if it matches (or update mode wrote the reference), failure
/// with the message of the comparison otherwise.
[[nodiscard]] inline ::testing::AssertionResult matches_image_snapshot(
    const gfx::Bitmap& bitmap, std::string_view name,
    const SnapshotOptions& options = {}) {
  return matches_image_snapshot(Image::from_bitmap(bitmap), name, options);
}

/// A snapshot of \a window (WindowRef::snapshot() at the options' scale)
/// against its reference, for LIBNGUI_EXPECT_IMAGE_SNAPSHOT
/// (specification 20.5).
/// \param window The window to take the snapshot of.
/// \param name The snapshot's name; the running test's suite name is put in
/// front of it in the file name.
/// \param options Look, scheme, backend and scale for the file name; for images
/// also the tolerance.
/// \return Success if it matches (or update mode wrote the reference), failure
/// with the message of the comparison or of a failed snapshot otherwise.
[[nodiscard]] inline ::testing::AssertionResult matches_image_snapshot(
    const WindowRef& window, std::string_view name,
    const SnapshotOptions& options = {}) {
  ngui::SnapshotOptions snapshot;
  snapshot.scale = options.scale;
  const std::expected<gfx::Bitmap, Error> bitmap = window.snapshot(snapshot);
  if (!bitmap.has_value()) {
    return ::testing::AssertionFailure()
           << "no snapshot: " << bitmap.error().message;
  }
  return matches_image_snapshot(*bitmap, name, options);
}

/// The dump of \a list (dump_text()) against its reference, for
/// LIBNGUI_EXPECT_LIST_SNAPSHOT. The backend in the file name is "dump" unless
/// \a options says otherwise.
/// \param list The display list to dump.
/// \param name The snapshot's name; the running test's suite name is put in
/// front of it in the file name.
/// \param options Look, scheme, backend and scale for the file name.
/// \return Success if it matches (or update mode wrote the reference), failure
/// with the message of the comparison otherwise.
[[nodiscard]] inline ::testing::AssertionResult matches_list_snapshot(
    const gfx::DisplayList& list, std::string_view name,
    SnapshotOptions options = {}) {
  if (options.backend == "none") {
    options.backend = "dump";
  }
  const SnapshotResult result =
      check_text_snapshot(snapshots(), current_snapshot_key(name, options),
                          "txt", gfx::dump_text(list));
  if (result.passed()) {
    return ::testing::AssertionSuccess() << result.message;
  }
  return ::testing::AssertionFailure() << result.message;
}

/// The SVG of \a list over its bounds (gfx::export_svg(), pretty, so that a
/// failing comparison shows readable lines) against its reference, for
/// LIBNGUI_EXPECT_SVG_SNAPSHOT; the backend in the file name is "svg", the
/// extension ".svg". Glyph outlines and font names come from \a text
/// (TextSystem::get_default() if nullptr).
/// \param list The display list to export.
/// \param name The snapshot's name; the running test's suite name is put in
/// front of it in the file name.
/// \param options Look, scheme, backend and scale for the file name.
/// \param export_options Options of the SVG export; `pretty` is always set.
/// \param text The text system for glyph outlines and font names; nullptr
/// for TextSystem::get_default().
/// \return Success if it matches (or update mode wrote the reference), failure
/// with the message of the comparison or of a failed export otherwise.
[[nodiscard]] inline ::testing::AssertionResult matches_svg_snapshot(
    const gfx::DisplayList& list, std::string_view name,
    SnapshotOptions options = {}, gfx::ExportOptions export_options = {},
    const text::TextSystem* text = nullptr) {
  if (options.backend == "none") {
    options.backend = "svg";
  }
  export_options.pretty = true;
  const auto svg = gfx::export_svg(list, list.bounds(), export_options, text);
  if (!svg.has_value()) {
    return ::testing::AssertionFailure()
           << "SVG export: " << svg.error().message;
  }
  const SnapshotResult result = check_text_snapshot(
      snapshots(), current_snapshot_key(name, options), "svg", *svg);
  if (result.passed()) {
    return ::testing::AssertionSuccess() << result.message;
  }
  return ::testing::AssertionFailure() << result.message;
}

/// The layout of \a window (layout_text()) against its reference, for
/// LIBNGUI_EXPECT_LAYOUT_SNAPSHOT; the backend in the file name is "layout".
/// \param window The window whose layout is written out.
/// \param name The snapshot's name; the running test's suite name is put in
/// front of it in the file name.
/// \param options Look, scheme, backend and scale for the file name.
/// \return Success if it matches (or update mode wrote the reference), failure
/// with the message of the comparison otherwise.
[[nodiscard]] inline ::testing::AssertionResult matches_layout_snapshot(
    const WindowRef& window, std::string_view name,
    SnapshotOptions options = {}) {
  if (options.backend == "none") {
    options.backend = "layout";
  }
  const SnapshotResult result =
      check_text_snapshot(snapshots(), current_snapshot_key(name, options),
                          "txt", layout_text(window));
  if (result.passed()) {
    return ::testing::AssertionSuccess() << result.message;
  }
  return ::testing::AssertionFailure() << result.message;
}

/// The accessibility tree of \a window (AccessibleTree::text()) against its
/// reference, for LIBNGUI_EXPECT_ACCESSIBILITY_SNAPSHOT; the backend in the
/// file name is "a11y".
/// \param window The window whose accessibility tree is written out.
/// \param name The snapshot's name; the running test's suite name is put in
/// front of it in the file name.
/// \param options Look, scheme, backend and scale for the file name.
/// \return Success if it matches (or update mode wrote the reference), failure
/// with the message of the comparison otherwise.
[[nodiscard]] inline ::testing::AssertionResult matches_accessibility_snapshot(
    const WindowRef& window, std::string_view name,
    SnapshotOptions options = {}) {
  if (options.backend == "none") {
    options.backend = "a11y";
  }
  const SnapshotResult result =
      check_text_snapshot(snapshots(), current_snapshot_key(name, options),
                          "txt", window.accessible_tree().text());
  if (result.passed()) {
    return ::testing::AssertionSuccess() << result.message;
  }
  return ::testing::AssertionFailure() << result.message;
}

/// Whether \a report has no errors, for LIBNGUI_EXPECT_LINT_CLEAN; lists them
/// otherwise (warnings too).
/// \param report The report of a layout lint.
/// \return Success with the report's text if it has no errors, failure with
/// it otherwise.
[[nodiscard]] inline ::testing::AssertionResult has_no_lint_errors(
    const LintReport& report) {
  if (!report.has_errors()) {
    return ::testing::AssertionSuccess() << report.text();
  }
  return ::testing::AssertionFailure() << "layout lint:\n" << report.text();
}

}  // namespace ngui::test

// Macros like GoogleTest's own: EXPECT_TRUE and ASSERT_TRUE report the
// test's file and line, and ASSERT_TRUE ends the test.
// NOLINTBEGIN(cppcoreguidelines-macro-usage)

/// Expects the layout of window \a window (a WindowRef) to match snapshot
/// \a name; optional SnapshotOptions.
#define LIBNGUI_EXPECT_LAYOUT_SNAPSHOT(window, ...) \
  EXPECT_TRUE(::ngui::test::matches_layout_snapshot((window), __VA_ARGS__))

/// Expects the accessibility tree of window \a window (a WindowRef) to match
/// snapshot \a name; optional SnapshotOptions.
#define LIBNGUI_EXPECT_ACCESSIBILITY_SNAPSHOT(window, ...) \
  EXPECT_TRUE(                                             \
      ::ngui::test::matches_accessibility_snapshot((window), __VA_ARGS__))

/// Expects the LintReport \a report to have no errors.
#define LIBNGUI_EXPECT_LINT_CLEAN(report) \
  EXPECT_TRUE(::ngui::test::has_no_lint_errors(report))

/// Expects \a image to match snapshot \a name; optional SnapshotOptions.
#define LIBNGUI_EXPECT_IMAGE_SNAPSHOT(image, ...) \
  EXPECT_TRUE(::ngui::test::matches_image_snapshot((image), __VA_ARGS__))

/// As LIBNGUI_EXPECT_IMAGE_SNAPSHOT, but ends the test on failure.
#define LIBNGUI_ASSERT_IMAGE_SNAPSHOT(image, ...) \
  ASSERT_TRUE(::ngui::test::matches_image_snapshot((image), __VA_ARGS__))

/// Expects the SVG of DisplayList \a list (matches_svg_snapshot()) to match
/// snapshot \a name; optional SnapshotOptions, ExportOptions and text system.
#define LIBNGUI_EXPECT_SVG_SNAPSHOT(list, ...) \
  EXPECT_TRUE(::ngui::test::matches_svg_snapshot((list), __VA_ARGS__))

/// Expects the dump of DisplayList \a list to match snapshot \a name.
#define LIBNGUI_EXPECT_LIST_SNAPSHOT(list, ...) \
  EXPECT_TRUE(::ngui::test::matches_list_snapshot((list), __VA_ARGS__))

/// As LIBNGUI_EXPECT_LIST_SNAPSHOT, but ends the test on failure.
#define LIBNGUI_ASSERT_LIST_SNAPSHOT(list, ...) \
  ASSERT_TRUE(::ngui::test::matches_list_snapshot((list), __VA_ARGS__))

// NOLINTEND(cppcoreguidelines-macro-usage)
