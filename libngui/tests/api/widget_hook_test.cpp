/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What the hooks of the widgets may do (ADR-150): value_changed() that ends
// the scroll bar, make_focus(false) that ends the view about to get the
// focus or the bar whose menus close, a tracking hook that ends its menu bar.
// The hooks of a plain view are in view_hook_test.cpp.

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr gfx::Rect frame = {0, 0, 100, 60};

// Tells \a window that it is active.
void activate(Window& window) {
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
}

// A view that calls a function once when it loses the focus.
class FocusLoser : public View {
 public:
  explicit FocusLoser(std::function<void()> lost = {})
      : View(gfx::Rect{0, 0, 10, 10}, "loser", follow_left_top,
             ViewFlag::navigable),
        lost_(std::move(lost)) {}

  void make_focus(bool focus = true) override {
    View::make_focus(focus);
    if (!focus && lost_) {
      const std::function<void()> once = std::exchange(lost_, nullptr);
      once();
    }
  }

  void on_lost(std::function<void()> lost) { lost_ = std::move(lost); }

 private:
  std::function<void()> lost_;
};

// A scroll bar that destroys itself at the first value from \a limit on.
class EndingScrollBar : public widgets::ScrollBar {
 public:
  EndingScrollBar(float limit, std::atomic<int>* changes)
      : widgets::ScrollBar(gfx::Rect{0, 0, 15, 200}, "bar", nullptr, 0.0F,
                           100.0F, layout::Orientation::vertical),
        limit_(limit),
        changes_(changes) {
    set_steps(1.0F, 10.0F);
    set_proportion(0.25F);
  }

  void value_changed(float new_value) override {
    (*changes_)++;
    if (new_value >= limit_) {
      // the last use of this bar
      remove_self().reset();
    }
  }

 private:
  float limit_;
  std::atomic<int>* changes_;
};

TEST(WidgetHookTest, AScrollBarMayEndInValueChanged) {
  // What is tested: Three bars in an active window whose value_changed()
  // takes the bar out of the window and destroys it: at set_value(), at a
  // press below the thumb, and, held on the lower arrow, at the second value
  // (a repeat, 300 ms later by a clock of the test, in a running window).
  // Success criteria: value_changed() was called once, once and twice; the
  // window has no bar any more; the address sanitizer sees no access to a
  // destroyed bar.
  // Why it matters: An application rebuilds its views when the user scrolls to
  // the end. The press and the repeat went on with the bar after the hook
  // (ADR-150).
  //
  // Given
  ManualClock clock;
  const ScopedDefault<Clock> scoped_clock(&clock);
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 200, 200}, "bars");
  activate(window);
  std::atomic<int> set = 0;
  std::atomic<int> pressed = 0;
  std::atomic<int> repeated = 0;

  // When
  dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<EndingScrollBar>(1.0F, &set)))
      ->set_value(5.0F);
  window.add_child(std::make_unique<EndingScrollBar>(1.0F, &pressed))
      ->mouse_down({7, 150});
  auto owned = std::make_unique<Window>(gfx::Rect{0, 0, 200, 200}, "repeat");
  owned->add_child(std::make_unique<EndingScrollBar>(2.0F, &repeated));
  const Messenger running = *Looper::run(std::move(owned));
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  Message press(msg_mouse_down);
  (void)press.add_point("where", {7, 190});
  (void)press.add_int32("buttons", 1);
  // an answer to a message nobody knows: the ones before it are done
  const auto settle = [&running] {
    Message reply;
    (void)running.send_message(Message(msg_ask), &reply, 5s);
  };
  (void)running.send_message(activated);
  (void)running.send_message(press);
  settle();
  const int before_repeat = repeated;
  for (int i = 0; i < 20; i++) {
    clock.advance(25ms);
    settle();
  }
  (void)running.send_message(msg_quit_requested);
  EXPECT_TRUE(running.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(set, 1);
  EXPECT_EQ(pressed, 1);
  EXPECT_EQ(before_repeat, 1);
  EXPECT_EQ(repeated, 2);
  EXPECT_EQ(window.find_view("bar"), nullptr);
}

