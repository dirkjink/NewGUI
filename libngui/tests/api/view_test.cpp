/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/stack_layout.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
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
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// A view that counts its draw() calls and fills a red square, and records
// its frame events.
class Probe : public View {
 public:
  Probe(gfx::Rect frame, std::string_view name,
        ResizingMode mode = follow_left_top,
        ViewFlags flags = ViewFlag::will_draw)
      : View(frame, name, mode, flags) {}

  ~Probe() override {
    if (destroyed != nullptr) {
      *destroyed = true;
    }
  }
  Probe(const Probe&) = delete;
  Probe& operator=(const Probe&) = delete;
  Probe(Probe&&) = delete;
  Probe& operator=(Probe&&) = delete;

  void draw(look::DrawContext& context) override {
    draws++;
    if (counted_draws != nullptr) {
      (*counted_draws)++;
    }
    context.canvas.fill_rect({1, 1, 3, 3}, gfx::Paint{.color = {1, 0, 0, 1}});
  }

  void draw_after_children(look::DrawContext& context) override {
    context.canvas.stroke_rect(bounds(), gfx::Paint{.color = {0, 0, 1, 1}});
  }

  void frame_moved(gfx::Point where) override {
    events.push_back("moved " + std::to_string(static_cast<int>(where.x)) +
                     "," + std::to_string(static_cast<int>(where.y)));
  }

  void frame_resized(float width, float height) override {
    events.push_back("resized " + std::to_string(static_cast<int>(width)) +
                     "x" + std::to_string(static_cast<int>(height)));
  }

  int draws = 0;
  // the draws counted outside, where they outlive the view
  int* counted_draws = nullptr;
  bool* destroyed = nullptr;
  std::vector<std::string> events;
};

struct Environment {
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::light(),
                                    .text = text,
                                    .scale = 1};
};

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

// A view that counts its attached_to_window() and all_attached() calls.
class AttachCounter : public View {
 public:
  explicit AttachCounter(std::string_view name = "counter")
      : View(gfx::Rect{0, 0, 10, 10}, name) {}

  void attached_to_window() override { attached++; }

  void all_attached() override { all_attached_calls++; }

  int attached = 0;
  int all_attached_calls = 0;
};

// A view that adds a child and a sibling in attached_to_window(), as Haiku
// programs build their views.
class BuildsWhenAttached : public View {
 public:
  BuildsWhenAttached() : View(gfx::Rect{0, 0, 50, 50}, "builder") {}

  void attached_to_window() override {
    child = dynamic_cast<AttachCounter*>(
        add_child(std::make_unique<AttachCounter>()));
    sibling = dynamic_cast<AttachCounter*>(
        parent()->add_child(std::make_unique<AttachCounter>()));
  }

  AttachCounter* child = nullptr;
  AttachCounter* sibling = nullptr;
};

TEST(ViewTest, AChildAddedInAttachedToWindowIsAttachedOnce) {
  // What is tested: A view that adds a child to itself and a sibling to
  // its parent in attached_to_window() is added to a window.
  // Success criteria: The child and the sibling are attached once each.
  // Why it matters: The window is set before the hook runs, so the child
  // is attached when it is added; attaching the children afterwards did
  // it a second time (Haiku skips attached children), and the sibling
  // changed the list being walked.
  //
  // Given
  Window window({0, 0, 200, 100}, "attach", WindowLook::titled);
  auto parent = std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent");
  auto* raw = dynamic_cast<BuildsWhenAttached*>(
      parent->add_child(std::make_unique<BuildsWhenAttached>()));

  // When
  window.add_child(std::move(parent));

  // Then
  ASSERT_NE(raw->child, nullptr);
  ASSERT_NE(raw->sibling, nullptr);
  EXPECT_EQ(raw->child->attached, 1);
  EXPECT_EQ(raw->sibling->attached, 1);
}

// A view whose attached_to_window() takes the view named \a victim out of
// its parent: itself or a sibling. The removed view goes to \a keeps, or is
// destroyed without one.
class RemovesWhenAttached : public View {
 public:
  RemovesWhenAttached(std::string_view name, std::string_view victim,
                      std::unique_ptr<View>* keeps, int* all_attached_calls)
      : View(gfx::Rect{0, 0, 10, 10}, name),
        victim_(victim),
        keeps_(keeps),
        all_attached_calls_(all_attached_calls) {}

  void attached_to_window() override {
    attached++;
    std::unique_ptr<View>* const keeps = keeps_;
    View* const victim = parent()->find_view(victim_);
    if (victim == nullptr) {
      return;
    }
    // may be this view: no member is used afterwards
    std::unique_ptr<View> removed = victim->remove_self();
    if (keeps != nullptr) {
      *keeps = std::move(removed);
    }
  }

  void all_attached() override { (*all_attached_calls_)++; }

  int attached = 0;

 private:
  std::string victim_;
  std::unique_ptr<View>* keeps_;
  int* all_attached_calls_;
};

TEST(ViewTest, AnAttachHookMayTakeItsViewOutOfTheWindow) {
  // What is tested: A parent with the children A, B and C is added to a
  // window; A listens to the keys (set_event_mask()) and has a child, and
  // its attached_to_window() removes A from the parent and keeps it. Then A
  // is destroyed and a key is sent to the window.
  // Success criteria: B and C are attached once each. A and its child have
  // no window, A hears no all_attached(), and neither is a handler of the
  // window; the key reaches no destroyed view (the address sanitizer
  // tells).
  // Why it matters: The attach went on with the view after its hook: it
  // registered the removed view with the window as a listener and attached
  // its children, and the walk over the siblings skipped B, which stayed in
  // an attached parent without a window.
  //
  // Given
  Window window({0, 0, 200, 100}, "attach", WindowLook::titled);
  const std::int32_t handlers = window.count_handlers();
  std::unique_ptr<View> kept;
  int all_attached_calls = 0;
  auto parent = std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent");
  View* a = parent->add_child(std::make_unique<RemovesWhenAttached>(
      "A", "A", &kept, &all_attached_calls));
  a->set_event_mask(EventMask::keyboard);
  auto* inner = dynamic_cast<AttachCounter*>(
      a->add_child(std::make_unique<AttachCounter>("inner")));
  auto* b = dynamic_cast<AttachCounter*>(
      parent->add_child(std::make_unique<AttachCounter>("B")));
  auto* c = dynamic_cast<AttachCounter*>(
      parent->add_child(std::make_unique<AttachCounter>("C")));

  // When
  window.add_child(std::move(parent));
  const bool a_kept = kept.get() == a;
  const bool a_has_window = a_kept && kept->window() != nullptr;
  const int inner_attached = a_kept ? inner->attached : -1;
  const std::int32_t handlers_in_window = window.count_handlers();
  kept.reset();
  Message key(msg_key_down);
  (void)key.add_string("bytes", "x");
  window.dispatch_message(&key, &window);

  // Then
  EXPECT_TRUE(a_kept);
  EXPECT_FALSE(a_has_window);
  EXPECT_EQ(all_attached_calls, 0);
  EXPECT_EQ(inner_attached, 0);
  EXPECT_EQ(b->attached, 1);
  EXPECT_EQ(b->all_attached_calls, 1);
  EXPECT_EQ(b->window(), &window);
  EXPECT_EQ(c->attached, 1);
  EXPECT_EQ(c->window(), &window);
  // the parent, B and C
  EXPECT_EQ(handlers_in_window, handlers + 3);
}

