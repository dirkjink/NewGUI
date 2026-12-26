// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "api/view_probe.hpp"
#include "support/code_of.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/tool_tip.hpp>

#include <gtest/gtest.h>

#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

namespace {

using ngui::test::code_of;

using namespace ngui;
using ngui::test::FixedTextSystem;
using namespace ngui::test::view;

TEST(ViewTest, ChildrenAreOwnedByTheirParent) {
  // What is tested: add_child() at the end and before a sibling,
  // remove_child(), remove_self(), the sibling and index queries, find_view(),
  // and the destruction of a parent with children.
  // Success criteria: The order of the children follows the insertions;
  // removing gives the child back as std::unique_ptr without a parent;
  // find_view() searches depth first (of two views of one name, the one in
  // the first child's subtree is found, though it lies deeper); destroying
  // the parent destroys its
  // children; adding before a view that is no child fails.
  // Why it matters: The view tree is the backbone of a window; its
  // ownership is explicit (CONVENTION.md, section N2.3) where Haiku deletes
  // children in the parent's destructor.
  //
  // Given
  auto root = std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "root");
  View* a =
      root->add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "a"));
  View* c =
      root->add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "c"));
  View* b =
      root->add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "b"), c);
  auto* deep = dynamic_cast<Probe*>(
      b->add_child(std::make_unique<Probe>(gfx::Rect{1, 1, 2, 2}, "deep")));
  // one "twin" below a's child, one right below b: depth first finds the
  // deeper one, which comes first; breadth first would find b's
  View* const inner =
      a->add_child(std::make_unique<View>(gfx::Rect{0, 0, 5, 5}, "inner"));
  View* const deeper_twin =
      inner->add_child(std::make_unique<View>(gfx::Rect{0, 0, 1, 1}, "twin"));
  b->add_child(std::make_unique<View>(gfx::Rect{0, 0, 1, 1}, "twin"));
  bool deep_destroyed = false;
  deep->destroyed = &deep_destroyed;
  View outsider({0, 0, 1, 1}, "outsider");

  // When / Then
  EXPECT_EQ(root->count_children(), 3);
  EXPECT_EQ(root->child_at(0), a);
  EXPECT_EQ(root->child_at(1), b);
  EXPECT_EQ(root->child_at(2), c);
  EXPECT_EQ(root->child_at(3), nullptr);
  EXPECT_EQ(a->next_sibling(), b);
  EXPECT_EQ(c->previous_sibling(), b);
  EXPECT_EQ(a->previous_sibling(), nullptr);
  EXPECT_EQ(root->find_view("deep"), deep);
  EXPECT_EQ(root->find_view("twin"), deeper_twin);
  EXPECT_EQ(root->find_view("root"), root.get());
  EXPECT_EQ(root->find_view("none"), nullptr);
  EXPECT_EQ(deep->parent(), b);
  EXPECT_EQ(root->add_child(std::make_unique<View>("x"), &outsider), nullptr);
  EXPECT_EQ(root->add_child(std::unique_ptr<View>()), nullptr);

  const std::unique_ptr<View> removed = root->remove_child(a);
  EXPECT_EQ(removed.get(), a);
  EXPECT_EQ(a->parent(), nullptr);
  EXPECT_EQ(root->remove_child(a), nullptr);
  const std::unique_ptr<View> self = c->remove_self();
  EXPECT_EQ(self.get(), c);
  EXPECT_EQ(root->count_children(), 1);
  EXPECT_EQ(outsider.remove_self(), nullptr);

  root.reset();
  EXPECT_TRUE(deep_destroyed);
}

