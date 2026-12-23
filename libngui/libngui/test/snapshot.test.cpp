/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/snapshot.hpp>

#include "support/scoped_environment.hpp"
#include <libngui/details/platform_config.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/private/report.hpp>

#include <gtest/gtest.h>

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

#if !LIBNGUI_IS(OS_WINDOWS)
#  include <unistd.h>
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
  // What is tested: SnapshotKey::file_name() and SnapshotKey::path() for
  // full keys, fractional scales and the defaults.
  // Success criteria: `<name>.<look>.<scheme>.<backend>.<scale>x.<extension>`:
  // "Button.be.dark.skia.2x.png", "1.5x" for 1.5, "none" for an unset look
  // or backend, and no scheme in the name of a key without one
  // ("List.none.none.1x.txt"); the path puts it in the directory of its look
  // and scheme, "be/dark/Button.be.dark.skia.2x.png", and one without a
  // scheme in that of its look, "none/List.none.none.1x.txt".
  // Why it matters: The naming of specification 20.5 keeps one reference
  // per combination of look, color scheme, backend and scale (the matrix of
  // 18.7); a directory per look and scheme keeps them together.
  //
  // When / Then
  EXPECT_EQ((SnapshotKey{"Button", "be", "dark", "skia", 2}).file_name("png"),
            "Button.be.dark.skia.2x.png");
  EXPECT_EQ(
      (SnapshotKey{"Button", "be", "light", "skia", 1.5F}).file_name("png"),
      "Button.be.light.skia.1.5x.png");
  EXPECT_EQ((SnapshotKey{"List"}).file_name("txt"), "List.none.none.1x.txt");
  EXPECT_EQ(
      (SnapshotKey{"Button", "be", "dark", "skia", 2}).path("png"),
      std::filesystem::path("be") / "dark" / "Button.be.dark.skia.2x.png");
  EXPECT_EQ((SnapshotKey{"List"}).path("txt"),
            std::filesystem::path("none") / "List.none.none.1x.txt");
}