TEST(ViewTest, AnAttachHookMayEndItsView) {
  // What is tested: A parent with the children A, B and C is added to a
  // window; A has a child, and its attached_to_window() removes A from the
  // parent and destroys it.
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells); B and C are attached once each and are the parent's children;
  // the window has no handler left of A or its child.
  // Why it matters: A view that finds in attached_to_window() that it has
  // nothing to show may end itself there; the attach went on with its
  // members and its children afterwards.
  //
  // Given
  Window window({0, 0, 200, 100}, "attach", WindowLook::titled);
  const std::int32_t handlers = window.count_handlers();
  int all_attached_calls = 0;
  auto parent = std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent");
  View* a = parent->add_child(std::make_unique<RemovesWhenAttached>(
      "A", "A", nullptr, &all_attached_calls));
  a->add_child(std::make_unique<AttachCounter>("inner"));
  auto* b = dynamic_cast<AttachCounter*>(
      parent->add_child(std::make_unique<AttachCounter>("B")));
  auto* c = dynamic_cast<AttachCounter*>(
      parent->add_child(std::make_unique<AttachCounter>("C")));

  // When
  View* const added = window.add_child(std::move(parent));

  // Then
  EXPECT_EQ(all_attached_calls, 0);
  ASSERT_EQ(added->count_children(), 2);
  EXPECT_EQ(added->child_at(0), b);
  EXPECT_EQ(added->child_at(1), c);
  EXPECT_EQ(b->attached, 1);
  EXPECT_EQ(c->attached, 1);
  EXPECT_EQ(window.count_handlers(), handlers + 3);
}

TEST(ViewTest, AViewAddedToAnAttachedParentMayEndInItsAttachHook) {
  // What is tested: Three views added one by one to a parent that is in a
  // window: one whose attached_to_window() removes it from the parent and
  // destroys it, one whose hook removes it and keeps it, and a plain one.
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells). add_child() returns nullptr for the two that left and the view
  // for the third, which is the parent's only child; the kept view has no
  // parent and no window, and neither hears all_attached().
  // Why it matters: add_child() of an attached view runs the attach hooks
  // of the new child at once. The attach itself ends when the hook takes
  // the view out, but add_child() went on to read the frame of the child
  // through the pointer it had (a heap use after free) and returned that
  // pointer as the added view.
  //
  // Given
  Window window({0, 0, 200, 100}, "attach", WindowLook::titled);
  View* parent = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent"));
  const std::int32_t handlers = window.count_handlers();
  int all_attached_calls = 0;
  std::unique_ptr<View> kept;

  // When
  View* const ended = parent->add_child(std::make_unique<RemovesWhenAttached>(
      "ends", "ends", nullptr, &all_attached_calls));
  View* const taken = parent->add_child(std::make_unique<RemovesWhenAttached>(
      "leaves", "leaves", &kept, &all_attached_calls));
  View* const stays = parent->add_child(std::make_unique<AttachCounter>("C"));

  // Then
  EXPECT_EQ(ended, nullptr);
  EXPECT_EQ(taken, nullptr);
  ASSERT_NE(kept, nullptr);
  EXPECT_EQ(kept->parent(), nullptr);
  EXPECT_EQ(kept->window(), nullptr);
  EXPECT_EQ(all_attached_calls, 0);
  ASSERT_EQ(parent->count_children(), 1);
  EXPECT_EQ(parent->child_at(0), stays);
  EXPECT_EQ(window.count_handlers(), handlers + 1);
}

TEST(ViewTest, AnAttachHookMayRemoveAnEarlierSibling) {
  // What is tested: A parent with the children S, C and T is added to a
  // window; C's attached_to_window() removes and destroys S, which is
  // attached already.
  // Success criteria: C and T are attached once each and hear
  // all_attached(); T has the window.
  // Why it matters: The attach walked the children by index; S's removal
  // moved T to C's place, so T was skipped and stayed in an attached parent
  // without a window: no attach hook, no handler, and the window never
  // learned when it left (a use after free through the view under the
  // mouse).
  //
  // Given
  Window window({0, 0, 200, 100}, "attach", WindowLook::titled);
  int all_attached_calls = 0;
  auto parent = std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent");
  parent->add_child(std::make_unique<AttachCounter>("S"));
  auto* c = dynamic_cast<RemovesWhenAttached*>(
      parent->add_child(std::make_unique<RemovesWhenAttached>(
          "C", "S", nullptr, &all_attached_calls)));
  auto* t = dynamic_cast<AttachCounter*>(
      parent->add_child(std::make_unique<AttachCounter>("T")));

  // When
  View* const added = window.add_child(std::move(parent));

  // Then
  EXPECT_EQ(added->count_children(), 2);
  EXPECT_EQ(c->attached, 1);
  EXPECT_EQ(all_attached_calls, 1);
  EXPECT_EQ(t->attached, 1);
  EXPECT_EQ(t->all_attached_calls, 1);
  EXPECT_EQ(t->window(), &window);
}

// A view whose detached_from_window() checks the tree of its parent and
// removes the sibling \a victim.
class DetachChecker : public View {
 public:
  DetachChecker(std::string_view name, View** victim)
      : View(gfx::Rect{0, 0, 10, 10}, name), victim_(victim) {}

  void detached_from_window() override {
    parent_whole = parent() != nullptr;
    for (std::int32_t i = 0; parent_whole && i < parent()->count_children();
         i++) {
      parent_whole = parent()->child_at(i) != nullptr;
    }
    found_self = parent_whole && window()->find_view(name()) == this;
    if (*victim_ != nullptr) {
      removed = (*victim_)->remove_self();
    }
  }

  bool parent_whole = false;
  bool found_self = false;
  std::unique_ptr<View> removed;

 private:
  View** victim_;
};