std::unique_ptr<widgets::Menu> small_menu() {
  auto menu = std::make_unique<widgets::Menu>("menu");
  (void)menu->add_item(
      std::make_unique<widgets::MenuItem>("One", std::make_unique<Message>(1)));
  return menu;
}

TEST(WidgetHookTest, AViewMayEndWhileItGetsTheFocus) {
  // What is tested: In a window, make_focus() of a text view, a list, a list
  // with columns, a tab view, a menu field, a button, a spinner and a text
  // field, each while a view has the focus whose make_focus(false) destroys
  // the one that is to get it; and a click on such a text view, list and
  // text field.
  // Success criteria: Each is gone afterwards and the window has no focus
  // view; the address sanitizer sees no access to a destroyed view.
  // Why it matters: The old focus view hears first that it loses the focus,
  // and may close the editor that would have got it. The widgets went on
  // with themselves after View::make_focus() (ADR-150).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const std::function<void(View&)> focus = [](View& view) {
    view.make_focus();
  };
  const std::function<void(View&)> click = [](View& view) {
    view.mouse_down({5, 5});
  };
  struct Case {
    std::string_view name;
    std::function<std::unique_ptr<View>()> make;
    std::function<void(View&)> act;
  };
  const auto text_view = [] {
    return std::make_unique<widgets::TextView>(frame, "victim", frame);
  };
  const auto list = [] {
    auto view = std::make_unique<widgets::ListView>(frame, "victim");
    (void)view->add_item(std::make_unique<widgets::StringItem>("One"));
    return view;
  };
  const std::vector<Case> cases = {
      {.name = "text view", .make = text_view, .act = focus},
      {.name = "text view clicked", .make = text_view, .act = click},
      {.name = "list", .make = list, .act = focus},
      {.name = "list clicked", .make = list, .act = click},
      {.name = "columns",
       .make =
           [] {
             return std::make_unique<widgets::ColumnListView>(
                 frame, "victim", follow_left_top,
                 ViewFlag::will_draw | ViewFlag::navigable);
           },
       .act = focus},
      {.name = "tabs",
       .make =
           [] { return std::make_unique<widgets::TabView>(frame, "victim"); },
       .act = focus},
      {.name = "menu field",
       .make =
           [] {
             return std::make_unique<widgets::MenuField>(frame, "victim",
                                                         "Menu:", small_menu());
           },
       .act = focus},
      {.name = "button",
       .make =
           [] {
             return std::make_unique<widgets::Button>(frame, "victim", "OK",
                                                      nullptr);
           },
       .act = focus},
      {.name = "spinner",
       .make =
           [] {
             return std::make_unique<widgets::Spinner>(frame, "victim",
                                                       "Count:", nullptr);
           },
       .act = focus},
      {.name = "text field",
       .make =
           [] {
             return std::make_unique<widgets::TextField>(
                 frame, "victim", "Name:", "Ada", nullptr);
           },
       .act = focus},
      {.name = "text field clicked",
       .make =
           [] {
             return std::make_unique<widgets::TextField>(
                 frame, "victim", "Name:", "Ada", nullptr);
           },
       .act =
           [](View& view) {
             dynamic_cast<widgets::TextField&>(view).text_view()->mouse_down(
                 {5, 5});
           }},
  };

  for (const Case& tested : cases) {
    Window window({0, 0, 200, 200}, "focus");
    activate(window);
    View* victim = window.add_child(tested.make());
    window
        .add_child(std::make_unique<FocusLoser>(
            [&window] { window.find_view("victim")->remove_self().reset(); }))
        ->make_focus();

    // When
    tested.act(*victim);

    // Then
    EXPECT_EQ(window.find_view("victim"), nullptr) << tested.name;
    EXPECT_EQ(window.current_focus(), nullptr) << tested.name;
  }
}

