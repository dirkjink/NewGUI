/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cmath>
#include <limits>
#include <string_view>

#include <libngui/error.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/private/byte_view.hpp>

LIBNGUI_FUZZ_TARGET(NumberParse) {
  // What is tested: NumberFormat::parse() of arbitrary bytes in the "C"
  // format; a number it reads written again with format() and read back.
  // Success criteria: Nothing crashes (checked by the sanitizers); a
  // failure is bad_data; a number read is not NaN, its text had a digit,
  // and what format() writes of it (with as many digits as it needs)
  // reads back as the same number: within one part in 10^14 (the
  // scaling by powers of ten rounds), or both subnormal.
  // Why it matters: DecimalSpinner reads whatever is typed into it.
  //
  // Given
  static const ngui::locale::NumberFormat format("C");
  const std::string_view text(ngui::details::byte_pointer<char>(data.data()),
                              data.size());

  // When
  const auto parsed = format.parse(text);

  // Then
  if (!parsed.has_value()) {
    LIBNGUI_FUZZ_CHECK(parsed.error().code == ngui::ErrorCode::bad_data);
    return;
  }
  LIBNGUI_FUZZ_CHECK(!std::isnan(*parsed));
  LIBNGUI_FUZZ_CHECK(text.find_first_of("0123456789") !=
                     std::string_view::npos);
  if (!std::isfinite(*parsed)) {
    return;
  }
  const auto again = format.parse(format.format(*parsed));
  LIBNGUI_FUZZ_CHECK(again.has_value());
  if (std::fabs(*parsed) < std::numeric_limits<double>::min()) {
    LIBNGUI_FUZZ_CHECK(std::fabs(*again) < std::numeric_limits<double>::min());
    return;
  }
  LIBNGUI_FUZZ_CHECK(std::fabs(*again - *parsed) <= std::fabs(*parsed) * 1e-14);
}