TEST(ViewTest, ADetachedChildIsInTheTreeDuringItsHooks) {
  // What is tested: In a window, the children S, C and T of a parent; C
  // is removed, and its detached_from_window() checks its parent's children
  // and find_view(), then removes its sibling S.
  // Success criteria: During the hook every child of the parent is there
  // and find_view() finds C. remove_child() gives C back; T is the only
  // child left, and S was given to the hook.
  // Why it matters: The child was taken out of its slot before the hooks
  // ran: they met an empty slot (a crash in find_view()), and a sibling
  // removed in a hook made the removal erase the wrong slot.
  //
  // Given
  Window window({0, 0, 200, 100}, "detach", WindowLook::titled);
  View* parent = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent"));
  View* victim = nullptr;
  View* s =
      parent->add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "S"));
  auto* c = dynamic_cast<DetachChecker*>(
      parent->add_child(std::make_unique<DetachChecker>("C", &victim)));
  View* t =
      parent->add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "T"));
  victim = s;

  // When
  const std::unique_ptr<View> removed = parent->remove_child(c);

  // Then
  ASSERT_EQ(removed.get(), c);
  EXPECT_TRUE(c->parent_whole);
  EXPECT_TRUE(c->found_self);
  EXPECT_EQ(c->removed.get(), s);
  ASSERT_EQ(parent->count_children(), 1);
  EXPECT_EQ(parent->child_at(0), t);
}

TEST(ViewTest, RemovingAParentDetachesEveryChild) {
  // What is tested: In a window, a parent P with the children S, C and T;
  // P is removed from the window, and C's detached_from_window() removes its
  // earlier sibling S, which is detached already.
  // Success criteria: S, C and T are out of the window: they have no
  // window, and T is no handler of the window any more.
  // Why it matters: Finding 12 of the defect analysis of 2026-12-06: the
  // detach walked the children by index; S's removal moved T to C's
  // place, so T was skipped and kept its window and the window's
  // pointers to it (the focus, the mouse view): a use after free once the
  // removed views were destroyed.
  //
  // Given
  std::unique_ptr<View> removed;
  Window window({0, 0, 200, 100}, "detach", WindowLook::titled);
  View* parent = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent"));
  View* victim = nullptr;
  View* s =
      parent->add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "S"));
  auto* c = dynamic_cast<DetachChecker*>(
      parent->add_child(std::make_unique<DetachChecker>("C", &victim)));
  View* t =
      parent->add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "T"));
  victim = s;

  // When
  removed = window.remove_child(parent);

  // Then
  ASSERT_EQ(removed.get(), parent);
  EXPECT_EQ(c->removed.get(), s);
  EXPECT_EQ(s->window(), nullptr);
  EXPECT_EQ(c->window(), nullptr);
  EXPECT_EQ(t->window(), nullptr);
  EXPECT_EQ(window.index_of(t), -1);
}

// A view that removes itself from its parent in one of its detach hooks; it
// goes to \a keeps, or is destroyed without one.
class LeavesWhenDetached : public View {
 public:
  enum class Hook : std::uint8_t { detached_from_window, all_detached };

  LeavesWhenDetached(std::string_view name, Hook hook,
                     std::unique_ptr<View>* keeps, int* calls)
      : View(gfx::Rect{0, 0, 10, 10}, name),
        hook_(hook),
        keeps_(keeps),
        calls_(calls) {}

  void detached_from_window() override {
    if (hook_ == Hook::detached_from_window) {
      leave();
    }
  }

  void all_detached() override {
    if (hook_ == Hook::all_detached) {
      leave();
    }
  }

 private:
  void leave() {
    (*calls_)++;
    std::unique_ptr<View>* const keeps = keeps_;
    // this view: no member is used afterwards
    std::unique_ptr<View> self = remove_self();
    if (keeps != nullptr) {
      *keeps = std::move(self);
    }
  }

  Hook hook_;
  std::unique_ptr<View>* keeps_;
  int* calls_;
};

TEST(ViewTest, AViewMayTakeItselfOutWhileItIsDetached) {
  // What is tested: In a window, a parent P with the children "keeps", which
  // has a child and removes itself in detached_from_window() and is kept,
  // "ends", which has a child and removes itself in all_detached() and is
  // destroyed, and "last"; P is removed from the window. Then a view that
  // removes itself in detached_from_window() is removed from the window
  // directly.
  // Success criteria: Each hook runs once; "keeps", its child and "last"
  // have no window; P has "last" as its only child; the window has the
  // handlers it had before P came. The direct removal gives nullptr, since
  // the hook took the view.
  // Why it matters: remove_self() is valid on any view with a parent, also
  // on one that is leaving its window: the removal detached the view a
  // second time, which called the hook again without end (a stack
  // overflow), or, with a hook that guards itself, cleared the window under
  // the first detach (a null dereference).
  //
  // Given
  Window window({0, 0, 200, 100}, "detach", WindowLook::titled);
  const std::int32_t handlers = window.count_handlers();
  std::unique_ptr<View> kept;
  int keeps_calls = 0;
  int ends_calls = 0;
  View* parent = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent"));
  View* keeps = parent->add_child(std::make_unique<LeavesWhenDetached>(
      "keeps", LeavesWhenDetached::Hook::detached_from_window, &kept,
      &keeps_calls));
  View* inner =
      keeps->add_child(std::make_unique<View>(gfx::Rect{0, 0, 5, 5}, "inner"));
  View* ends = parent->add_child(std::make_unique<LeavesWhenDetached>(
      "ends", LeavesWhenDetached::Hook::all_detached, nullptr, &ends_calls));
  ends->add_child(std::make_unique<View>(gfx::Rect{0, 0, 5, 5}, "inner"));
  View* last = parent->add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "last"));

  // When
  const std::unique_ptr<View> removed = window.remove_child(parent);
  const std::int32_t handlers_afterwards = window.count_handlers();
  std::unique_ptr<View> kept_direct;
  int direct_calls = 0;
  View* direct = window.add_child(std::make_unique<LeavesWhenDetached>(
      "direct", LeavesWhenDetached::Hook::detached_from_window, &kept_direct,
      &direct_calls));
  const std::unique_ptr<View> removed_direct = window.remove_child(direct);

  // Then
  ASSERT_EQ(removed.get(), parent);
  EXPECT_EQ(keeps_calls, 1);
  EXPECT_EQ(ends_calls, 1);
  ASSERT_EQ(kept.get(), keeps);
  EXPECT_EQ(keeps->parent(), nullptr);
  EXPECT_EQ(keeps->window(), nullptr);
  EXPECT_EQ(inner->window(), nullptr);
  EXPECT_EQ(last->window(), nullptr);
  ASSERT_EQ(parent->count_children(), 1);
  EXPECT_EQ(parent->child_at(0), last);
  EXPECT_EQ(handlers_afterwards, handlers);
  EXPECT_EQ(direct_calls, 1);
  EXPECT_EQ(removed_direct, nullptr);
  EXPECT_EQ(kept_direct.get(), direct);
  EXPECT_EQ(direct->window(), nullptr);
  EXPECT_EQ(window.count_handlers(), handlers);
}

