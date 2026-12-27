// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The font of Windows' message boxes (NONCLIENTMETRICS), "Segoe UI" unless the
// user changed it. Windows names no monospaced one.

#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/system_fonts.hpp>

#include <cstddef>
#include <string>
#include <string_view>

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>

namespace ngui::platform::details {

extension::SystemFontNames read_system_fonts() {
  NONCLIENTMETRICSW metrics{};
  metrics.cbSize = sizeof(metrics);
  if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics,
                            0) == FALSE) {
    return {};
  }
  const std::wstring_view face(&metrics.lfMessageFont.lfFaceName[0]);
  if (face.empty()) {
    return {};
  }
  const int wide = static_cast<int>(face.size());
  const int length = WideCharToMultiByte(CP_UTF8, 0, face.data(), wide, nullptr,
                                         0, nullptr, nullptr);
  std::string name(static_cast<std::size_t>(length), '\0');
  (void)WideCharToMultiByte(CP_UTF8, 0, face.data(), wide, name.data(), length,
                            nullptr, nullptr);
  return {.plain = name, .fixed = {}};
}

}  // namespace ngui::platform::details
