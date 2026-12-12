/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/view.hpp>

#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// A view that counts its Draw() calls and fills a red square, and records
// its frame events.
class Probe : public BView {
 public:
  Probe(gfx::Rect frame, std::string_view name,
        BResizingMode mode = kFollowLeftTop,
        BViewFlags flags = BViewFlag::WillDraw)
      : BView(frame, name, mode, flags) {}

  ~Probe() override {
    if (destroyed != nullptr) {
      *destroyed = true;
    }
  }

  void Draw(look::DrawContext& context) override {
    draws++;
    context.canvas.fill_rect({1, 1, 3, 3}, gfx::Paint{.color = {1, 0, 0, 1}});
  }

  void DrawAfterChildren(look::DrawContext& context) override {
    context.canvas.stroke_rect(Bounds(), gfx::Paint{.color = {0, 0, 1, 1}});
  }

  void FrameMoved(gfx::Point where) override {
    events.push_back("moved " + std::to_string(static_cast<int>(where.x)) +
                     "," + std::to_string(static_cast<int>(where.y)));
  }

  void FrameResized(float width, float height) override {
    events.push_back("resized " + std::to_string(static_cast<int>(width)) +
                     "x" + std::to_string(static_cast<int>(height)));
  }

  int draws = 0;
  bool* destroyed = nullptr;
  std::vector<std::string> events;
};

struct Environment {
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  const DrawEnvironment environment{caps, look::Palette::get_default(), text,
                                    1};
};

TEST(ViewTest, ChildrenAreOwnedByTheirParent) {
  // What is tested: AddChild() at the end and before a sibling,
  // RemoveChild(), RemoveSelf(), the sibling and index queries, FindView(),
  // and the destruction of a parent with children.
  // Success criteria: The order of the children follows the insertions;
  // removing gives the child back as std::unique_ptr without a parent;
  // FindView() searches depth first; destroying the parent destroys its
  // children; adding before a view that is no child fails.
  // Why it matters: The view tree is the backbone of a window (G8); its
  // ownership is explicit (CONVENTION.md, section N2.3) where Haiku deletes
  // children in the parent's destructor.
  //
  // Given
  auto root = std::make_unique<BView>(gfx::Rect{0, 0, 100, 100}, "root");
  BView* a =
      root->AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 10, 10}, "a"));
  BView* c =
      root->AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 10, 10}, "c"));
  BView* b =
      root->AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 10, 10}, "b"), c);
  auto* deep = static_cast<Probe*>(
      b->AddChild(std::make_unique<Probe>(gfx::Rect{1, 1, 2, 2}, "deep")));
  bool deepDestroyed = false;
  deep->destroyed = &deepDestroyed;
  BView outsider({0, 0, 1, 1}, "outsider");

  // When / Then
  EXPECT_EQ(root->CountChildren(), 3);
  EXPECT_EQ(root->ChildAt(0), a);
  EXPECT_EQ(root->ChildAt(1), b);
  EXPECT_EQ(root->ChildAt(2), c);
  EXPECT_EQ(root->ChildAt(3), nullptr);
  EXPECT_EQ(a->NextSibling(), b);
  EXPECT_EQ(c->PreviousSibling(), b);
  EXPECT_EQ(a->PreviousSibling(), nullptr);
  EXPECT_EQ(root->FindView("deep"), deep);
  EXPECT_EQ(root->FindView("root"), root.get());
  EXPECT_EQ(root->FindView("none"), nullptr);
  EXPECT_EQ(deep->Parent(), b);
  EXPECT_EQ(root->AddChild(std::make_unique<BView>("x"), &outsider), nullptr);
  EXPECT_EQ(root->AddChild(std::unique_ptr<BView>()), nullptr);

  std::unique_ptr<BView> removed = root->RemoveChild(a);
  EXPECT_EQ(removed.get(), a);
  EXPECT_EQ(a->Parent(), nullptr);
  EXPECT_EQ(root->RemoveChild(a), nullptr);
  std::unique_ptr<BView> self = c->RemoveSelf();
  EXPECT_EQ(self.get(), c);
  EXPECT_EQ(root->CountChildren(), 1);
  EXPECT_EQ(outsider.RemoveSelf(), nullptr);

  root.reset();
  EXPECT_TRUE(deepDestroyed);
}

