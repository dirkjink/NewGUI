/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the unit tests of remote control share: the signature of their
// application, a temporary directory to listen in, and a call that must
// finish in time.

#include "support/fixed_text_system.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/local_socket.hpp>
#include <libngui/remote/private/remote_server.hpp>
#include <libngui/remote/remote_control.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <future>
#include <ios>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace ngui::test::remote_control {

// Short, so that the socket paths stay within the limit of AF_UNIX.
inline constexpr const char* signature = "application/x-vnd.nr";

inline std::int64_t this_process() {
#ifdef _WIN32
  return _getpid();
#else
  return getpid();
#endif
}

// A new empty directory under the temporary directory, removed at the end.
class TemporaryDirectory {
 public:
  TemporaryDirectory()
      : path_(std::filesystem::temp_directory_path() /
              ("nr" + std::to_string(this_process()) + "-" +
               std::to_string(count++))) {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
    std::filesystem::create_directories(path_);
#ifndef _WIN32
    std::filesystem::permissions(path_, std::filesystem::perms::owner_all);
#endif
  }

  ~TemporaryDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  TemporaryDirectory(const TemporaryDirectory&) = delete;
  TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;
  TemporaryDirectory(TemporaryDirectory&&) = delete;
  TemporaryDirectory& operator=(TemporaryDirectory&&) = delete;

  [[nodiscard]] const std::filesystem::path& path() const { return path_; }

 private:
  static inline int count = 0;
  std::filesystem::path path_;
};

// Runs \a call on a thread; false if it took longer than \a limit, and then
// \a release, which must end what the call waits for, runs before the
// thread is joined (a hang becomes a failure, not a test that never ends).
template <typename Call, typename Release>
bool finishes_within(std::chrono::milliseconds limit, Call call,
                     Release release) {
  std::promise<void> finished;
  const std::future<void> done = finished.get_future();
  std::thread thread([&call, &finished] {
    call();
    finished.set_value();
  });
  const bool in_time = done.wait_for(limit) == std::future_status::ready;
  if (!in_time) {
    release();
  }
  thread.join();
  return in_time;
}

}  // namespace ngui::test::remote_control
