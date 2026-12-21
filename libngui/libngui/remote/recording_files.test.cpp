/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Unit tests of the files of recordings: saving into a file of its own,
// symbolic links and what is no regular file, any name, a new file
// where another name leads elsewhere, and a saved file's rights on POSIX
// systems.

#include "support/fixed_text_system.hpp"
#include "support/recording_login.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/remote/recording.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#include <process.h>
#else
#include <signal.h>  // NOLINT(modernize-deprecated-headers): SIGXFSZ
#include <stdio.h>   // NOLINT(modernize-deprecated-headers): popen()
#include <stdlib.h>  // NOLINT(modernize-deprecated-headers): WIFEXITED()
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using namespace ngui::test::recording;

TEST(RecordingFilesTest, ASaveWritesAFileOfItsOwn) {
  // What is tested: Recording::save() over an old file while its ".part"
  // name exists already as another name of the old file (a hard link).
  // Success criteria: The save succeeds and the file loads as the
  // recording; the old file's content, kept under a further hard link, is
  // as it was; no ".part" name is left.
  // Why it matters: Finding 6 of the defect analysis 2026-12-19T12-40-14:
  // save() opened "<file>.part" as it was and cut it off, so that a name left
  // there wrote through to the file it named: the old recording was gone before
  // the save had succeeded, against save()'s promise.
  //
  // Given
  const remote::Recording recording{
      .start = {.signature = "application/x-vnd.test",
                .look = "haiku",
                .languages = {},
                .windows = {}},
      .events = {}};
  const std::filesystem::path file = temporary_file("ngui-save-own");
  std::filesystem::path partial = file;
  partial += ".part";
  std::filesystem::path backup = file;
  backup += ".backup";
  {
    std::ofstream old(file, std::ios::binary);
    old << "an old file";
  }
  std::error_code linked;
  std::filesystem::create_hard_link(file, backup, linked);
  ASSERT_FALSE(linked) << linked.message();
  std::filesystem::create_hard_link(file, partial, linked);
  ASSERT_FALSE(linked) << linked.message();

  // When
  const auto saved = recording.save(file);
  const std::vector<std::byte> old_content = read_bytes(backup);
  const bool link_left = std::filesystem::exists(partial);
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  for (const auto& path : {file, partial, backup}) {
    std::filesystem::remove(path, ignored);
  }

  // Then
  EXPECT_TRUE(saved.has_value());
  EXPECT_TRUE(contains(old_content, "an old file"));
  EXPECT_EQ(old_content.size(), 11U);
  EXPECT_FALSE(link_left);
  EXPECT_TRUE(loaded.has_value());
}

#ifndef _WIN32
TEST(RecordingFilesTest, ASaveReplacesASymbolicLinkAtItsPartName) {
  // What is tested: Recording::save() over an old file while its ".part"
  // name is a symbolic link to another file.
  // Success criteria: The save succeeds and the file loads as the
  // recording; the other file is as it was; no ".part" name is left, and
  // the file is no symbolic link.
  // Why it matters: Finding 6 of the defect analysis 2026-12-19T12-40-14:
  // save() followed a link left at "<file>.part", wrote the recording into the
  // file it named and then renamed the link over the file: a file the save was
  // never given was overwritten, and the recording's name pointed at it.
  // Symbolic links need a privilege on Windows, hence POSIX only.
  //
  // Given
  const remote::Recording recording{
      .start = {.signature = "application/x-vnd.test",
                .look = "haiku",
                .languages = {},
                .windows = {}},
      .events = {}};
  const std::filesystem::path file = temporary_file("ngui-save-link");
  std::filesystem::path partial = file;
  partial += ".part";
  std::filesystem::path other = file;
  other += ".other";
  {
    std::ofstream old(file, std::ios::binary);
    old << "an old file";
    std::ofstream third(other, std::ios::binary);
    third << "another file";
  }
  std::error_code linked;
  std::filesystem::create_symlink(other, partial, linked);
  ASSERT_FALSE(linked) << linked.message();

  // When
  const auto saved = recording.save(file);
  const std::vector<std::byte> other_content = read_bytes(other);
  const bool symlink_left =
      std::filesystem::exists(std::filesystem::symlink_status(partial));
  const bool became_symlink = std::filesystem::is_symlink(file);
  const auto loaded = remote::Recording::load(file);
  std::error_code ignored;
  for (const auto& path : {file, partial, other}) {
    std::filesystem::remove(path, ignored);
  }

  // Then
  EXPECT_TRUE(saved.has_value());
  EXPECT_TRUE(contains(other_content, "another file"));
  EXPECT_EQ(other_content.size(), 12U);
  EXPECT_FALSE(symlink_left);
  EXPECT_FALSE(became_symlink);
  EXPECT_TRUE(loaded.has_value());
}
#endif