TEST(ViewTest, GeometryIsHalfOpen) {
  // What is tested: frame() and bounds() of a view of 100 × 50 at (10, 20),
  // moved, resized and scrolled; the conversions between its coordinates
  // and its parent's; the frame hooks with and without frame_events.
  // Success criteria: bounds() has the frame's size at the scroll
  // position; a point and a rectangle convert there and back; the hooks
  // report the new position and size only with frame_events.
  // Why it matters: Every event position and every drawing in a window
  // goes through these coordinates; rectangles are half-open
  // (specification 4.1), unlike Haiku's.
  //
  // Given
  Probe view({10, 20, 110, 70}, "view", follow_left_top,
             ViewFlag::will_draw | ViewFlag::frame_events);
  Probe quiet({0, 0, 10, 10}, "quiet");

  // When / Then
  EXPECT_EQ(view.bounds(), (gfx::Rect{0, 0, 100, 50}));
  view.move_by(5, 5);
  view.move_to({0, 0});
  view.resize_by(10, 0);
  view.resize_to(40, 30);
  EXPECT_EQ(view.events,
            (std::vector<std::string>{"moved 15,25", "moved 0,0",
                                      "resized 110x50", "resized 40x30"}));
  view.move_to({10, 20});
  view.scroll_to({5, 7});
  EXPECT_EQ(view.frame(), (gfx::Rect{10, 20, 50, 50}));
  EXPECT_EQ(view.bounds(), (gfx::Rect{5, 7, 45, 37}));
  EXPECT_EQ(view.convert_to_parent(gfx::Point{5, 7}), (gfx::Point{10, 20}));
  EXPECT_EQ(view.convert_from_parent(gfx::Point{10, 20}), (gfx::Point{5, 7}));
  EXPECT_EQ(view.convert_to_parent(gfx::Rect{5, 7, 15, 17}),
            (gfx::Rect{10, 20, 20, 30}));
  EXPECT_EQ(view.convert_from_parent(gfx::Rect{10, 20, 20, 30}),
            (gfx::Rect{5, 7, 15, 17}));

  quiet.move_by(1, 1);
  quiet.resize_by(1, 1);
  EXPECT_TRUE(quiet.events.empty());
}

TEST(ViewTest, WithoutAWindowConversionsStopAtTheRoot) {
  // What is tested: A root view at (10, 20) without a window and a child at
  // (5, 5) in it; the child's point (1, 1) and rectangle (1, 1, 3, 4)
  // converted to the window and the screen and back.
  // Success criteria: Both give (6, 6) and (6, 6, 8, 9), in the root
  // view's coordinates, and convert back; the rectangles as the points
  // (API consistency analysis 2026-12-16T15-02-14, finding 70: View had no
  // rectangle versions of convert_from_window() and of the screen conversions).
  // Why it matters: The documentation promised the root view's coordinates,
  // as Haiku's ConvertToScreen() gave; the frame of the root was added
  // anyway (API consistency analysis 2026-12-16T15-02-14, finding 20).
  //
  // Given
  View root({10, 20, 110, 120}, "root");
  const View* child =
      root.add_child(std::make_unique<View>(gfx::Rect{5, 5, 25, 25}, "child"));

  // When
  const gfx::Point in_window = child->convert_to_window(gfx::Point{1, 1});
  const gfx::Point on_screen = child->convert_to_screen(gfx::Point{1, 1});
  const gfx::Rect rect{1, 1, 3, 4};
  const gfx::Rect rect_in_window = child->convert_to_window(rect);
  const gfx::Rect rect_on_screen = child->convert_to_screen(rect);

  // Then
  EXPECT_EQ(in_window, (gfx::Point{6, 6}));
  EXPECT_EQ(on_screen, (gfx::Point{6, 6}));
  EXPECT_EQ(child->convert_from_window(in_window), (gfx::Point{1, 1}));
  EXPECT_EQ(child->convert_from_screen(on_screen), (gfx::Point{1, 1}));
  EXPECT_EQ(rect_in_window, (gfx::Rect{6, 6, 8, 9}));
  EXPECT_EQ(rect_on_screen, (gfx::Rect{6, 6, 8, 9}));
  EXPECT_EQ(child->convert_from_window(rect_in_window), rect);
  EXPECT_EQ(child->convert_from_screen(rect_on_screen), rect);
}