// A view whose detached_from_window() takes its parent out of the tree and
// destroys it, and with the parent itself.
class EndsItsParentWhenDetached : public View {
 public:
  explicit EndsItsParentWhenDetached(bool* ended)
      : View(gfx::Rect{0, 0, 10, 10}, "child"), ended_(ended) {}

  ~EndsItsParentWhenDetached() override { *ended_ = true; }
  EndsItsParentWhenDetached(const EndsItsParentWhenDetached&) = delete;
  EndsItsParentWhenDetached& operator=(const EndsItsParentWhenDetached&) =
      delete;
  EndsItsParentWhenDetached(EndsItsParentWhenDetached&&) = delete;
  EndsItsParentWhenDetached& operator=(EndsItsParentWhenDetached&&) = delete;

  void detached_from_window() override {
    // destroys the parent and this view with it: no member is used
    // afterwards
    (void)parent()->remove_self();
  }

 private:
  bool* ended_;
};

TEST(ViewTest, ADetachHookMayEndTheParentThatRemovesItsView) {
  // What is tested: In a window, a view "outer" with the child "parent",
  // which has one child; "parent" removes that child, whose
  // detached_from_window() takes "parent" out of "outer" and destroys it,
  // and so the child too.
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells). The child is destroyed, remove_child() returns nullptr, "outer"
  // has no child left, and the window has the handlers it had before
  // "parent" came.
  // Why it matters: A view that leaves may close the group it was the last
  // member of. remove_child() looked the child up again after the detach
  // hooks, in the list of children of a parent that was destroyed meanwhile
  // (a heap use after free).
  //
  // Given
  Window window({0, 0, 200, 100}, "detach", WindowLook::titled);
  View* outer = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "outer"));
  const std::int32_t handlers = window.count_handlers();
  View* parent = outer->add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 50, 50}, "parent"));
  bool ended = false;
  View* child =
      parent->add_child(std::make_unique<EndsItsParentWhenDetached>(&ended));

  // When
  const std::unique_ptr<View> removed = parent->remove_child(child);

  // Then
  EXPECT_TRUE(ended);
  EXPECT_EQ(removed, nullptr);
  EXPECT_EQ(outer->count_children(), 0);
  EXPECT_EQ(window.count_handlers(), handlers);
}

// A view whose first frame_resized() changes its siblings: it removes the one
// named "victim" and adds eight new ones.
class SiblingChanger : public View {
 public:
  explicit SiblingChanger(gfx::Rect frame)
      : View(frame, "changer", follow_all, ViewFlag::frame_events) {}

  void frame_resized(float /* width*/, float /* height*/) override {
    if (changed_) {
      return;
    }
    changed_ = true;
    if (View* found = parent()->find_view("victim")) {
      removed = found->remove_self();
    }
    for (int i = 0; i < 8; i++) {
      parent()->add_child(
          std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "added"));
    }
  }

  std::unique_ptr<View> removed;

 private:
  bool changed_ = false;
};

TEST(ViewTest, AFrameHookMayChangeTheSiblingsThatFollow) {
  // What is tested: A parent of 100 × 100 without a layout, with the
  // children "first", a SiblingChanger, "victim" and "last", all following
  // every side (follow_all); the parent grown by 10 × 10, and the changer's
  // frame_resized() removes "victim" and adds eight views of 10 × 10.
  // Success criteria: "first", the changer and "last" grow to 110 × 110
  // once; "victim" is given to the hook unchanged; the added views stay
  // 10 × 10; the parent has eleven children.
  // Why it matters: Finding 13 of the defect analysis of 2026-12-06: the
  // children followed their parent in a range-for over the list that the
  // synchronous frame hooks changed (a heap use after free when the list
  // grew, a null view when it shrank).
  //
  // Given
  View parent({0, 0, 100, 100}, "parent");
  const gfx::Rect frame{0, 0, 100, 100};
  View* first =
      parent.add_child(std::make_unique<View>(frame, "first", follow_all));
  auto* changer = dynamic_cast<SiblingChanger*>(
      parent.add_child(std::make_unique<SiblingChanger>(frame)));
  View* victim =
      parent.add_child(std::make_unique<View>(frame, "victim", follow_all));
  View* last =
      parent.add_child(std::make_unique<View>(frame, "last", follow_all));

  // When
  parent.resize_by(10, 10);

  // Then
  const gfx::Rect grown{0, 0, 110, 110};
  EXPECT_EQ(first->frame(), grown);
  EXPECT_EQ(changer->frame(), grown);
  EXPECT_EQ(last->frame(), grown);
  ASSERT_EQ(changer->removed.get(), victim);
  EXPECT_EQ(victim->frame(), frame);
  ASSERT_EQ(parent.count_children(), 11);
  for (std::int32_t i = 3; i < parent.count_children(); i++) {
    EXPECT_EQ(parent.child_at(i)->frame(), (gfx::Rect{0, 0, 10, 10}));
  }
}

// A view whose first layout_changed() changes its siblings: it removes and
// destroys the one named "victim" and adds eight new ones.
class ChangesSiblingsWhenLaidOut : public View {
 public:
  ChangesSiblingsWhenLaidOut() : View("changer") {}

  void layout_changed() override {
    if (changed_) {
      return;
    }
    changed_ = true;
    if (View* found = parent()->find_view("victim")) {
      (void)found->remove_self();
    }
    for (int i = 0; i < 8; i++) {
      parent()->add_child(std::make_unique<View>("added"));
    }
  }

 private:
  bool changed_ = false;
};

// A view that counts its layout_changed() calls.
class CountsLayouts : public View {
 public:
  CountsLayouts(std::string_view name, int& layouts)
      : View(name), layouts_(layouts) {}

  void layout_changed() override { layouts_++; }

 private:
  int& layouts_;
};

TEST(ViewTest, ALayoutHookMayChangeTheSiblingsThatFollow) {
  // What is tested: A parent without a layout, with the children "first",
  // a ChangesSiblingsWhenLaidOut, "victim" and "last"; layout(true), and
  // the changer's layout_changed() removes and destroys "victim" and adds
  // eight views.
  // Success criteria: "first" and "last" are laid out once, "victim" not
  // at all; the parent has eleven children.
  // Why it matters: Finding 2 of the defect analysis 2026-12-19T12-40-14: the
  // layout pass went through the children in a range-for over the list that
  // layout_changed() may change (a heap use after free when the list grew, a
  // destroyed view when it shrank).
  //
  // Given
  View parent("parent");
  int first_layouts = 0;
  int victim_layouts = 0;
  int last_layouts = 0;
  parent.add_child(std::make_unique<CountsLayouts>("first", first_layouts));
  parent.add_child(std::make_unique<ChangesSiblingsWhenLaidOut>());
  parent.add_child(std::make_unique<CountsLayouts>("victim", victim_layouts));
  parent.add_child(std::make_unique<CountsLayouts>("last", last_layouts));

  // When
  parent.layout(true);

  // Then
  EXPECT_EQ(first_layouts, 1);
  EXPECT_EQ(victim_layouts, 0);
  EXPECT_EQ(last_layouts, 1);
  EXPECT_EQ(parent.find_view("victim"), nullptr);
  EXPECT_EQ(parent.count_children(), 11);
}

