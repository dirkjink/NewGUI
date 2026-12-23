/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What the hooks of a TextView may do while it edits its text: put in or take
// out another text than asked for, and end the view when its layout or its
// container's frame changes.

#include "api/text_view_fixed.hpp"
#include "api/text_view_window.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;
using namespace ngui::test::text_view_api;
using ngui::test::text_view::composition;

// A text view whose insert_text() puts every text in twice.
class Doubling : public widgets::TextView {
 public:
  using TextView::TextView;

 protected:
  void insert_text(std::string_view text, std::int32_t offset,
                   const widgets::TextRunArray* runs) override {
    TextView::insert_text(std::string(text) + std::string(text), offset, runs);
  }
};

TEST(TextViewHookTest, TheCaretFollowsWhatTheInsertHookPutIn) {
  // What is tested: A text view whose insert_text() puts each text in twice,
  //   with "ab" set: "x" typed at the end, undone, redone and undone; then "y"
  //   composed by an input method and the composition stopped with no text.
  // Success criteria: Typing gives "xx" behind the text with the caret after
  //   both; undo takes out both. Redo puts "xx" in through the hook, which
  //   doubles it too, and the next undo takes out all of that. The
  //   composition takes out all it had put in.
  // Why it matters: An override may put in more or less than asked for. The
  //   caret, the undo step and the composition counted the text asked for:
  //   the caret stood inside the text and undo left a part of it (defect
  //   analysis 2026-12-21T19-10-20, findings 1 and 9).
  //
  // Given
  const FixedText fixed;
  Doubling view({0, 0, 200, 100}, "view", {0, 0, 200, 100});
  view.set_text("ab");
  const std::string before(view.text());
  view.select(view.text_length(), view.text_length());

  // When
  view.key_down("x");
  const std::string typed(view.text());
  const std::pair<std::int32_t, std::int32_t> caret = selection(view);
  view.undo(nullptr);
  const std::string undone(view.text());
  view.undo(nullptr);
  const std::string redone(view.text());
  view.undo(nullptr);
  const std::string undone_again(view.text());
  Message composing = composition("y");
  view.message_received(&composing);
  const std::string composed(view.text());
  Message stopped = composition("");
  view.message_received(&stopped);
  const std::string ended(view.text());

  // Then
  EXPECT_EQ(typed, before + "xx");
  EXPECT_EQ(caret.first, static_cast<std::int32_t>(typed.size()));
  EXPECT_EQ(caret.second, caret.first);
  EXPECT_EQ(undone, before);
  EXPECT_EQ(redone, before + "xxxx");
  EXPECT_EQ(undone_again, before);
  EXPECT_EQ(composed, before + "yy");
  EXPECT_EQ(ended, before);
}

// A text view that destroys itself in layout_invalidated(), once armed.
class Ending : public widgets::TextView {
 public:
  explicit Ending(bool* ended)
      : TextView({0, 0, 200, 100}, "ends", {0, 0, 200, 100}), ended_(ended) {}

  ~Ending() override { *ended_ = true; }
  Ending(const Ending&) = delete;
  Ending& operator=(const Ending&) = delete;
  Ending(Ending&&) = delete;
  Ending& operator=(Ending&&) = delete;

  bool armed = false;

 protected:
  void layout_invalidated(bool descendants) override {
    TextView::layout_invalidated(descendants);
    if (armed && parent() != nullptr) {
      // destroys this view: no member is used afterwards
      (void)remove_self();
    }
  }

 private:
  bool* ended_;
};

TEST(TextViewHookTest, AViewMayEndWhenASettingInvalidatesItsLayout) {
  // What is tested: Text views that destroy themselves in
  //   layout_invalidated(): new insets, no word wrap, a larger font, a text
  //   typed, an insertion and typing shown as bullets, each with a view of
  //   its own.
  // Success criteria: No destroyed view is touched (the address sanitizer
  //   tells); those whose layout was invalidated are destroyed: at least by
  //   the insets, the wrap and the font.
  // Why it matters: layout_invalidated() is a hook that may end its view
  //   (ADR-150); the setters went on to lay the text out and draw the caret
  //   (defect analysis 2026-12-21T19-10-20, finding 3).
  //
  // Given
  const FixedText fixed;
  const auto ends = [](const std::function<void(widgets::TextView&)>& change) {
    View parent("parent");
    bool ended = false;
    auto* view = dynamic_cast<Ending*>(
        parent.add_child(std::make_unique<Ending>(&ended)));
    view->set_stylable(true);
    view->set_text("one two");
    view->select(0, 3);
    parent.layout(true);
    view->armed = true;
    change(*view);
    return ended;
  };
  text::Font large = text::Font::plain();
  large.set_size(30);

  // When
  const bool insets =
      ends([](widgets::TextView& view) { view.set_insets(9, 9, 9, 9); });
  const bool wrap =
      ends([](widgets::TextView& view) { view.set_word_wrap(false); });
  const bool font = ends([&large](widgets::TextView& view) {
    view.set_font_and_color(0, 3, &large);
  });
  (void)ends([](widgets::TextView& view) { view.key_down("x"); });
  (void)ends([](widgets::TextView& view) { view.insert("three"); });
  (void)ends([](widgets::TextView& view) { view.hide_typing(true); });

  // Then
  EXPECT_TRUE(insets);
  EXPECT_TRUE(wrap);
  EXPECT_TRUE(font);
}