TEST(ViewTest, TheSizeStopsAtZero) {
  // What is tested: A view of 100 × 50 with frame_events and a child that
  // follows the right and bottom edges; the view shrunk by 150 × 20, then
  // resized to -5 × -5, then to 0 × 0 again.
  // Success criteria: The first shrink gives 0 × 30 and the child moves by
  // the width the view had, not by 150; the negative size gives 0 × 0;
  // 0 × 0 again changes nothing and calls no hook.
  // Why it matters: ADR-007 says views never see a negative size; it held
  // only for sizes from the window, while resize_by() and resize_to()
  // inverted the frame and reported a negative size to frame_resized()
  // (API consistency analysis 2026-12-16T15-02-14, finding 17).
  //
  // Given
  Probe view({0, 0, 100, 50}, "view", follow_left_top, ViewFlag::frame_events);
  const View* child = view.add_child(
      std::make_unique<View>(gfx::Rect{90, 40, 100, 50}, "child",
                             ResizingMode{.horizontal = HorizontalFollow::right,
                                          .vertical = VerticalFollow::bottom}));

  // When
  view.resize_by(-150, -20);
  const gfx::Rect shrunk = view.frame();
  const gfx::Rect child_frame = child->frame();
  view.resize_to(-5, -5);
  const gfx::Rect negative = view.frame();
  view.resize_to(0, 0);

  // Then
  EXPECT_EQ(shrunk, (gfx::Rect{0, 0, 0, 30}));
  EXPECT_EQ(child_frame, (gfx::Rect{-10, 20, 0, 30}));
  EXPECT_EQ(negative, (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(view.events,
            (std::vector<std::string>{"resized 0x30", "resized 0x0"}));
}

TEST(ViewTest, GeometryKeepsItsValueForOneThatIsNoNumber) {
  // What is tested: A view of 100 × 50 at (10, 20) with frame_events, moved
  // and resized with NaN and with infinity, each in one coordinate and in
  // both, and scrolled to NaN; then moved, resized and scrolled with
  // numbers.
  // Success criteria: A coordinate that is NaN or infinite keeps its old
  // value, the other one is applied; no hook reports a value that is no
  // number; the calls with numbers work as before.
  // Why it matters: ADR-138: NaN keeps the old value. The clamps let NaN
  // through, and since the frame changes by differences, a frame that held
  // NaN once never became a number again, so that the view stayed empty
  // and deaf.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();
  Probe view({10, 20, 110, 70}, "view", follow_left_top,
             ViewFlag::frame_events);

  // When
  view.resize_to(nan, 60);
  view.resize_by(nan, nan);
  view.resize_to(infinity, -infinity);
  view.move_to({nan, 25});
  view.move_by(nan, -infinity);
  view.move_to({infinity, nan});
  view.scroll_to({nan, 3});
  view.scroll_by(infinity, nan);
  const gfx::Rect kept = view.frame();
  const gfx::Rect kept_bounds = view.bounds();
  view.move_to({1, 2});
  view.resize_to(30, 40);
  view.scroll_to({0, 0});

  // Then
  EXPECT_EQ(kept, (gfx::Rect{10, 25, 110, 85}));
  EXPECT_EQ(kept_bounds, (gfx::Rect{0, 3, 100, 63}));
  EXPECT_EQ(view.frame(), (gfx::Rect{1, 2, 31, 42}));
  EXPECT_EQ(view.bounds(), (gfx::Rect{0, 0, 30, 40}));
  EXPECT_EQ(view.events,
            (std::vector<std::string>{"resized 100x60", "moved 10,25",
                                      "moved 1,2", "resized 30x40"}));
}

TEST(ViewTest, AConstViewGivesConstViews) {
  // What is tested: parent(), child_at(), next_sibling(), previous_sibling()
  // and find_view() of a view and of the same view through a const reference.
  // Success criteria: Through the const reference each gives a const View*,
  // otherwise a View*; both find the same views, the view itself included.
  // Why it matters: A function that takes a const View& promises to change
  // nothing in it. The lookups used to hand out changeable views, and
  // find_view() even the const view itself (ADR-162).
  //
  // Given
  View root({0, 0, 100, 100}, "root");
  View* first =
      root.add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "first"));
  View* second =
      root.add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "second"));
  const View& read_root = root;
  const View& read_first = *first;
  const View& read_second = *second;

  // Then
  static_assert(std::is_same_v<decltype(root.parent()), View*>);
  static_assert(std::is_same_v<decltype(root.child_at(0)), View*>);
  static_assert(std::is_same_v<decltype(root.next_sibling()), View*>);
  static_assert(std::is_same_v<decltype(root.previous_sibling()), View*>);
  static_assert(std::is_same_v<decltype(root.find_view("")), View*>);
  static_assert(std::is_same_v<decltype(read_root.parent()), const View*>);
  static_assert(std::is_same_v<decltype(read_root.child_at(0)), const View*>);
  static_assert(
      std::is_same_v<decltype(read_root.next_sibling()), const View*>);
  static_assert(
      std::is_same_v<decltype(read_root.previous_sibling()), const View*>);
  static_assert(std::is_same_v<decltype(read_root.find_view("")), const View*>);
  EXPECT_EQ(read_first.parent(), &root);
  EXPECT_EQ(read_root.parent(), nullptr);
  EXPECT_EQ(read_root.child_at(1), second);
  EXPECT_EQ(read_root.child_at(-1), nullptr);
  EXPECT_EQ(read_root.child_at(2), nullptr);
  EXPECT_EQ(read_first.next_sibling(), second);
  EXPECT_EQ(read_second.next_sibling(), nullptr);
  EXPECT_EQ(read_second.previous_sibling(), first);
  EXPECT_EQ(read_first.previous_sibling(), nullptr);
  EXPECT_EQ(read_root.next_sibling(), nullptr);
  EXPECT_EQ(read_root.find_view("root"), &root);
  EXPECT_EQ(read_root.find_view("second"), second);
  EXPECT_EQ(read_root.find_view("none"), nullptr);
}

