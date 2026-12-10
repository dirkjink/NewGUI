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

#include <libngui/message.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

namespace {

using ngui::BMenu;
using ngui::BMenuBar;
using ngui::BMenuItem;

// An item labeled by \a byte: with a submenu of one item, or without.
std::unique_ptr<BMenuItem> MakeItem(std::uint8_t byte) {
  const std::string label(static_cast<std::size_t>(byte % 12 + 1),
                          static_cast<char>('a' + byte % 26));
  if ((byte & 1) == 0) {
    return std::make_unique<BMenuItem>(label,
                                       std::make_unique<ngui::BMessage>(1));
  }
  auto menu = std::make_unique<BMenu>(label);
  (void)menu->AddItem(
      std::make_unique<BMenuItem>("x", std::make_unique<ngui::BMessage>(2)));
  return std::make_unique<BMenuItem>(std::move(menu));
}

// Every submenu with its item or, while the item is in the overflow menu,
// with the item standing in for it there.
void CheckOwners(const BMenuBar& bar) {
  const ngui::int32 count = bar.CountItems();
  const BMenuItem* overflow = bar.OverflowItem();
  const BMenu* hiddenMenu = overflow != nullptr ? overflow->Submenu() : nullptr;
  const ngui::int32 hidden =
      hiddenMenu != nullptr ? hiddenMenu->CountItems() : 0;
  if (hidden > count) {
    std::abort();
  }
  for (ngui::int32 i = 0; i < count; i++) {
    BMenuItem* item = bar.ItemAt(i);
    BMenu* submenu = item->Submenu();
    if (i < count - hidden) {
      if (submenu != nullptr && submenu->Superitem() != item) {
        std::abort();
      }
      continue;
    }
    const BMenuItem* proxy = hiddenMenu->ItemAt(i - (count - hidden));
    if (proxy->Label() != item->Label() && proxy->Submenu() == nullptr) {
      std::abort();
    }
    if (submenu != nullptr &&
        (submenu->Superitem() != proxy || proxy->Submenu() != submenu)) {
      std::abort();
    }
  }
}

}  // namespace

NGUI_FUZZ_TARGET(MenuBar) {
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
  ngui::BWindow window({0, 0, 300, 100}, "fuzz");
  auto& bar = static_cast<BMenuBar&>(
      *window.AddChild(std::make_unique<BMenuBar>("bar")));
  bar.ResizeTo(150, 20);
  for (std::size_t i = 0; i + 1 < data.size(); i += 2) {
    const std::uint8_t op = data[i];
    const std::uint8_t arg = data[i + 1];
    const ngui::int32 count = bar.CountItems();
    const ngui::int32 index = count > 0 ? arg % count : 0;
    const ngui::int32 other = count > 0 ? (arg / 16) % count : 0;

    // When
    switch (op % 10) {
      case 0:
      case 1:
        if (count < 24) {
          (void)bar.AddItem(MakeItem(arg), arg % (count + 1));
        }
        break;
      case 2: {
        std::unique_ptr<BMenuItem> removed = bar.RemoveItem(index);
        // Then
        if (removed != nullptr && removed->Submenu() != nullptr &&
            (removed->Submenu()->Superitem() != removed.get() ||
             removed->Submenu()->Supermenu() != nullptr)) {
          std::abort();
        }
        break;
      }
      case 3:
        (void)bar.MoveItem(index, other);
        break;
      case 4:
        (void)bar.SwapItems(index, other);
        break;
      case 5:
        bar.ResizeTo(static_cast<float>(arg) + 1, 20);
        break;
      case 6:
        if (count > 0) {
          bar.ItemAt(index)->SetLabel(
              std::string(static_cast<std::size_t>(arg % 9 + 1), 'm'));
        }
        break;
      case 7:
        if (count > 0) {
          bar.ItemAt(index)->SetEnabled((arg & 0x10) != 0);
        }
        break;
      case 8:
        bar.SortItems([](const BMenuItem* a, const BMenuItem* b) {
          return a->Label().compare(b->Label());
        });
        break;
      case 9:
        if (count > 0 && bar.ItemAt(index)->Submenu() != nullptr) {
          BMenu* submenu = bar.ItemAt(index)->Submenu();
          if ((arg & 1) != 0) {
            (void)submenu->AddItem(std::make_unique<BMenuItem>(
                "y", std::make_unique<ngui::BMessage>(3)));
          } else if ((arg & 0x80) == 0) {
            (void)submenu->RemoveItems(0, 1);
          } else {
            // Then: the largest count removes all from index 2
            (void)submenu->RemoveItems(2,
                                       std::numeric_limits<ngui::int32>::max());
            if (submenu->CountItems() > 2) {
              std::abort();
            }
          }
        }
        break;
      default:
        break;
    }
    // as the window does before it draws
    bar.Layout(false);

    // Then
    CheckOwners(bar);
  }
}