// A view whose layout_invalidated() changes its siblings once it is armed:
// it removes and destroys the one named "victim" and adds eight new ones.
class ChangesSiblingsWhenInvalidated : public View {
 public:
  ChangesSiblingsWhenInvalidated() : View("changer") {}

  bool armed = false;

 protected:
  void layout_invalidated(bool /* descendants*/) override {
    if (!armed) {
      return;
    }
    armed = false;
    if (View* found = parent()->find_view("victim")) {
      (void)found->remove_self();
    }
    for (int i = 0; i < 8; i++) {
      parent()->add_child(std::make_unique<View>("added"));
    }
  }
};

// A view that counts its layout_invalidated() calls.
class CountsInvalidations : public View {
 public:
  CountsInvalidations(std::string_view name, int& invalidations)
      : View(name), invalidations_(invalidations) {}

 protected:
  void layout_invalidated(bool /* descendants*/) override { invalidations_++; }

 private:
  int& invalidations_;
};

TEST(ViewTest, ALayoutInvalidatedHookMayChangeTheSiblingsThatFollow) {
  // What is tested: A laid out parent with the children "first", a
  // ChangesSiblingsWhenInvalidated, "victim" and "last";
  // invalidate_layout(true), and the changer's layout_invalidated() removes
  // and destroys "victim" and adds eight views.
  // Success criteria: "first" and "last" hear the invalidation once,
  // "victim" not at all; the parent has eleven children.
  // Why it matters: The invalidation of the descendants went through the
  // children in a range-for over the list that layout_invalidated() may
  // change (a heap use after free when the list grew, a destroyed view when
  // it shrank); a look change invalidates every window that way.
  //
  // Given
  View parent("parent");
  int first_invalidations = 0;
  int victim_invalidations = 0;
  int last_invalidations = 0;
  parent.add_child(
      std::make_unique<CountsInvalidations>("first", first_invalidations));
  auto* changer = dynamic_cast<ChangesSiblingsWhenInvalidated*>(
      parent.add_child(std::make_unique<ChangesSiblingsWhenInvalidated>()));
  parent.add_child(
      std::make_unique<CountsInvalidations>("victim", victim_invalidations));
  parent.add_child(
      std::make_unique<CountsInvalidations>("last", last_invalidations));
  parent.layout(true);
  changer->armed = true;

  // When
  parent.invalidate_layout(true);

  // Then
  EXPECT_EQ(first_invalidations, 1);
  EXPECT_EQ(victim_invalidations, 0);
  EXPECT_EQ(last_invalidations, 1);
  EXPECT_EQ(parent.find_view("victim"), nullptr);
  EXPECT_EQ(parent.count_children(), 11);
}

// A view that ends when its layout is invalidated: it removes itself from
// its parent and is destroyed.
class EndsItselfWhenInvalidated : public View {
 public:
  explicit EndsItselfWhenInvalidated(bool* ended)
      : View(gfx::Rect{0, 0, 10, 10}, "ends", follow_left_top,
             ViewFlag::will_draw),
        ended_(ended) {}

  ~EndsItselfWhenInvalidated() override { *ended_ = true; }
  EndsItselfWhenInvalidated(const EndsItselfWhenInvalidated&) = delete;
  EndsItselfWhenInvalidated& operator=(const EndsItselfWhenInvalidated&) =
      delete;
  EndsItselfWhenInvalidated(EndsItselfWhenInvalidated&&) = delete;
  EndsItselfWhenInvalidated& operator=(EndsItselfWhenInvalidated&&) = delete;

 protected:
  void layout_invalidated(bool /* descendants*/) override {
    if (parent() != nullptr) {
      // destroys this view: no member is used afterwards
      (void)remove_self();
    }
  }

 private:
  bool* ended_;
};

TEST(ViewTest, AViewMayEndItselfWhenItsFontChanges) {
  // What is tested: A parent with the children "first", a view that removes
  // and destroys itself in layout_invalidated(), and "last"; the view gets
  // set_font_size(24), its first font of its own.
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells). The view is destroyed; "first" and "last" are the parent's
  // children.
  // Why it matters: A new font changes the size a view asks for, so
  // set_font() invalidates its layout, and layout_invalidated() is a hook
  // that may end its view. set_font() invalidated the drawing of the view
  // after the hook, which reset the lists of a view that was destroyed (a
  // heap use after free).
  //
  // Given
  View parent("parent");
  bool ended = false;
  View* first = parent.add_child(std::make_unique<View>("first"));
  View* ends =
      parent.add_child(std::make_unique<EndsItselfWhenInvalidated>(&ended));
  View* last = parent.add_child(std::make_unique<View>("last"));

  // When
  ends->set_font_size(24);

  // Then
  EXPECT_TRUE(ended);
  ASSERT_EQ(parent.count_children(), 2);
  EXPECT_EQ(parent.child_at(0), first);
  EXPECT_EQ(parent.child_at(1), last);
}

// A view whose first draw() changes its siblings: it removes and destroys
// the one named "victim" and adds eight new ones.
class ChangesSiblingsWhenDrawn : public View {
 public:
  ChangesSiblingsWhenDrawn() : View(gfx::Rect{0, 0, 10, 10}, "changer") {}

  void draw(look::DrawContext& /*context*/) override {
    if (changed_) {
      return;
    }
    changed_ = true;
    if (View* found = parent()->find_view("victim")) {
      (void)found->remove_self();
    }
    for (int i = 0; i < 8; i++) {
      parent()->add_child(
          std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "added"));
    }
  }

 private:
  bool changed_ = false;
};

