/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Snapshot tests: images and text compared with reference files.

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <libngui/export_testkit.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>

namespace ngui::test {

/// Where snapshots are kept and what happens to them (specification 20.5).
struct LIBNGUI_TESTKIT_EXPORT SnapshotSettings {
  /// The checked-in references.
  std::filesystem::path reference_directory = "snapshots";
  /// Where a failed comparison leaves its HTML report, with reference, result
  /// and difference.
  std::filesystem::path report_directory = "snapshot-report";
  /// Take the results as new references instead of failing
  /// (`--update-snapshots`).
  bool update = false;

  /// The defaults, changed by NGUI_SNAPSHOT_DIR, NGUI_SNAPSHOT_REPORT_DIR and
  /// NGUI_UPDATE_SNAPSHOTS=1. \a lookup reads a variable; nullptr reads the
  /// environment of the process.
  static SnapshotSettings from_environment(
      const std::function<std::optional<std::string>(const char*)>& lookup =
          nullptr);
};

/// The process-wide settings, from the environment at first use; the main of
/// the GoogleTest adapter applies the command line with
/// consume_snapshot_flags().
LIBNGUI_TESTKIT_EXPORT
SnapshotSettings& snapshots();

/// Applies and removes the snapshot arguments of a command line:
/// `--update-snapshots`, `--snapshot-dir=<path>` and
/// `--snapshot-report-dir=<path>`. They override the environment.
LIBNGUI_TESTKIT_EXPORT
void consume_snapshot_flags(int& argc, char** argv, SnapshotSettings& settings);

/// What a snapshot is of: its file is
/// `<name>.<look>.<backend>.<scale>x.<extension>` (specification 20.5),
/// e.g. `Button_pressed.be.skia.2x.png`.
struct LIBNGUI_TESTKIT_EXPORT SnapshotKey {
  std::string name;              ///< Unique within the directory.
  std::string look = "none";     ///< Look id, e.g. "be".
  std::string backend = "none";  ///< Backend id, e.g. "skia", "dump".
  float scale = 1;               ///< Scale of the rendering.

  /// The file name with \a extension (without dot).
  [[nodiscard]] std::string file_name(std::string_view extension) const;
};

/// How a snapshot check ended.
enum class SnapshotOutcome {
  matched,  ///< The result matches the reference.
  updated,  ///< Update mode: the reference was written.
  failed    ///< No reference, or the result differs; see the report.
};

/// The result of a snapshot check.
struct LIBNGUI_TESTKIT_EXPORT SnapshotResult {
  /// How it ended.
  SnapshotOutcome outcome = SnapshotOutcome::failed;
  /// What happened, with the report's path on failure.
  std::string message;
  /// The HTML report of a failure, else empty.
  std::filesystem::path report;

  /// Not Failed.
  [[nodiscard]] bool passed() const;
};

/// Compares \a actual with the PNG reference of \a key under \a tolerance. A
/// missing or different reference fails with a report, or is written in update
/// mode. A reference within the tolerance is never rewritten, so updates change
/// only what really changed.
LIBNGUI_TESTKIT_EXPORT
SnapshotResult check_image_snapshot(
    const SnapshotSettings& settings, const SnapshotKey& key,
    const Image& actual, const Tolerance& tolerance = Tolerance::exact());

/// Compares \a actual with the text reference of \a key (file extension \a
/// extension), exactly, after converting CR LF to LF in the reference. Failures
/// report a line diff.
LIBNGUI_TESTKIT_EXPORT
SnapshotResult check_text_snapshot(const SnapshotSettings& settings,
                                   const SnapshotKey& key,
                                   std::string_view extension,
                                   std::string_view actual);

}  // namespace ngui::test
