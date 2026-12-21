/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the tests of Message share: the message code of their messages
// and the bytes of their raw data.

#include <libngui/message.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace ngui::test::message {

inline constexpr std::uint32_t test_what = four_char_code("TEST");

inline constexpr std::array<std::byte, 3> raw_bytes = {
    std::byte{1}, std::byte{2}, std::byte{3}};

}  // namespace ngui::test::message