TEST(ViewTest, ChildrenFollowTheirResizingModes) {
  // What is tested: A parent of 100 × 100 with children in each resizing
  // mode, the parent grown by 10 × 21.
  // Success criteria: Left/Top keeps the frame; Right/Bottom moves by the
  // change; left_right/top_bottom grows by it; Center moves by half of it,
  // truncated to whole pixels as Haiku does (21 → 10).
  // Why it matters: Views without a layout keep their place this way when
  // a window is resized (Haiku's B_FOLLOW_* modes).
  //
  // Given
  View parent({0, 0, 100, 100}, "parent");
  const gfx::Rect frame{10, 10, 30, 30};
  const View* left_top =
      parent.add_child(std::make_unique<View>(frame, "lt", follow_left_top));
  const View* right_bottom = parent.add_child(
      std::make_unique<View>(frame, "rb",
                             ResizingMode{.horizontal = HorizontalFollow::right,
                                          .vertical = VerticalFollow::bottom}));
  const View* all =
      parent.add_child(std::make_unique<View>(frame, "all", follow_all));
  const View* center = parent.add_child(std::make_unique<View>(
      frame, "center",
      ResizingMode{.horizontal = HorizontalFollow::center,
                   .vertical = VerticalFollow::center}));

  // When
  parent.resize_by(10, 21);

  // Then
  EXPECT_EQ(left_top->frame(), (gfx::Rect{10, 10, 30, 30}));
  EXPECT_EQ(right_bottom->frame(), (gfx::Rect{20, 31, 40, 51}));
  EXPECT_EQ(all->frame(), (gfx::Rect{10, 10, 40, 51}));
  EXPECT_EQ(center->frame(), (gfx::Rect{15, 20, 35, 40}));
  EXPECT_EQ(parent.frame(), (gfx::Rect{0, 0, 110, 121}));
}

