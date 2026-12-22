/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a hook invalidates while a layout runs: one more pass follows, and no
// further one (ADR-062).

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/view.hpp>

#include <gtest/gtest.h>

#include <functional>
#include <memory>
#include <utility>

namespace {

using namespace ngui;

// A view that calls on_resize when its size changes.
class ResizeHookView : public View {
 public:
  ResizeHookView() : View("hook", ViewFlag::frame_events) {}

  void frame_resized(float /*new_width*/, float /*new_height*/) override {
    if (on_resize) {
      on_resize();
    }
  }

  std::function<void()> on_resize;
};

// A row that counts how often it places its items.
class CountingRow : public layout::GroupLayout {
 public:
  CountingRow() : GroupLayout(layout::Orientation::horizontal, 0.0F) {}

  void do_layout() override {
    placed++;
    GroupLayout::do_layout();
  }

  int placed = 0;
};

// A view of 300 × 50 with a row of two boxes, at least 10 wide each; the
// second one has the hook. Laid out.
struct Row {
  Row() {
    row = dynamic_cast<CountingRow*>(
        owner.set_layout(std::make_unique<CountingRow>()));
    box = row->add_view(std::make_unique<View>("box"))->view();
    box->set_explicit_min_size({10, 10});
    hook = dynamic_cast<ResizeHookView*>(
        row->add_view(std::make_unique<ResizeHookView>())->view());
    hook->set_explicit_min_size({10, 10});
    owner.layout(false);
    row->placed = 0;
  }

  View owner{{0, 0, 300, 50}, "owner"};
  CountingRow* row = nullptr;
  View* box = nullptr;
  ResizeHookView* hook = nullptr;
};

TEST(LayoutPassesTest, ASizeThatAHookChangesCountsAtOnce) {
  // What is tested: A row of two boxes, laid out, then widened from 300 to
  // 320. The second box, when the layout resizes it, gives the first one,
  // which is placed already, a minimum width of 250.
  // Success criteria: After the one relayout() the first box has its 250
  // pixels, the second the other 70, the row was placed twice and the
  // layout is valid.
  // Why it matters: A layout in progress takes no invalidation. The pass
  // ended with the sizes from before the change, until something else
  // invalidated the layout (finding 119 of the defect analysis
  // 2026-12-19T20-52-47).
  //
  // Given
  Row test;
  test.hook->on_resize = [&test] {
    test.hook->on_resize = nullptr;
    test.box->set_explicit_min_size({250, 10});
  };

  // When
  test.owner.resize_to(320, 50);
  test.owner.relayout();

  // Then
  EXPECT_EQ(test.box->frame(), (gfx::Rect{0, 0, 250, 50}));
  EXPECT_EQ(test.hook->frame(), (gfx::Rect{250, 0, 320, 50}));
  EXPECT_EQ(test.row->placed, 2);
  EXPECT_TRUE(test.owner.is_layout_valid());
}

TEST(LayoutPassesTest, AHookThatAlwaysChangesASizeEnds) {
  // What is tested: The same row; its second box gives the first one 20
  // pixels more each time it is resized.
  // Success criteria: relayout() returns, the row was placed twice, and the
  // layout is valid: nothing is laid out again before the next change.
  // Why it matters: Such a hook would keep the window laying out for ever if
  // every change were followed by another pass.
  //
  // Given
  Row test;
  float width = 200;
  test.hook->on_resize = [&test, &width] {
    width += 20;
    test.box->set_explicit_min_size({width, 10});
  };

  // When
  test.owner.resize_to(320, 50);
  test.owner.relayout();

  // Then
  EXPECT_EQ(test.row->placed, 2);
  EXPECT_EQ(test.box->frame().width(), 220);
  EXPECT_EQ(width, 240);
  EXPECT_TRUE(test.owner.is_layout_valid());
}

TEST(LayoutPassesTest, AViewThatWaitsForItsTurnTakesAChange) {
  // What is tested: A row in a view, everything invalidated, so that the
  // first box waits for its turn; the second box, when the layout resizes
  // it, gives the first one a minimum width of 250.
  // Success criteria: The first box has its 250 pixels after one layout().
  // Why it matters: A view that is invalid already takes no invalidation
  // either, although its sizes were read before the change.
  //
  // Given
  Row test;
  test.hook->on_resize = [&test] {
    test.hook->on_resize = nullptr;
    test.box->set_explicit_min_size({250, 10});
  };
  test.owner.resize_to(320, 50);
  test.owner.invalidate_layout(true);

  // When
  test.owner.layout(false);

  // Then
  EXPECT_EQ(test.box->frame().width(), 250);
  EXPECT_EQ(test.row->placed, 2);
}

TEST(LayoutPassesTest, WhatAHookDestroysIsNotLaidOutAgain) {
  // What is tested: The same row; the second box changes the first one's
  // minimum width and then takes it out of the view and destroys it.
  // Success criteria: The layout ends (checked by the sanitizers) with the
  // second box over the whole width.
  // Why it matters: The pass remembers what it has to invalidate again; a
  // view that is gone by then must not be touched.
  //
  // Given
  Row test;
  test.hook->on_resize = [&test] {
    if (View* const box = std::exchange(test.box, nullptr)) {
      box->set_explicit_min_size({250, 10});
      box->invalidate_layout();
      (void)test.owner.remove_child(box);
    }
  };
  test.owner.resize_to(320, 50);
  test.owner.invalidate_layout(true);

  // When
  test.owner.layout(false);

  // Then
  EXPECT_EQ(test.hook->frame(), (gfx::Rect{0, 0, 320, 50}));
  EXPECT_TRUE(test.owner.is_layout_valid());
}

}  // namespace