#ifndef _WIN32
TEST(RecordingFilesTest, WhatIsNoRegularFileIsNoRecording) {
  // What is tested: Recording::load() of the device /dev/zero and of a
  // FIFO nobody writes to.
  // Success criteria: io_error for both, and both calls return: the device
  // is not read without end and the FIFO is not waited for.
  // Why it matters: The path of a recording comes from the user (the
  // replay tool's argument, NGUI_RECORD). A device opens like a file and
  // never ends, so reading it whole takes all memory; a FIFO blocks the
  // thread until someone writes to it.
  //
  // Given
  const std::filesystem::path fifo = temporary_file("ngui-recording-fifo");
  std::error_code ignored;
  std::filesystem::remove(fifo, ignored);
  ASSERT_EQ(::mkfifo(fifo.c_str(), 0600), 0);

  // When
  const auto endless = remote::Recording::load("/dev/zero");
  const auto unwritten = remote::Recording::load(fifo);
  std::filesystem::remove(fifo, ignored);

  // Then
  ASSERT_FALSE(endless.has_value());
  EXPECT_EQ(endless.error().code, ErrorCode::io_error);
  ASSERT_FALSE(unwritten.has_value());
  EXPECT_EQ(unwritten.error().code, ErrorCode::io_error);
}
#endif

TEST(RecordingFilesTest, ARecordingMayHaveAnyName) {
  // What is tested: start_recording() into a file named with CJK
  // characters ("記録.ngrec"), then stop_recording() and load(); save()
  // and load() of the recording under another such name; start_recording()
  // into a directory "無い" that does not exist.
  // Success criteria: It records, saves and loads; the last is io_error
  // and its message names the directory in UTF-8.
  // Why it matters: Paths are UTF-8 and may hold any character. MSVC's
  // path::string() throws for characters outside the process's code page,
  // so start_recording() would throw instead of returning an error
  // (finding 22 of the defect analysis of 2026-12-06).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const TestEnvironment environment;
  const std::filesystem::path directory = temporary_file("ngui-names");
  std::error_code ignored;
  std::filesystem::remove_all(directory, ignored);
  std::filesystem::create_directories(directory);
  const std::filesystem::path named =
      directory / std::filesystem::path(u8"記録.ngrec");
  const std::filesystem::path copy =
      directory / std::filesystem::path(u8"保存.ngrec");
  const std::filesystem::path missing =
      directory / std::filesystem::path(u8"無い") / "x.ngrec";
  Application app("application/x-vnd.ngui-recording-names");

  // When
  const auto started = app.start_recording(named);
  const auto stopped = app.stop_recording();
  const auto loaded = remote::Recording::load(named);
  const auto saved =
      loaded.has_value()
          ? loaded->save(copy)
          : std::expected<void, Error>(std::unexpected(loaded.error()));
  const auto reloaded = remote::Recording::load(copy);
  const auto refused = app.start_recording(missing);
  std::filesystem::remove_all(directory, ignored);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(started.has_value()) << started.error().message;
  EXPECT_TRUE(stopped.has_value());
  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_EQ(loaded->start.signature, "application/x-vnd.ngui-recording-names");
  EXPECT_TRUE(saved.has_value());
  ASSERT_TRUE(reloaded.has_value()) << reloaded.error().message;
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::io_error);
  EXPECT_NE(refused.error().message.find("\xE7\x84\xA1\xE3\x81\x84"),
            std::string::npos)
      << refused.error().message;
}

