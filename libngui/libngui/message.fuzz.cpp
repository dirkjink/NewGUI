/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/message.hpp>

#include "fuzz_target.hpp"
#include <libngui/error.hpp>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <span>
#include <vector>

LIBNGUI_FUZZ_TARGET(Message) {
  // What is tested: Message::from_flattened() of arbitrary bytes, and for
  // every message it accepts, flatten() and from_flattened() again.
  // Success criteria: No crash or sanitizer report; an accepted input is
  // canonical: flattening the message gives exactly the input bytes, and
  // reading those gives an equal message. No field of an accepted message
  // is without items.
  // Why it matters: Flattened messages come from other processes
  // (clipboard, drag and drop, remote control); forged counts and lengths
  // must neither crash nor allocate without bound.
  //
  // When
  const std::span<const std::byte> bytes = std::as_bytes(data);
  const std::expected<ngui::Message, ngui::Error> message =
      ngui::Message::from_flattened(bytes);
  if (!message.has_value()) {
    return;
  }

  // Then
  for (const ngui::FieldInfo& field : message->fields()) {
    LIBNGUI_FUZZ_CHECK(field.count >= 1);
  }
  const std::expected<std::vector<std::byte>, ngui::Error> flattened =
      message->flatten();
  LIBNGUI_FUZZ_CHECK(flattened.has_value());
  LIBNGUI_FUZZ_CHECK(std::ranges::equal(bytes, *flattened));
  const std::expected<ngui::Message, ngui::Error> again =
      ngui::Message::from_flattened(*flattened);
  LIBNGUI_FUZZ_CHECK(again.has_value() && *again == *message);
}
