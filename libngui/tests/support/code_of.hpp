/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/error.hpp>

#include <expected>
#include <optional>

namespace ngui::test {

// The error code of \a result, nullopt if it holds a value: for
// EXPECT_EQ(code_of(x), ErrorCode::...). Reading x.error() of a result with a
// value is undefined and may well give the code expected.
template <typename T>
std::optional<ErrorCode> code_of(const std::expected<T, Error>& result) {
  if (result.has_value()) {
    return std::nullopt;
  }
  return result.error().code;
}

}  // namespace ngui::test