// A running window with a menu bar "bar" (File: One) and a focus view.
// msg_ask is answered with whether the bar is there and how many popups are
// open. In which hook the bar is destroyed: when the focus view loses the
// focus, when the bar loses it, or in the tracking hook of "File".
class EndingBarWindow : public Window {
 public:
  enum class When : std::uint8_t { view_loses, bar_loses, tracked };

  explicit EndingBarWindow(When when) : Window({0, 0, 200, 100}, "bar") {
    struct Bar : widgets::MenuBar {
      using widgets::MenuBar::MenuBar;
      void make_focus(bool focus = true) override {
        widgets::MenuBar::make_focus(focus);
        if (!focus && ends) {
          // the last use of this bar
          remove_self().reset();
        }
      }
      bool ends = false;
    };
    auto bar = std::make_unique<Bar>(gfx::Rect{0, 0, 200, 20}, "bar");
    bar->ends = when == When::bar_loses;
    auto file = std::make_unique<widgets::Menu>("File");
    (void)file->add_item(std::make_unique<widgets::MenuItem>(
        "One", std::make_unique<Message>(1)));
    const auto end_bar = [this] {
      if (View* found = find_view("bar"); found != nullptr) {
        found->remove_self().reset();
      }
    };
    if (when == When::tracked) {
      file->set_tracking_hook([end_bar](widgets::Menu* /*menu*/) {
        end_bar();
        return false;
      });
    }
    (void)bar->add_item(std::move(file));
    add_child(std::move(bar));
    if (when != When::bar_loses) {
      add_child(std::make_unique<FocusLoser>(
                    when == When::view_loses ? std::function<void()>(end_bar)
                                             : std::function<void()>()))
          ->make_focus();
    }
  }

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_bool("bar", find_view("bar") != nullptr);
    (void)reply.add_int32("popups", count_popups());
    (void)message->send_reply(reply);
  }
};

TEST(WidgetHookTest, AMenuBarMayEndWhileItsMenusTakeTheFocusOrAreTracked) {
  // What is tested: Three running windows with the bar "File", opened with
  // Command+Escape and closed with Escape. The bar is destroyed when the
  // focus view loses the focus to it (as the menus open), when the bar gives
  // the focus back (as they close), and in the tracking hook of "File".
  // Success criteria: Each window has no bar and no open menu afterwards and
  // still answers; the address sanitizer sees no access to the destroyed bar
  // or its tracking.
  // Why it matters: The tracking belongs to the bar and went on after these
  // hooks (ADR-150).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  using When = EndingBarWindow::When;
  for (const When when : {When::view_loses, When::bar_loses, When::tracked}) {
    const Messenger window =
        *Looper::run(std::make_unique<EndingBarWindow>(when));

    // When
    for (const ModifierFlags modifiers :
         {ModifierFlags(Modifier::command), ModifierFlags()}) {
      Message key(msg_key_down);
      (void)key.add_string("bytes", std::string(1, keys::escape));
      (void)add_modifiers(key, modifiers);
      EXPECT_TRUE(window.send_message(key).has_value());
    }
    Message reply;
    // twice: a tracking hook is polled between messages
    (void)window.send_message(Message(msg_ask), &reply, 5s);
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (reply.get_bool("bar", true) &&
           std::chrono::steady_clock::now() < end) {
      (void)window.send_message(Message(msg_ask), &reply, 5s);
    }
    (void)window.send_message(msg_quit_requested);
    EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

    // Then
    EXPECT_FALSE(reply.get_bool("bar", true)) << static_cast<int>(when);
    EXPECT_EQ(reply.get_int32("popups", -1), 0) << static_cast<int>(when);
  }
}

// A scroll bar that calls a function once when its value changes.
class HookedScrollBar : public widgets::ScrollBar {
 public:
  HookedScrollBar(View* target, layout::Orientation orientation)
      : widgets::ScrollBar(gfx::Rect{100, 0, 115, 50}, "bar", target, 0.0F,
                           0.0F, orientation) {}

