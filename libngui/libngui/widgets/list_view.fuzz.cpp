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
#include <libngui/window.hpp>

namespace {

// An item of a fixed height that draws nothing; its key orders it.
class FuzzItem : public ngui::widgets::ListItem {
 public:
  FuzzItem(float height, std::uint8_t key) : key_(key), fixed_height_(height) {}

  void draw_item(ngui::View* /*owner*/, ngui::look::DrawContext& /*context*/,
                 ngui::gfx::Rect /*frame*/,
                 const ngui::gfx::Color& /*text_color*/,
                 bool /*complete*/) override {}

  void update(ngui::View* /*owner*/, const ngui::text::TextSystem& /*text*/,
              const ngui::text::Font* /*font*/) override {
    set_height(fixed_height_);
  }

  [[nodiscard]] std::uint8_t key() const { return key_; }

 private:
  std::uint8_t key_;
  float fixed_height_;
};

std::unique_ptr<FuzzItem> make_item(std::uint8_t byte) {
  // heights 0 to 31 in quarter pixels, some disabled
  auto item =
      std::make_unique<FuzzItem>(static_cast<float>(byte % 128) / 4.0F, byte);
  if ((byte & 0x80) != 0) {
    item->set_enabled(false);
  }
  return item;
}

// Inserts one item, or a list of one or two items, at a position the
// argument picks among the count items of the list.
void insert_items(ngui::widgets::ListView& list, std::uint8_t op,
                  std::uint8_t arg, std::int32_t count) {
  if ((op & 0x10) != 0) {
    std::vector<std::unique_ptr<ngui::widgets::ListItem>> items;
    items.push_back(make_item(arg));
    if ((op & 0x20) != 0) {
      items.push_back(make_item(static_cast<std::uint8_t>(arg ^ 0x55)));
    }
    (void)list.add_list(std::move(items), arg % (count + 1));
  } else {
    (void)list.add_item(make_item(arg), arg % (count + 1));
  }
}

// Applies the operation op with its argument arg to the list of count
// items; index and other are indices picked from them.
void apply(ngui::widgets::ListView& list, std::uint8_t op, std::uint8_t arg,
           std::int32_t count, std::int32_t index, std::int32_t other) {
  switch (op % 16) {
    case 0:
      (void)list.add_item(make_item(arg));
      break;
    case 1:
      insert_items(list, op, arg, count);
      break;
    case 2:
      (void)list.remove_item(index);
      break;
    case 3:
      list.select(index, (op & 0x10) != 0);
      break;
    case 4:
      list.select(other < index ? other : index, other < index ? index : other,
                  (op & 0x10) != 0);
      break;
    case 5:
      list.deselect(index);
      break;
    case 6:
      if ((op & 0x10) != 0) {
        list.deselect_all();
      } else {
        list.deselect_except(other < index ? other : index,
                             other < index ? index : other);
      }
      break;
    case 7:
      (void)list.move_item(index, other);
      break;
    case 8:
      (void)list.swap_items(index, other);
      break;
    case 9: {
      std::unique_ptr<FuzzItem> item = make_item(arg);
      if ((op & 0x10) != 0 && item->is_enabled()) {
        item->select();
      }
      (void)list.replace_item(index, std::move(item));
      break;
    }
    case 10:
      (void)list.remove_items(index, other);
      break;
    case 11:
      list.set_list_type((op & 0x10) != 0
                             ? ngui::widgets::ListViewType::single_selection
                             : ngui::widgets::ListViewType::multiple_selection);
      break;
    case 12: {
      const auto keys = std::to_array<char>(
          {ngui::keys::up_arrow, ngui::keys::down_arrow, ngui::keys::home,
           ngui::keys::end, ngui::keys::page_up, ngui::keys::page_down});
      list.key_down(std::string(1, keys.at(arg % keys.size())));
      break;
    }
    case 13:
      list.sort_items([](const ngui::widgets::ListItem* a,
                         const ngui::widgets::ListItem* b) {
        return static_cast<int>(dynamic_cast<const FuzzItem*>(a)->key()) -
               static_cast<int>(dynamic_cast<const FuzzItem*>(b)->key());
      });
      break;
    case 14:
      if (arg == 0) {
        list.make_empty();
      } else {
        list.scroll_to(index);
      }
      break;
    case 15:
      list.scroll_to_selection();
      break;
    default:
      break;
  }
}

// Checks that current_selection() lists exactly the selected items in
// order.
void check_selection(const ngui::widgets::ListView& list) {
  std::vector<std::int32_t> selected;
  for (std::int32_t j = 0; j < list.count_items(); j++) {
    if (list.item_at(j)->is_selected()) {
      selected.push_back(j);
    }
  }
  std::vector<std::int32_t> reported;
  for (std::int32_t j = 0;
       list.current_selection(j) >= 0 && j <= list.count_items(); j++) {
    reported.push_back(list.current_selection(j));
  }
  LIBNGUI_FUZZ_CHECK(reported == selected);
}

// Checks that the items lie one below the other from 0 and that
// index_of() finds each with a height at its middle.
void check_frames(ngui::widgets::ListView& list) {
  float top = 0;
  for (std::int32_t j = 0; j < list.count_items(); j++) {
    const ngui::gfx::Rect frame = list.item_frame(j);
    const float height = std::ceil(list.item_at(j)->height());
    LIBNGUI_FUZZ_CHECK(frame.y0 == top);
    LIBNGUI_FUZZ_CHECK(frame.y1 == top + height);
    if (height > 0) {
      LIBNGUI_FUZZ_CHECK(
          list.index_of(ngui::gfx::Point{5, top + (height / 2)}) == j);
    }
    top += height;
  }
}

}  // namespace

LIBNGUI_FUZZ_TARGET(ListView) {
  // What is tested: A list view of 100 × 60 in a window, changed by
  // arbitrary bytes taken in pairs: an operation and its argument, which
  // adds items one by one and in lists, removes, moves, swaps, replaces,
  // sorts and empties items, selects, extends and deselects them,
  // switches the list type and presses the selection keys; items of 0 to
  // 31.75 pixels, some disabled.
  // Success criteria: No crash or sanitizer report; after every
  // operation current_selection() lists exactly the selected items in
  // order; the items lie one below the other from 0, each as high as its
  // rounded-up height, and index_of() finds each with a height at its
  // middle.
  // Why it matters: The list keeps its first and last selected index
  // through every change; when they drift, selections are reported wrong
  // or items are read out of range.
  //
  // Given
  ngui::Window window({0, 0, 200, 100}, "fuzz");
  auto& list = dynamic_cast<ngui::widgets::ListView&>(
      *window.add_child(std::make_unique<ngui::widgets::ListView>(
          ngui::gfx::Rect{0, 0, 100, 60}, "list",
          ngui::widgets::ListViewType::multiple_selection)));

  for (std::size_t i = 0; i + 1 < data.size(); i += 2) {
    const std::uint8_t op = data[i];
    const std::uint8_t arg = data[i + 1];
    const std::int32_t count = list.count_items();
    const std::int32_t index = count > 0 ? arg % count : 0;
    const std::int32_t other = count > 0 ? (arg / 16) % count : 0;

    // When
    apply(list, op, arg, count, index, other);

    // Then
    check_selection(list);
    check_frames(list);
  }
}
