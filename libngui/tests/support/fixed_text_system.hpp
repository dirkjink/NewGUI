/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace ngui::test {

// Fixed metrics: 7 pixels per byte at size 12, ascent 9, descent 3.
class FixedTextSystem : public text::TextSystem {
 public:
  [[nodiscard]] float font_size(text::FontRole /*role*/) const override {
    return 12;
  }

  [[nodiscard]] text::FontHeight height(
      text::FontRole /*role*/) const override {
    return {.ascent = 9, .descent = 3, .leading = 1};
  }

  [[nodiscard]] float string_width(std::string_view text,
                                   text::FontRole /*role*/) const override {
    return 7.0F * static_cast<float>(text.size());
  }

  [[nodiscard]] std::string truncate(std::string_view text, float width,
                                     text::TruncationMode /*mode*/,
                                     text::FontRole /*role*/) const override {
    const auto fits = static_cast<std::size_t>(std::max(width, 0.0F) / 7.0F);
    return std::string(text.substr(0, fits));
  }

  [[nodiscard]] text::ShapedText shape(std::string_view text,
                                       text::FontRole /*role*/) const override {
    text::ShapedText shaped;
    shaped.font = 1;
    shaped.size_px = 12;
    for (std::size_t i = 0; i < text.size(); i++) {
      shaped.glyphs.push_back(static_cast<std::uint32_t>(text[i]));
      shaped.positions.emplace_back(7.0F * static_cast<float>(i), 0.0F);
    }
    shaped.advance = 7.0F * static_cast<float>(text.size());
    return shaped;
  }
};

}  // namespace ngui::test
