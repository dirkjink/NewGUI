/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Hooks of a View that are reached on a detour (ADR-150): through a layout and
// its items, a snapshot, the end of a drag, a change of the look. The view
// they end or move must not be used by the call that reached them. The hooks
// that are called directly are in view_hook_test.cpp.

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_default.hpp"
#include "support/stack_layout.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A view that calls a function once in a hook; the function may destroy it.
class HookView : public View {
 public:
  using Action = std::function<void(HookView&)>;

  HookView(std::string_view name, bool* ended, gfx::Rect frame = {0, 0, 50, 50})
      : View(frame, name, follow_left_top, ViewFlag::will_draw),
        ended_(ended) {}

  ~HookView() override {
    if (ended_ != nullptr) {
      *ended_ = true;
    }
  }
  HookView(const HookView&) = delete;
  HookView& operator=(const HookView&) = delete;
  HookView(HookView&&) = delete;
  HookView& operator=(HookView&&) = delete;

  void draw(look::DrawContext& /*context*/) override { run(on_draw); }

  void attached_to_window() override { attached++; }

  void detached_from_window() override { run(on_detached); }

  void mouse_moved(gfx::Point /*where*/, MouseTransit transit,
                   const Message* dragged) override {
    if (transit == MouseTransit::exited && dragged != nullptr) {
      run(on_drag_left);
    }
  }

  bool context_menu_requested(gfx::Point /*where*/) override {
    asked++;
    run(on_context_menu);
    return false;
  }

  Action on_draw;
  Action on_detached;
  Action on_drag_left;
  Action on_context_menu;
  Action on_invalidated;
  int attached = 0;
  int asked = 0;

 protected:
  void layout_invalidated(bool /*descendants*/) override {
    run(on_invalidated);
  }

 private:
  // The last use of this view in a hook.
  void run(Action& action) {
    if (action) {
      const Action once = std::exchange(action, nullptr);
      once(*this);
    }
  }

  bool* ended_;
};

// Destroys the view.
void end(HookView& view) { view.remove_self().reset(); }

HookView* add_hook_view(View& parent, std::string_view name, bool* ended) {
  return dynamic_cast<HookView*>(
      parent.add_child(std::make_unique<HookView>(name, ended)));
}

TEST(ViewIndirectHookTest, AViewMayEndInTheSnapshotOfItsDragImage) {
  // What is tested: drag_message() with a part of the view as the image, in
  // a window with a frame pending, whose draw() destroys the view.
  // Success criteria: The view is destroyed and not touched afterwards (the
  // address sanitizer tells); no drag begins, so no popup has its image.
  // Why it matters: The image is a snapshot, which draws the pending frame
  // first; the drag went on with the view that frame had ended (defect
  // analysis 2026-12-21T19-12-44, finding 1).
  //
  // Given
  Window window({50, 50, 170, 130}, "drag", WindowLook::titled);
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  bool ended = false;
  HookView* view = add_hook_view(*window.root_view(), "ends", &ended);
  view->on_draw = end;

  // When
  view->drag_message(Message(1), gfx::Rect{0, 0, 10, 10});

  // Then
  EXPECT_TRUE(ended);
  EXPECT_EQ(window.count_popups(), 0);
}

TEST(ViewIndirectHookTest, AParentMayEndAViewWithSeveralLayoutItems) {
  // What is tested: A text field with two items, its label's and its text's,
  // in its parent's layout; the field's layout is invalidated, and the
  // parent's layout_invalidated() destroys the field.
  // Success criteria: The field is destroyed; its items, which go with it,
  // are not used afterwards (the address sanitizer tells).
  // Why it matters: Each item's layout is told, and the first one reaches
  // the parent's hook; the loop went on with the item destroyed there
  // (defect analysis 2026-12-21T19-12-44, finding 2).
  //
  // Given
  HookView parent("parent", nullptr);
  layout::Layout* layout = parent.set_layout(std::make_unique<StackLayout>());
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> text_default(&text);
  auto owned =
      std::make_unique<widgets::TextField>("field", "Label", "text", nullptr);
  widgets::TextField* field = owned.get();
  auto label = field->create_label_layout_item();
  auto entry = field->create_text_view_layout_item();
  (void)label->take_view(std::move(owned));
  (void)layout->add_item(std::move(label));
  (void)layout->add_item(std::move(entry));
  ASSERT_EQ(layout->count_items(), 2);
  parent.layout(true);
  parent.on_invalidated = [field](HookView&) { field->remove_self().reset(); };

  // When
  field->invalidate_layout();

  // Then
  EXPECT_EQ(parent.count_children(), 0);
  EXPECT_EQ(layout->count_items(), 0);
}