TEST(RecordingFilesTest, ARecordingIsANewFileWhereAnotherNameLeadsElsewhere) {
  // What is tested: start_recording() into a path that is the second name
  // of a file of 11 bytes (a hard link), and on POSIX into a path that is a
  // symbolic link to another such file; both files of mode 0644 on POSIX;
  // then stop_recording().
  // Success criteria: Both recordings start and stop. Each path is then a
  // file of its own that load() reads as a recording, mode 0600 on POSIX;
  // the files the names led to keep their 11 bytes and, on POSIX, their
  // mode 0644.
  // Why it matters: A recording holds what the user typed and is the
  // user's alone (rule T5). The recorder wrote into an existing file in
  // place, so a file that another user owns and the user may write kept its
  // owner and its mode, and others could read the recording.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-recording-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::filesystem::path shared = temporary_file("ngui-new-shared");
  const std::filesystem::path linked = temporary_file("ngui-new-linked");
  std::error_code ignored;
  std::filesystem::remove(linked, ignored);
  {
    std::ofstream file(shared, std::ios::binary);
    file << "an old file";
  }
  std::filesystem::create_hard_link(shared, linked);
#ifndef _WIN32
  const std::filesystem::path target = temporary_file("ngui-new-target");
  const std::filesystem::path symbolic = temporary_file("ngui-new-symbolic");
  std::filesystem::remove(symbolic, ignored);
  {
    std::ofstream file(target, std::ios::binary);
    file << "an old file";
  }
  std::filesystem::create_symlink(target, symbolic);
  const mode_t previous = umask(022);
  std::filesystem::permissions(shared, std::filesystem::perms(0644));
  std::filesystem::permissions(target, std::filesystem::perms(0644));
#endif

  // When
  const auto started_linked = app.start_recording(linked);
  const auto stopped_linked = app.stop_recording();
  const auto read_linked = remote::Recording::load(linked);
  const std::uintmax_t shared_size = std::filesystem::file_size(shared);
#ifndef _WIN32
  const auto started_symbolic = app.start_recording(symbolic);
  const auto stopped_symbolic = app.stop_recording();
  const auto read_symbolic = remote::Recording::load(symbolic);
  const bool still_a_link = std::filesystem::is_symlink(symbolic);
  const std::uintmax_t target_size = std::filesystem::file_size(target);
  struct stat linked_status{};
  struct stat shared_status{};
  struct stat symbolic_status{};
  struct stat target_status{};
  const bool stated = stat(linked.c_str(), &linked_status) == 0 &&
                      stat(shared.c_str(), &shared_status) == 0 &&
                      lstat(symbolic.c_str(), &symbolic_status) == 0 &&
                      stat(target.c_str(), &target_status) == 0;
  (void)umask(previous);
  std::filesystem::remove(target, ignored);
  std::filesystem::remove(symbolic, ignored);
#endif
  std::filesystem::remove(shared, ignored);
  std::filesystem::remove(linked, ignored);

  // Then
  ASSERT_TRUE(started_linked.has_value()) << started_linked.error().message;
  EXPECT_TRUE(stopped_linked.has_value());
  EXPECT_TRUE(read_linked.has_value());
  EXPECT_EQ(shared_size, 11U);
#ifndef _WIN32
  ASSERT_TRUE(started_symbolic.has_value()) << started_symbolic.error().message;
  EXPECT_TRUE(stopped_symbolic.has_value());
  EXPECT_TRUE(read_symbolic.has_value());
  EXPECT_FALSE(still_a_link);
  EXPECT_EQ(target_size, 11U);
  ASSERT_TRUE(stated);
  EXPECT_EQ(linked_status.st_mode & 0777, 0600U)
      << std::oct << (linked_status.st_mode & 0777);
  EXPECT_EQ(symbolic_status.st_mode & 0777, 0600U)
      << std::oct << (symbolic_status.st_mode & 0777);
  EXPECT_EQ(shared_status.st_mode & 0777, 0644U)
      << std::oct << (shared_status.st_mode & 0777);
  EXPECT_EQ(target_status.st_mode & 0777, 0644U)
      << std::oct << (target_status.st_mode & 0777);
#endif
}

#ifndef _WIN32
TEST(RecordingFilesTest, ASavedRecordingIsPrivate) {
  // What is tested: Recording::save() of a recording with typed text over
  // a file of mode 0600, and into a new file, while the process's file
  // mode mask is 022.
  // Success criteria: Both files have mode 0600.
  // Why it matters: A recording holds what the user typed;
  // start_recording() writes it for the user only. Saving it must not make
  // it readable for others, least of all by replacing a private file
  // (open question Q15 of the defect analysis of 2026-12-06).
  //
  // Given
  remote::Recording recording;
  recording.start = {.signature = "application/x-vnd.test",
                     .look = "haiku",
                     .languages = {"en"},
                     .windows = {{"Main"}}};
  Message key(msg_key_down);
  (void)key.add_string("bytes", "s");
  recording.events.push_back({250ms, 0, -1, false, key});
  const std::filesystem::path old = temporary_file("ngui-private-old");
  const std::filesystem::path fresh = temporary_file("ngui-private-new");
  std::error_code ignored;
  std::filesystem::remove(fresh, ignored);
  {
    std::ofstream file(old, std::ios::binary);
    file << "an old recording";
  }
  std::filesystem::permissions(old, std::filesystem::perms::owner_read |
                                        std::filesystem::perms::owner_write);
  const mode_t previous = umask(022);

  // When
  const auto over = recording.save(old);
  const auto made = recording.save(fresh);
  struct stat over_status{};
  struct stat made_status{};
  const int over_stated = stat(old.c_str(), &over_status);
  const int made_stated = stat(fresh.c_str(), &made_status);
  (void)umask(previous);
  std::filesystem::remove(old, ignored);
  std::filesystem::remove(fresh, ignored);

  // Then
  EXPECT_TRUE(over.has_value());
  EXPECT_TRUE(made.has_value());
  ASSERT_EQ(over_stated, 0);
  ASSERT_EQ(made_stated, 0);
  EXPECT_EQ(over_status.st_mode & 0777, 0600U)
      << std::oct << (over_status.st_mode & 0777);
  EXPECT_EQ(made_status.st_mode & 0777, 0600U)
      << std::oct << (made_status.st_mode & 0777);
}
#endif

}  // namespace
