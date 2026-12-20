/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <limits>
#include <optional>
#include <system_error>
#include <vector>

namespace ngui::details {

// The bytes of the file \a path; nullopt if it is no regular file (or a
// link to one), cannot be opened or read, or holds more than \a limit
// bytes. A caller whose path comes from outside (a file the user or the
// environment names) gives a limit that fits its format, so that a file far
// too large is refused and not read into memory.
//
// Read with std::istream::read(), which turns a failure of the file buffer
// into the stream's badbit. Iterators over the buffer
// (std::istreambuf_iterator) let the buffer's exception out instead:
// libstdc++ throws from basic_filebuf::underflow() when read() fails, e.g.
// with EISDIR for a directory, which opens for reading on Linux
// (RecordingTest.TheFileIsFramesThatMayBeCutOff,
// CatalogTest.BrokenFilesAreRejected). What is no regular file is refused
// before it is opened: a directory, which some standard libraries open and read
// nothing from (it would be an empty file); a device such as /dev/zero, which
// never ends; a FIFO, which blocks until someone writes to it.
inline std::optional<std::vector<char>> read_file(
    const std::filesystem::path& path,
    std::size_t limit = std::numeric_limits<std::size_t>::max()) {
  std::error_code error;
  if (!std::filesystem::is_regular_file(path, error)) {
    return std::nullopt;
  }
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::nullopt;
  }
  std::vector<char> bytes;
  std::array<char, 16384> chunk{};
  while (file) {
    file.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    const auto count = static_cast<std::size_t>(file.gcount());
    if (count > limit - bytes.size()) {
      return std::nullopt;
    }
    bytes.insert(bytes.end(), chunk.begin(),
                 chunk.begin() + static_cast<std::ptrdiff_t>(count));
  }
  // the end of the file sets eofbit and failbit; a read error badbit
  if (file.bad()) {
    return std::nullopt;
  }
  return bytes;
}

}  // namespace ngui::details
