/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/window.hpp>

namespace {

// An item of a fixed height that draws nothing; its key orders it.
class OutlineFuzzItem : public ngui::widgets::ListItem {
 public:
  OutlineFuzzItem(std::uint8_t key)
      : ngui::widgets::ListItem(key % 4, (key & 0x10) != 0), key_(key) {}

  void draw_item(ngui::View* /*owner*/, ngui::look::DrawContext& /*context*/,
                 ngui::gfx::Rect /*frame*/,
                 const ngui::gfx::Color& /*text_color*/,
                 bool /*complete*/) override {}

  void update(ngui::View* /*owner*/, const ngui::text::TextSystem& /*text*/,
              const ngui::text::Font* /*font*/) override {
    set_height(static_cast<float>(key_ % 32) / 2.0F);
  }

  [[nodiscard]] std::uint8_t key() const { return key_; }

 private:
  std::uint8_t key_;
};

std::unique_ptr<OutlineFuzzItem> make_item(std::uint8_t key) {
  auto item = std::make_unique<OutlineFuzzItem>(key);
  if ((key & 0xe0) == 0xe0) {
    item->set_enabled(false);
  }
  return item;
}

int compare_keys(const ngui::widgets::ListItem* a,
                 const ngui::widgets::ListItem* b) {
  return static_cast<int>(dynamic_cast<const OutlineFuzzItem*>(a)->key()) -
         static_cast<int>(dynamic_cast<const OutlineFuzzItem*>(b)->key());
}

// The item counts of the list and the indices an argument picks from them.
struct Picks {
  std::int32_t full;
  std::int32_t full_index;
  std::int32_t index;
  std::int32_t other;
};

// Applies the operation op with its argument arg to the list.
void apply(ngui::widgets::OutlineListView& list, std::uint8_t op,
           std::uint8_t arg, const Picks& picks) {
  const std::int32_t full = picks.full;
  const std::int32_t full_index = picks.full_index;
  const std::int32_t index = picks.index;
  const std::int32_t other = picks.other;
  switch (op % 16) {
    case 0:
      (void)list.add_item(make_item(arg));
      break;
    case 1:
      (void)list.add_item(make_item(arg), (op / 16) % (full + 1));
      break;
    case 2:
      (void)list.add_under(make_item(arg),
                           list.full_list_item_at((op / 16) % (full + 1)));
      break;
    case 3:
      (void)list.remove_item(full_index);
      break;
    case 4:
      list.expand(list.full_list_item_at(full_index));
      break;
    case 5:
      list.collapse(list.full_list_item_at(full_index));
      break;
    case 6:
      list.select(index, (op & 0x10) != 0);
      break;
    case 7:
      list.select(other < index ? other : index, other < index ? index : other,
                  (op & 0x10) != 0);
      break;
    case 8:
      if ((op & 0x10) != 0) {
        list.deselect_all();
      } else {
        list.deselect(index);
      }
      break;
    case 9:
      (void)list.swap_items(index, other);
      break;
    case 10: {
      std::unique_ptr<OutlineFuzzItem> item = make_item(arg);
      if ((op & 0x10) != 0 && item->is_enabled()) {
        item->select();
      }
      (void)list.replace_item(index, std::move(item));
      break;
    }
    case 11:
      (void)list.move_item(index, other);
      break;
    case 12:
      if ((op & 0x10) != 0) {
        list.sort_items(compare_keys);
      } else {
        list.sort_items_under(list.full_list_item_at(full_index),
                              (op & 0x20) != 0, compare_keys);
      }
      break;
    case 13: {
      const auto keys = std::to_array<char>(
          {ngui::keys::up_arrow, ngui::keys::down_arrow, ngui::keys::left_arrow,
           ngui::keys::right_arrow, ngui::keys::home, ngui::keys::end});
      list.key_down(std::string(1, keys.at(arg % keys.size())));
      break;
    }
    case 14:
      (void)list.remove_items(full_index, (op / 16) % 4);
      break;
    case 15:
      if (arg == 0) {
        list.make_empty();
      } else {
        (void)list.count_items_under(list.full_list_item_at(full_index),
                                     (op & 0x10) != 0);
      }
      break;
    default:
      break;
  }
}

// The items of the full list whose superitems are all expanded, in its
// order; checks that the others are not selected.
std::vector<const ngui::widgets::ListItem*> visible_items(
    const ngui::widgets::OutlineListView& list) {
  std::vector<const ngui::widgets::ListItem*> expected;
  std::vector<std::pair<std::uint32_t, bool>> ancestors;
  for (std::int32_t j = 0; j < list.full_list_count_items(); j++) {
    const ngui::widgets::ListItem* item = list.full_list_item_at(j);
    while (!ancestors.empty() &&
           ancestors.back().first >= item->outline_level()) {
      ancestors.pop_back();
    }
    const bool visible = ancestors.empty() || ancestors.back().second;
    ancestors.emplace_back(item->outline_level(),
                           visible && item->is_expanded());
    if (visible) {
      expected.push_back(item);
    } else {
      LIBNGUI_FUZZ_CHECK(!item->is_selected());
    }
  }
  return expected;
}

// Checks the shown items against the expected ones, the selection and the
// frames of the items.
void check_shown(ngui::widgets::OutlineListView& list,
                 const std::vector<const ngui::widgets::ListItem*>& expected) {
  std::vector<const ngui::widgets::ListItem*> shown;
  std::vector<std::int32_t> selected;
  for (std::int32_t j = 0; j < list.count_items(); j++) {
    shown.push_back(list.item_at(j));
    if (list.item_at(j)->is_selected()) {
      selected.push_back(j);
    }
  }
  LIBNGUI_FUZZ_CHECK(shown == expected);

  std::vector<std::int32_t> reported;
  for (std::int32_t j = 0;
       list.current_selection(j) >= 0 && j <= list.count_items(); j++) {
    reported.push_back(list.current_selection(j));
  }
  LIBNGUI_FUZZ_CHECK(reported == selected);

  float top = 0;
  for (std::int32_t j = 0; j < list.count_items(); j++) {
    const ngui::gfx::Rect frame = list.item_frame(j);
    LIBNGUI_FUZZ_CHECK(frame.y0 == top);
    top += std::ceil(list.item_at(j)->height());
  }
}

}  // namespace

