/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the tests of TextView's interface share: a text view with the fixed
// text system, and its selection.

#include "support/fixed_text_system.hpp"
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/text_view.hpp>

#include <cstdint>
#include <utility>

namespace ngui::test::text_view_api {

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

}  // namespace ngui::test::text_view_api
