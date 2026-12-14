/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/snapshot.hpp>

#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/test/image.hpp>
#include <libngui/test/private/report.hpp>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace {

using namespace ngui::test;

// Settings with fresh reference and report directories under the temporary
// directory, removed again at the end of the test.
class TemporarySnapshots {
 public:
  explicit TemporarySnapshots(const std::string& name)
      : root_(std::filesystem::temp_directory_path() /
              ("ngui-snapshot-test-" + name)) {
    std::filesystem::remove_all(root_);
    settings.reference_directory = root_ / "references";
    settings.report_directory = root_ / "report";
  }

  ~TemporarySnapshots() {
    std::error_code error;
    std::filesystem::remove_all(root_, error);
  }
  TemporarySnapshots(const TemporarySnapshots&) = delete;
  TemporarySnapshots& operator=(const TemporarySnapshots&) = delete;
  TemporarySnapshots(TemporarySnapshots&&) = delete;
  TemporarySnapshots& operator=(TemporarySnapshots&&) = delete;

  SnapshotSettings settings;

 private:
  std::filesystem::path root_;
};

std::string contents(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

TEST(SnapshotTest, FileNamesFollowTheSpecification) {
  // What is tested: SnapshotKey::file_name() for full keys, fractional
  // scales and the defaults.
  // Success criteria: `<name>.<look>.<backend>.<scale>x.<extension>`:
  // "Button.be.skia.2x.png", "1.5x" for 1.5, "none" for an unset look or
  // backend.
  // Why it matters: The naming of specification 20.5 keeps one reference
  // per combination of look, backend and scale (the matrix of 18.7).
  //
  // When / Then
  EXPECT_EQ((SnapshotKey{"Button", "be", "skia", 2}).file_name("png"),
            "Button.be.skia.2x.png");
  EXPECT_EQ((SnapshotKey{"Button", "be", "skia", 1.5F}).file_name("png"),
            "Button.be.skia.1.5x.png");
  EXPECT_EQ((SnapshotKey{"List"}).file_name("txt"), "List.none.none.1x.txt");
}

TEST(SnapshotTest, ImageSnapshotsFailUpdateAndMatch) {
  // What is tested: check_image_snapshot() through the life of a reference:
  // missing, written in update mode, matched, changed, and changed within
  // the tolerance in update mode.
  // Success criteria: Missing fails with a report that shows the result;
  // update writes the reference; the same image then matches; a changed
  // pixel fails with a report holding reference, result and difference
  // and naming --update-snapshots; a change within the tolerance matches
  // even in update mode and leaves the reference file untouched.
  // Why it matters: This is the snapshot mechanism of specification 20.5;
  // rewriting references that are within the tolerance would make every
  // update churn antialiased pixels.
  //
  // Given
  const TemporarySnapshots snapshots("image");
  const SnapshotKey key{
      .name = "Box", .look = "be", .backend = "skia", .scale = 1};
  const Image image(4, 4, {.r = 255, .g = 255, .b = 255, .a = 255});
  Image changed = image;
  changed.set(1, 1, {.r = 0, .g = 0, .b = 0, .a = 255});
  Image nearly = image;
  nearly.set(1, 1, {.r = 250, .g = 255, .b = 255, .a = 255});
  const std::filesystem::path reference =
      snapshots.settings.reference_directory / "Box.be.skia.1x.png";
  const std::filesystem::path report =
      snapshots.settings.report_directory / "Box.be.skia.1x.html";

  // When / Then: no reference yet.
  const SnapshotResult missing =
      check_image_snapshot(snapshots.settings, key, image);
  EXPECT_EQ(missing.outcome, SnapshotOutcome::failed);
  EXPECT_EQ(missing.report, report);
  EXPECT_TRUE(std::filesystem::exists(snapshots.settings.report_directory /
                                      "Box.be.skia.1x.actual.png"));
  EXPECT_FALSE(std::filesystem::exists(reference));

  // When / Then: update mode writes it, and afterwards it matches.
  SnapshotSettings update = snapshots.settings;
  update.update = true;
  EXPECT_EQ(check_image_snapshot(update, key, image).outcome,
            SnapshotOutcome::updated);
  EXPECT_EQ(*read_png(reference), image);
  EXPECT_EQ(check_image_snapshot(snapshots.settings, key, image).outcome,
            SnapshotOutcome::matched);

  // When / Then: a changed pixel fails with the full report.
  const SnapshotResult different =
      check_image_snapshot(snapshots.settings, key, changed);
  EXPECT_EQ(different.outcome, SnapshotOutcome::failed);
  EXPECT_NE(different.message.find("1 of 16 pixels differ"), std::string::npos);
  EXPECT_NE(different.message.find("--update-snapshots"), std::string::npos);
  EXPECT_NE(different.message.find(report.string()), std::string::npos);
  const std::string page = contents(report);
  for (const char* file :
       {"Box.be.skia.1x.reference.png", "Box.be.skia.1x.actual.png",
        "Box.be.skia.1x.difference.png"}) {
    EXPECT_NE(page.find(file), std::string::npos) << file;
    EXPECT_TRUE(
        std::filesystem::exists(snapshots.settings.report_directory / file))
        << file;
  }

  // When / Then: within the tolerance, the reference stays as it is.
  const std::string before = contents(reference);
  EXPECT_EQ(check_image_snapshot(update, key, nearly, {0.1, 5}).outcome,
            SnapshotOutcome::matched);
  EXPECT_EQ(contents(reference), before);
}

TEST(SnapshotTest, TextSnapshotsShowALineDiff) {
  // What is tested: check_text_snapshot() with a missing reference, update,
  // a reference with CR LF line ends, and a changed text with characters
  // that HTML escapes.
  // Success criteria: Missing fails; update writes the text; a CR LF copy
  // of the same text matches; a change fails with a report whose diff
  // marks the old line "-" and the new one "+", with "<" escaped.
  // Why it matters: DisplayList snapshots are text (specification 20.5);
  // a Windows checkout may convert their line ends, and the diff is what
  // shows which operation changed.
  //
  // Given
  const TemporarySnapshots snapshots("text");
  SnapshotSettings update = snapshots.settings;
  update.update = true;
  const SnapshotKey key{
      .name = "List", .look = "be", .backend = "dump", .scale = 1};
  const std::string text = "first\nsecond\nthird\n";
  const std::filesystem::path reference =
      snapshots.settings.reference_directory / "List.be.dump.1x.txt";

  // When / Then
  EXPECT_EQ(check_text_snapshot(snapshots.settings, key, "txt", text).outcome,
            SnapshotOutcome::failed);
  EXPECT_EQ(check_text_snapshot(update, key, "txt", text).outcome,
            SnapshotOutcome::updated);
  EXPECT_EQ(contents(reference), text);
  {
    std::ofstream file(reference, std::ios::binary | std::ios::trunc);
    file << "first\r\nsecond\r\nthird\r\n";
  }
  EXPECT_EQ(check_text_snapshot(snapshots.settings, key, "txt", text).outcome,
            SnapshotOutcome::matched);

  const SnapshotResult changed = check_text_snapshot(
      snapshots.settings, key, "txt", "first\n<second>\nthird\n");
  EXPECT_EQ(changed.outcome, SnapshotOutcome::failed);
  const std::string page = contents(changed.report);
  EXPECT_NE(page.find("<span class=\"del\">- second</span>"), std::string::npos)
      << page;
  EXPECT_NE(page.find("<span class=\"ins\">+ &lt;second&gt;</span>"),
            std::string::npos)
      << page;
  EXPECT_NE(page.find("<pre>  first\n"), std::string::npos) << page;
}

TEST(SnapshotTest, LineDiffIsMinimal) {
  // What is tested: diff_lines() for an insertion, a removal and a
  // replacement in the middle of a text.
  // Success criteria: Common lines stay unmarked; only the changed lines
  // are "-" or "+", the removed line before the added one.
  // Why it matters: A diff that marks too much hides the one operation of
  // a DisplayList that changed.
  //
  // When
  const std::vector<details::DiffLine> diff =
      details::diff_lines("a\nb\nc\nd\n", "a\nx\nc\nd\ne\n");

  // Then
  std::string marks;
  for (const details::DiffLine& line : diff) {
    marks += std::string(1, line.kind) + line.text + "|";
  }
  EXPECT_EQ(marks, " a|-b|+x| c| d|+e|");
}

TEST(SnapshotTest, SettingsComeFromEnvironmentAndFlag) {
  // What is tested: SnapshotSettings::from_environment() with and without
  // the variables, and consume_snapshot_flags() on a command line.
  // Success criteria: Defaults "snapshots" and "snapshot-report" without
  // update; the variables set both directories, and update only for "1";
  // the three arguments set update and both directories over the
  // environment and are removed from argv, the others keep their order.
  // Why it matters: CI and developers switch the directories and the
  // update mode this way (specification 20.5).
  //
  // Given
  using Value = std::optional<std::string>;
  const auto none = [](const char*) -> Value { return std::nullopt; };
  const auto all = [](const char* name) -> Value {
    if (std::strcmp(name, "NGUI_SNAPSHOT_DIR") == 0) {
      return "/refs";
    }
    if (std::strcmp(name, "NGUI_SNAPSHOT_REPORT_DIR") == 0) {
      return "/report";
    }
    if (std::strcmp(name, "NGUI_UPDATE_SNAPSHOTS") == 0) {
      return "1";
    }
    return std::nullopt;
  };
  const auto zero = [](const char* name) -> Value {
    if (std::strcmp(name, "NGUI_UPDATE_SNAPSHOTS") == 0) {
      return "0";
    }
    return std::nullopt;
  };
  std::string program = "tests";
  std::string filter = "--gtest_filter=X";
  std::string flag = "--update-snapshots";
  std::string directory = "--snapshot-dir=/flag/refs";
  std::string other = "extra";
  std::string report = "--snapshot-report-dir=/flag/report";
  std::vector<char*> argv = {program.data(),   filter.data(), flag.data(),
                             directory.data(), other.data(),  report.data(),
                             nullptr};
  int argc = 6;

  // When
  const SnapshotSettings defaults = SnapshotSettings::from_environment(none);
  const SnapshotSettings set = SnapshotSettings::from_environment(all);
  SnapshotSettings from_flags = SnapshotSettings::from_environment(all);
  from_flags.update = false;
  consume_snapshot_flags(argc, argv.data(), from_flags);

  // Then
  EXPECT_EQ(defaults.reference_directory, "snapshots");
  EXPECT_EQ(defaults.report_directory, "snapshot-report");
  EXPECT_FALSE(defaults.update);
  EXPECT_EQ(set.reference_directory, "/refs");
  EXPECT_EQ(set.report_directory, "/report");
  EXPECT_TRUE(set.update);
  EXPECT_FALSE(SnapshotSettings::from_environment(zero).update);
  EXPECT_TRUE(from_flags.update);
  EXPECT_EQ(from_flags.reference_directory, "/flag/refs");
  EXPECT_EQ(from_flags.report_directory, "/flag/report");
  ASSERT_EQ(argc, 3);
  EXPECT_STREQ(argv[1], "--gtest_filter=X");
  EXPECT_STREQ(argv[2], "extra");
  EXPECT_EQ(argv[3], nullptr);
}

#ifndef _WIN32
TEST(SnapshotTest, AnUnreadableReferenceDirectoryIsNoException) {
  // What is tested: check_image_snapshot() with a reference directory that
  // may not be entered (mode 0). Skipped for root, who may enter it.
  // Success criteria: No exception: the check fails as without a
  // reference, with a report.
  // Why it matters: No exception crosses the API (CONVENTION.md, section N2.2);
  // a test run must report the snapshot, not end in std::terminate.
  //
  // Given
  if (geteuid() == 0) {
    GTEST_SKIP() << "root may enter any directory";
  }
  const TemporarySnapshots snapshots("locked");
  const std::filesystem::path& locked = snapshots.settings.reference_directory;
  std::filesystem::create_directories(locked);
  std::filesystem::permissions(locked, std::filesystem::perms::none);
  const Image image(4, 4, {.r = 255, .g = 255, .b = 255, .a = 255});

  // When
  std::optional<SnapshotResult> result;
  try {
    result = check_image_snapshot(
        snapshots.settings,
        {.name = "Box", .look = "be", .backend = "skia", .scale = 1}, image);
  } catch (const std::exception& exception) {
    ADD_FAILURE() << "exception: " << exception.what();
  }
  std::filesystem::permissions(locked, std::filesystem::perms::owner_all);

  // Then
  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->outcome, SnapshotOutcome::failed);
  EXPECT_FALSE(result->report.empty());
}
#endif

}  // namespace
