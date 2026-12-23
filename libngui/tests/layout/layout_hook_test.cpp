/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Hooks that change or destroy the view whose layout works (ADR-150): a frame
// hook of a placed view that ends the owner, and layouts that go on after a
// hook took the cells or the card they work with.

#include "support/stack_layout.hpp"
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/view.hpp>

#include <gtest/gtest.h>

#include <functional>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;

// A view that calls a function once when its size changes.
class ResizeHook : public View {
 public:
  ResizeHook() : View("hook", ViewFlag::frame_events) {
    set_explicit_min_size({10, 10});
    set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  }

  void frame_resized(float /*width*/, float /*height*/) override {
    if (on_resize) {
      const std::function<void()> once = std::exchange(on_resize, nullptr);
      once();
    }
  }

  std::function<void()> on_resize;
};

TEST(LayoutHookTest, APlacedViewMayEndTheOwnerOfItsLayout) {
  // What is tested: A parent with a view "owner" of 200 x 50 whose layout is
  //   a row, a grid, a stack (a layout of the application), a row nested in a
  //   row, and a split view. The first of the two views in it removes and
  //   destroys "owner" when the layout gives it its size.
  // Success criteria: "owner" is gone from the parent each time; the address
  //   sanitizer sees no access to a destroyed view, layout or item.
  // Why it matters: A frame hook may destroy views (ADR-150), as a pane that
  //   closes its container when it gets too narrow. The layout went with its
  //   view and read and wrote its members afterwards (defect analysis
  //   2026-12-23T20-33-14, finding 1).
  //
  // Given
  using MakeLayout = std::function<std::unique_ptr<layout::Layout>()>;
  struct Case {
    std::string_view name;
    MakeLayout make;
    bool nested;
  };
  const MakeLayout row = [] {
    return std::make_unique<layout::GroupLayout>(
        layout::Orientation::horizontal, 0.0F);
  };
  const std::vector<Case> cases = {
      {.name = "row", .make = row, .nested = false},
      {.name = "grid",
       .make = [] { return std::make_unique<layout::GridLayout>(0.0F, 0.0F); },
       .nested = false},
      {.name = "stack",
       .make = [] { return std::make_unique<ngui::test::StackLayout>(); },
       .nested = false},
      {.name = "nested row", .make = row, .nested = true},
      {.name = "split view", .make = {}, .nested = false},
  };

  for (const Case& tested : cases) {
    View parent({0, 0, 300, 100}, "parent");
    View* owner = nullptr;
    layout::Layout* items = nullptr;
    if (tested.make) {
      owner = parent.add_child(
          std::make_unique<View>(gfx::Rect{0, 0, 200, 50}, "owner"));
      items = owner->set_layout(tested.make());
      if (tested.nested) {
        items = dynamic_cast<layout::Layout*>(
            items->add_item(std::make_unique<layout::GroupLayout>(
                layout::Orientation::horizontal, 0.0F)));
      }
    } else {
      owner = parent.add_child(std::make_unique<layout::SplitView>(
          layout::Orientation::horizontal, 0.0F));
      owner->resize_to(200, 50);
      items = owner->get_layout();
    }
    ASSERT_NE(items, nullptr) << tested.name;
    auto* hook = dynamic_cast<ResizeHook*>(
        items->add_view(std::make_unique<ResizeHook>())->view());
    items->add_view(std::make_unique<ResizeHook>());
    hook->on_resize = [owner] { owner->remove_self().reset(); };

    // When
    owner->layout(true);

    // Then
    EXPECT_EQ(parent.count_children(), 0) << tested.name;
  }
}

TEST(LayoutHookTest, APaneMayEndItsSplitViewDuringADrag) {
  // What is tested: Two split views of 300 x 50 with two panes, the splitter
  //   dragged by 40 pixels: the first pane destroys its split view when the
  //   drag resizes it; in the other, when the layout after the release does.
  // Success criteria: Both split views are gone; the address sanitizer sees
  //   no access to them.
  // Why it matters: mouse_moved() and mouse_up() went on with the split view
  //   after the layout (defect analysis 2026-12-23T20-33-14, finding 1).
  //
  // Given
  for (const bool when_released : {false, true}) {
    View parent({0, 0, 300, 100}, "parent");
    auto* split = dynamic_cast<layout::SplitView*>(
        parent.add_child(std::make_unique<layout::SplitView>(
            layout::Orientation::horizontal, 0.0F)));
    split->resize_to(300, 50);
    auto* hook = dynamic_cast<ResizeHook*>(
        split->add_view(std::make_unique<ResizeHook>(), 1.0F)->view());
    const View* second =
        split->add_view(std::make_unique<ResizeHook>(), 1.0F)->view();
    split->layout(true);
    const float splitter = second->frame().x0 - 3;
    const auto end_split = [split] { split->remove_self().reset(); };

    // When
    split->mouse_down({splitter, 25});
    if (!when_released) {
      hook->on_resize = end_split;
    }
    split->mouse_moved({splitter + 40, 25}, MouseTransit::inside, nullptr);
    if (when_released) {
      // a size the layout after the release corrects
      hook->resize_to(20, 20);
      hook->on_resize = end_split;
      split->mouse_up({splitter + 40, 25});
    }

    // Then
    EXPECT_EQ(parent.count_children(), 0) << when_released;
  }
}