TEST(ViewIndirectHookTest, AParentMayEndWhileItsLayoutLosesAChild) {
  // What is tested: remove_child() of a child in its parent's layout; the
  // parent's layout_invalidated() destroys the parent.
  // Success criteria: The child is handed back; the parent is destroyed and
  // not touched afterwards (the address sanitizer tells).
  // Why it matters: Taking the child's items out of the layout invalidates
  // it, which reaches the hook; the removal then invalidated the parent once
  // more (defect analysis 2026-12-21T19-12-44, finding 3).
  //
  // Given
  View top("top");
  bool ended = false;
  HookView* parent = add_hook_view(top, "parent", &ended);
  (void)parent->set_layout(std::make_unique<StackLayout>());
  View* child = parent->add_child(std::make_unique<View>("child"));
  parent->layout(true);
  parent->on_invalidated = end;

  // When
  const std::unique_ptr<View> removed = parent->remove_child(child);

  // Then
  EXPECT_EQ(removed.get(), child);
  EXPECT_TRUE(ended);
  EXPECT_EQ(top.count_children(), 0);
}

TEST(ViewIndirectHookTest, ADetachHookMayMoveItsViewToAnotherParent) {
  // What is tested: In a window, a child of "from" that removes itself in
  // detached_from_window() and adds itself to "to"; it is removed from
  // "from".
  // Success criteria: remove_child() hands nothing back; the child is in
  // "to", attached to the window a second time, and one of its handlers.
  // Why it matters: The view is added while it still leaves the window; it
  // stayed in the tree without a window, or was a handler twice (defect
  // analysis 2026-12-21T19-12-44, finding 7).
  //
  // Given
  Window window({0, 0, 200, 100}, "moves", WindowLook::titled);
  View* from = window.add_child(std::make_unique<View>("from"));
  View* to = window.add_child(std::make_unique<View>("to"));
  HookView* child = add_hook_view(*from, "child", nullptr);
  const auto handlers = window.count_handlers();
  child->on_detached = [to](HookView& view) {
    to->add_child(view.remove_self());
  };

  // When
  const std::unique_ptr<View> removed = from->remove_child(child);

  // Then
  EXPECT_EQ(removed, nullptr);
  EXPECT_EQ(from->count_children(), 0);
  EXPECT_EQ(child->parent(), to);
  EXPECT_EQ(child->window(), &window);
  EXPECT_EQ(child->attached, 2);
  EXPECT_EQ(window.count_handlers(), handlers);
}

TEST(ViewIndirectHookTest, AViewMayEndWhenItIsAskedForItsContextMenu) {
  // What is tested: The Menu key with the focus on a child whose
  // context_menu_requested() destroys it and declines.
  // Success criteria: The child is destroyed and not touched afterwards (the
  // address sanitizer tells); its parent is asked next.
  // Why it matters: The way up through the parents read the parent of the
  // view its hook had destroyed (defect analysis 2026-12-21T19-12-44,
  // finding 4).
  //
  // Given
  Window window({0, 0, 200, 100}, "menu", WindowLook::titled);
  HookView* parent = add_hook_view(*window.root_view(), "parent", nullptr);
  bool ended = false;
  HookView* child = add_hook_view(*parent, "child", &ended);
  child->make_focus(true);
  child->on_context_menu = end;
  Message key(msg_key_down);
  (void)key.add_int32("key", keys::menu_key_code);
  (void)key.add_string("bytes", "");

  // When
  window.dispatch_message(&key, &window);

  // Then
  EXPECT_TRUE(ended);
  EXPECT_EQ(parent->asked, 1);
}

