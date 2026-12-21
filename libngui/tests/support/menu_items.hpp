/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the unit tests of the menus share: items, the item a window's
// menus selected, the message code that asks a window, and a look with
// margins and marks of its own.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/one_slot.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/menu_symbols.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace ngui::test::menu {

inline std::unique_ptr<widgets::MenuItem> item(std::string_view label,
                                               std::uint32_t what,
                                               std::uint32_t shortcut = 0,
                                               ModifierFlags modifiers = {}) {
  return std::make_unique<widgets::MenuItem>(
      label, std::make_unique<Message>(what), shortcut, modifiers);
}

// Whether \a item is selected: is_selected() is protected, as in Haiku.
struct SelectedItem : widgets::MenuItem {
  static bool of(const widgets::MenuItem* item) {
    return (item->*(&SelectedItem::is_selected))();
  }
};

inline constexpr std::uint32_t msg_ask = four_char_code("ASK ");

// The marks MarginLook drew: their margin and flags.
struct DrawnMark {
  gfx::Rect margin;
  look::ControlStateFlags flags;
};
inline std::vector<DrawnMark>& marks() {
  static std::vector<DrawnMark> value;
  return value;
}

// A look with wider menu item margins (30 left, 3 top, 20 right, 1 bottom)
// that records the marks it draws into marks.
class MarginLook : public test::StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "menu-margins",
            .display_name = "Menu margins",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  look::Insets menu_item_margins(
      const text::TextSystem& /*text*/) const override {
    return {.left = 30, .top = 3, .right = 20, .bottom = 1};
  }

  void draw_menu_item_mark(look::DrawContext& /*context*/,
                           const gfx::Rect& margin, const gfx::Color& /*color*/,
                           look::ControlStateFlags flags) const override {
    marks().push_back({margin, flags});
  }
};

// The look "menu-margins" registered once.
inline void register_margin_look() {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("menu-margins",
               [] { return std::make_shared<const MarginLook>(); })
          .has_value();
  (void)registered;
}

}  // namespace ngui::test::menu