// A view that calls a function once when its layout is invalidated.
class InvalidationHook : public View {
 public:
  using View::View;

  void layout_invalidated(bool /*descendants*/) override {
    if (on_invalidated) {
      const std::function<void()> once = std::exchange(on_invalidated, nullptr);
      once();
    }
  }

  std::function<void()> on_invalidated;
};

TEST(LayoutHookTest, ACardMayGoWhileItIsShown) {
  // What is tested: A view with a card layout and two pages, the first one
  //   shown; set_visible_item(1), where the view's layout_invalidated(),
  //   which hiding the first page calls, destroys the second page, shows no
  //   page, or destroys the view itself.
  // Success criteria: Without the second page none is shown and one is left;
  //   what the hook chose stays; the view is gone. The address sanitizer sees
  //   no access to a destroyed item or layout.
  // Why it matters: The layout showed the item it was asked for after the
  //   hook had destroyed it (defect analysis 2026-12-23T20-33-14, finding
  //   11).
  //
  // Given
  View parent({0, 0, 300, 100}, "parent");
  const auto make = [&parent] {
    auto* view = dynamic_cast<InvalidationHook*>(parent.add_child(
        std::make_unique<InvalidationHook>(gfx::Rect{0, 0, 200, 50}, "cards")));
    layout::Layout* cards =
        view->set_layout(std::make_unique<layout::CardLayout>());
    cards->add_view(std::make_unique<View>("one"));
    cards->add_view(std::make_unique<View>("two"));
    // valid, so that hiding a page invalidates it
    view->layout(true);
    return std::pair{view, dynamic_cast<layout::CardLayout*>(cards)};
  };
  const auto [removing, without_second] = make();
  removing->on_invalidated = [cards = without_second] {
    (void)cards->remove_item(1);
  };
  const auto [choosing, without_page] = make();
  choosing->on_invalidated = [cards = without_page] {
    cards->set_visible_item(-1);
  };
  const auto [ending, ended] = make();
  ending->on_invalidated = [view = ending] { view->remove_self().reset(); };

  // When
  without_second->set_visible_item(1);
  without_page->set_visible_item(1);
  ended->set_visible_item(1);

  // Then
  EXPECT_EQ(without_second->count_items(), 1);
  EXPECT_EQ(without_second->visible_item(), nullptr);
  EXPECT_EQ(without_page->visible_item(), nullptr);
  EXPECT_FALSE(without_page->item_at(1)->is_visible());
  EXPECT_EQ(parent.count_children(), 2);
}

TEST(LayoutHookTest, AGridCellAHookFilledIsNotFilledTwice) {
  // What is tested: A grid in a view whose layout_invalidated(), which adding
  //   a view to cell (1, 0) calls, adds another view over the cells (0, 0)
  //   and (1, 0).
  // Success criteria: The view of the hook has the cells and is the only
  //   item; the outer add_view() gives back nullptr, as for a cell that is
  //   taken.
  // Why it matters: The cells were checked before the hook only: both items
  //   were in the grid with one cell for two (defect analysis
  //   2026-12-23T20-33-14, finding 18).
  //
  // Given
  InvalidationHook owner(gfx::Rect{0, 0, 200, 50}, "owner");
  auto* grid = dynamic_cast<layout::GridLayout*>(
      owner.set_layout(std::make_unique<layout::GridLayout>(0.0F, 0.0F)));
  owner.layout(true);
  layout::LayoutItem* wide = nullptr;
  owner.on_invalidated = [grid, &wide] {
    wide = grid->add_view(std::make_unique<View>("wide"), 0, 0, 2);
  };

  // When
  const layout::LayoutItem* const late =
      grid->add_view(std::make_unique<View>("late"), 1, 0);

  // Then
  ASSERT_NE(wide, nullptr);
  EXPECT_EQ(late, nullptr);
  EXPECT_EQ(grid->count_items(), 1);
  EXPECT_EQ(grid->item_at(0, 0), wide);
  EXPECT_EQ(grid->item_at(1, 0), wide);
}

}  // namespace