TEST(ViewTest, ADrawHookMayChangeTheSiblingsThatFollow) {
  // What is tested: record_tree() of a parent with the children "first", a
  // ChangesSiblingsWhenDrawn, "victim" and "last"; the changer's draw()
  // removes and destroys "victim" and adds eight views.
  // Success criteria: "first" and "last" draw once, "victim" is destroyed
  // without drawing; the parent has eleven children.
  // Why it matters: The frame was put together in a range-for over the
  // children across each child's draw(), which may change the list (a heap
  // use after free when the list grew, a destroyed view when it shrank): a
  // view that makes a sibling when it first draws.
  //
  // Given
  const Environment environment;
  View parent({0, 0, 100, 100}, "parent");
  bool victim_destroyed = false;
  auto* first = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 10, 10}, "first")));
  parent.add_child(std::make_unique<ChangesSiblingsWhenDrawn>());
  auto* victim = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 10, 10}, "victim")));
  victim->destroyed = &victim_destroyed;
  int victim_draws = 0;
  victim->counted_draws = &victim_draws;
  auto* last = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 10, 10}, "last")));

  // When
  (void)parent.record_tree(environment.environment);

  // Then
  EXPECT_EQ(first->draws, 1);
  EXPECT_TRUE(victim_destroyed);
  EXPECT_EQ(victim_draws, 0);
  EXPECT_EQ(last->draws, 1);
  EXPECT_EQ(parent.count_children(), 11);
}

// A view that ends in one of its hooks: it removes itself from its parent
// and is destroyed. Before, it notes its frame in \a seen.
class EndsItselfIn : public View {
 public:
  enum class Hook : std::uint8_t {
    draw,
    draw_after_children,
    frame_moved,
    frame_resized,
    layout_changed,
    layout_invalidated
  };

  EndsItselfIn(Hook hook, gfx::Rect frame, ResizingMode mode, bool* ended,
               gfx::Rect* seen = nullptr)
      : View(frame, "ends", mode,
             ViewFlag::will_draw | ViewFlag::frame_events |
                 (hook == Hook::draw_after_children
                      ? ViewFlags(ViewFlag::draw_on_children)
                      : ViewFlags())),
        hook_(hook),
        ended_(ended),
        seen_(seen) {}

  ~EndsItselfIn() override { *ended_ = true; }
  EndsItselfIn(const EndsItselfIn&) = delete;
  EndsItselfIn& operator=(const EndsItselfIn&) = delete;
  EndsItselfIn(EndsItselfIn&&) = delete;
  EndsItselfIn& operator=(EndsItselfIn&&) = delete;

  void draw(look::DrawContext& context) override {
    context.canvas.fill_rect({1, 1, 3, 3}, gfx::Paint{.color = {0, 1, 0, 1}});
    end_in(Hook::draw);
  }

  void draw_after_children(look::DrawContext& /*context*/) override {
    end_in(Hook::draw_after_children);
  }

  void frame_moved(gfx::Point /*where*/) override { end_in(Hook::frame_moved); }

  void frame_resized(float /*width*/, float /*height*/) override {
    end_in(Hook::frame_resized);
  }

  void layout_changed() override { end_in(Hook::layout_changed); }

  void layout_invalidated(bool /*descendants*/) override {
    end_in(Hook::layout_invalidated);
  }

 private:
  void end_in(Hook hook) {
    if (hook != hook_ || parent() == nullptr) {
      return;
    }
    if (seen_ != nullptr) {
      *seen_ = frame();
    }
    // destroys this view: no member is used afterwards
    (void)remove_self();
  }

  Hook hook_;
  bool* ended_;
  gfx::Rect* seen_;
};

TEST(ViewTest, AViewMayEndItselfWhileItDraws) {
  // What is tested: record_tree() of a parent with the children "first", a
  // view with a child of its own that removes and destroys itself in
  // draw(), one that does so in draw_after_children(), and "last"; then
  // record_tree() once more.
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells). Both views are destroyed, "first" and "last" draw once and are
  // the parent's children; the first list is the same as the second one,
  // which is recorded without the views that ended.
  // Why it matters: A view that finds while drawing that it has run out (a
  // notice that expired) may end itself there; the recording stored the new
  // list in the destroyed view and went on with its children.
  //
  // Given
  const Environment environment;
  View parent({0, 0, 100, 100}, "parent");
  bool ended_in_draw = false;
  bool ended_after_children = false;
  auto* first = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 10, 10}, "first")));
  View* ends = parent.add_child(std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::draw, gfx::Rect{10, 0, 20, 10}, follow_left_top,
      &ended_in_draw));
  ends->add_child(std::make_unique<Probe>(gfx::Rect{0, 0, 5, 5}, "inner"));
  parent.add_child(std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::draw_after_children, gfx::Rect{20, 0, 30, 10},
      follow_left_top, &ended_after_children));
  auto* last = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{30, 0, 40, 10}, "last")));

  // When
  const gfx::DisplayListRef with_endings =
      parent.record_tree(environment.environment);
  const gfx::DisplayListRef afterwards =
      parent.record_tree(environment.environment);

  // Then
  EXPECT_TRUE(ended_in_draw);
  EXPECT_TRUE(ended_after_children);
  EXPECT_EQ(first->draws, 1);
  EXPECT_EQ(last->draws, 1);
  ASSERT_EQ(parent.count_children(), 2);
  EXPECT_EQ(parent.child_at(0), first);
  EXPECT_EQ(parent.child_at(1), last);
  ASSERT_NE(with_endings, nullptr);
  ASSERT_NE(afterwards, nullptr);
  EXPECT_EQ(gfx::dump_text(*with_endings), gfx::dump_text(*afterwards));
}

TEST(ViewTest, AViewMayEndItselfInAFrameHook) {
  // What is tested: A parent of 100 × 100 without a layout, grown by
  // 10 × 10, with the children "first" and "last", which follow every side,
  // and between them two views of 50 × 50 that keep to the right edge and
  // follow the height, so that they move and grow: one removes and destroys
  // itself in frame_moved(), the other in frame_resized(). Each notes its
  // frame first.
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells). Both views are destroyed; each saw its new position and its new
  // size in its hook, (10, 0, 60, 60); "first" and "last" are 110 × 110 and
  // heard their frame_resized() once.
  // Why it matters: Position and size were applied one after the other,
  // with frame_moved() in between: a view that ended itself there was
  // resized afterwards (a heap use after free). Both are applied now before
  // the first hook runs, and frame_resized() is left out for a view that
  // left in frame_moved().
  //
  // Given
  View parent({0, 0, 100, 100}, "parent");
  const ResizingMode right_and_height{.horizontal = HorizontalFollow::right,
                                      .vertical = VerticalFollow::top_bottom};
  bool ended_when_moved = false;
  bool ended_when_resized = false;
  gfx::Rect seen_when_moved{0, 0, 0, 0};
  gfx::Rect seen_when_resized{0, 0, 0, 0};
  auto* first = dynamic_cast<Probe*>(parent.add_child(std::make_unique<Probe>(
      gfx::Rect{0, 0, 100, 100}, "first", follow_all, ViewFlag::frame_events)));
  parent.add_child(std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::frame_moved, gfx::Rect{0, 0, 50, 50},
      right_and_height, &ended_when_moved, &seen_when_moved));
  parent.add_child(std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::frame_resized, gfx::Rect{0, 0, 50, 50},
      right_and_height, &ended_when_resized, &seen_when_resized));
  auto* last = dynamic_cast<Probe*>(parent.add_child(std::make_unique<Probe>(
      gfx::Rect{0, 0, 100, 100}, "last", follow_all, ViewFlag::frame_events)));

  // When
  parent.resize_by(10, 10);

  // Then
  EXPECT_TRUE(ended_when_moved);
  EXPECT_TRUE(ended_when_resized);
  EXPECT_EQ(seen_when_moved, (gfx::Rect{10, 0, 60, 60}));
  EXPECT_EQ(seen_when_resized, (gfx::Rect{10, 0, 60, 60}));
  ASSERT_EQ(parent.count_children(), 2);
  EXPECT_EQ(first->frame(), (gfx::Rect{0, 0, 110, 110}));
  EXPECT_EQ(last->frame(), (gfx::Rect{0, 0, 110, 110}));
  EXPECT_EQ(first->events, (std::vector<std::string>{"resized 110x110"}));
  EXPECT_EQ(last->events, (std::vector<std::string>{"resized 110x110"}));
}