// A view that counts its AttachedToWindow() calls.
class AttachCounter : public BView {
 public:
  AttachCounter() : BView(gfx::Rect{0, 0, 10, 10}, "counter") {}

  void AttachedToWindow() override { attached++; }

  int attached = 0;
};

// A view that adds a child and a sibling in AttachedToWindow(), as Haiku
// programs build their views.
class BuildsWhenAttached : public BView {
 public:
  BuildsWhenAttached() : BView(gfx::Rect{0, 0, 50, 50}, "builder") {}

  void AttachedToWindow() override {
    child = static_cast<AttachCounter*>(
        AddChild(std::make_unique<AttachCounter>()));
    sibling = static_cast<AttachCounter*>(
        Parent()->AddChild(std::make_unique<AttachCounter>()));
  }

  AttachCounter* child = nullptr;
  AttachCounter* sibling = nullptr;
};

TEST(ViewTest, AChildAddedInAttachedToWindowIsAttachedOnce) {
  // What is tested: A view that adds a child to itself and a sibling to
  // its parent in AttachedToWindow() is added to a window.
  // Success criteria: The child and the sibling are attached once each.
  // Why it matters: The window is set before the hook runs, so the child
  // is attached when it is added; attaching the children afterwards did
  // it a second time (Haiku skips attached children), and the sibling
  // changed the list being walked.
  //
  // Given
  BWindow window({0, 0, 200, 100}, "attach", BWindowLook::Titled);
  auto parent = std::make_unique<BView>(gfx::Rect{0, 0, 100, 100}, "parent");
  auto* raw = static_cast<BuildsWhenAttached*>(
      parent->AddChild(std::make_unique<BuildsWhenAttached>()));

  // When
  window.AddChild(std::move(parent));

  // Then
  ASSERT_NE(raw->child, nullptr);
  ASSERT_NE(raw->sibling, nullptr);
  EXPECT_EQ(raw->child->attached, 1);
  EXPECT_EQ(raw->sibling->attached, 1);
}

// A view whose DetachedFromWindow() checks the tree of its parent and
// removes the sibling \a victim.
class DetachChecker : public BView {
 public:
  DetachChecker(std::string_view name, BView** victim)
      : BView(gfx::Rect{0, 0, 10, 10}, name), fVictim(victim) {}

  void DetachedFromWindow() override {
    parentWhole = Parent() != nullptr;
    for (std::int32_t i = 0; parentWhole && i < Parent()->CountChildren();
         i++) {
      parentWhole = Parent()->ChildAt(i) != nullptr;
    }
    foundSelf = parentWhole && Window()->FindView(name()) == this;
    if (*fVictim != nullptr) {
      removed = (*fVictim)->RemoveSelf();
    }
  }

  bool parentWhole = false;
  bool foundSelf = false;
  std::unique_ptr<BView> removed;

 private:
  BView** fVictim;
};

