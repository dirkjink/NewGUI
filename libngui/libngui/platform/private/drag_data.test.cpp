/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/private/drag_data.hpp>

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

using ngui::platform::details::file_uri;
using ngui::platform::details::paths_of;

TEST(DragDataTest, PathsBecomeFileUrisAndComeBack) {
  // What is tested: file_uri() of a POSIX path with letters, digits, the
  // unreserved marks, a space, "%", ":" and a byte beyond ASCII (as a
  // system without drives makes it), and of Windows paths with "\" and "/"
  // (as a system with drives makes it); paths_of() of the URIs made, each
  // read as it was made.
  // Success criteria: Letters, digits, "-", ".", "_", "~" and "/" stay;
  // every other byte becomes %XX in capitals, a ":" too except the drive's;
  // a Windows path gets "file:///C:/" with forward slashes; paths_of()
  // gives each path back, the Windows one with forward slashes.
  // Why it matters: Files dragged to other applications travel as a
  // text/uri-list; a byte encoded wrongly names another file
  // on the other side.
  //
  // Given
  const std::string posix = "/home/u/Az09-._~ 100%:\xc3\xa4.txt";

  // When
  const std::string posix_uri = file_uri(posix, false);
  const std::string backslashes = file_uri("C:\\Users\\a b", true);
  const std::string slashes = file_uri("D:/x", true);
  const std::vector<std::string> posix_back = paths_of(posix_uri, false);
  const std::vector<std::string> back =
      paths_of(backslashes + "\r\n" + slashes, true);

  // Then
  EXPECT_EQ(posix_uri, "file:///home/u/Az09-._~%20100%25%3A%C3%A4.txt");
  EXPECT_EQ(backslashes, "file:///C:/Users/a%20b");
  EXPECT_EQ(slashes, "file:///D:/x");
  EXPECT_EQ(posix_back, (std::vector<std::string>{posix}));
  EXPECT_EQ(back, (std::vector<std::string>{"C:/Users/a b", "D:/x"}));
}

TEST(DragDataTest, ADriveIsReadOnlyWhereDrivesAre) {
  // What is tested: On a system without drives: file_uri() of "/a:/x" (a
  // directory "a:" in the root) and of "/tmp/a\b" (a name with a
  // backslash), paths_of() of these URIs and of "file:///a:/x" as another
  // program may write it. On a system with drives: paths_of() of
  // "file:///1:/x" (no letter, so no drive). And file_uri("/a:/x") and
  // paths_of() of its URI as this system makes them.
  // Success criteria: Without drives both paths come back as they went in,
  // their ":" and "\" encoded as %3A and %5C, and "file:///a:/x" is
  // "/a:/x"; with drives a digit names no drive, so "/1:/x" keeps its
  // slash. This system gives "/a:/x" back as it went in.
  // Why it matters: A file dragged out and dropped again must be the same
  // file. With the drive rule of Windows applied everywhere, a POSIX path
  // whose first directory is one character and a colon comes back without
  // its leading slash: a relative path that names another file or none.
  //
  // Given
  const std::string rooted = "/a:/x";
  const std::string backslash = "/tmp/a\\b";

  // When
  const std::string rooted_uri = file_uri(rooted, false);
  const std::string backslash_uri = file_uri(backslash, false);
  const std::vector<std::string> back =
      paths_of(rooted_uri + "\n" + backslash_uri + "\nfile:///a:/x", false);
  const std::vector<std::string> digit = paths_of("file:///1:/x", true);
  const std::vector<std::string> here = paths_of(file_uri(rooted));

  // Then
  EXPECT_EQ(rooted_uri, "file:///a%3A/x");
  EXPECT_EQ(backslash_uri, "file:///tmp/a%5Cb");
  EXPECT_EQ(back, (std::vector<std::string>{rooted, backslash, rooted}));
  EXPECT_EQ(digit, (std::vector<std::string>{"/1:/x"}));
  EXPECT_EQ(here, (std::vector<std::string>{rooted}));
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