TEST(ViewTest, AViewMayEndItselfWhenALayoutPlacesIt) {
  // What is tested: A view of 100 × 100 with a layout that puts every item
  // into its whole area, and the items "first", "second" and a view of at
  // most 10 × 10, which the layout centers and which removes and destroys
  // itself in frame_moved(); laid out.
  // Success criteria: No destroyed view or layout item is touched (the
  // address sanitizer tells). The view is destroyed and saw its place,
  // (45, 45, 55, 55), in the hook; the layout has two items, which cover
  // the area.
  // Why it matters: The layout item moved its view and then resized it;
  // the removal in frame_moved() destroyed the item in between, which then
  // read its view pointer (a heap use after free).
  //
  // Given
  View owner({0, 0, 100, 100}, "owner");
  auto* stack = dynamic_cast<ngui::test::StackLayout*>(
      owner.set_layout(std::make_unique<ngui::test::StackLayout>()));
  ASSERT_NE(stack, nullptr);
  bool ended = false;
  gfx::Rect seen{0, 0, 0, 0};
  View* first = stack->add_view(std::make_unique<View>("first"))->view();
  View* second = stack->add_view(std::make_unique<View>("second"))->view();
  View* ends = stack
                   ->add_view(std::make_unique<EndsItselfIn>(
                       EndsItselfIn::Hook::frame_moved, gfx::Rect{0, 0, 0, 0},
                       follow_left_top, &ended, &seen))
                   ->view();
  ends->set_explicit_max_size({10, 10});
  ends->set_explicit_alignment(
      {.horizontal = layout::HorizontalAlignment::center,
       .vertical = layout::VerticalAlignment::middle});

  // When
  owner.layout(true);

  // Then
  EXPECT_TRUE(ended);
  EXPECT_EQ(seen, (gfx::Rect{45, 45, 55, 55}));
  EXPECT_EQ(stack->count_items(), 2);
  EXPECT_EQ(first->frame(), (gfx::Rect{0, 0, 100, 100}));
  EXPECT_EQ(second->frame(), (gfx::Rect{0, 0, 100, 100}));
}

TEST(ViewTest, AViewMayEndItselfInLayoutChanged) {
  // What is tested: A parent without a layout, with the children "first", a
  // view that removes and destroys itself in layout_changed(), and "last";
  // layout(true).
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells). The view is destroyed; "first" and "last" are laid out once and
  // are the parent's children.
  // Why it matters: The layout pass put the view's layout context back and
  // read its flags after layout_changed() (a heap use after free for a view
  // that ended there).
  //
  // Given
  View parent("parent");
  int first_layouts = 0;
  int last_layouts = 0;
  bool ended = false;
  parent.add_child(std::make_unique<CountsLayouts>("first", first_layouts));
  parent.add_child(std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::layout_changed, gfx::Rect{0, 0, 10, 10},
      follow_left_top, &ended));
  parent.add_child(std::make_unique<CountsLayouts>("last", last_layouts));

  // When
  parent.layout(true);

  // Then
  EXPECT_TRUE(ended);
  EXPECT_EQ(first_layouts, 1);
  EXPECT_EQ(last_layouts, 1);
  EXPECT_EQ(parent.count_children(), 2);
}

// A view whose first do_layout() takes it out of its parent, into \a keeps;
// it counts its do_layout() and layout_changed() calls.
class LeavesWhenLaidOut : public View {
 public:
  LeavesWhenLaidOut(std::unique_ptr<View>* keeps, int* laid_out, int* changed)
      : View("leaves"), keeps_(keeps), laid_out_(laid_out), changed_(changed) {}

  void layout_changed() override { (*changed_)++; }

 protected:
  void do_layout() override {
    (*laid_out_)++;
    if (!left_ && parent() != nullptr) {
      left_ = true;
      *keeps_ = remove_self();
    }
  }

 private:
  std::unique_ptr<View>* keeps_;
  int* laid_out_;
  int* changed_;
  bool left_ = false;
};

TEST(ViewTest, AViewTakenOutInDoLayoutHearsNoLayoutChanged) {
  // What is tested: A parent without a layout, with the children "first", a
  // view with a child of its own whose do_layout() takes it out of the
  // parent and keeps it, and "last"; layout(true). Then the kept view is
  // added again and the parent is laid out once more.
  // Success criteria: In the first pass the view hears do_layout() once and
  // no layout_changed(), and neither does its child; "first" and "last" are
  // laid out once. In the second pass the view, which stays this time, hears
  // do_layout() and layout_changed() once each, and its child
  // layout_changed().
  // Why it matters: A view that a hook took out of its parent gets no
  // further hook of that walk (View's class block, "Hooks and the tree"); the
  // layout pass told only a destroyed view from one that goes on, so a view
  // that was taken out and kept still heard layout_changed() for a layout it
  // was no part of any more. What the pass set in the view for its time must
  // not stay either, or the view is never laid out again.
  //
  // Given
  View parent("parent");
  int first_layouts = 0;
  int last_layouts = 0;
  int inner_layouts = 0;
  int laid_out = 0;
  int changed = 0;
  std::unique_ptr<View> kept;
  parent.add_child(std::make_unique<CountsLayouts>("first", first_layouts));
  View* leaves = parent.add_child(
      std::make_unique<LeavesWhenLaidOut>(&kept, &laid_out, &changed));
  leaves->add_child(std::make_unique<CountsLayouts>("inner", inner_layouts));
  parent.add_child(std::make_unique<CountsLayouts>("last", last_layouts));

  // When
  parent.layout(true);
  const int laid_out_first = laid_out;
  const int changed_first = changed;
  const int inner_first = inner_layouts;
  const int first_first = first_layouts;
  const int last_first = last_layouts;
  const bool was_kept = kept.get() == leaves && leaves->parent() == nullptr;
  if (kept != nullptr) {
    parent.add_child(std::move(kept));
  }
  parent.layout(true);

  // Then
  EXPECT_TRUE(was_kept);
  EXPECT_EQ(laid_out_first, 1);
  EXPECT_EQ(changed_first, 0);
  EXPECT_EQ(inner_first, 0);
  EXPECT_EQ(first_first, 1);
  EXPECT_EQ(last_first, 1);
  EXPECT_EQ(laid_out, 2);
  EXPECT_EQ(changed, 1);
  EXPECT_EQ(inner_layouts, 1);
}

