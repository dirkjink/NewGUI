/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "support/fake_platform.hpp"
#include <libngui/error.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <expected>

namespace ngui::test {

// A platform whose window system refuses the clipboard.
class RefusingClipboard : public FakePlatform {
 public:
  std::expected<void, Error> set_clipboard(
      const platform::extension::ClipboardData& /*data*/) override {
    return failure(ErrorCode::io_error, "the window system refused");
  }
  [[nodiscard]] std::expected<platform::extension::ClipboardData, Error>
  clipboard() const override {
    return platform::extension::ClipboardData{};
  }
};

}  // namespace ngui::test