TEST(ViewTest, ADetachedChildIsInTheTreeDuringItsHooks) {
  // What is tested: In a window, the children S, C and T of a parent; C
  // is removed, and its DetachedFromWindow() checks its parent's children
  // and FindView(), then removes its sibling S.
  // Success criteria: During the hook every child of the parent is there
  // and FindView() finds C. RemoveChild() gives C back; T is the only
  // child left, and S was given to the hook.
  // Why it matters: The child was taken out of its slot before the hooks
  // ran: they met an empty slot (a crash in FindView()), and a sibling
  // removed in a hook made the removal erase the wrong slot.
  //
  // Given
  BWindow window({0, 0, 200, 100}, "detach", BWindowLook::Titled);
  BView* parent = window.AddChild(
      std::make_unique<BView>(gfx::Rect{0, 0, 100, 100}, "parent"));
  BView* victim = nullptr;
  BView* s =
      parent->AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 10, 10}, "S"));
  auto* c = static_cast<DetachChecker*>(
      parent->AddChild(std::make_unique<DetachChecker>("C", &victim)));
  BView* t =
      parent->AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 10, 10}, "T"));
  victim = s;

  // When
  std::unique_ptr<BView> removed = parent->RemoveChild(c);

  // Then
  ASSERT_EQ(removed.get(), c);
  EXPECT_TRUE(c->parentWhole);
  EXPECT_TRUE(c->foundSelf);
  EXPECT_EQ(c->removed.get(), s);
  ASSERT_EQ(parent->CountChildren(), 1);
  EXPECT_EQ(parent->ChildAt(0), t);
}

TEST(ViewTest, RemovingAParentDetachesEveryChild) {
  // What is tested: In a window, a parent P with the children S, C and T;
  // P is removed from the window, and C's DetachedFromWindow() removes its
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
  std::unique_ptr<BView> removed;
  BWindow window({0, 0, 200, 100}, "detach", BWindowLook::Titled);
  BView* parent = window.AddChild(
      std::make_unique<BView>(gfx::Rect{0, 0, 100, 100}, "parent"));
  BView* victim = nullptr;
  BView* s =
      parent->AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 10, 10}, "S"));
  auto* c = static_cast<DetachChecker*>(
      parent->AddChild(std::make_unique<DetachChecker>("C", &victim)));
  BView* t =
      parent->AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 10, 10}, "T"));
  victim = s;

  // When
  removed = window.RemoveChild(parent);

  // Then
  ASSERT_EQ(removed.get(), parent);
  EXPECT_EQ(c->removed.get(), s);
  EXPECT_EQ(s->Window(), nullptr);
  EXPECT_EQ(c->Window(), nullptr);
  EXPECT_EQ(t->Window(), nullptr);
  EXPECT_EQ(window.index_of(t), -1);
}

// A view whose first FrameResized() changes its siblings: it removes the one
// named "victim" and adds eight new ones.
class SiblingChanger : public BView {
 public:
  explicit SiblingChanger(gfx::Rect frame)
      : BView(frame, "changer", kFollowAll, BViewFlag::FrameEvents) {}

  void FrameResized(float /* width*/, float /* height*/) override {
    if (changed_) {
      return;
    }
    changed_ = true;
    if (BView* found = Parent()->FindView("victim")) {
      removed = found->RemoveSelf();
    }
    for (int i = 0; i < 8; i++) {
      Parent()->AddChild(
          std::make_unique<BView>(gfx::Rect{0, 0, 10, 10}, "added"));
    }
  }

  std::unique_ptr<BView> removed;

 private:
  bool changed_ = false;
};

TEST(ViewTest, AFrameHookMayChangeTheSiblingsThatFollow) {
  // What is tested: A parent of 100 × 100 without a layout, with the
  // children "first", a SiblingChanger, "victim" and "last", all following
  // every side (kFollowAll); the parent grown by 10 × 10, and the changer's
  // FrameResized() removes "victim" and adds eight views of 10 × 10.
  // Success criteria: "first", the changer and "last" grow to 110 × 110
  // once; "victim" is given to the hook unchanged; the added views stay
  // 10 × 10; the parent has eleven children.
  // Why it matters: Finding 13 of the defect analysis of 2026-12-06: the
  // children followed their parent in a range-for over the list that the
  // synchronous frame hooks changed (a heap use after free when the list
  // grew, a null view when it shrank).
  //
  // Given
  BView parent({0, 0, 100, 100}, "parent");
  const gfx::Rect frame{0, 0, 100, 100};
  BView* first =
      parent.AddChild(std::make_unique<BView>(frame, "first", kFollowAll));
  auto* changer = static_cast<SiblingChanger*>(
      parent.AddChild(std::make_unique<SiblingChanger>(frame)));
  BView* victim =
      parent.AddChild(std::make_unique<BView>(frame, "victim", kFollowAll));
  BView* last =
      parent.AddChild(std::make_unique<BView>(frame, "last", kFollowAll));

  // When
  parent.ResizeBy(10, 10);

  // Then
  const gfx::Rect grown{0, 0, 110, 110};
  EXPECT_EQ(first->Frame(), grown);
  EXPECT_EQ(changer->Frame(), grown);
  EXPECT_EQ(last->Frame(), grown);
  ASSERT_EQ(changer->removed.get(), victim);
  EXPECT_EQ(victim->Frame(), frame);
  ASSERT_EQ(parent.CountChildren(), 11);
  for (std::int32_t i = 3; i < parent.CountChildren(); i++) {
    EXPECT_EQ(parent.ChildAt(i)->Frame(), (gfx::Rect{0, 0, 10, 10}));
  }
}