TEST(ViewTest, AViewMayEndItselfWhenItsLayoutIsInvalidated) {
  // What is tested: Three children of a parent, each of which removes and
  // destroys itself in layout_invalidated() while it has a parent: one is
  // given a layout with set_layout(), one with a layout and a valid size gets
  // a child through add_child(), and one with a layout and a valid size gets
  // a new view through its layout's add_view().
  // Success criteria: No destroyed view or layout is touched (the address
  // sanitizer tells). All three are destroyed, the three calls return
  // nullptr, and the parent has no children left.
  // Why it matters: The class block lets layout_invalidated() destroy its
  // own view. set_layout() and add_child() end with invalidate_layout() and
  // read the view's layout afterwards, and the layout's add_view() went on
  // with the layout of the destroyed view (a heap use after free).
  //
  // Given
  View parent({0, 0, 100, 100}, "parent");
  bool ended_in_set_layout = false;
  bool ended_in_add_child = false;
  bool ended_in_add_view = false;
  // the hook ends a view only while it has a parent, so the layouts of the
  // second and the third view are set before they are added
  auto ends_in_add_child = std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::layout_invalidated, gfx::Rect{0, 0, 10, 10},
      follow_left_top, &ended_in_add_child);
  (void)ends_in_add_child->set_layout(
      std::make_unique<ngui::test::StackLayout>());
  auto ends_in_add_view = std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::layout_invalidated, gfx::Rect{0, 0, 10, 10},
      follow_left_top, &ended_in_add_view);
  layout::Layout* layout_of_third =
      ends_in_add_view->set_layout(std::make_unique<ngui::test::StackLayout>());
  View* first = parent.add_child(std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::layout_invalidated, gfx::Rect{0, 0, 10, 10},
      follow_left_top, &ended_in_set_layout));
  View* second = parent.add_child(std::move(ends_in_add_child));
  View* third = parent.add_child(std::move(ends_in_add_view));
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(third, nullptr);
  ASSERT_NE(layout_of_third, nullptr);
  second->reset_layout_invalidation();
  third->reset_layout_invalidation();

  // When
  layout::Layout* const set =
      first->set_layout(std::make_unique<ngui::test::StackLayout>());
  View* const added = second->add_child(std::make_unique<View>("inner"));
  layout::LayoutItem* const item =
      layout_of_third->add_view(std::make_unique<View>("inner"));

  // Then
  EXPECT_TRUE(ended_in_set_layout);
  EXPECT_TRUE(ended_in_add_child);
  EXPECT_TRUE(ended_in_add_view);
  EXPECT_EQ(set, nullptr);
  EXPECT_EQ(added, nullptr);
  EXPECT_EQ(item, nullptr);
  EXPECT_EQ(parent.count_children(), 0);
}

// A view that takes itself out of its parent in draw() and goes to \a keeps;
// it counts its draw_after_children().
class LeavesWhenDrawn : public View {
 public:
  LeavesWhenDrawn(std::unique_ptr<View>* keeps, int* after_children)
      : View(gfx::Rect{10, 0, 40, 30}, "leaves", follow_left_top,
             ViewFlags(ViewFlag::will_draw) | ViewFlag::draw_on_children),
        keeps_(keeps),
        after_children_(after_children) {}

  void draw(look::DrawContext& /*context*/) override {
    if (parent() != nullptr) {
      *keeps_ = remove_self();
    }
  }

  void draw_after_children(look::DrawContext& /*context*/) override {
    ++*after_children_;
  }

 private:
  std::unique_ptr<View>* keeps_;
  int* after_children_;
};

TEST(ViewTest, AViewTakenOutInDrawHearsNoMoreOfTheWalk) {
  // What is tested: record_tree() of a parent with the children "first", a
  // view with a child of its own and draw_on_children that takes itself out
  // of the parent in draw() and keeps itself, and "last".
  // Success criteria: The view was kept and has no parent; it heard no
  // draw_after_children() and its child was not drawn; "first" and "last"
  // were drawn once.
  // Why it matters: A view that a hook took out of its parent gets no
  // further hook of that walk (View's class block, "Hooks and the tree"). The
  // drawing walk only asked whether the view was destroyed, so one that lived
  // on still had its children drawn and heard draw_after_children(), outside
  // the tree it was drawn for.
  //
  // Given
  const Environment environment;
  View parent({0, 0, 100, 100}, "parent");
  std::unique_ptr<View> kept;
  int after_children = 0;
  auto* first = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 10, 10}, "first")));
  View* leaves = parent.add_child(
      std::make_unique<LeavesWhenDrawn>(&kept, &after_children));
  auto* inner = dynamic_cast<Probe*>(leaves->add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 5, 5}, "inner")));
  auto* last = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{40, 0, 50, 10}, "last")));
  ASSERT_NE(inner, nullptr);

  // When
  (void)parent.record_tree(environment.environment);

  // Then
  EXPECT_EQ(kept.get(), leaves);
  EXPECT_EQ(leaves->parent(), nullptr);
  EXPECT_EQ(after_children, 0);
  EXPECT_EQ(inner->draws, 0);
  EXPECT_EQ(first->draws, 1);
  EXPECT_EQ(last->draws, 1);
  EXPECT_EQ(parent.count_children(), 2);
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
  View* child =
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
  View* child = view.add_child(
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
  View* left_top =
      parent.add_child(std::make_unique<View>(frame, "lt", follow_left_top));
  View* right_bottom = parent.add_child(
      std::make_unique<View>(frame, "rb",
                             ResizingMode{.horizontal = HorizontalFollow::right,
                                          .vertical = VerticalFollow::bottom}));
  View* all =
      parent.add_child(std::make_unique<View>(frame, "all", follow_all));
  View* center = parent.add_child(std::make_unique<View>(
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
  (void)message.add_int32("modifiers",
                          static_cast<std::int32_t>(modifiers.raw()));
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
  EXPECT_EQ(focus.error().code, ErrorCode::not_supported);
  EXPECT_EQ(item.error().code, ErrorCode::not_supported);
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
