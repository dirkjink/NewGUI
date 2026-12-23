/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/locale/private/plural_forms.hpp>

#include "fuzz_target.hpp"
#include <libngui/private/foundation/byte_view.hpp>

#include <cstdint>
#include <string_view>

LIBNGUI_FUZZ_TARGET(PluralForms) {
  // What is tested: PluralForms::parse() of arbitrary bytes as a
  // "Plural-Forms" value, then form_for() for counts 0 to 200 and some
  // large ones.
  // Success criteria: No crash, sanitizer report or stack overflow; a
  // rule that parses has 1 to 16 forms, and every form it gives is below
  // that count.
  // Why it matters: The formula is a small language read from catalog
  // files (gettext's C expressions) and evaluated for every plural text.
  //
  // Given
  const std::string_view text(ngui::details::byte_pointer<char>(data.data()),
                              data.size());
  const auto rule = ngui::locale::details::PluralForms::parse(text);

  // When / Then
  if (!rule.has_value()) {
    return;
  }
  LIBNGUI_FUZZ_CHECK(rule->count() >= 1 && rule->count() <= 16);
  for (std::uint64_t n = 0; n <= 200; n++) {
    LIBNGUI_FUZZ_CHECK(rule->form_for(n) < rule->count());
  }
  for (const std::uint64_t n :
       {UINT64_MAX, UINT64_MAX / 2 + 1, std::uint64_t{1} << 32}) {
    LIBNGUI_FUZZ_CHECK(rule->form_for(n) < rule->count());
  }
}
