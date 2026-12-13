/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include "fuzz_target.hpp"

#include <span>

#include <libngui/remote/recording.hpp>

#include <libngui/remote/private/recorder.hpp>

LIBNGUI_FUZZ_TARGET(Recording) {
  // What is tested: Recording::read() of arbitrary bytes; of what it
  // reads, write() and read() again, and mask_typing() of each event, once
  // and twice.
  // Success criteria: Nothing crashes (checked by the sanitizers); a
  // failure is bad_data; what was read is written and read back with as
  // many events and windows; masking twice is masking once.
  // Why it matters: Recordings come from other machines and from crashes
  // (specification 20.8); no file may crash a test that replays it.
  //
  // When
  const auto recording = ngui::remote::Recording::read(std::as_bytes(data));

  // Then
  if (!recording.has_value()) {
    LIBNGUI_FUZZ_CHECK(recording.error().code == ngui::ErrorCode::bad_data);
    return;
  }
  const auto bytes = recording->write();
  LIBNGUI_FUZZ_CHECK(bytes.has_value());
  if (!bytes.has_value()) {
    return;
  }
  const auto again = ngui::remote::Recording::read(*bytes);
  LIBNGUI_FUZZ_CHECK(again.has_value());
  if (!again.has_value()) {
    return;
  }
  LIBNGUI_FUZZ_CHECK(again->events.size() == recording->events.size());
  LIBNGUI_FUZZ_CHECK(again->start.windows.size() ==
                     recording->start.windows.size());
  for (const ngui::remote::RecordedEvent& event : recording->events) {
    const ngui::Message once =
        ngui::remote::details::mask_typing(event.message);
    const ngui::Message twice = ngui::remote::details::mask_typing(once);
    LIBNGUI_FUZZ_CHECK(once.flatten() == twice.flatten());
  }
}
