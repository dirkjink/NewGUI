/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/drag_data.hpp>

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

using ngui::details::file_uri;
using ngui::details::paths_of;

TEST(DragDataTest, PathsBecomeFileUrisAndComeBack) {
  // What is tested: file_uri() of a POSIX path with letters, digits, the
  // unreserved marks, a space, "%", ":" and a byte beyond ASCII, and of
  // Windows paths with "\" and "/"; paths_of() of the URIs made.
  // Success criteria: Letters, digits, "-", ".", "_", "~" and "/" stay;
  // every other byte becomes %XX in capitals, a ":" too except the drive's;
  // a Windows path gets "file:///C:/" with forward slashes; paths_of()
  // gives each path back, the Windows one with forward slashes.
  // Why it matters: Files dragged to other applications travel as a
  // text/uri-list (module P4); a byte encoded wrongly names another file
  // on the other side.
  //
  // Given
  const std::string posix = "/home/u/Az09-._~ 100%:\xc3\xa4.txt";

  // When
  const std::string posix_uri = file_uri(posix);
  const std::string backslashes = file_uri("C:\\Users\\a b");
  const std::string slashes = file_uri("D:/x");
  const std::vector<std::string> back =
      paths_of(posix_uri + "\r\n" + backslashes + "\n" + slashes);

  // Then
  EXPECT_EQ(posix_uri, "file:///home/u/Az09-._~%20100%25%3A%C3%A4.txt");
  EXPECT_EQ(backslashes, "file:///C:/Users/a%20b");
  EXPECT_EQ(slashes, "file:///D:/x");
  EXPECT_EQ(back, (std::vector<std::string>{posix, "C:/Users/a b", "D:/x"}));
}

TEST(DragDataTest, UriListsFromOtherApplicationsAreReadLeniently) {
  // What is tested: paths_of() of a text/uri-list with an http URI, an
  // empty line, a comment, a URI with a host, lower-case escapes, a "%"
  // without two hex digits, a "%" with a non-hex digit and a "%" at the
  // end, and a last line without a line end.
  // Success criteria: Only the file URIs come back, the host left out;
  // escapes decode in either case; a "%" that starts no escape stays as
  // it is.
  // Why it matters: Other applications write their lists as they like
  // (Nautilus with a host, some in lower case); a drop must still give
  // the files that were meant, and not drop a name with a "%" in it.
  //
  // Given
  const std::string list =
      "http://example.org/a\r\n"
      "\r\n"
      "# a comment\n"
      "file://host/srv/share/f%c3%b6.txt\n"
      "file:///tmp/50%\n"
      "file:///tmp/%zz%4\n"
      "file:///tmp/%G1%aG";

  // When
  const std::vector<std::string> paths = paths_of(list);

  // Then
  EXPECT_EQ(paths,
            (std::vector<std::string>{"/srv/share/f\xc3\xb6.txt", "/tmp/50%",
                                      "/tmp/%zz%4", "/tmp/%G1%aG"}));
}

}  // namespace