TEST(SnapshotTest, AKeyOfALookNamesItsColorScheme) {
  // What is tested: check_image_snapshot() and check_text_snapshot() for
  //   a key of the look "be" without a color scheme, one with the scheme
  //   "sepia", and one without a look but with the scheme "light", in
  //   update mode.
  // Success criteria: All three fail without writing a file; the messages
  //   say that a look's snapshot names "light" or "dark", and that one
  //   without a look has no scheme.
  // Why it matters: A look draws in a color scheme; a reference that does
  //   not say which would be compared with the drawing of either.
  //
  // Given
  TemporarySnapshots snapshots("scheme");
  snapshots.settings.update = true;
  const Image image(4, 4, {.r = 255, .g = 255, .b = 255, .a = 255});

  // When
  const SnapshotResult unnamed = check_image_snapshot(
      snapshots.settings,
      {.name = "Box", .look = "be", .backend = "skia", .scale = 1}, image);
  const SnapshotResult unknown = check_text_snapshot(
      snapshots.settings,
      {.name = "Box", .look = "be", .scheme = "sepia", .backend = "dump"},
      "txt", "text\n");
  const SnapshotResult lookless = check_image_snapshot(
      snapshots.settings, {.name = "Box", .scheme = "light"}, image);

  // Then
  EXPECT_EQ(unnamed.outcome, SnapshotOutcome::failed);
  EXPECT_NE(unnamed.message.find("\"light\" or \"dark\""), std::string::npos)
      << unnamed.message;
  EXPECT_EQ(unknown.outcome, SnapshotOutcome::failed);
  EXPECT_NE(unknown.message.find("not \"sepia\""), std::string::npos)
      << unknown.message;
  EXPECT_EQ(lookless.outcome, SnapshotOutcome::failed);
  EXPECT_NE(lookless.message.find("without a look has no color scheme"),
            std::string::npos)
      << lookless.message;
  std::error_code error;
  EXPECT_FALSE(
      std::filesystem::exists(snapshots.settings.reference_directory, error));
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
  const SnapshotKey key{.name = "Box",
                        .look = "be",
                        .scheme = "light",
                        .backend = "skia",
                        .scale = 1};
  const Image image(4, 4, {.r = 255, .g = 255, .b = 255, .a = 255});
  Image changed = image;
  changed.set(1, 1, {.r = 0, .g = 0, .b = 0, .a = 255});
  Image nearly = image;
  nearly.set(1, 1, {.r = 250, .g = 255, .b = 255, .a = 255});
  const std::filesystem::path reference =
      snapshots.settings.reference_directory / "be" / "light" /
      "Box.be.light.skia.1x.png";
  const std::filesystem::path report =
      snapshots.settings.report_directory / "Box.be.light.skia.1x.html";

  // When / Then: no reference yet.
  const SnapshotResult missing =
      check_image_snapshot(snapshots.settings, key, image);
  EXPECT_EQ(missing.outcome, SnapshotOutcome::failed);
  EXPECT_EQ(missing.report, report);
  EXPECT_TRUE(std::filesystem::exists(snapshots.settings.report_directory /
                                      "Box.be.light.skia.1x.actual.png"));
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
       {"Box.be.light.skia.1x.reference.png", "Box.be.light.skia.1x.actual.png",
        "Box.be.light.skia.1x.difference.png"}) {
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

TEST(SnapshotTest, AReferenceWhereReferencesWereKeptBeforeIsPointedOut) {
  // What is tested: check_image_snapshot() and check_text_snapshot() for
  //   keys of the look "be" in the scheme "light" whose references lie
  //   where the test kit kept them before: the image directly in the
  //   reference directory, before the directories per look; the text in
  //   "be/" without a scheme, before the directories per scheme. Then the
  //   same with no reference anywhere.
  // Success criteria: Both fail, as no reference is in "be/light/"; the
  //   message names where the file lies and where to move it
  //   ("be/light/Box.be.light.skia.1x.png",
  //   "be/light/Box.be.light.dump.1x.txt"). Without any reference, the
  //   message has no such note.
  // Why it matters: References of an older layout would otherwise only be
  //   "missing"; the note says what to do with them.
  //
  // Given
  const TemporarySnapshots snapshots("moved");
  const SnapshotKey key{.name = "Box",
                        .look = "be",
                        .scheme = "light",
                        .backend = "skia",
                        .scale = 1};
  const SnapshotKey text_key{.name = "Box",
                             .look = "be",
                             .scheme = "light",
                             .backend = "dump",
                             .scale = 1};
  const SnapshotKey elsewhere{.name = "Other",
                              .look = "be",
                              .scheme = "light",
                              .backend = "skia",
                              .scale = 1};
  const Image image(4, 4, {.r = 255, .g = 255, .b = 255, .a = 255});
  const std::filesystem::path& directory =
      snapshots.settings.reference_directory;
  std::filesystem::create_directories(directory / "be");
  ASSERT_TRUE(write_png(image, directory / "Box.be.skia.1x.png").has_value());
  {
    std::ofstream file(directory / "be" / "Box.be.dump.1x.txt",
                       std::ios::binary);
    file << "text\n";
  }

  // When
  const SnapshotResult flat_image =
      check_image_snapshot(snapshots.settings, key, image);
  const SnapshotResult look_text =
      check_text_snapshot(snapshots.settings, text_key, "txt", "text\n");
  const SnapshotResult missing =
      check_image_snapshot(snapshots.settings, elsewhere, image);

  // Then
  EXPECT_EQ(flat_image.outcome, SnapshotOutcome::failed);
  EXPECT_NE(flat_image.message.find("(Box.be.skia.1x.png lies where"),
            std::string::npos)
      << flat_image.message;
  EXPECT_NE(
      flat_image.message.find("move it to be/light/Box.be.light.skia.1x.png"),
      std::string::npos)
      << flat_image.message;
  EXPECT_EQ(look_text.outcome, SnapshotOutcome::failed);
  EXPECT_NE(look_text.message.find("(be/Box.be.dump.1x.txt lies where"),
            std::string::npos)
      << look_text.message;
  EXPECT_NE(
      look_text.message.find("move it to be/light/Box.be.light.dump.1x.txt"),
      std::string::npos)
      << look_text.message;
  EXPECT_EQ(missing.outcome, SnapshotOutcome::failed);
  EXPECT_EQ(missing.message.find("move it"), std::string::npos)
      << missing.message;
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
  const SnapshotKey key{.name = "List",
                        .look = "be",
                        .scheme = "light",
                        .backend = "dump",
                        .scale = 1};
  const std::string text = "first\nsecond\nthird\n";
  const std::filesystem::path reference =
      snapshots.settings.reference_directory / "be" / "light" /
      "List.be.light.dump.1x.txt";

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
  // update; the variables set both directories, and update for "1" and
  // "True", not for "0" (NewGUI's rule for switches, API consistency
  // analysis 2026-12-16T15-02-14, finding 76: "true" turned updating off
  // before); the three arguments set update and both directories over the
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
  const auto word = [](const char* name) -> Value {
    if (std::strcmp(name, "NGUI_UPDATE_SNAPSHOTS") == 0) {
      return "True";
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
  EXPECT_TRUE(SnapshotSettings::from_environment(word).update);
  EXPECT_TRUE(from_flags.update);
  EXPECT_EQ(from_flags.reference_directory, "/flag/refs");
  EXPECT_EQ(from_flags.report_directory, "/flag/report");
  ASSERT_EQ(argc, 3);
  EXPECT_STREQ(argv[1], "--gtest_filter=X");
  EXPECT_STREQ(argv[2], "extra");
  EXPECT_EQ(argv[3], nullptr);
}

#if !LIBNGUI_IS(OS_WINDOWS)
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
    result = check_image_snapshot(snapshots.settings,
                                  {.name = "Box",
                                   .look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = 1},
                                  image);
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

TEST(SnapshotTest, BrokenFilesAndDirectoriesAreReported) {
  // What is tested: check_image_snapshot() with a reference that is no
  // PNG, without and with update; snapshots whose report directory or
  // reference directory is a file; a reference with a lone CR; a large
  // image's report; escape_html() of every character it escapes;
  // diff_lines() of texts too long to compare line by line and of a text
  // without a final newline; consume_snapshot_flags() without arguments.
  // Success criteria: The unreadable reference fails naming it, and is
  // replaced in update mode. Without a report directory the failure says
  // there is no report; without a reference directory the update fails.
  // A lone CR is kept, so the text differs. The large image is shown at
  // its size, the small one four times as large. The escapes are
  // "&amp;", "&lt;", "&gt;" and "&quot;". The long texts are all removed,
  // then all added; the last line counts without a newline. No arguments
  // stay none.
  // Why it matters: A snapshot that cannot be checked must say why, and
  // the report must show any text and image as it is.
  //
  // Given
  const TemporarySnapshots snapshots("broken");
  const SnapshotKey key{.name = "Broken",
                        .look = "be",
                        .scheme = "light",
                        .backend = "skia",
                        .scale = 1};
  const Image image(4, 4, {.r = 255, .g = 255, .b = 255, .a = 255});
  const Image large(300, 2, {.r = 0, .g = 0, .b = 255, .a = 255});
  std::filesystem::create_directories(
      (snapshots.settings.reference_directory / key.path("png")).parent_path());
  {
    std::ofstream file(snapshots.settings.reference_directory / key.path("png"),
                       std::ios::binary);
    file << "no PNG";
  }
  {
    std::ofstream file(snapshots.settings.reference_directory / key.path("txt"),
                       std::ios::binary);
    file << "a\rb\n";
  }
  SnapshotSettings update = snapshots.settings;
  update.update = true;
  SnapshotSettings no_report = snapshots.settings;
  no_report.report_directory =
      snapshots.settings.reference_directory / key.path("png");
  SnapshotSettings no_references = update;
  no_references.reference_directory = no_report.report_directory;
  std::string long_text;
  for (int i = 0; i < 4001; i++) {
    long_text += "line\n";
  }
  int argc = 0;

  // When
  const SnapshotResult unreadable =
      check_image_snapshot(snapshots.settings, key, image);
  const SnapshotResult replaced = check_image_snapshot(update, key, image);
  const SnapshotResult without_report =
      check_text_snapshot(no_report, key, "txt", "other\n");
  const SnapshotResult without_references =
      check_text_snapshot(no_references, key, "txt", "text");
  const SnapshotResult lone_cr =
      check_text_snapshot(snapshots.settings, key, "txt", "ab\n");
  const std::filesystem::path large_report =
      details::write_image_report(snapshots.settings.report_directory, "large",
                                  nullptr, large, nullptr, "large");
  const std::filesystem::path no_image_report = details::write_image_report(
      no_report.report_directory, "large", nullptr, large, nullptr, "large");
  const std::string escaped = details::escape_html("&<>\"x");
  const std::vector<details::DiffLine> long_diff =
      details::diff_lines(long_text, "other");
  const std::vector<details::DiffLine> open_end =
      details::diff_lines("a\nb", "a\nc");
  consume_snapshot_flags(argc, nullptr, update);

  // Then
  EXPECT_EQ(unreadable.outcome, SnapshotOutcome::failed);
  EXPECT_NE(unreadable.message.find("unreadable reference"), std::string::npos)
      << unreadable.message;
  EXPECT_EQ(replaced.outcome, SnapshotOutcome::updated);
  EXPECT_EQ(without_report.outcome, SnapshotOutcome::failed);
  EXPECT_NE(without_report.message.find("no report"), std::string::npos)
      << without_report.message;
  EXPECT_EQ(without_references.outcome, SnapshotOutcome::failed);
  EXPECT_NE(without_references.message.find("cannot write the reference"),
            std::string::npos);
  EXPECT_EQ(lone_cr.outcome, SnapshotOutcome::failed);
  EXPECT_NE(contents(large_report).find("width=\"300\" height=\"2\""),
            std::string::npos);
  EXPECT_TRUE(no_image_report.empty());
  EXPECT_EQ(escaped, "&amp;&lt;&gt;&quot;x");
  ASSERT_EQ(long_diff.size(), 4002U);
  EXPECT_EQ(long_diff.front().kind, '-');
  EXPECT_EQ(long_diff.back().kind, '+');
  EXPECT_EQ(long_diff.back().text, "other");
  ASSERT_EQ(open_end.size(), 3U);
  EXPECT_EQ(open_end[1].text, "b");
  EXPECT_EQ(argc, 0);
}

TEST(SnapshotTest, TheProcessEnvironmentAndEmptyValuesAreRead) {
  // What is tested: SnapshotSettings::from_environment() without a lookup,
  // with NGUI_SNAPSHOT_REPORT_DIR set in the process and
  // NGUI_SNAPSHOT_DIR unset; with a lookup that gives empty values.
  // Success criteria: The process's report directory is taken and the
  // reference directory stays the default; empty values keep both
  // defaults.
  // Why it matters: CI sets the directories in the environment; an empty
  // variable must not make the working directory the reference.
  //
  // Given
  const ScopedEnvironment report("NGUI_SNAPSHOT_REPORT_DIR", "env-report");
  const auto empty = [](const char*) -> std::optional<std::string> {
    return "";
  };

  // When
  const SnapshotSettings from_process = SnapshotSettings::from_environment();
  const SnapshotSettings from_empty = SnapshotSettings::from_environment(empty);

  // Then
  EXPECT_EQ(from_process.report_directory, "env-report");
  EXPECT_EQ(from_empty.reference_directory, "snapshots");
  EXPECT_EQ(from_empty.report_directory, "snapshot-report");
  EXPECT_FALSE(from_empty.update);
}

}  // namespace
