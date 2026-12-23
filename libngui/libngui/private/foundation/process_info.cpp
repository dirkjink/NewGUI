/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/foundation/process_info.hpp>

#include <libngui/details/platform_config.hpp>

#include <cstdint>
#include <filesystem>
#include <system_error>

#if LIBNGUI_IS(OS_WINDOWS)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <process.h>
#else
#  include <unistd.h>
#endif
#if LIBNGUI_IS(OS_MACOS)
#  include <string>

#  include <mach-o/dyld.h>
#endif

namespace ngui::details {

std::filesystem::path executable_path() {
#if LIBNGUI_IS(OS_WINDOWS)
  std::wstring buffer(MAX_PATH, L'\0');
  while (true) {
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                            static_cast<DWORD>(buffer.size()));
    if (length == 0) {
      return {};
    }
    if (length < buffer.size()) {
      buffer.resize(length);
      return buffer;
    }
    buffer.resize(buffer.size() * 2);
  }
#elif LIBNGUI_IS(OS_LINUX)
  std::error_code error;
  std::filesystem::path path =
      std::filesystem::read_symlink("/proc/self/exe", error);
  if (error) {
    return {};
  }
  return path;
#elif LIBNGUI_IS(OS_MACOS)
  std::uint32_t size = 0;
  (void)_NSGetExecutablePath(nullptr, &size);
  std::string buffer(size, '\0');
  if (_NSGetExecutablePath(buffer.data(), &size) != 0) {
    return {};
  }
  buffer.resize(std::char_traits<char>::length(buffer.c_str()));
  std::error_code error;
  std::filesystem::path path = std::filesystem::canonical(buffer, error);
  if (error) {
    return {};
  }
  return path;
#else
  return {};
#endif
}

std::int64_t process_id() {
#if LIBNGUI_IS(OS_WINDOWS)
  return static_cast<std::int64_t>(_getpid());
#else
  return static_cast<std::int64_t>(getpid());
#endif
}

}  // namespace ngui::details