TEST(ViewTest, HidingNestsAndHidesTheSubtree) {
  // What is tested: hide() twice and show() once on a parent, and the
  // recording of a parent with a hidden child.
  // Success criteria: The parent stays hidden until shown as often as
  // hidden; its child counts as hidden through it; a hidden child is left
  // out of the parent's recording.
  // Why it matters: Haiku's nested Hide()/Show() is relied on by views
  // that hide parts of themselves temporarily.
  //
  // Given
  const Environment environment;
  View parent({0, 0, 20, 20}, "parent");
  View* child =
      parent.add_child(std::make_unique<Probe>(gfx::Rect{0, 0, 5, 5}, "child"));

  // When / Then
  parent.hide();
  parent.hide();
  parent.show();
  EXPECT_TRUE(parent.is_hidden());
  EXPECT_TRUE(child->is_hidden());
  parent.show();
  EXPECT_FALSE(child->is_hidden());
  child->hide();
  EXPECT_EQ(parent.record_tree(environment.environment)->op_count(), 1U);
  child->show();
  EXPECT_EQ(parent.record_tree(environment.environment)->op_count(), 2U);
}

TEST(ViewTest, RecordingFollowsSection11_4) {
  // What is tested: record_tree() of a parent with a view color and a
  // transparent, scrolled child that draws, twice, then after the child
  // was invalidated; and a view that draws after its children.
  // Success criteria: The tree's list holds the parent's own list, then
  // the child's, clipped to its frame and placed at frame minus scroll;
  // the child draws only on the first recording and after invalidate();
  // a transparent view has no background; draw_after_children() comes last.
  // Why it matters: Specification 11.4: each view keeps its list, an
  // invalidation drops only its own, and the window's list is put
  // together from references for every frame.
  //
  // Given
  const Environment environment;
  Probe parent({0, 0, 20, 20}, "parent", follow_left_top,
               ViewFlag::will_draw | ViewFlag::draw_on_children);
  parent.set_view_color(gfx::Color{0.5F, 0.5F, 0.5F, 1});
  auto* child = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{5, 5, 15, 15}, "child")));
  child->set_view_color(std::nullopt);
  child->scroll_by(1, 0);

  // When
  const gfx::DisplayListRef first = parent.record_tree(environment.environment);
  (void)parent.record_tree(environment.environment);
  const int draws_before = child->draws;
  child->invalidate();
  EXPECT_FALSE(child->is_valid());
  (void)parent.record_tree(environment.environment);

  // Then
  EXPECT_EQ(draws_before, 1);
  EXPECT_EQ(child->draws, 2);
  EXPECT_EQ(parent.draws, 1);
  EXPECT_EQ(gfx::dump_text(*first),
            "DisplayList bounds=[0 0 20 20] ops=3\n"
            "clip [0 0 20 20]\n"
            "DrawList offset=(0 0)\n"
            "  DisplayList bounds=[0 0 20 20] ops=2\n"
            "  clip [0 0 20 20]\n"
            "  FillRect rect=[0 0 20 20] color=(0.5 0.5 0.5 1) width=1 "
            "cap=Butt join=Miter aa=1\n"
            "  FillRect rect=[1 1 3 3] color=(1 0 0 1) width=1 cap=Butt "
            "join=Miter aa=1\n"
            "clip [5 5 15 15]\n"
            "DrawList offset=(4 5)\n"
            "  DisplayList bounds=[1 0 11 10] ops=1\n"
            "  clip [1 0 11 10]\n"
            "  FillRect rect=[1 1 3 3] color=(1 0 0 1) width=1 cap=Butt "
            "join=Miter aa=1\n"
            "clip [0 0 20 20]\n"
            "DrawList offset=(0 0)\n"
            "  DisplayList bounds=[0 0 20 20] ops=1\n"
            "  clip [0 0 20 20]\n"
            "  StrokeRect rect=[0 0 20 20] color=(0 0 1 1) width=1 cap=Butt "
            "join=Miter aa=1\n");
}

