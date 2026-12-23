/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/mime_type.hpp>

#include "fuzz_target.hpp"
#include <libngui/private/foundation/byte_view.hpp>

#include <string_view>

LIBNGUI_FUZZ_TARGET(MimeType) {
  // What is tested: Arbitrary bytes as a MIME type (is_valid(), set_to(),
  // the supertype, the database) and as a file name (guess_mime_type()).
  // Success criteria: No crash, hang or sanitizer report. set_to() succeeds
  // exactly for a valid type, which it then holds; the supertype of a
  // valid type with a subtype is valid and contains it; a guessed type is
  // always valid and either installed or application/octet-stream.
  // Why it matters: Types and file names come from files, drops and
  // messages of other programs.
  //
  const std::string_view text(ngui::details::byte_pointer<char>(data.data()),
                              data.size());

  ngui::MimeType type;
  const bool valid = ngui::MimeType::is_valid(text);
  LIBNGUI_FUZZ_CHECK(type.set_to(text).has_value() == valid);
  LIBNGUI_FUZZ_CHECK(type.is_valid() == valid);
  if (valid) {
    LIBNGUI_FUZZ_CHECK(type.type() == text);
    const auto super = type.get_supertype();
    LIBNGUI_FUZZ_CHECK(super.has_value() == !type.is_supertype_only());
    if (super.has_value()) {
      LIBNGUI_FUZZ_CHECK(super->is_valid() && super->contains(type));
    }
    (void)type.short_description();
    (void)type.file_extensions();
  }

  const ngui::MimeType guessed = ngui::MimeType::guess_mime_type(text);
  LIBNGUI_FUZZ_CHECK(guessed.is_valid());
  LIBNGUI_FUZZ_CHECK(guessed.is_installed() || guessed == ngui::file_mime_type);
}
