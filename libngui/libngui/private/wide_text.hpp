/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// UTF-8 to UTF-16 and back for the Win32 API, which takes and gives text as
// UTF-16 (wchar_t). Windows only.

#include <libngui/details/platform_config.hpp>

#if LIBNGUI_IS(OS_WINDOWS)

#  include <algorithm>
#  include <cstddef>
#  include <string>
#  include <string_view>

#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>

namespace ngui::details {

// \a text, UTF-8, as UTF-16; empty for empty text and for text Windows
// cannot convert.
inline std::wstring to_wide(std::string_view text) {
  if (text.empty()) {
    return {};
  }
  const int length = MultiByteToWideChar(
      CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  std::wstring wide(static_cast<std::size_t>((std::max)(length, 0)), L'\0');
  (void)MultiByteToWideChar(CP_UTF8, 0, text.data(),
                            static_cast<int>(text.size()), wide.data(), length);
  return wide;
}

// \a text, UTF-16, as UTF-8; empty for empty text and for text Windows
// cannot convert.
inline std::string to_utf8(std::wstring_view text) {
  if (text.empty()) {
    return {};
  }
  const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                         static_cast<int>(text.size()), nullptr,
                                         0, nullptr, nullptr);
  std::string utf8(static_cast<std::size_t>((std::max)(length, 0)), '\0');
  (void)WideCharToMultiByte(CP_UTF8, 0, text.data(),
                            static_cast<int>(text.size()), utf8.data(), length,
                            nullptr, nullptr);
  return utf8;
}

}  // namespace ngui::details

#endif
