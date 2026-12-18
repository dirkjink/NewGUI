/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's BString as far as the ported looks use it: a std::string with
// c_string(); it takes what Font::truncate_string() returns.

#include <string>
#include <utility>

namespace ngui::compat {

class String : public std::string {
 public:
  using std::string::string;
  explicit String(std::string text) : std::string(std::move(text)) {}

  [[nodiscard]] const char* c_string() const { return c_str(); }
};

}  // namespace ngui::compat
