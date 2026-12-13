/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <string>
#include <utility>

#include <libngui/message.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

namespace {

using ngui::widgets::Menu;
using ngui::widgets::MenuBar;
using ngui::widgets::MenuItem;

// An item labeled by \a byte: with a submenu of one item, or without.
std::unique_ptr<MenuItem> make_item(std::uint8_t byte) {
  const std::string label(static_cast<std::size_t>((byte % 12) + 1),
                          static_cast<char>('a' + (byte % 26)));
  if ((byte & 1) == 0) {
    return std::make_unique<MenuItem>(label,
                                      std::make_unique<ngui::Message>(1));
  }
  auto menu = std::make_unique<Menu>(label);
  (void)menu->add_item(
      std::make_unique<MenuItem>("x", std::make_unique<ngui::Message>(2)));
  return std::make_unique<MenuItem>(std::move(menu));
}

// Every submenu with its item or, while the item is in the overflow menu,
// with the item standing in for it there.
void check_owners(const MenuBar& bar) {
  const std::int32_t count = bar.count_items();
  const MenuItem* overflow = bar.overflow_item();
  const Menu* hidden_menu = overflow != nullptr ? overflow->submenu() : nullptr;
  const std::int32_t hidden =
      hidden_menu != nullptr ? hidden_menu->count_items() : 0;
  if (hidden > count) {
    std::abort();
  }
  for (std::int32_t i = 0; i < count; i++) {
    MenuItem* item = bar.item_at(i);
    Menu* submenu = item->submenu();
    if (i < count - hidden) {
      if (submenu != nullptr && submenu->superitem() != item) {
        std::abort();
      }
      continue;
    }
    const MenuItem* proxy = hidden_menu->item_at(i - (count - hidden));
    if (proxy->label() != item->label() && proxy->submenu() == nullptr) {
      std::abort();
    }
    if (submenu != nullptr &&
        (submenu->superitem() != proxy || proxy->submenu() != submenu)) {
      std::abort();
    }
  }
}

// Removes the item at index and checks that its submenu came with it.
void remove_item(MenuBar& bar, std::int32_t index) {
  std::unique_ptr<MenuItem> removed = bar.remove_item(index);
  // Then
  if (removed != nullptr && removed->submenu() != nullptr &&
      (removed->submenu()->superitem() != removed.get() ||
       removed->submenu()->supermenu() != nullptr)) {
    std::abort();
  }
}

// Adds an item to the submenu or removes one or all from index 2 on, as
// the argument says.
void change_submenu(Menu& submenu, std::uint8_t arg) {
  if ((arg & 1) != 0) {
    (void)submenu.add_item(
        std::make_unique<MenuItem>("y", std::make_unique<ngui::Message>(3)));
  } else if ((arg & 0x80) == 0) {
    (void)submenu.remove_items(0, 1);
  } else {
    // Then: the largest count removes all from index 2
    (void)submenu.remove_items(2, std::numeric_limits<std::int32_t>::max());
    if (submenu.count_items() > 2) {
      std::abort();
    }
  }
}

}  // namespace

LIBNGUI_FUZZ_TARGET(MenuBar) {
  // What is tested: A menu bar in a window, changed by arbitrary bytes
  // taken in pairs: an operation and its argument, which adds items (with
  // a submenu or without), removes, moves, swaps, sorts, relabels,
  // enables and disables them, changes a submenu (also removing its
  // items from index 2 on with the largest count), and makes the bar 1
  // to 256 pixels wide; after each the items are laid out.
  // Success criteria: No crash or sanitizer report; every submenu belongs
  // to its item, or, while the item is in the overflow menu ("»"), to the
  // item standing in for it there; a removed item comes with its submenu;
  // the largest count removes all items from its index on.
  // Why it matters: The overflow menu lends the submenus of the items
  // that do not fit; one lent and not given back is destroyed twice or
  // lost.
  //
  // Given
  ngui::Window window({0, 0, 300, 100}, "fuzz");
  auto& bar = dynamic_cast<MenuBar&>(
      *window.add_child(std::make_unique<MenuBar>("bar")));
  bar.resize_to(150, 20);
  for (std::size_t i = 0; i + 1 < data.size(); i += 2) {
    const std::uint8_t op = data[i];
    const std::uint8_t arg = data[i + 1];
    const std::int32_t count = bar.count_items();
    const std::int32_t index = count > 0 ? arg % count : 0;
    const std::int32_t other = count > 0 ? (arg / 16) % count : 0;

    // When
    switch (op % 10) {
      case 0:
      case 1:
        if (count < 24) {
          (void)bar.add_item(make_item(arg), arg % (count + 1));
        }
        break;
      case 2:
        remove_item(bar, index);
        break;
      case 3:
        (void)bar.move_item(index, other);
        break;
      case 4:
        (void)bar.swap_items(index, other);
        break;
      case 5:
        bar.resize_to(static_cast<float>(arg) + 1, 20);
        break;
      case 6:
        if (count > 0) {
          bar.item_at(index)->set_label(
              std::string(static_cast<std::size_t>((arg % 9) + 1), 'm'));
        }
        break;
      case 7:
        if (count > 0) {
          bar.item_at(index)->set_enabled((arg & 0x10) != 0);
        }
        break;
      case 8:
        bar.sort_items([](const MenuItem* a, const MenuItem* b) {
          return a->label().compare(b->label());
        });
        break;
      case 9:
        if (count > 0 && bar.item_at(index)->submenu() != nullptr) {
          change_submenu(*bar.item_at(index)->submenu(), arg);
        }
        break;
      default:
        break;
    }
    // as the window does before it draws
    bar.layout(false);

    // Then
    check_owners(bar);
  }
}
