// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// What the hooks of a View may do to the tree while the view walks it:
// attach and detach hooks that add, take out or end views, and frame,
// layout, invalidation and draw hooks that change the siblings that
// follow or end their own view.

#include "api/view_probe.hpp"
#include "support/stack_layout.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test::view;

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

TEST(ViewHookTest, AChildAddedInAttachedToWindowIsAttachedOnce) {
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
  const auto* raw = dynamic_cast<BuildsWhenAttached*>(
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

TEST(ViewHookTest, AnAttachHookMayTakeItsViewOutOfTheWindow) {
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
  const auto* inner = dynamic_cast<AttachCounter*>(
      a->add_child(std::make_unique<AttachCounter>("inner")));
  const auto* b = dynamic_cast<AttachCounter*>(
      parent->add_child(std::make_unique<AttachCounter>("B")));
  const auto* c = dynamic_cast<AttachCounter*>(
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

TEST(ViewHookTest, AnAttachHookMayEndItsView) {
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

TEST(ViewHookTest, AViewAddedToAnAttachedParentMayEndInItsAttachHook) {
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

TEST(ViewHookTest, AnAttachHookMayRemoveAnEarlierSibling) {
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
  const auto* c = dynamic_cast<RemovesWhenAttached*>(
      parent->add_child(std::make_unique<RemovesWhenAttached>(
          "C", "S", nullptr, &all_attached_calls)));
  const auto* t = dynamic_cast<AttachCounter*>(
      parent->add_child(std::make_unique<AttachCounter>("T")));

  // When
  const View* const added = window.add_child(std::move(parent));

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

TEST(ViewHookTest, ADetachedChildIsInTheTreeDuringItsHooks) {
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

TEST(ViewHookTest, RemovingAParentDetachesEveryChild) {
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
  const auto* c = dynamic_cast<DetachChecker*>(
      parent->add_child(std::make_unique<DetachChecker>("C", &victim)));
  const View* t =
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

TEST(ViewHookTest, AViewMayTakeItselfOutWhileItIsDetached) {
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
  const View* inner =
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

TEST(ViewHookTest, ADetachHookMayEndTheParentThatRemovesItsView) {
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

TEST(ViewHookTest, AFrameHookMayChangeTheSiblingsThatFollow) {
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
  const View* first =
      parent.add_child(std::make_unique<View>(frame, "first", follow_all));
  const auto* changer = dynamic_cast<SiblingChanger*>(
      parent.add_child(std::make_unique<SiblingChanger>(frame)));
  View* victim =
      parent.add_child(std::make_unique<View>(frame, "victim", follow_all));
  const View* last =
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

// A view that always lives in the same storage: one destroyed and one made
// afterwards have the same address.
class RecycledView : public View {
 public:
  using View::View;

  static void* operator new(std::size_t size) {
    alignas(std::max_align_t) static std::array<std::byte, 4096> storage{};
    EXPECT_LE(size, storage.size());
    return storage.data();
  }
  static void operator delete(void* /*pointer*/) {}
};

// A view whose first frame_resized() destroys its sibling "victim" and adds
// "newcomer" where it was: both are RecycledViews.
class ReplacesAtTheSameAddress : public View {
 public:
  explicit ReplacesAtTheSameAddress(gfx::Rect frame)
      : View(frame, "replacer", follow_all, ViewFlag::frame_events) {}

  void frame_resized(float /* width*/, float /* height*/) override {
    if (replaced_) {
      return;
    }
    replaced_ = true;
    if (View* found = parent()->find_view("victim")) {
      victim_address = found;
      found->remove_self().reset();
    }
    newcomer = parent()->add_child(std::make_unique<RecycledView>(
        gfx::Rect{0, 0, 10, 10}, "newcomer", follow_all));
  }

  const View* victim_address = nullptr;
  View* newcomer = nullptr;

 private:
  bool replaced_ = false;
};

TEST(ViewHookTest, AViewMadeWhereADestroyedOneWasIsNotTakenForIt) {
  // What is tested: A parent of 100 × 100 without a layout, with the
  // children "replacer" and "victim", both following every side; the
  // parent grown by 10 × 10, and the replacer's frame_resized() destroys
  // "victim" and adds "newcomer" of 10 × 10, made in the storage "victim"
  // had.
  // Success criteria: "newcomer" has the address "victim" had and stays
  // 10 × 10: the walk over the children does not take it for "victim".
  // Why it matters: ADR-150: a view added during a walk is not visited by
  // it, and views are told apart by their tokens. The walk compared
  // addresses, and a view made at the address of a destroyed one followed
  // the parent as if it had been there.
  //
  // Given
  View parent({0, 0, 100, 100}, "parent");
  const gfx::Rect frame{0, 0, 100, 100};
  const auto* replacer = dynamic_cast<ReplacesAtTheSameAddress*>(
      parent.add_child(std::make_unique<ReplacesAtTheSameAddress>(frame)));
  (void)parent.add_child(
      std::make_unique<RecycledView>(frame, "victim", follow_all));

  // When
  parent.resize_by(10, 10);

  // Then
  ASSERT_NE(replacer->newcomer, nullptr);
  EXPECT_EQ(replacer->newcomer, replacer->victim_address);
  EXPECT_EQ(replacer->newcomer->frame(), (gfx::Rect{0, 0, 10, 10}));
  EXPECT_EQ(replacer->frame(), (gfx::Rect{0, 0, 110, 110}));
}

// A view whose first frame_resized() takes its sibling "moved" out and adds it
// again, as the last child.
class AddsAgain : public View {
 public:
  explicit AddsAgain(gfx::Rect frame)
      : View(frame, "adder", follow_all, ViewFlag::frame_events) {}

  void frame_resized(float /* width*/, float /* height*/) override {
    if (View* found = parent()->find_view("moved"); found != nullptr && !done) {
      done = true;
      (void)parent()->add_child(found->remove_self());
    }
  }

  bool done = false;
};

TEST(ViewHookTest, AViewTakenOutAndAddedAgainIsStillVisited) {
  // What is tested: A parent of 100 × 100 without a layout with the children
  // "adder", "moved" and "last", all following every side; the parent grown by
  // 10 × 10, and the adder's frame_resized() takes "moved" out and adds it
  // again.
  // Success criteria: "moved" is the last child and grew once, to 110 × 110,
  // as the others did.
  // Why it matters: ADR-150: a view that is in the tree when its turn comes is
  // visited, also if a hook reordered the children meanwhile; it would keep
  // its old size otherwise.
  //
  // Given
  View parent({0, 0, 100, 100}, "parent");
  const gfx::Rect frame{0, 0, 100, 100};
  const auto* adder = dynamic_cast<AddsAgain*>(
      parent.add_child(std::make_unique<AddsAgain>(frame)));
  View* moved =
      parent.add_child(std::make_unique<View>(frame, "moved", follow_all));
  const View* last =
      parent.add_child(std::make_unique<View>(frame, "last", follow_all));

  // When
  parent.resize_by(10, 10);

  // Then
  const gfx::Rect grown{0, 0, 110, 110};
  EXPECT_TRUE(adder->done);
  EXPECT_EQ(parent.child_at(2), moved);
  EXPECT_EQ(moved->frame(), grown);
  EXPECT_EQ(last->frame(), grown);
}

// A RecycledView that counts the window_activated() it hears.
class CountsActivations : public RecycledView {
 public:
  using RecycledView::RecycledView;

  void window_activated(bool /*active*/) override { activations++; }

  int activations = 0;
};

// A view whose window_activated() destroys its sibling "victim" and adds
// "newcomer" where it was, once: both are RecycledViews.
class ReplacesWhenActivated : public View {
 public:
  ReplacesWhenActivated() : View(gfx::Rect{0, 0, 10, 10}, "replacer") {}

  void window_activated(bool /*active*/) override {
    if (newcomer != nullptr) {
      return;
    }
    if (View* found = parent()->find_view("victim")) {
      victim_address = found;
      found->remove_self().reset();
    }
    newcomer = dynamic_cast<CountsActivations*>(
        parent()->add_child(std::make_unique<CountsActivations>(
            gfx::Rect{0, 0, 10, 10}, "newcomer")));
  }

  const View* victim_address = nullptr;
  CountsActivations* newcomer = nullptr;
};

TEST(ViewHookTest, AViewMadeWhereADestroyedOneWasDoesNotHearTheWindowsWalk) {
  // What is tested: A window that does not run with the views "replacer"
  // and "victim"; msg_window_activated dispatched to it, and the
  // replacer's window_activated() destroys "victim" and adds "newcomer",
  // made in the storage "victim" had.
  // Success criteria: "newcomer" has the address "victim" had and hears
  // no window_activated() of that message: the walk over the window's
  // views does not take it for "victim".
  // Why it matters: ADR-150: a view added during a walk is not visited by
  // it, and views are told apart by their tokens. The walk looked the
  // views left up among the window's views by their addresses, and a view
  // made at the address of a destroyed one heard the message as if it had
  // been there.
  //
  // Given
  Window window({0, 0, 200, 100}, "Activated");
  const auto* replacer = dynamic_cast<ReplacesWhenActivated*>(
      window.add_child(std::make_unique<ReplacesWhenActivated>()));
  (void)window.add_child(
      std::make_unique<CountsActivations>(gfx::Rect{0, 0, 10, 10}, "victim"));
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", false);

  // When
  window.dispatch_message(&activated, &window);

  // Then
  ASSERT_NE(replacer->newcomer, nullptr);
  EXPECT_EQ(replacer->newcomer, replacer->victim_address);
  EXPECT_EQ(replacer->newcomer->activations, 0);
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

TEST(ViewHookTest, ALayoutHookMayChangeTheSiblingsThatFollow) {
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

TEST(ViewHookTest, ALayoutInvalidatedHookMayChangeTheSiblingsThatFollow) {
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

TEST(ViewHookTest, AViewMayEndItselfWhenItsFontChanges) {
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

TEST(ViewHookTest, ADrawHookMayChangeTheSiblingsThatFollow) {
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
  const auto* first = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 10, 10}, "first")));
  parent.add_child(std::make_unique<ChangesSiblingsWhenDrawn>());
  auto* victim = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 10, 10}, "victim")));
  victim->destroyed = &victim_destroyed;
  int victim_draws = 0;
  victim->counted_draws = &victim_draws;
  const auto* last = dynamic_cast<Probe*>(parent.add_child(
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

TEST(ViewHookTest, AViewMayEndItselfWhileItDraws) {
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

TEST(ViewHookTest, AViewMayEndItselfInAFrameHook) {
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
  const auto* first = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 100, 100}, "first", follow_all,
                              ViewFlag::frame_events)));
  parent.add_child(std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::frame_moved, gfx::Rect{0, 0, 50, 50},
      right_and_height, &ended_when_moved, &seen_when_moved));
  parent.add_child(std::make_unique<EndsItselfIn>(
      EndsItselfIn::Hook::frame_resized, gfx::Rect{0, 0, 50, 50},
      right_and_height, &ended_when_resized, &seen_when_resized));
  const auto* last = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 100, 100}, "last", follow_all,
                              ViewFlag::frame_events)));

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

TEST(ViewHookTest, AViewMayEndItselfWhenALayoutPlacesIt) {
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
  const View* first = stack->add_view(std::make_unique<View>("first"))->view();
  const View* second =
      stack->add_view(std::make_unique<View>("second"))->view();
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

TEST(ViewHookTest, AViewMayEndItselfInLayoutChanged) {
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

TEST(ViewHookTest, AViewTakenOutInDoLayoutHearsNoLayoutChanged) {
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

TEST(ViewHookTest, AViewMayEndItselfWhenItsLayoutIsInvalidated) {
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

TEST(ViewHookTest, AViewTakenOutInDrawHearsNoMoreOfTheWalk) {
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
  const auto* first = dynamic_cast<Probe*>(parent.add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 10, 10}, "first")));
  View* leaves = parent.add_child(
      std::make_unique<LeavesWhenDrawn>(&kept, &after_children));
  auto* inner = dynamic_cast<Probe*>(leaves->add_child(
      std::make_unique<Probe>(gfx::Rect{0, 0, 5, 5}, "inner")));
  const auto* last = dynamic_cast<Probe*>(parent.add_child(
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

}  // namespace
