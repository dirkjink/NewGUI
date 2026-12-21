/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the tests of TextView's interface share: a text view with the fixed
// text system, and its selection.

#include "support/bytes.hpp"
#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/text_view.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace ngui::test {

// The fixed text system (7 pixels a byte, lines of 14) while it lives.
class FixedText {
 public:
  FixedText() { text::TextSystem::set_default(&text_); }
  ~FixedText() { text::TextSystem::set_default(nullptr); }
  FixedText(const FixedText&) = delete;
  FixedText& operator=(const FixedText&) = delete;
  FixedText(FixedText&&) = delete;
  FixedText& operator=(FixedText&&) = delete;

 private:
  test::FixedTextSystem text_;
};

// The selection of \a view as a pair.
inline std::pair<std::int32_t, std::int32_t> selection(
    const widgets::TextView& view) {
  std::int32_t start = -1;
  std::int32_t end = -1;
  view.get_selection(&start, &end);
  return {start, end};
}

}  // namespace ngui::test