LIBNGUI_FUZZ_TARGET(OutlineListView) {
  // What is tested: An outline list view of 100 × 60 in a window,
  // changed by arbitrary bytes taken in pairs: an operation and its
  // argument, which adds items at levels 0 to 3 (at the end, anywhere,
  // under another item), removes items with their subitems, expands,
  // collapses, selects, deselects, swaps, replaces, moves and sorts
  // items, presses the selection keys and empties the list; items of 0
  // to 15.5 pixels, some collapsed, some disabled.
  // Success criteria: No crash, leak or sanitizer report; after every
  // operation the visible items are exactly those of the full list whose
  // superitems are all expanded, in its order; only visible items are
  // selected, and current_selection() lists exactly them; the visible
  // items lie one below the other from 0.
  // Why it matters: The outline view keeps two lists and the ownership
  // of every item between them; when they drift, items are lost, shown
  // twice or freed while still listed.
  //
  // Given
  ngui::Window window({0, 0, 200, 100}, "fuzz");
  auto& list = dynamic_cast<ngui::widgets::OutlineListView&>(
      *window.add_child(std::make_unique<ngui::widgets::OutlineListView>(
          ngui::gfx::Rect{0, 0, 100, 60}, "outline",
          ngui::widgets::ListViewType::multiple_selection)));

  for (std::size_t i = 0; i + 1 < data.size(); i += 2) {
    const std::uint8_t op = data[i];
    const std::uint8_t arg = data[i + 1];
    const std::int32_t full = list.full_list_count_items();
    const std::int32_t full_index = full > 0 ? arg % full : 0;
    const std::int32_t count = list.count_items();
    const std::int32_t index = count > 0 ? arg % count : 0;
    const std::int32_t other = count > 0 ? (arg / 16) % count : 0;

    // When
    apply(list, op, arg,
          {.full = full,
           .full_index = full_index,
           .index = index,
           .other = other});

    // Then
    const std::vector<const ngui::widgets::ListItem*> expected =
        visible_items(list);
    check_shown(list, expected);
  }
}