TEST(ViewTest, GeometryIsHalfOpen) {
  // What is tested: Frame() and Bounds() of a view of 100 × 50 at (10, 20),
  // moved, resized and scrolled; the conversions between its coordinates
  // and its parent's; the frame hooks with and without FrameEvents.
  // Success criteria: Bounds() has the frame's size at the scroll
  // position; a point and a rectangle convert there and back; the hooks
  // report the new position and size only with FrameEvents.
  // Why it matters: Every event position and every drawing in a window
  // goes through these coordinates; rectangles are half-open
  // (specification 4.1), unlike Haiku's.
  //
  // Given
  Probe view({10, 20, 110, 70}, "view", kFollowLeftTop,
             BViewFlag::WillDraw | BViewFlag::FrameEvents);
  Probe quiet({0, 0, 10, 10}, "quiet");

  // When / Then
  EXPECT_EQ(view.Bounds(), (gfx::Rect{0, 0, 100, 50}));
  view.MoveBy(5, 5);
  view.MoveTo({0, 0});
  view.ResizeBy(10, 0);
  view.ResizeTo(40, 30);
  EXPECT_EQ(view.events,
            (std::vector<std::string>{"moved 15,25", "moved 0,0",
                                      "resized 110x50", "resized 40x30"}));
  view.MoveTo({10, 20});
  view.ScrollTo({5, 7});
  EXPECT_EQ(view.Frame(), (gfx::Rect{10, 20, 50, 50}));
  EXPECT_EQ(view.Bounds(), (gfx::Rect{5, 7, 45, 37}));
  EXPECT_EQ(view.ConvertToParent(gfx::Point{5, 7}), (gfx::Point{10, 20}));
  EXPECT_EQ(view.ConvertFromParent(gfx::Point{10, 20}), (gfx::Point{5, 7}));
  EXPECT_EQ(view.ConvertToParent(gfx::Rect{5, 7, 15, 17}),
            (gfx::Rect{10, 20, 20, 30}));
  EXPECT_EQ(view.ConvertFromParent(gfx::Rect{10, 20, 20, 30}),
            (gfx::Rect{5, 7, 15, 17}));

  quiet.MoveBy(1, 1);
  quiet.ResizeBy(1, 1);
  EXPECT_TRUE(quiet.events.empty());
}