  void value_changed(float new_value) override {
    widgets::ScrollBar::value_changed(new_value);
    if (on_change) {
      const std::function<void()> once = std::exchange(on_change, nullptr);
      once();
    }
  }

  std::function<void()> on_change;
};

TEST(WidgetHookTest, AScrollBarMayEndWhenItsContentShrinks) {
  // What is tested: In a window, a list with a vertical and one with a
  // horizontal scroll bar and a text view with a vertical one, each scrolled
  // to its end; then all but one item are removed and the text is set to one
  // line. value_changed() of each bar destroys the bar.
  // Success criteria: No bar is left; the address sanitizer sees no access to
  // a destroyed bar.
  // Why it matters: A smaller range moves the bar's value, and its hook runs
  // inside the view's own update, which went on setting the proportion and the
  // steps (defect analysis 2026-12-23T20-33-14, finding 3).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 200}, "shrinking");
  const auto add_bar = [&window](View* target,
                                 layout::Orientation orientation) {
    return dynamic_cast<HookedScrollBar*>(window.add_child(
        std::make_unique<HookedScrollBar>(target, orientation)));
  };
  const auto ends = [](HookedScrollBar* bar, float value) {
    bar->set_value(value);
    EXPECT_GT(bar->value(), 0);
    bar->on_change = [bar] { bar->remove_self().reset(); };
  };
  auto* tall = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "tall")));
  HookedScrollBar* tall_bar = add_bar(tall, layout::Orientation::vertical);
  auto* wide = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 60, 100, 110}, "wide")));
  HookedScrollBar* wide_bar = add_bar(wide, layout::Orientation::horizontal);
  for (int i = 0; i < 10; i++) {
    tall->add_item(std::make_unique<widgets::StringItem>("item"));
    wide->add_item(std::make_unique<widgets::StringItem>(
        i == 1 ? "an item much wider than the list it is in" : "item"));
  }
  auto* lines = dynamic_cast<widgets::TextView*>(
      window.add_child(std::make_unique<widgets::TextView>(
          gfx::Rect{0, 120, 100, 160}, "lines", gfx::Rect{0, 0, 100, 40})));
  HookedScrollBar* lines_bar = add_bar(lines, layout::Orientation::vertical);
  lines->set_text("1\n2\n3\n4\n5\n6\n7\n8\n9");
  ends(tall_bar, 1000);
  ends(wide_bar, 1000);
  ends(lines_bar, 1000);

  // When
  while (tall->count_items() > 1) {
    (void)tall->remove_item(1);
    (void)wide->remove_item(1);
  }
  lines->set_text("1");

  // Then
  EXPECT_EQ(window.find_view("bar"), nullptr);
  EXPECT_EQ(tall->count_items(), 1);
}