// A container that destroys itself, with the text view in it, when its size
// changes, once armed.
class EndingContainer : public View {
 public:
  explicit EndingContainer(bool* ended)
      : View(gfx::Rect{0, 0, 40, 40}, "container", follow_left_top,
             ViewFlag::frame_events),
        ended_(ended) {}

  ~EndingContainer() override { *ended_ = true; }
  EndingContainer(const EndingContainer&) = delete;
  EndingContainer& operator=(const EndingContainer&) = delete;
  EndingContainer(EndingContainer&&) = delete;
  EndingContainer& operator=(EndingContainer&&) = delete;

  void frame_resized(float /*width*/, float /*height*/) override {
    if (armed && parent() != nullptr) {
      // destroys this view: no member is used afterwards
      (void)remove_self();
    }
  }

  bool armed = false;

 private:
  bool* ended_;
};

TEST(TextViewHookTest, AContainerMayEndWhenItFollowsTheText) {
  // What is tested: A text view that resizes its container with its text
  //   (make_resizable()); the container's frame_resized() destroys it, with
  //   the text view in it, as text is typed.
  // Success criteria: Both are destroyed and not touched afterwards (the
  //   address sanitizer tells).
  // Why it matters: The container's hooks run while the text is laid out;
  //   the text view went on placing its text and scrolling (defect analysis
  //   2026-12-21T19-10-20, finding 4).
  //
  // Given
  const FixedText fixed;
  // only a view in a window resizes its container
  const Window window({0, 0, 400, 100}, "container");
  View* parent = window.root_view();
  bool ended = false;
  auto* container = dynamic_cast<EndingContainer*>(
      parent->add_child(std::make_unique<EndingContainer>(&ended)));
  auto* view = dynamic_cast<widgets::TextView*>(
      container->add_child(std::make_unique<widgets::TextView>(
          gfx::Rect{0, 0, 40, 40}, "text", gfx::Rect{0, 0, 40, 40})));
  view->set_word_wrap(false);
  view->make_resizable(true, container);
  container->armed = true;

  // When
  view->insert("a text wider than the container");

  // Then
  EXPECT_TRUE(ended);
  EXPECT_EQ(parent->count_children(), 0);
}

TEST(TextViewHookTest, AContainerMayEndAsACompositionEnds) {
  // What is tested: A text view that resizes its container with its text, in
  //   which an input method composes a wide text; the composition is stopped,
  //   which takes its text out, and the container's frame_resized() destroys
  //   it.
  // Success criteria: Both are destroyed and not touched afterwards (the
  //   address sanitizer tells).
  // Why it matters: The text view dropped its composition after the hook had
  //   destroyed it (defect analysis 2026-12-23T20-33-14, finding 13).
  //
  // Given
  const FixedText fixed;
  const Window window({0, 0, 400, 100}, "container");
  View* parent = window.root_view();
  bool ended = false;
  auto* container = dynamic_cast<EndingContainer*>(
      parent->add_child(std::make_unique<EndingContainer>(&ended)));
  auto* view = dynamic_cast<widgets::TextView*>(
      container->add_child(std::make_unique<widgets::TextView>(
          gfx::Rect{0, 0, 40, 40}, "text", gfx::Rect{0, 0, 40, 40})));
  view->set_word_wrap(false);
  view->make_resizable(true, container);
  Message composing(msg_input_method_event);
  (void)composing.add_int32("be:opcode", input_method_changed);
  (void)composing.add_string("be:string", "a text wider than the container");
  Message stopped(msg_input_method_event);
  (void)stopped.add_int32("be:opcode", input_method_stopped);
  view->message_received(&composing);
  container->armed = true;

  // When
  view->message_received(&stopped);

  // Then
  EXPECT_TRUE(ended);
  EXPECT_EQ(parent->count_children(), 0);
}

}  // namespace
