/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
// UTF-8 encoded and decoded (utf8_text.hpp).

#include <libngui/private/foundation/utf8_text.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace {

using ngui::details::append_utf8;
using ngui::details::utf8_character_at;

TEST(Utf8TextTest, ACodePointSurvivesEncodingAndDecoding) {
  // What is tested: append_utf8() with the first and the last code point of
  //   each length, 1 to 4 bytes, and utf8_character_at() on the result.
  // Success criteria: The text has the length UTF-8 gives the code point,
  //   and decoding gives the code point back.
  // Why it matters: Shortcuts in menus and dumps of drawings are written
  //   with the encoder; each had one of its own.
  //
  // Given
  struct Case {
    std::uint32_t code_point;
    std::size_t length;
  };

  for (const Case& c : {Case{.code_point = 0x01, .length = 1},
                        Case{.code_point = 0x7f, .length = 1},
                        Case{.code_point = 0x80, .length = 2},
                        Case{.code_point = 0x7ff, .length = 2},
                        Case{.code_point = 0x800, .length = 3},
                        Case{.code_point = 0xffff, .length = 3},
                        Case{.code_point = 0x10000, .length = 4},
                        Case{.code_point = 0x10ffff, .length = 4}}) {
    // When
    std::string text = "a";
    append_utf8(text, c.code_point);
    const auto decoded = utf8_character_at(text, 1);

    // Then
    EXPECT_EQ(text.size(), 1 + c.length) << c.code_point;
    EXPECT_EQ(decoded.code_point, c.code_point);
    EXPECT_EQ(decoded.length, c.length);
  }
}

}  // namespace
