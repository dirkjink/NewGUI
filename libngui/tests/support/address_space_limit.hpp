/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Limits the address space of the process, so that a large allocation or
// a new thread fails as it does when memory runs out (Linux only). The
// limit stays until the process ends: for the child of a death test.

#include <libngui/details/platform_config.hpp>

#include <cstddef>

#if LIBNGUI_IS(OS_LINUX)
#  include <fstream>

#  include <sys/resource.h>
#  include <unistd.h>
#endif

namespace ngui::test {

// Whether the address space could be limited to what the process maps now
// plus \a extra bytes; false where that is not supported.
inline bool limit_address_space(std::size_t extra) {
#if LIBNGUI_IS(OS_LINUX)
  std::ifstream statm("/proc/self/statm");
  std::size_t pages = 0;
  if (!(statm >> pages)) {
    return false;
  }
  const long page_size = sysconf(_SC_PAGESIZE);
  if (page_size <= 0) {
    return false;
  }
  rlimit limit{};
  if (getrlimit(RLIMIT_AS, &limit) != 0) {
    return false;
  }
  limit.rlim_cur = static_cast<rlim_t>(
      (pages * static_cast<std::size_t>(page_size)) + extra);
  return setrlimit(RLIMIT_AS, &limit) == 0;
#else
  (void)extra;
  return false;
#endif
}

// Whether limit_address_space() works here: Linux, without a sanitizer
// (they map their shadow memory and die instead of failing an allocation).
constexpr bool can_limit_address_space() {
#if LIBNGUI_IS(OS_LINUX) && !defined(__SANITIZE_ADDRESS__) && \
    !defined(__SANITIZE_THREAD__)
#  if defined(__has_feature)
#    if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || \
        __has_feature(memory_sanitizer)
  return false;
#    else
  return true;
#    endif
#  else
  return true;
#  endif
#else
  return false;
#endif
}

}  // namespace ngui::test
