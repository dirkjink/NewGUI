/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/dump.hpp>

#include "fuzz_target.hpp"
#include <libngui/gfx/display_list.hpp>
#include <libngui/private/utf8_text.hpp>

#include <cstddef>
#include <span>
#include <string>

LIBNGUI_FUZZ_TARGET(Dump) {
  // What is tested: dump_text() of every list deserialize() accepts from
  // arbitrary bytes.
  // Success criteria: It does not crash (checked by the sanitizers); the
  // text is valid UTF-8, not empty and ends with a newline.
  // Why it matters: Dumps of lists from outside are how one looks at a
  // suspicious remote-rendering stream; they must be readable whatever
  // the list contains.
  //
  // Given
  const auto list = ngui::gfx::DisplayList::deserialize(std::as_bytes(data));
  if (!list.has_value()) {
    return;
  }

  // When
  const std::string text = ngui::gfx::dump_text(**list);

  // Then
  LIBNGUI_FUZZ_CHECK(!text.empty() && text.back() == '\n');
  LIBNGUI_FUZZ_CHECK(ngui::details::is_well_formed_utf8(text));
}
