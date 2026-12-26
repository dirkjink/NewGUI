// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <libngui/details/platform_config.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>

#if LIBNGUI_IS(OS_WINDOWS)
#  include <process.h>
#else
#  include <unistd.h>
#endif

namespace ngui::test {

// A new empty directory under the temporary directory, removed at the end.
// Its name ends in the process id and a number, so that test programs that
// run at the same time (ctest -j, several build directories) do not write
// and remove each other's files.
class ScratchDirectory {
 public:
  explicit ScratchDirectory(const std::string& name)
      : path_(std::filesystem::temp_directory_path() /
              (name + "-" + std::to_string(process()) + "-" +
               std::to_string(count++))) {
    // Left by an earlier process of the same id that did not end normally.
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }

  ~ScratchDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  ScratchDirectory(const ScratchDirectory&) = delete;
  ScratchDirectory& operator=(const ScratchDirectory&) = delete;
  ScratchDirectory(ScratchDirectory&&) = delete;
  ScratchDirectory& operator=(ScratchDirectory&&) = delete;

  [[nodiscard]] const std::filesystem::path& path() const { return path_; }

 private:
  static std::int64_t process() {
#if LIBNGUI_IS(OS_WINDOWS)
    return _getpid();
#else
    return getpid();
#endif
  }

  static inline int count = 0;
  std::filesystem::path path_;
};

}  // namespace ngui::test
