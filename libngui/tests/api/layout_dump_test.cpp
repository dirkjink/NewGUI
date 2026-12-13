/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/layout/layout_utils.hpp>

#include <cctype>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/view.hpp>

namespace {

using namespace ngui;

TEST(LayoutDumpTest, AlignmentsHaveHaikusAccessors) {
  // What is tested: The accessors of Alignment on an unset alignment, on
  // (Right, Middle), after set_horizontal(Center) and set_vertical(Unset),
  // and the relative values of every part.
  // Success criteria: Unset parts are reported as not set; the getters
  // give the parts; the relative values are 0, 1 and 0.5 for the sides
  // and the middle, -1 for unset and -2 for the full extent (Haiku's
  // values), the same as layout::LayoutUtils gives.
  // Why it matters: Ported layout code uses Haiku's BAlignment methods.
  //
  // Given
  const layout::Alignment unset;
  const layout::Alignment set{.horizontal = layout::HorizontalAlignment::right,
                              .vertical = layout::VerticalAlignment::middle};
  layout::Alignment changed = set;

  // When
  changed.set_horizontal(layout::HorizontalAlignment::center);
  changed.set_vertical(layout::VerticalAlignment::unset);

  // Then
  EXPECT_FALSE(unset.is_horizontal_set());
  EXPECT_FALSE(unset.is_vertical_set());
  EXPECT_TRUE(set.is_horizontal_set());
  EXPECT_TRUE(set.is_vertical_set());
  EXPECT_EQ(set.horizontal, layout::HorizontalAlignment::right);
  EXPECT_EQ(set.vertical, layout::VerticalAlignment::middle);
  EXPECT_EQ(changed.horizontal, layout::HorizontalAlignment::center);
  EXPECT_FALSE(changed.is_vertical_set());
  for (const auto& [horizontal, expected] :
       {std::pair{layout::HorizontalAlignment::left, 0.0F},
        std::pair{layout::HorizontalAlignment::right, 1.0F},
        std::pair{layout::HorizontalAlignment::center, 0.5F},
        std::pair{layout::HorizontalAlignment::unset, -1.0F},
        std::pair{layout::HorizontalAlignment::use_full_width, -2.0F}}) {
    const layout::Alignment alignment{
        .horizontal = horizontal, .vertical = layout::VerticalAlignment::unset};
    EXPECT_EQ(alignment.relative_horizontal(), expected);
    EXPECT_EQ(layout::LayoutUtils::relative_horizontal(alignment), expected);
  }
  for (const auto& [vertical, expected] :
       {std::pair{layout::VerticalAlignment::top, 0.0F},
        std::pair{layout::VerticalAlignment::bottom, 1.0F},
        std::pair{layout::VerticalAlignment::middle, 0.5F},
        std::pair{layout::VerticalAlignment::unset, -1.0F},
        std::pair{layout::VerticalAlignment::use_full_height, -2.0F}}) {
    const layout::Alignment alignment{
        .horizontal = layout::HorizontalAlignment::unset, .vertical = vertical};
    EXPECT_EQ(alignment.relative_vertical(), expected);
    EXPECT_EQ(layout::LayoutUtils::relative_vertical(alignment), expected);
  }
}

TEST(LayoutDumpTest, TheLayoutTreeIsDumpedAsInHaiku) {
  // What is tested: get_layout_tree_dump() of a group view "group" whose
  // layout holds a view "child" and a glue item; of that glue item alone;
  // of nullptr.
  // Success criteria: Haiku's format: the group as "view <pointer>
  // (ngui::GroupView group):" with frame, min, max and pref lines, its
  // layout as "  [layout <pointer> (ngui::GroupLayout)]", then "    ---"
  // before each item: the child view one level deeper (four spaces), the
  // glue as "item ...". The item alone starts at level 0; nullptr is
  // "<null view>".
  // Why it matters: Haiku's debugging aid for layouts that come out wrong;
  // ported code and tests print it.
  //
  // Given
  layout::GroupView group("group");
  group.group_layout()->add_view(
      std::make_unique<View>("child", ViewFlag::will_draw));
  layout::LayoutItem* glue =
      group.group_layout()->add_item(layout::SpaceLayoutItem::create_glue());

  // When
  const std::string tree = layout::LayoutUtils::get_layout_tree_dump(&group);
  const std::string item = layout::LayoutUtils::get_layout_tree_dump(glue);
  const std::string none =
      layout::LayoutUtils::get_layout_tree_dump(static_cast<View*>(nullptr));

  // Then
  // the pointers (std::format: "0x" and hex digits) as "P"
  const auto masked = [](const std::string& text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); i++) {
      if (text.compare(i, 2, "0x") == 0) {
        result += 'P';
        i += 2;
        while (i < text.size() &&
               std::isxdigit(static_cast<unsigned char>(text[i]))) {
          i++;
        }
        i--;
        continue;
      }
      result += text[i];
    }
    return result;
  };
  const std::string dump = masked(tree);
  const auto has = [&dump](const std::string& part) {
    return dump.find(part) != std::string::npos;
  };
  EXPECT_EQ(
      dump.rfind("view P (ngui::layout::GroupView group):\n  frame: (", 0), 0U)
      << dump;
  EXPECT_TRUE(has(")\n  min:   (")) << dump;
  EXPECT_TRUE(has("\n  [layout P (ngui::layout::GroupLayout)]\n")) << dump;
  EXPECT_TRUE(has("\n    ---\n    view P (ngui::View child):\n      frame: ("))
      << dump;
  EXPECT_TRUE(has(
      "\n    ---\n    item P (ngui::layout::SpaceLayoutItem):\n      frame: ("))
      << dump;
  EXPECT_EQ(masked(item).rfind(
                "item P (ngui::layout::SpaceLayoutItem):\n  frame: (", 0),
            0U)
      << item;
  EXPECT_EQ(none, "<null view>\n");
}

}  // namespace