// A wheel message with the deltas \a dx, \a dy and \a modifiers.
Message wheel_message(float dx, float dy, ModifierFlags modifiers = {}) {
  Message message(msg_mouse_wheel_changed);
  (void)message.add_float("be:wheel_delta_x", dx);
  (void)message.add_float("be:wheel_delta_y", dy);
  (void)add_modifiers(message, modifiers);
  return message;
}

TEST(ViewTest, TheWheelScrollsWithTheScrollBars) {
  // What is tested: msg_mouse_wheel_changed given to views without a
  // window: one without scroll bars, one with a vertical bar only (a
  // horizontal delta, then a vertical one), one with both bars (both
  // deltas, then a vertical delta with Control); scroll_to() onto the
  // current position and beyond both ends of the horizontal range.
  // Success criteria: Without bars nothing scrolls; a delta without its
  // bar is ignored; a delta of 1 moves a bar by three small steps (3);
  // with Control the vertical wheel scrolls horizontally; scroll_to()
  // stays within the bars' ranges.
  // Why it matters: Every scrollable view of Haiku scrolls with the
  // wheel this way (BView::MessageReceived()); Control is how a mouse
  // with one wheel scrolls sideways.
  //
  // Given
  View plain({0, 0, 50, 50}, "plain", follow_left_top, ViewFlag::will_draw);
  View column({0, 0, 50, 50}, "column", follow_left_top, ViewFlag::will_draw);
  const widgets::ScrollBar column_bar({0, 0, 15, 50}, "column bar", &column, 0,
                                      100, layout::Orientation::vertical);
  View both({0, 0, 50, 50}, "both", follow_left_top, ViewFlag::will_draw);
  const widgets::ScrollBar across({0, 0, 50, 15}, "across", &both, 0, 100,
                                  layout::Orientation::horizontal);
  const widgets::ScrollBar down({0, 0, 15, 50}, "down", &both, 0, 100,
                                layout::Orientation::vertical);

  // When
  Message plain_wheel = wheel_message(0, 1);
  plain.message_received(&plain_wheel);
  Message sideways = wheel_message(1, 0);
  column.message_received(&sideways);
  const float column_after_sideways = column_bar.value();
  Message downwards = wheel_message(0, 1);
  column.message_received(&downwards);
  Message diagonal = wheel_message(1, 1);
  both.message_received(&diagonal);
  const gfx::Point after_diagonal{both.bounds().x0, both.bounds().y0};
  Message with_control = wheel_message(0, 1, Modifier::control);
  both.message_received(&with_control);
  const gfx::Point after_control{both.bounds().x0, both.bounds().y0};
  both.scroll_to({6, 3});
  both.scroll_to({-20, 3});
  const float at_start = both.bounds().x0;
  both.scroll_to({500, 3});
  const float at_end = both.bounds().x0;

  // Then
  EXPECT_EQ(plain.bounds().y0, 0);
  EXPECT_EQ(column_after_sideways, 0);
  EXPECT_EQ(column_bar.value(), 3);
  EXPECT_EQ(column.bounds().y0, 3);
  EXPECT_EQ(after_diagonal, (gfx::Point{3, 3}));
  EXPECT_EQ(after_control, (gfx::Point{6, 3}));
  EXPECT_EQ(at_start, 0);
  EXPECT_EQ(at_end, 100);
}

