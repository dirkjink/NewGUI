/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the tests of ListView share: the messages of their windows, the
// text of an item, the selection as a list of indexes, and a plain
// item.

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/string_item.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace ngui::test::list_view {

inline constexpr std::uint32_t msg_ask = four_char_code("ASK ");
inline constexpr std::uint32_t msg_selected = four_char_code("sel ");
inline constexpr std::uint32_t msg_invoked = four_char_code("inv ");

inline std::string text_at(const widgets::ListView& list, std::int32_t index) {
  const auto* item =
      dynamic_cast<const widgets::StringItem*>(list.item_at(index));
  return item != nullptr ? item->text() : "?";
}

inline std::vector<std::int32_t> selection(const widgets::ListView& list) {
  std::vector<std::int32_t> selection;
  for (std::int32_t i = 0; list.current_selection(i) >= 0; i++) {
    selection.push_back(list.current_selection(i));
  }
  return selection;
}

// A list item that draws nothing and is measured by ListItem::update().
class PlainItem : public widgets::ListItem {
 public:
  void draw_item(View* /*owner*/, look::DrawContext& /*context*/,
                 gfx::Rect /*frame*/, const gfx::Color& /*text_color*/,
                 bool /*complete*/) override {}
};

}  // namespace ngui::test::list_view
