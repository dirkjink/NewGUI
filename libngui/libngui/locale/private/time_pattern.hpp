/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The time patterns of the C library's locales (strftime()).

#include <cstddef>
#include <string>
#include <string_view>

namespace ngui::locale::details {

// \a pattern, a locale's T_FMT, without its seconds and the separator before
// them: %T is %H:%M:%S, %r %I:%M:%S %p. A conversion may have a modifier or a
// flag: "%OH:%OM:%OS" writes the locale's own digits (fa_IR).
inline std::string without_seconds(std::string_view pattern) {
  std::string result;
  for (std::size_t i = 0; i < pattern.size(); i++) {
    if (pattern[i] != '%') {
      result.push_back(pattern[i]);
      continue;
    }
    std::size_t at = i + 1;
    while (at < pattern.size() && std::string_view("EO-_0^#").find(
                                      pattern[at]) != std::string_view::npos) {
      at++;
    }
    const char conversion = at < pattern.size() ? pattern[at] : '\0';
    if (conversion == 'T') {
      result += "%H:%M";
    } else if (conversion == 'r') {
      result += "%I:%M %p";
    } else if (conversion == 'S') {
      // and the separator before it
      if (!result.empty() && (result.back() == ':' || result.back() == '.')) {
        result.pop_back();
      }
    } else {
      result.append(pattern.substr(i, at + 1 - i));
    }
    i = at;
  }
  return result;
}

}  // namespace ngui::locale::details