TEST(ViewTest, AccessibleTextCursorAndLayoutItemsHaveDefaults) {
  // What is tested: set_accessible_name(), set_accessible_description(),
  // set_live_region() and their getters; get_accessible_info() with
  // nullptr, with a tooltip and no description, and with both;
  // perform_accessible_action(focus) of a view that is not navigable and
  // perform_accessible_item_action(); set_view_cursor(),
  // clear_view_cursor() and view_cursor();
  // add_child() of a layout item and get_height_for_width() without a
  // layout; the empty hooks pulse() and draw_after_children().
  // Success criteria: The accessible texts read back as set; the tooltip's
  // text is the description only while there is none of its own; actions
  // the view cannot take are not_supported; the cursor is there until
  // cleared; without a layout no item is taken
  // and the height for a width is left as it was.
  // Why it matters: Screen readers read these texts (specification 22);
  // ported code calls the hooks and getters of BView without checks.
  //
  // Given
  View view({0, 0, 40, 20}, "view", follow_left_top, ViewFlag::will_draw);
  view.set_tool_tip("Tip");
  accessibility::AccessibleInfo with_tip;
  accessibility::AccessibleInfo with_description;
  float min = -1;
  float max = -1;
  float preferred = -1;
  const FixedTextSystem text;
  gfx::Canvas canvas({0, 0, 40, 20});
  const gfx::extension::Caps caps;
  look::DrawContext context = {.canvas = canvas,
                               .caps = caps,
                               .palette = look::Palette::light(),
                               .text = text,
                               .scale = 1};

  // When
  view.get_accessible_info(nullptr);
  view.get_accessible_info(&with_tip);
  view.set_accessible_name("Name");
  view.set_accessible_description("Description");
  view.set_live_region(accessibility::AccessibleLive::polite);
  view.get_accessible_info(&with_description);
  const auto focus = view.perform_accessible_action(
      accessibility::AccessibleAction::focus, Message());
  const auto item = view.perform_accessible_item_action(
      0, accessibility::AccessibleAction::click, Message());
  view.set_view_cursor(Cursor(StandardCursor::i_beam));
  const bool had_cursor = view.view_cursor() != nullptr;
  view.clear_view_cursor();
  layout::LayoutItem* taken =
      view.add_child(layout::SpaceLayoutItem::create_glue());
  view.get_height_for_width(10, &min, &max, &preferred);
  view.pulse();
  view.draw_after_children(context);

  // Then
  EXPECT_EQ(with_tip.description, "Tip");
  EXPECT_EQ(view.accessible_name(), "Name");
  EXPECT_EQ(view.accessible_description(), "Description");
  EXPECT_EQ(view.live_region(), accessibility::AccessibleLive::polite);
  EXPECT_EQ(with_description.name, "Name");
  EXPECT_EQ(with_description.description, "Description");
  EXPECT_EQ(with_description.live, accessibility::AccessibleLive::polite);
  EXPECT_EQ(code_of(focus), ErrorCode::not_supported);
  EXPECT_EQ(code_of(item), ErrorCode::not_supported);
  EXPECT_TRUE(had_cursor);
  EXPECT_EQ(view.view_cursor(), nullptr);
  EXPECT_EQ(taken, nullptr);
  EXPECT_EQ(min, -1);
  EXPECT_EQ(preferred, -1);
}

TEST(ViewTest, TheToolTipHookIgnoresAMissingOutput) {
  // What is tested: View::get_tool_tip_at() of a view with a tooltip, called
  // with nullptr for the output and with a pointer.
  // Success criteria: With nullptr the call is a programming error: a debug
  // build asserts, a release build returns false and touches nothing; with a
  // pointer it gives the view's tooltip and returns true.
  // Why it matters: The documentation rules nullptr out; ADR-138 has such a
  // call asserted and ignored instead of a write through a null pointer.
  //
  // Given
  View view({0, 0, 40, 20}, "view", follow_left_top, ViewFlag::will_draw);
  view.set_tool_tip("Tip");
  std::shared_ptr<widgets::ToolTip> tip;

  // When / Then
#ifdef NDEBUG
  EXPECT_FALSE(view.get_tool_tip_at({1, 1}, nullptr));
#else
  EXPECT_DEATH((void)view.get_tool_tip_at({1, 1}, nullptr), "tip is nullptr");
#endif
  EXPECT_TRUE(view.get_tool_tip_at({1, 1}, &tip));
  EXPECT_EQ(tip, view.tool_tip());
}

}  // namespace