TEST(WidgetHookTest, AListMayBecomeEmptyWhenItsScrollBarMoves) {
  // What is tested: A list of ten items with a vertical scroll bar at its end
  // whose value_changed() empties the list; one item is removed. The same with
  // an outline from which a subtree of eight items is taken.
  // Success criteria: Both lists are empty; the item and the whole subtree, in
  // its order, are the caller's.
  // Why it matters: The list read the height of its first item after the hook
  // (a null pointer), and the outline had taken only a part of the subtree
  // when the hook destroyed the rest (defect analysis 2026-12-23T20-33-14,
  // findings 3 and 12).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 200}, "emptied");
  auto* list = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "list")));
  auto* outline = dynamic_cast<widgets::OutlineListView*>(
      window.add_child(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 60, 100, 110}, "outline")));
  std::vector<std::pair<widgets::ListView*, HookedScrollBar*>> bars;
  for (widgets::ListView* view :
       {list, static_cast<widgets::ListView*>(outline)}) {
    bars.emplace_back(view, dynamic_cast<HookedScrollBar*>(window.add_child(
                                std::make_unique<HookedScrollBar>(
                                    view, layout::Orientation::vertical))));
  }
  for (int i = 0; i < 10; i++) {
    list->add_item(std::make_unique<widgets::StringItem>("item"));
    outline->add_item(std::make_unique<widgets::StringItem>(
        std::to_string(i), i > 1 && i < 9 ? 1U : 0U));
  }
  for (const auto& [view, bar] : bars) {
    bar->set_value(1000);
    ASSERT_GT(bar->value(), 0);
    bar->on_change = [emptied = view] { emptied->make_empty(); };
  }

  // When
  const std::unique_ptr<widgets::ListItem> item = list->remove_item(9);
  const std::vector<std::unique_ptr<widgets::ListItem>> subtree =
      outline->remove_subtree(outline->full_list_item_at(1));

  // Then
  EXPECT_NE(item, nullptr);
  EXPECT_EQ(list->count_items(), 0);
  EXPECT_EQ(outline->full_list_count_items(), 0);
  std::string texts;
  for (const std::unique_ptr<widgets::ListItem>& taken : subtree) {
    const auto* string_item =
        dynamic_cast<const widgets::StringItem*>(taken.get());
    texts += string_item != nullptr ? string_item->text() : "?";
  }
  EXPECT_EQ(texts, "12345678");
}

// A page of a tab view that calls a function once when it comes into the
// window, and another once when it leaves.
class HookedPage : public View {
 public:
  explicit HookedPage(std::string_view name)
      : View(name, ViewFlag::will_draw) {}

  void attached_to_window() override { call(on_attached); }
  void detached_from_window() override { call(on_detached); }

  std::function<void()> on_attached;
  std::function<void()> on_detached;

 private:
  static void call(std::function<void()>& hook) {
    if (hook) {
      const std::function<void()> once = std::exchange(hook, nullptr);
      once();
    }
  }
};

TEST(WidgetHookTest, APageMayEndItsTabViewOrChooseAnotherTab) {
  // What is tested: Tab views with three pages in a window, the first page
  // shown, then the second one selected. The tab view is destroyed when the
  // first page leaves the window or the second one arrives, by select(), as
  // the first tab is removed, and when the tab view itself comes into the
  // window. In one more, the second page selects the third as it arrives, in
  // another it removes its own tab.
  // Success criteria: The destroyed tab views are gone (the address sanitizer
  // sees no access to them). The third tab stays selected, its page alone in
  // the container; the removed tab's page is not, and a tab that is there is
  // selected.
  // Why it matters: The pages' attach and detach hooks may destroy views
  // (ADR-150), as a page that closes its dialog; select() went on with the
  // tab view (defect analysis 2026-12-23T20-33-14, finding 2).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  struct Built {
    std::unique_ptr<widgets::TabView> tabs;
    HookedPage* first;
    HookedPage* second;
  };
  const auto build = [] {
    auto tabs =
        std::make_unique<widgets::TabView>(gfx::Rect{0, 0, 200, 100}, "tabs");
    std::vector<HookedPage*> pages;
    for (const char* name : {"one", "two", "three"}) {
      auto page = std::make_unique<HookedPage>(name);
      pages.push_back(page.get());
      tabs->add_tab(std::move(page));
    }
    return Built{
        .tabs = std::move(tabs), .first = pages[0], .second = pages[1]};
  };
  Window window({0, 0, 300, 200}, "tabs");
  const auto end_tabs = [&window] {
    window.find_view("tabs")->remove_self().reset();
  };
  const auto add = [&window](Built& built) {
    return dynamic_cast<widgets::TabView*>(
        window.add_child(std::move(built.tabs)));
  };

  // When
  Built leaving = build();
  leaving.first->on_detached = end_tabs;
  add(leaving)->select(1);
  const bool after_leaving = window.find_view("tabs") == nullptr;
  Built arriving = build();
  arriving.second->on_attached = end_tabs;
  add(arriving)->select(1);
  const bool after_arriving = window.find_view("tabs") == nullptr;
  Built removing = build();
  removing.second->on_attached = end_tabs;
  const std::unique_ptr<widgets::Tab> removed = add(removing)->remove_tab(0);
  const bool after_removing = window.find_view("tabs") == nullptr;
  Built attaching = build();
  attaching.first->on_attached = end_tabs;
  (void)window.add_child(std::move(attaching.tabs));
  const bool after_attaching = window.find_view("tabs") == nullptr;

  Built choosing = build();
  HookedPage* chooser = choosing.second;
  widgets::TabView* chosen = add(choosing);
  chooser->on_attached = [chosen] { chosen->select(2); };
  chosen->select(1);
  Built dropping = build();
  HookedPage* dropped_page = dropping.second;
  widgets::TabView* dropped = add(dropping);
  std::unique_ptr<widgets::Tab> dropped_tab;
  dropped_page->on_attached = [dropped, &dropped_tab] {
    dropped_tab = dropped->remove_tab(1);
  };
  dropped->select(1);

  // Then
  EXPECT_TRUE(after_leaving);
  EXPECT_TRUE(after_arriving);
  EXPECT_NE(removed, nullptr);
  EXPECT_TRUE(after_removing);
  EXPECT_TRUE(after_attaching);
  EXPECT_EQ(chosen->selection(), 2);
  ASSERT_EQ(chosen->container_view()->count_children(), 1);
  EXPECT_EQ(chosen->container_view()->child_at(0)->name(), "three");
  EXPECT_EQ(dropped->count_tabs(), 2);
  EXPECT_NE(dropped_tab, nullptr);
  EXPECT_EQ(dropped_page->parent(), nullptr);
  ASSERT_NE(dropped->tab_at(dropped->selection()), nullptr);
  EXPECT_TRUE(dropped->tab_at(dropped->selection())->is_selected());
}