TEST(ViewIndirectHookTest, ADrawHookMayReplaceTheBackendDuringASnapshot) {
  // What is tested: snapshot() of a view in a window that never drew a
  // frame; the view's draw() gives the window another backend.
  // Success criteria: The snapshot succeeds with the size of the view; the
  // first backend, destroyed by then, is not used (the address sanitizer
  // tells).
  // Why it matters: The snapshot kept a pointer to the window's backend
  // while it called the draw hooks (defect analysis 2026-12-21T19-12-44,
  // finding 6).
  //
  // Given
  Window window({50, 50, 170, 130}, "backend", WindowLook::titled);
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  HookView* view = add_hook_view(*window.root_view(), "draws", nullptr);
  bool replaced = false;
  view->on_draw = [&](HookView&) {
    replaced = window.use_backend(std::make_unique<PixelBackend>()).has_value();
  };

  // When
  const auto shot = view->snapshot();

  // Then
  EXPECT_TRUE(replaced);
  ASSERT_TRUE(shot.has_value()) << shot.error().message;
  EXPECT_EQ(shot->bounds().width(), 50);
}

TEST(ViewIndirectHookTest, ALayoutHookMayTakeTheMessageOfANewLook) {
  // What is tested: A running window told that the look changed
  // (msg_look_changed), whose view takes the current message in
  // layout_invalidated() and destroys it.
  // Success criteria: The hook took a message, which is not read afterwards
  // (the address sanitizer tells); the window goes on answering.
  // Why it matters: The new look invalidates the layouts before the views
  // hear the message, and that a hook took it was only noticed from then on
  // (defect analysis 2026-12-21T19-12-44, finding 5).
  //
  // Given
  std::atomic<bool> took = false;
  auto owned = std::make_unique<Window>(gfx::Rect{0, 0, 200, 100}, "look",
                                        WindowLook::titled);
  HookView* view = add_hook_view(*owned->root_view(), "takes", nullptr);
  owned->layout(true);
  view->on_invalidated = [&took](HookView& taker) {
    took = taker.window()->detach_current_message() != nullptr;
  };
  const Messenger window = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(window.send_message(Message(msg_look_changed)).has_value());
  Message count(msg_count_properties);
  (void)count.add_specifier("View");
  Message reply;
  const bool answers = window.send_message(count, &reply, 5s).has_value();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_TRUE(took);
  EXPECT_TRUE(answers);
}

TEST(ViewIndirectHookTest, ADragStartedAsAnotherOneEndsGoesOn) {
  // What is tested: A drag with an image over a view; another one started,
  // which ends the first, and the view starts a third as it hears that.
  // Success criteria: One drag image is shown in the end, that of the drag
  // started last.
  // Why it matters: The drag asked for replaced the one the hook had started
  // without ending it, and left its image on the screen (defect analysis
  // 2026-12-21T19-12-44).
  //
  // Given
  Window window({50, 50, 170, 130}, "drags", WindowLook::titled);
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  HookView* view = add_hook_view(*window.root_view(), "drags", nullptr);
  Message moved(msg_mouse_moved);
  (void)moved.add_point("where", {20, 20});
  (void)moved.add_int32("buttons", 1);
  window.dispatch_message(&moved, &window);
  bool heard = false;
  view->on_drag_left = [&heard](HookView& left) {
    heard = true;
    left.drag_message(Message(3), gfx::Rect{0, 0, 30, 30});
  };
  view->drag_message(Message(1), gfx::Rect{0, 0, 10, 10});
  const auto first = window.count_popups();

  // When
  view->drag_message(Message(2), gfx::Rect{0, 0, 20, 20});

  // Then
  EXPECT_EQ(first, 1);
  EXPECT_TRUE(heard);
  ASSERT_EQ(window.count_popups(), 1);
  EXPECT_EQ(window.popup_at(0)->frame().width(), 30);
}

}  // namespace
