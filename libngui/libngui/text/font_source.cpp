/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/font_source.hpp>

#include <memory>
#include <utility>
#include <vector>

namespace ngui::text {

std::vector<SourceFont> FontSource::list() const { return {}; }

std::unique_ptr<FontSource> system_font_source() {
  // each is not_supported on the systems it is not for
  if (auto direct_write = create_directwrite_source()) {
    return std::move(*direct_write);
  }
  if (auto core_text = create_core_text_source()) {
    return std::move(*core_text);
  }
  if (auto fontconfig = create_fontconfig_source()) {
    return std::move(*fontconfig);
  }
  return nullptr;
}

}  // namespace ngui::text
