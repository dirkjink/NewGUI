/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <span>

#include <libngui/locale/catalog.hpp>

LIBNGUI_FUZZ_TARGET(Catalog) {
  // What is tested: Catalog::from_data() of arbitrary bytes, then
  // get_string() and get_plural_string() of a few texts, in a few contexts
  // and for counts from the bytes, on the catalogs that load.
  // Success criteria: No crash or sanitizer report; a broken file is an
  // error, never a read outside the bytes; every text returned is there
  // and terminated.
  // Why it matters: Catalogs are files on disk that may be damaged or
  // made to attack (module G7).
  //
  // Given
  const auto catalog = ngui::locale::Catalog::from_data(std::as_bytes(data));

  // When / Then
  if (!catalog.has_value()) {
    return;
  }
  auto texts = std::to_array<const char*>({"", "Open", "a", "%d file"});
  auto contexts = std::to_array<const char*>({nullptr, "", "Menu", "a"});
  for (const char* text : texts) {
    for (const char* context : contexts) {
      const char* translated = (*catalog)->get_string(text, context);
      LIBNGUI_FUZZ_CHECK(translated != nullptr);
      (void)std::strlen(translated);
    }
  }
  const auto counts = std::to_array<std::uint64_t>(
      {0, 1, 2, 5, 11, 21, 101, data.empty() ? 7U : data[0]});
  for (const std::uint64_t count : counts) {
    const char* form =
        (*catalog)->get_plural_string("%d file", "%d files", count, "Menu");
    LIBNGUI_FUZZ_CHECK(form != nullptr);
    (void)std::strlen(form);
  }
}
