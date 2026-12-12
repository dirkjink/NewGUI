/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cstddef>
#include <span>

#include <libngui/message.hpp>

#include <libngui/remote/private/local_socket.hpp>

LIBNGUI_FUZZ_TARGET(RemoteFrame) {
  // What is tested: decode_frame() of arbitrary bytes, as a remote control
  // client may send them, and for a frame that decodes, the message
  // encoded and decoded again.
  // Success criteria: Nothing crashes (checked by the sanitizers); a
  // decoded message survives a round trip unchanged.
  // Why it matters: Remote control reads frames from another process
  // (specification 20.7); its length and payload must never make the
  // application read out of bounds, allocate what the sender likes, or
  // crash.
  //
  // Given
  const auto bytes = std::as_bytes(data);

  // When
  const auto message = ngui::remote::details::decode_frame(bytes);
  if (!message.has_value()) {
    return;
  }
  const auto frame = ngui::remote::details::encode_frame(*message);

  // Then
  LIBNGUI_FUZZ_CHECK(frame.has_value());
  const auto again = ngui::remote::details::decode_frame(*frame);
  LIBNGUI_FUZZ_CHECK(again.has_value() && *again == *message);
}