TEST(WidgetHookTest, AnOutlineIsScrollableRightWhenItsSelectionChanged) {
  // What is tested: An outline with a scroll bar in a window: "top" with ten
  //   subitems, the last one selected; "top" collapsed. "top" expanded again
  //   and the last subitem selected, then a collapsed item inserted in front
  //   of the subitems, which hides them too.
  // Success criteria: Collapsing and inserting call selection_changed() once
  //   each, which finds the scroll range of the one or two items left, 0.
  // Why it matters: A hook that scrolls to the new selection worked with the
  //   range of the items that were just hidden (ADR-140, defect analysis
  //   2026-12-23T20-33-14, finding 27).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  struct Outline : widgets::OutlineListView {
    using widgets::OutlineListView::OutlineListView;
    void selection_changed() override {
      if (changed) {
        changed();
      }
    }
    std::function<void()> changed;
  };
  Window window({0, 0, 300, 200}, "outline");
  auto* list = dynamic_cast<Outline*>(window.add_child(
      std::make_unique<Outline>(gfx::Rect{0, 0, 100, 50}, "outline")));
  const auto* bar = dynamic_cast<HookedScrollBar*>(window.add_child(
      std::make_unique<HookedScrollBar>(list, layout::Orientation::vertical)));
  list->add_item(std::make_unique<widgets::StringItem>("top"));
  for (int i = 0; i < 10; i++) {
    list->add_item(std::make_unique<widgets::StringItem>("sub", 1));
  }
  list->select(10);
  const float range_before = bar->range().max;
  std::vector<float> ranges;
  const auto record = [bar, &ranges] { ranges.push_back(bar->range().max); };

  // When
  list->changed = record;
  list->collapse(list->item_at(0));
  list->changed = nullptr;
  list->expand(list->item_at(0));
  list->select(10);
  list->changed = record;
  list->add_item(std::make_unique<widgets::StringItem>("closed", 0, false), 1);

  // Then
  EXPECT_GT(range_before, 0);
  EXPECT_EQ(list->count_items(), 2);
  EXPECT_EQ(ranges, (std::vector<float>{0, 0}));
}

}  // namespace