TEST(ViewTest, ChildrenFollowTheirResizingModes) {
  // What is tested: A parent of 100 × 100 with children in each resizing
  // mode, the parent grown by 10 × 21.
  // Success criteria: Left/Top keeps the frame; Right/Bottom moves by the
  // change; LeftRight/TopBottom grows by it; Center moves by half of it,
  // truncated to whole pixels as Haiku does (21 → 10).
  // Why it matters: Views without a layout keep their place this way when
  // a window is resized (Haiku's B_FOLLOW_* modes).
  //
  // Given
  BView parent({0, 0, 100, 100}, "parent");
  const gfx::Rect frame{10, 10, 30, 30};
  BView* leftTop =
      parent.AddChild(std::make_unique<BView>(frame, "lt", kFollowLeftTop));
  BView* rightBottom = parent.AddChild(std::make_unique<BView>(
      frame, "rb",
      BResizingMode{BHorizontalFollow::Right, BVerticalFollow::Bottom}));
  BView* all =
      parent.AddChild(std::make_unique<BView>(frame, "all", kFollowAll));
  BView* center = parent.AddChild(std::make_unique<BView>(
      frame, "center",
      BResizingMode{BHorizontalFollow::Center, BVerticalFollow::Center}));

  // When
  parent.ResizeBy(10, 21);

  // Then
  EXPECT_EQ(leftTop->Frame(), (gfx::Rect{10, 10, 30, 30}));
  EXPECT_EQ(rightBottom->Frame(), (gfx::Rect{20, 31, 40, 51}));
  EXPECT_EQ(all->Frame(), (gfx::Rect{10, 10, 40, 51}));
  EXPECT_EQ(center->Frame(), (gfx::Rect{15, 20, 35, 40}));
  EXPECT_EQ(parent.Frame(), (gfx::Rect{0, 0, 110, 121}));
}

TEST(ViewTest, HidingNestsAndHidesTheSubtree) {
  // What is tested: Hide() twice and Show() once on a parent, and the
  // recording of a parent with a hidden child.
  // Success criteria: The parent stays hidden until shown as often as
  // hidden; its child counts as hidden through it; a hidden child is left
  // out of the parent's recording.
  // Why it matters: Haiku's nested Hide()/Show() is relied on by views
  // that hide parts of themselves temporarily.
  //
  // Given
  const Environment environment;
  BView parent({0, 0, 20, 20}, "parent");
  BView* child =
      parent.AddChild(std::make_unique<Probe>(gfx::Rect{0, 0, 5, 5}, "child"));

  // When / Then
  parent.Hide();
  parent.Hide();
  parent.Show();
  EXPECT_TRUE(parent.IsHidden());
  EXPECT_TRUE(child->IsHidden());
  parent.Show();
  EXPECT_FALSE(child->IsHidden());
  child->Hide();
  EXPECT_EQ(parent.RecordTree(environment.environment)->op_count(), 1u);
  child->Show();
  EXPECT_EQ(parent.RecordTree(environment.environment)->op_count(), 2u);
}

TEST(ViewTest, RecordingFollowsSection11_4) {
  // What is tested: RecordTree() of a parent with a view color and a
  // transparent, scrolled child that draws, twice, then after the child
  // was invalidated; and a view that draws after its children.
  // Success criteria: The tree's list holds the parent's own list, then
  // the child's, clipped to its frame and placed at frame minus scroll;
  // the child draws only on the first recording and after Invalidate();
  // a transparent view has no background; DrawAfterChildren() comes last.
  // Why it matters: Specification 11.4: each view keeps its list, an
  // invalidation drops only its own, and the window's list is put
  // together from references for every frame.
  //
  // Given
  const Environment environment;
  Probe parent({0, 0, 20, 20}, "parent", kFollowLeftTop,
               BViewFlag::WillDraw | BViewFlag::DrawOnChildren);
  parent.SetViewColor(gfx::Color{0.5f, 0.5f, 0.5f, 1});
  auto* child = static_cast<Probe*>(parent.AddChild(
      std::make_unique<Probe>(gfx::Rect{5, 5, 15, 15}, "child")));
  child->SetViewColor(std::nullopt);
  child->ScrollBy(1, 0);

  // When
  const gfx::DisplayListRef first = parent.RecordTree(environment.environment);
  (void)parent.RecordTree(environment.environment);
  const int drawsBefore = child->draws;
  child->Invalidate();
  EXPECT_FALSE(child->IsValid());
  (void)parent.RecordTree(environment.environment);

  // Then
  EXPECT_EQ(drawsBefore, 1);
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

}  // namespace
