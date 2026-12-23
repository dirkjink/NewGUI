/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Decimal numbers in text.
// Workaround (libc++ before LLVM 20, Xcode's): parsed by hand; it has no
// from_chars() for floating-point numbers, and strtod() follows the locale.

#include <cstddef>
#include <optional>
#include <string_view>

namespace ngui::details {

// The digits at \a at of \a text with at most one decimal point, one of the
// characters \a points ("21.07", ".5", "3."); \a at moves behind them.
// std::nullopt without a digit; no sign, no exponent. Infinite for more
// digits than a double holds.
inline std::optional<double> read_decimal(std::string_view text,
                                          std::size_t& at,
                                          std::string_view points = ".") {
  double value = 0;
  double fraction = 1;
  bool point = false;
  bool digits = false;
  for (; at < text.size(); at++) {
    const char c = text[at];
    if (!point && points.contains(c)) {
      point = true;
    } else if (c >= '0' && c <= '9') {
      digits = true;
      if (point) {
        fraction /= 10;
        value += (c - '0') * fraction;
      } else {
        value = (value * 10) + (c - '0');
      }
    } else {
      break;
    }
  }
  if (!digits) {
    return std::nullopt;
  }
  return value;
}

// \a text as such a number and nothing else; std::nullopt for anything else.
inline std::optional<double> decimal_from_text(std::string_view text,
                                               std::string_view points = ".") {
  std::size_t at = 0;
  const std::optional<double> value = read_decimal(text, at, points);
  return at == text.size() ? value : std::nullopt;
}

}  // namespace ngui::details
