/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cstdint>
#include <string>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/message.hpp>

#include <libngui/remote/details/hey.hpp>

LIBNGUI_FUZZ_TARGET(HeyCommand) {
  // What is tested: parse_hey_command() of arbitrary words (the bytes split
  // at spaces), and describe_reply() and result_text() of what it makes.
  // Success criteria: Nothing crashes (checked by the sanitizers); a
  // parsed command is a scripting message that flattens; a failure is
  // bad_script_syntax with a message.
  // Why it matters: ngui-hey takes whatever a user or a script types
  // (specification 20.7); no command line may crash it.
  //
  // Given
  std::vector<std::string> words;
  std::string word;
  for (const std::uint8_t byte : data) {
    if (byte == ' ') {
      if (!word.empty()) {
        words.push_back(word);
      }
      word.clear();
    } else {
      word += static_cast<char>(byte);
    }
  }
  if (!word.empty()) {
    words.push_back(word);
  }

  // When
  const auto message = ngui::remote::details::parse_hey_command(words);

  // Then
  if (!message.has_value()) {
    LIBNGUI_FUZZ_CHECK(message.error().code ==
                       ngui::ErrorCode::bad_script_syntax);
    LIBNGUI_FUZZ_CHECK(!message.error().message.empty());
    return;
  }
  LIBNGUI_FUZZ_CHECK(message->flatten().has_value());
  LIBNGUI_FUZZ_CHECK(!ngui::remote::details::describe_reply(*message).empty());
  (void)ngui::remote::details::result_text(*message);
}
