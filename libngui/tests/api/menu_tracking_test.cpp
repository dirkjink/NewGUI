/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Menus opened, placed and tracked on the headless platform: where menus and
// submenus go on a small screen, menus that scroll, pop-up menus moved by the
// keyboard and by assistive technology, and the cases in which go() fails.

#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_go = four_char_code("GO  ");
constexpr std::uint32_t msg_go_view = four_char_code("GOVW");

// What a TrackWindow saw, kept beyond it.
struct Log {
  std::mutex lock;
  std::vector<std::string> events;

  void add(std::string event) {
    const std::scoped_lock guard(lock);
    events.push_back(std::move(event));
  }

  std::vector<std::string> all() {
    const std::scoped_lock guard(lock);
    return events;
  }
};

// An item sending \a what (none for 0).
std::unique_ptr<widgets::MenuItem> item(std::string_view label,
                                        std::uint32_t what = 0) {
  return std::make_unique<widgets::MenuItem>(
      label, what == 0 ? nullptr : std::make_unique<Message>(what));
}

// A menu named \a name of \a count items "<prefix> 1", ... sending nothing.
std::unique_ptr<widgets::Menu> numbered(std::string_view name,
                                        std::string_view prefix, int count) {
  auto menu = std::make_unique<widgets::Menu>(name);
  for (int i = 1; i <= count; i++) {
    menu->add_item(item(std::string(prefix) + " " + std::to_string(i)));
  }
  return menu;
}

// A window at \a frame with the menu bar "bar" across its top and a pop-up
// menu that msg_go opens at "where" (sticky with "keep_open"). It notes the
// messages 1 to 99 as "got <what>", the end of go() as "done <label>" or
// "done none" and a failed go() as "go failed". msg_go_view adds a pop-up
// menu as a view and calls its go(), noting "view: <error>".
class TrackWindow : public Window {
 public:
  TrackWindow(gfx::Rect frame, std::shared_ptr<Log> log,
              std::unique_ptr<widgets::MenuBar> bar,
              std::unique_ptr<widgets::PopUpMenu> popup)
      : Window(frame, "Track"), log_(std::move(log)), popup_(std::move(popup)) {
    add_child(std::move(bar));
  }

  [[nodiscard]] widgets::PopUpMenu* popup() const { return popup_.get(); }

  void message_received(Message* message) override {
    if (message->what == msg_go) {
      widgets::PopUpOptions options;
      options.keep_open = message->get_bool("keep_open", false);
      if (message->has_rect("open_rect")) {
        options.click_to_open = message->get_rect("open_rect", {});
      }
      options.auto_invoke = true;
      const auto went = popup_->go(
          message->get_point("where", {0, 0}), options,
          [log = log_](widgets::MenuItem* chosen) {
            log->add(chosen != nullptr ? "done " + std::string(chosen->label())
                                       : "done none");
          });
      if (!went.has_value()) {
        log_->add("go failed");
      }
      return;
    }
    if (message->what == msg_go_view) {
      auto shown = std::make_unique<widgets::PopUpMenu>("shown");
      shown->add_item(item("Shown", 9));
      auto* view =
          dynamic_cast<widgets::PopUpMenu*>(add_child(std::move(shown)));
      const auto went = view->go({70, 70});
      log_->add(went.has_value() ? "view opened"
                                 : "view: " + went.error().message);
      return;
    }
    if (message->what >= 1 && message->what < 100) {
      log_->add("got " + std::to_string(message->what));
      return;
    }
    Window::message_received(message);
  }

 private:
  std::shared_ptr<Log> log_;
  std::unique_ptr<widgets::PopUpMenu> popup_;
};

// A bar 20 high across a window \a width wide, with \a menus.
std::unique_ptr<widgets::MenuBar> bar_of(
    float width, std::vector<std::unique_ptr<widgets::Menu>> menus) {
  auto bar =
      std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, width, 20}, "bar");
  for (auto& menu : menus) {
    bar->add_item(std::move(menu));
  }
  return bar;
}

// A TrackWindow running on the headless platform with a screen of
// \a screen, and the fixed text system.
class Session {
 public:
  Session(gfx::Size screen, gfx::Rect frame,
          std::unique_ptr<widgets::MenuBar> bar,
          std::unique_ptr<widgets::PopUpMenu> popup)
      : app_("application/x-vnd.ngui-menu-tracking-test"), driver_(app_) {
    text::TextSystem::set_default(&text_);
    driver_.platform().set_screen(screen, 1);
    auto window = std::make_unique<TrackWindow>(frame, log_, std::move(bar),
                                                std::move(popup));
    window->show();
    messenger_ = *Looper::run(std::move(window));
    (void)driver_.wait_for_idle();
  }

  ~Session() {
    (void)messenger_.send_message(msg_quit_requested);
    (void)messenger_.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
  }

  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;
  Session(Session&&) = delete;
  Session& operator=(Session&&) = delete;

  Driver& driver() { return driver_; }
  Log& log() { return *log_; }

  // Runs \a work in the window's thread.
  void run(const std::function<void(TrackWindow&)>& work) {
    (void)driver_.window("Track").find("bar").run(
        [&](View& view) { work(*dynamic_cast<TrackWindow*>(view.window())); });
  }

  // The popups of the window, in the order they opened.
  std::vector<HeadlessWindow*> popups() {
    (void)driver_.wait_for_idle();
    std::vector<HeadlessWindow*> popups;
    for (HeadlessWindow* candidate : driver_.platform().windows()) {
      if (candidate->is_popup()) {
        popups.push_back(candidate);
      }
    }
    return popups;
  }

  // The window of the platform.
  HeadlessWindow* main() { return driver_.window("Track").platform_window(); }

  // The middle of the item at \a path on the screen: the bar's items, or
  // the pop-up menu's with \a in_popup.
  gfx::Point middle_of(std::vector<std::string_view> path,
                       bool in_popup = false) {
    gfx::Point middle{-1, -1};
    run([&](TrackWindow& window) {
      widgets::Menu* menu =
          in_popup ? static_cast<widgets::Menu*>(window.popup())
                   : dynamic_cast<widgets::Menu*>(window.find_view("bar"));
      for (std::size_t i = 0; i < path.size() && menu != nullptr; i++) {
        widgets::MenuItem* found = menu->find_item(path[i]);
        if (found == nullptr) {
          return;
        }
        if (i + 1 == path.size()) {
          const gfx::Rect frame = found->frame();
          middle = menu->convert_to_screen(
              {(frame.x0 + frame.x1) / 2, (frame.y0 + frame.y1) / 2});
          return;
        }
        menu = found->submenu();
      }
    });
    return middle;
  }

  // Sends a mouse event at \a screen to the surface under it, the newest
  // popup first; then waits until idle.
  void mouse(std::uint32_t what, gfx::Point screen, std::int32_t buttons) {
    HeadlessWindow* target = main();
    std::vector<HeadlessWindow*> open = popups();
    for (HeadlessWindow* popup : std::views::reverse(open)) {
      const gfx::Rect frame = popup->frame();
      if (screen.x >= frame.x0 && screen.x < frame.x1 && screen.y >= frame.y0 &&
          screen.y < frame.y1) {
        target = popup;
        break;
      }
    }
    const gfx::Rect frame = target->frame();
    Message message(what);
    (void)message.add_point("where",
                            {screen.x - frame.x0, screen.y - frame.y0});
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers", 0);
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    (void)target->send(message);
    (void)driver_.wait_for_idle();
  }

  // A click at \a screen.
  void click(gfx::Point screen) {
    mouse(msg_mouse_moved, screen, 0);
    mouse(msg_mouse_down, screen, 1);
    mouse(msg_mouse_up, screen, 0);
  }

  // Opens the pop-up menu at \a where.
  void go(gfx::Point where, bool keep_open = true) {
    Message message(msg_go);
    (void)message.add_point("where", where);
    (void)message.add_bool("keep_open", keep_open);
    (void)messenger_.send_message(message);
    (void)driver_.wait_for_idle();
  }

  void post(const Message& message) {
    (void)messenger_.send_message(message);
    (void)driver_.wait_for_idle();
  }

  void send(std::uint32_t what) {
    (void)messenger_.send_message(what);
    (void)driver_.wait_for_idle();
  }

  void key(char key) {
    (void)driver_.key(key);
    (void)driver_.wait_for_idle();
  }

  void type(std::string_view text) {
    (void)driver_.type(text);
    (void)driver_.wait_for_idle();
  }

 private:
  const TestEnvironment environment_;
  FixedTextSystem text_;
  Application app_;
  Driver driver_;
  std::shared_ptr<Log> log_ = std::make_shared<Log>();
  Messenger messenger_;
};

// A pop-up menu: One (1), Two (2, disabled), Sub (with Été 3, € 4, 😀 5),
// a separator and Last (6); triggers on.
std::unique_ptr<widgets::PopUpMenu> keyed_popup() {
  auto popup = std::make_unique<widgets::PopUpMenu>("popup", false, false);
  popup->add_item(item("One", 1));
  popup->add_item(item("Two", 2));
  popup->item_at(1)->set_enabled(false);
  auto sub = std::make_unique<widgets::Menu>("Sub");
  sub->add_item(item("\xc3\x89t\xc3\xa9", 3));
  sub->add_item(item("\xe2\x82\xac", 4));
  sub->add_item(item("\xf0\x9f\x98\x80", 5));
  sub->set_triggers_enabled(true);
  popup->add_item(std::move(sub));
  popup->add_item(std::make_unique<widgets::SeparatorItem>());
  popup->add_item(item("Last", 6));
  popup->set_triggers_enabled(true);
  return popup;
}

TEST(MenuTrackingTest, PopUpMenusAreMovedOntoTheScreen) {
  // What is tested: On a screen of 300 × 300, a pop-up menu of three
  // items opened with go() at (290, 290), closed with Escape, and opened
  // at (-30, -20).
  // Success criteria: The first popup ends at the screen's right and
  // bottom edges (its 1 pixel border at 301), the second begins at its
  // left and top edges (the border at -1). Both end without a choice.
  // Why it matters: Haiku moves a menu that would leave the screen back
  // onto it, so that all its items can be reached.
  //
  // Given
  auto popup = std::make_unique<widgets::PopUpMenu>("popup", false, false);
  popup->add_item(item("One", 1));
  popup->add_item(item("Two", 2));
  popup->add_item(item("Three", 3));
  Session session({300, 300}, {0, 0, 300, 300}, bar_of(300, {}),
                  std::move(popup));

  // When
  session.go({290, 290});
  const std::vector<HeadlessWindow*> right_bottom = session.popups();
  ASSERT_EQ(right_bottom.size(), 1U);
  const gfx::Rect first = right_bottom[0]->frame();
  session.key(keys::escape);
  session.go({-30, -20});
  const std::vector<HeadlessWindow*> left_top = session.popups();
  ASSERT_EQ(left_top.size(), 1U);
  const gfx::Rect second = left_top[0]->frame();
  session.key(keys::escape);

  // Then
  EXPECT_EQ(first.x1, 301);
  EXPECT_EQ(first.y1, 301);
  EXPECT_LT(first.x0, 290);
  EXPECT_LT(first.y0, 290);
  EXPECT_EQ(second.x0, -1);
  EXPECT_EQ(second.y0, -1);
  EXPECT_EQ(session.log().all(),
            (std::vector<std::string>{"done none", "done none"}));
}

TEST(MenuTrackingTest, SubmenusMoveWhereTheyFit) {
  // What is tested: On a screen of 300 × 300: the bar's menu "M" (ten
  // items and "More", whose submenu has eight items of 33 characters)
  // opened and "More" hovered; the menu "Far" (one item of 35
  // characters); in a second window at the screen's bottom (y 240) the
  // menu "Up" of eight items.
  // Success criteria: The submenu of "More" fits neither right nor left
  // of its item: it lies 6 pixels from the screen's left edge, moved up
  // to end at the bottom edge. "Far" is moved left to end at the right
  // edge. "Up" opens above the bar, where there is more room.
  // Why it matters: Haiku's menus open beside or below their item if
  // they fit, else where they do; parts off the screen cannot be chosen.
  //
  // Given
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered("M", "Item", 10));
  menus.back()->add_item(
      numbered("More", "A rather long label for a submenu", 8));
  auto far = std::make_unique<widgets::Menu>("Far");
  far->add_item(item("A rather long label for a menu item"));
  menus.push_back(std::move(far));
  std::vector<std::unique_ptr<widgets::Menu>> low_menus;
  low_menus.push_back(numbered("Up", "Item", 8));
  gfx::Rect more{};
  gfx::Rect far_frame{};
  gfx::Rect up{};

  // When
  {
    Session session({300, 300}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                    std::make_unique<widgets::PopUpMenu>("popup"));
    session.click(session.middle_of({"M"}));
    session.mouse(msg_mouse_moved, session.middle_of({"M", "More"}), 0);
    const std::vector<HeadlessWindow*> open = session.popups();
    ASSERT_EQ(open.size(), 2U);
    more = open[1]->frame();
    session.key(keys::escape);
    session.click(session.middle_of({"Far"}));
    ASSERT_EQ(session.popups().size(), 1U);
    far_frame = session.popups()[0]->frame();
    session.key(keys::escape);
  }
  {
    Session session({300, 300}, {0, 240, 300, 300},
                    bar_of(300, std::move(low_menus)),
                    std::make_unique<widgets::PopUpMenu>("popup"));
    session.click(session.middle_of({"Up"}));
    ASSERT_EQ(session.popups().size(), 1U);
    up = session.popups()[0]->frame();
    session.key(keys::escape);
  }

  // Then
  EXPECT_EQ(more.x0, 5);
  EXPECT_EQ(more.y1, 301);
  EXPECT_EQ(far_frame.x1, 301);
  EXPECT_LE(up.y1, 240);
  EXPECT_LT(up.y0, 240);
}

// Turns the mouse wheel by \a delta_y over \a popup (with Shift).
void wheel(Session& session, HeadlessWindow* popup, float delta_y, bool shift) {
  Message message(msg_mouse_wheel_changed);
  (void)message.add_float("be:wheel_delta_y", delta_y);
  (void)message.add_int32(
      "modifiers",
      shift ? static_cast<std::int32_t>(ModifierFlags(Modifier::shift).raw())
            : 0);
  (void)popup->send(message);
  (void)session.driver().wait_for_idle();
}

TEST(MenuTrackingTest, AMenuTallerThanTheScreenScrolls) {
  // What is tested: On a screen of 300 × 300, the bar's menu "Long" of 25
  // items, "Item 20" marked: opened; Page Down and Page Up; with the mouse
  // over it the wheel down, up with Shift, by 0; the wheel with the mouse
  // outside the menu; the mouse over the lower scroller, a tick of 5 ms,
  // then over the upper scroller.
  // Success criteria: The menu ends at the screen's bottom, scrolled so
  // that the marked item is in view, at the end already: Page Down
  // changes nothing, Page Up scrolls back by a page. The wheel scrolls by
  // an item, with Shift by a page (here to the top); by 0 or outside the
  // menu nothing scrolls. Over the lower scroller the menu scrolls by an
  // item and again after the tick; over the upper scroller back by one.
  // Why it matters: Haiku's menus that do not fit the screen scroll, so
  // that every item can be reached with the mouse, the wheel and the
  // keyboard.
  //
  // Given
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered("Long", "Item", 25));
  menus.back()->item_at(19)->set_marked(true);
  Session session({300, 300}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                  std::make_unique<widgets::PopUpMenu>("popup"));
  const auto marked_y = [&session] {
    return session.middle_of({"Long", "Item 20"}).y;
  };

  // When
  session.click(session.middle_of({"Long"}));
  ASSERT_EQ(session.popups().size(), 1U);
  HeadlessWindow* popup = session.popups()[0];
  const gfx::Rect frame = popup->frame();
  const float opened = marked_y();
  session.key(keys::page_down);
  const float page_down = marked_y();
  session.key(keys::page_up);
  const float page_up = marked_y();
  const gfx::Point inside{40, 150};
  session.mouse(msg_mouse_moved, inside, 0);
  wheel(session, popup, 1, false);
  const float wheel_down = marked_y();
  wheel(session, popup, -1, true);
  const float wheel_page_up = marked_y();
  wheel(session, popup, 0, false);
  const float wheel_none = marked_y();
  session.mouse(msg_mouse_moved, {250, 250}, 0);
  wheel(session, popup, 1, false);
  const float wheel_outside = marked_y();
  session.mouse(msg_mouse_moved, {40, frame.y1 - 4}, 0);
  const float lower = marked_y();
  (void)session.driver().advance(5ms);
  const float lower_again = marked_y();
  session.mouse(msg_mouse_moved, {40, frame.y0 + 4}, 0);
  const float upper = marked_y();
  session.key(keys::escape);

  // Then
  const float item_height = page_up - wheel_down;
  EXPECT_EQ(frame.y1, 301);
  EXPECT_LT(opened, 300);
  EXPECT_EQ(page_down, opened);
  EXPECT_GT(page_up, opened + item_height);
  EXPECT_GT(item_height, 10);
  EXPECT_EQ(wheel_page_up, page_up);
  EXPECT_EQ(wheel_none, page_up);
  EXPECT_EQ(wheel_outside, page_up);
  EXPECT_EQ(lower, page_up - item_height);
  EXPECT_EQ(lower_again, page_up - (2 * item_height));
  EXPECT_EQ(upper, page_up - item_height);
}

// The texts drawn in the display list \a dump with the fixed text system
// (a glyph per byte).
std::string texts_of(const std::string& dump) {
  std::string texts;
  const std::string marker = "glyphs=";
  for (std::size_t at = dump.find(marker); at != std::string::npos;
       at = dump.find(marker, at + 1)) {
    std::size_t position = at + marker.size();
    // glyph@(x y),glyph@(x y),...
    while (true) {
      const std::size_t end = dump.find('@', position);
      texts += static_cast<char>(
          std::stoi(dump.substr(position, end - position)) & 0xff);
      position = dump.find(')', end) + 1;
      if (position >= dump.size() || dump[position] != ',') {
        break;
      }
      position++;
    }
    texts += '|';
  }
  return texts;
}

TEST(MenuTrackingTest, AnEmptyMenuSaysSo) {
  // What is tested: The bar's menu "Empty" without items opened with a
  // click; its popup drawn; Down and a trigger key; Escape.
  // Success criteria: The menu opens wide enough for "<empty>", which its
  // popup draws; the keys find nothing to select and the menu stays
  // open; Escape closes it.
  // Why it matters: Haiku shows an empty menu as "<empty>"; it must not
  // look broken nor take a key for an item.
  //
  // Given
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(std::make_unique<widgets::Menu>("Empty"));
  menus.back()->set_triggers_enabled(true);
  Session session({300, 300}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                  std::make_unique<widgets::PopUpMenu>("popup"));

  // When
  session.click(session.middle_of({"Empty"}));
  const std::vector<HeadlessWindow*> open = session.popups();
  ASSERT_EQ(open.size(), 1U);
  // read while the popup is open: Escape destroys its window
  const float open_width = open[0]->frame().width();
  std::string drawn;
  session.run([&drawn](TrackWindow& window) {
    auto* bar = dynamic_cast<widgets::Menu*>(window.find_view("bar"));
    View* frame = bar->item_at(0)->submenu()->parent();
    const gfx::extension::Caps caps;
    drawn = texts_of(gfx::dump_text(
        *frame->record_tree({.caps = caps,
                             .palette = look::Palette::current(),
                             .text = text::TextSystem::get_default(),
                             .scale = 1})));
  });
  session.key(keys::down_arrow);
  session.type("e");
  const std::size_t after_keys = session.popups().size();
  session.key(keys::escape);

  // Then
  EXPECT_GE(open_width, 7 * 7);
  EXPECT_NE(drawn.find("<empty>"), std::string::npos) << drawn;
  EXPECT_EQ(after_keys, 1U);
  EXPECT_TRUE(session.popups().empty());
}

TEST(MenuTrackingTest, GoFailsWhileMenusAreOpen) {
  // What is tested: go() of a pop-up menu that is open; go() while a menu
  // of the bar is open; go() of a pop-up menu that is a view of the
  // window; go() outside a message of the window; the owning go() with no
  // menu.
  // Success criteria: Each fails (invalid_argument; the view: "the menu
  // cannot be shown"), and the menus that were open stay so: one popup
  // each time.
  // Why it matters: One window tracks one hierarchy of menus at a time
  // (Haiku's menus would fight over the mouse); a menu that is shown as
  // a view cannot open in a popup too.
  //
  // Given
  auto popup = std::make_unique<widgets::PopUpMenu>("popup", false, false);
  popup->add_item(item("One", 1));
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered("M", "Item", 2));
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                  std::move(popup));

  // When
  session.go({50, 50});
  session.go({60, 60});
  const std::size_t twice = session.popups().size();
  session.key(keys::escape);
  session.click(session.middle_of({"M"}));
  session.go({60, 60});
  const std::size_t over_bar = session.popups().size();
  session.key(keys::escape);
  session.send(msg_go_view);
  std::expected<void, Error> outside;
  std::expected<void, Error> no_menu;
  session.run([&](TrackWindow& window) {
    outside = window.popup()->go({70, 70});
    no_menu = widgets::PopUpMenu::go(nullptr, {70, 70});
  });
  const std::size_t after = session.popups().size();

  // Then
  EXPECT_EQ(twice, 1U);
  EXPECT_EQ(over_bar, 1U);
  ASSERT_FALSE(outside.has_value());
  EXPECT_EQ(outside.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(no_menu.has_value());
  EXPECT_EQ(no_menu.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(after, 0U);
  EXPECT_EQ(session.log().all(),
            (std::vector<std::string>{"go failed", "done none", "go failed",
                                      "view: the menu cannot be shown"}));
}

TEST(MenuTrackingTest, KeysMoveThroughAPopUpMenu) {
  // What is tested: A sticky pop-up menu with One, Two (disabled), Sub
  // (Été, €, 😀), a separator and Last, triggers on: Down, Down, Right,
  // the wheel (the mouse not seen yet), Down, Down, Right,
  // Left, Up, Up, Page Down, Down, Down, Enter, the lone bytes 0x80 and
  // 0xc3, then "€". Opened again, "t" (Two's trigger), "s" and Escape;
  // opened again, Down, Down, Right and "😀"; opened again, "s" and "T".
  // Success criteria: The wheel does nothing (the menu does not scroll,
  // and the mouse is not over it). Down skips the disabled Two to Sub;
  // Right opens its
  // submenu (two popups), Left closes it (one); Up from One wraps to Last
  // past the separator; Page Down changes nothing in a menu that does not
  // scroll; Enter on Sub opens it; the lone bytes choose nothing; "€"
  // chooses € (4). The disabled Two's trigger chooses nothing, "s" opens
  // Sub. "😀" chooses 😀 (5), "T" chooses Été (3) by its trigger t.
  // Why it matters: Haiku's menus are used with the keyboard alone;
  // triggers are whole characters, of any length in UTF-8.
  //
  // Given
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, {}), keyed_popup());
  std::vector<std::size_t> counts;
  const auto press = [&](char key) {
    session.key(key);
    counts.push_back(session.popups().size());
  };

  // When
  session.go({50, 50});
  wheel(session, session.popups()[0], 1, false);
  counts.push_back(session.popups().size());
  for (const char key :
       {keys::down_arrow, keys::down_arrow, keys::right_arrow, keys::left_arrow,
        keys::up_arrow, keys::up_arrow, keys::page_down, keys::down_arrow,
        keys::down_arrow, keys::enter, '\x80', '\xc3'}) {
    press(key);
  }
  session.type("\xe2\x82\xac");
  counts.push_back(session.popups().size());
  session.go({50, 50});
  session.type("t");
  counts.push_back(session.popups().size());
  session.type("s");
  counts.push_back(session.popups().size());
  session.key(keys::escape);
  session.go({50, 50});
  session.key(keys::down_arrow);
  session.key(keys::down_arrow);
  session.key(keys::right_arrow);
  session.type("\xf0\x9f\x98\x80");
  session.go({50, 50});
  session.type("s");
  session.type("T");

  // Then
  EXPECT_EQ(counts, (std::vector<std::size_t>{1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 2,
                                              2, 2, 0, 1, 2}));
  EXPECT_EQ(session.log().all(),
            (std::vector<std::string>{"done \xe2\x82\xac", "got 4", "done none",
                                      "done \xf0\x9f\x98\x80", "got 5",
                                      "done \xc3\x89t\xc3\xa9", "got 3"}));
}

// The error code of \a result, ErrorCode::ok if it succeeded.
std::string outcome(const std::expected<void, Error>& result) {
  return result.has_value() ? "ok" : result.error().message;
}

TEST(MenuTrackingTest, AssistiveTechnologyClicksItemsOfOpenMenus) {
  // What is tested: perform_accessible_item_action() on the items of a
  // sticky pop-up menu (One, Two disabled, Sub, a separator, Last): a
  // click on Sub, on index 99, on Two, on the separator, the focus action
  // on One; after Escape a click on One. On a bar with M and the disabled
  // menu Off a click on index 99, on Off, the focus action, a click on M,
  // then, M open, a click on Off; the mouse over Off's title and Down.
  // Success criteria: The click on Sub opens its submenu (two popups).
  // Index 99 is "no such item", the disabled item and the separator "the
  // item is disabled", other actions are the view's ("the view has no
  // items"), a closed pop-up menu "the menu is not open". The bar opens
  // M (one popup); while it tracks, a click goes to the item as in a
  // menu (Off: "the item is disabled"). Over Off M closes, and Down
  // opens nothing.
  // Why it matters: Assistive technology clicks menu items as a user
  // does; what cannot be clicked must say why.
  //
  // Given
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered("M", "Item", 2));
  menus.push_back(numbered("Off", "Item", 1));
  menus.back()->set_enabled(false);
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                  keyed_popup());
  std::vector<std::string> results;
  const auto act = [&](bool on_bar, std::int32_t index,
                       accessibility::AccessibleAction action) {
    session.run([&](TrackWindow& window) {
      widgets::Menu* menu =
          on_bar ? dynamic_cast<widgets::Menu*>(window.find_view("bar"))
                 : window.popup();
      results.push_back(outcome(
          menu->perform_accessible_item_action(index, action, Message())));
    });
    results.push_back(std::to_string(session.popups().size()));
  };
  const auto click = accessibility::AccessibleAction::click;
  const auto focus = accessibility::AccessibleAction::focus;

  // When
  session.go({50, 50});
  act(false, 2, click);
  act(false, 99, click);
  act(false, 1, click);
  act(false, 3, click);
  act(false, 0, focus);
  session.key(keys::escape);
  act(false, 0, click);
  act(true, 99, click);
  act(true, 1, click);
  act(true, 0, focus);
  act(true, 0, click);
  act(true, 1, click);
  session.mouse(msg_mouse_moved, session.middle_of({"Off"}), 0);
  session.key(keys::down_arrow);
  results.push_back(std::to_string(session.popups().size()));
  session.key(keys::escape);

  // Then
  EXPECT_EQ(results, (std::vector<std::string>{"ok",
                                               "2",
                                               "no such item",
                                               "2",
                                               "the item is disabled",
                                               "2",
                                               "the item is disabled",
                                               "2",
                                               "the view has no items",
                                               "2",
                                               "the menu is not open",
                                               "0",
                                               "no such item",
                                               "0",
                                               "the item is disabled",
                                               "0",
                                               "the view has no items",
                                               "0",
                                               "ok",
                                               "1",
                                               "the item is disabled",
                                               "1",
                                               "0"}));
}

TEST(MenuTrackingTest, AssistiveTechnologyClicksNoItemOutsideTheOpenMenus) {
  // What is tested: A window with a menu "palette" (the item Plain, 9) as
  // a plain view, while the window's sticky pop-up menu is open: assistive
  // technology clicks Plain; then Escape.
  // Success criteria: The click is refused with "the menu is not open";
  // the pop-up menu stays open, Plain's message is not sent, and Escape
  // ends the pop-up menu without a choice.
  // Why it matters: A menu may be a view of a window like any other. Its
  // item was handed to the tracking of the menus that happened to be open,
  // which ended them with an item that is none of theirs.
  //
  // Given
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, {}), keyed_popup());
  widgets::Menu* palette = nullptr;
  session.run([&palette](TrackWindow& window) {
    auto menu = std::make_unique<widgets::Menu>("palette");
    menu->add_item(item("Plain", 9));
    palette = dynamic_cast<widgets::Menu*>(window.add_child(std::move(menu)));
  });
  std::string clicked;

  // When
  session.go({50, 150});
  session.run([&](TrackWindow&) {
    clicked = outcome(palette->perform_accessible_item_action(
        0, accessibility::AccessibleAction::click, Message()));
  });
  const std::size_t open = session.popups().size();
  session.key(keys::escape);

  // Then
  EXPECT_EQ(clicked, "the menu is not open");
  EXPECT_EQ(open, 1U);
  EXPECT_EQ(session.log().all(), std::vector<std::string>{"done none"});
}

TEST(MenuTrackingTest, AMenuInTheOverflowOpensThere) {
  // What is tested: A bar 100 wide with Alpha, Beta, Gamma (disabled) and
  // Delta, of which none fits: Beta's item marked, Gamma's enabled and
  // Delta's relabeled Omega; at once assistive technology clicks Omega
  // (index 3); then Left, Left and Right.
  // Success criteria: The overflow menu opens with Omega's stand-in and
  // its menu (two popups); the stand-ins show the items as they are now
  // (Beta marked, Gamma enabled, Omega's label). The keys move from menu
  // to menu; one stays open throughout.
  // Why it matters: A menu that does not fit the bar is still reached as
  // the others are, in the overflow menu "»", and looks as its item does.
  //
  // Given
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered("Alpha", "Item", 2));
  menus.push_back(numbered("Beta", "Item", 2));
  menus.push_back(numbered("Gamma", "Item", 2));
  menus.push_back(numbered("Delta", "Item", 2));
  auto bar = bar_of(100, std::move(menus));
  bar->item_at(2)->set_enabled(false);
  Session session({800, 600}, {0, 0, 100, 100}, std::move(bar),
                  std::make_unique<widgets::PopUpMenu>("popup"));
  std::string clicked;
  std::string stand_ins;

  // When
  session.run([&](TrackWindow& window) {
    auto* bar = dynamic_cast<widgets::MenuBar*>(window.find_view("bar"));
    bar->item_at(1)->set_marked(true);
    bar->item_at(2)->set_enabled(true);
    bar->item_at(3)->set_label("Omega");
    clicked = outcome(bar->perform_accessible_item_action(
        3, accessibility::AccessibleAction::click, Message()));
    widgets::Menu* overflow = bar->find_item("Omega")->menu();
    for (std::int32_t i = 0; i < overflow->count_items(); i++) {
      const widgets::MenuItem* stand_in = overflow->item_at(i);
      stand_ins += std::string(stand_in->label()) +
                   (stand_in->is_marked() ? "+" : "") +
                   (stand_in->is_enabled() ? "" : "-") + ",";
    }
  });
  std::vector<std::size_t> counts{session.popups().size()};
  for (const char key :
       {keys::left_arrow, keys::left_arrow, keys::right_arrow}) {
    session.key(key);
    counts.push_back(session.popups().size());
  }
  session.key(keys::escape);

  // Then
  EXPECT_EQ(clicked, "ok");
  EXPECT_EQ(stand_ins, "Alpha,Beta+,Gamma,Omega,");
  EXPECT_EQ(counts, (std::vector<std::size_t>{2, 1, 1, 1}));
}

TEST(MenuTrackingTest, ABarItemWithoutMenuTakesKeysAndClicks) {
  // What is tested: A bar with the menu File and the item Help (7),
  // triggers on: File opened with a click; Right, Page Down, Down, "f",
  // Right, "h". Then with the mouse: File opened, its first item
  // hovered, the mouse moved off the bar and the menu, Enter; the mouse
  // over Help, pressed and released there; File pressed and dragged to
  // the bar's empty part, then off the bar, and released.
  // Success criteria: Right selects Help and closes File's menu; Page
  // Down and Down do nothing there; "f" opens File, "h" chooses Help (7).
  // Nothing is selected off the menus, so Enter chooses nothing and the
  // menu stays open. Over Help the menu closes, the release on Help chooses
  // it (7). Dragged to the bar's empty part nothing is selected (no
  // menu), released off the bar nothing is chosen.
  // Why it matters: Haiku's bars may hold plain items; they are reached
  // and chosen as titles are, by keys and by the mouse.
  //
  // Given
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered("File", "Item", 2));
  auto bar = bar_of(300, std::move(menus));
  bar->add_item(item("Help", 7));
  bar->set_triggers_enabled(true);
  Session session({800, 600}, {0, 0, 300, 300}, std::move(bar),
                  std::make_unique<widgets::PopUpMenu>("popup"));
  std::vector<std::size_t> counts;
  const auto note = [&] { counts.push_back(session.popups().size()); };

  // When
  session.click(session.middle_of({"File"}));
  note();
  session.key(keys::right_arrow);
  note();
  session.key(keys::page_down);
  session.key(keys::down_arrow);
  note();
  session.type("f");
  note();
  session.key(keys::right_arrow);
  session.type("h");
  note();
  session.click(session.middle_of({"File"}));
  session.mouse(msg_mouse_moved, session.middle_of({"File", "Item 1"}), 0);
  session.mouse(msg_mouse_moved, {200, 200}, 0);
  session.key(keys::enter);
  note();
  const gfx::Point help = session.middle_of({"Help"});
  session.mouse(msg_mouse_moved, help, 0);
  note();
  session.mouse(msg_mouse_down, help, 1);
  session.mouse(msg_mouse_up, help, 0);
  note();
  session.mouse(msg_mouse_moved, session.middle_of({"File"}), 0);
  session.mouse(msg_mouse_down, session.middle_of({"File"}), 1);
  session.mouse(msg_mouse_moved, {250, 10}, 1);
  note();
  session.mouse(msg_mouse_moved, {200, 200}, 1);
  session.mouse(msg_mouse_up, {200, 200}, 0);
  note();

  // Then
  EXPECT_EQ(counts, (std::vector<std::size_t>{1, 0, 0, 1, 0, 1, 0, 0, 0, 0}));
  EXPECT_EQ(session.log().all(), (std::vector<std::string>{"got 7", "got 7"}));
}

TEST(MenuTrackingTest, TheMouseOffTheItemsSelectsNothing) {
  // What is tested: A sticky pop-up menu (One, Two disabled, Sub, a
  // separator, Last): One hovered, then the separator, Enter; One
  // hovered, then a point off the menu, Enter; Sub hovered, the wheel
  // turned over it, also with Shift; then a point off the menus; Escape.
  // Success criteria: Over the separator and off the menu nothing is
  // selected: Enter chooses nothing and the menu stays open. Sub's
  // submenu opens; the wheel over a menu that does not scroll changes
  // nothing; the submenu stays open when the mouse leaves the menus. Escape
  // ends without a choice.
  // Why it matters: As in Haiku, an item is chosen only where the mouse
  // shows it; an open submenu waits for the mouse to come back.
  //
  // Given
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, {}), keyed_popup());
  std::vector<std::size_t> counts;
  const auto note = [&] { counts.push_back(session.popups().size()); };

  // When
  session.go({50, 50});
  const gfx::Point one = session.middle_of({"One"}, true);
  const gfx::Point last = session.middle_of({"Last"}, true);
  session.mouse(msg_mouse_moved, one, 0);
  session.mouse(msg_mouse_moved, {last.x, last.y - 10}, 0);
  session.key(keys::enter);
  note();
  session.mouse(msg_mouse_moved, one, 0);
  session.mouse(msg_mouse_moved, {250, 250}, 0);
  session.key(keys::enter);
  note();
  session.mouse(msg_mouse_moved, session.middle_of({"Sub"}, true), 0);
  note();
  wheel(session, session.popups()[0], 1, false);
  wheel(session, session.popups()[0], 1, true);
  note();
  session.mouse(msg_mouse_moved, {250, 250}, 0);
  note();
  session.key(keys::escape);

  // Then
  EXPECT_EQ(counts, (std::vector<std::size_t>{1, 1, 2, 2, 2}));
  EXPECT_EQ(session.log().all(), (std::vector<std::string>{"done none"}));
}

TEST(MenuTrackingTest, TheNavigationAreaLeadsToSubmenusOnBothSides) {
  // What is tested: On a screen of 300 × 300 with a ManualClock: in the
  // first menu (twelve items, "Sub 1" with 16 items, which is moved up to
  // fit, and "Sub 2" with 3) the mouse on Sub 1, then right and up onto
  // Item 12 towards the submenu, the clock advanced by 1.1 s; back on Sub
  // 1, then up onto Item 12 near Sub 1 (outside the triangle); back on
  // Sub 1, then right and down onto Sub 2, 1.1 s. In the menu Far at the
  // screen's right edge, whose submenu "Left" opens to the left (moved up
  // too): the mouse on Left, then left and up onto Item 14; back on Left,
  // then left and down onto Below.
  // Success criteria: Towards the submenu, above and below, the item
  // under the mouse is not selected at once: the submenu stays open (two
  // popups); after Haiku's timeout of one second Item 12 is selected (one
  // popup), Sub 2 with its own submenu (smaller than Sub 1's). Up near
  // the item, away from the submenu, Item 12 is selected at once. The
  // same holds for the submenu on the left.
  // Why it matters: The navigation area lets the user reach a submenu
  // diagonally, whichever side it opened on and also when it was moved
  // up to fit the screen.
  //
  // Given
  const std::string_view first = "A long title for the first menu";
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered(first, "Item", 12));
  menus.back()->add_item(numbered("Sub 1", "x", 16));
  menus.back()->add_item(numbered("Sub 2", "y", 3));
  auto far = numbered("Far", "Item", 14);
  far->add_item(numbered("Left", "z", 12));
  far->add_item(item("Below"));
  menus.push_back(std::move(far));
  Session session({300, 300}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                  std::make_unique<widgets::PopUpMenu>("popup"));
  std::vector<std::size_t> counts;
  const auto note = [&] { counts.push_back(session.popups().size()); };

  // When
  session.click(session.middle_of({first}));
  const gfx::Point sub1 = session.middle_of({first, "Sub 1"});
  const gfx::Point item12 = session.middle_of({first, "Item 12"});
  const gfx::Point sub2 = session.middle_of({first, "Sub 2"});
  session.mouse(msg_mouse_moved, sub1, 0);
  ASSERT_EQ(session.popups().size(), 2U);
  const float right = session.popups()[0]->frame().x1;
  const gfx::Rect sub1_frame = session.popups()[1]->frame();
  session.mouse(msg_mouse_moved, {right - 3, item12.y}, 0);
  note();
  (void)session.driver().advance(1100ms);
  note();
  session.mouse(msg_mouse_moved, sub1, 0);
  session.mouse(msg_mouse_moved, {sub1.x + 10, item12.y}, 0);
  note();
  session.mouse(msg_mouse_moved, sub1, 0);
  session.mouse(msg_mouse_moved, {right - 3, sub2.y}, 0);
  note();
  (void)session.driver().advance(1100ms);
  note();
  const gfx::Rect sub2_frame = session.popups().back()->frame();
  session.key(keys::escape);
  session.click(session.middle_of({"Far"}));
  const gfx::Point left = session.middle_of({"Far", "Left"});
  const gfx::Point below = session.middle_of({"Far", "Below"});
  const gfx::Point above = session.middle_of({"Far", "Item 14"});
  session.mouse(msg_mouse_moved, left, 0);
  ASSERT_EQ(session.popups().size(), 2U);
  const gfx::Rect far_frame = session.popups()[0]->frame();
  const gfx::Rect left_frame = session.popups()[1]->frame();
  session.mouse(msg_mouse_moved, {far_frame.x0 + 3, above.y}, 0);
  note();
  session.mouse(msg_mouse_moved, left, 0);
  session.mouse(msg_mouse_moved, {far_frame.x0 + 3, below.y}, 0);
  note();
  session.key(keys::escape);

  // Then
  EXPECT_LT(sub1_frame.y0, sub1.y - 8);
  EXPECT_LT(sub2_frame.height(), sub1_frame.height());
  EXPECT_LT(left_frame.x0, far_frame.x0);
  EXPECT_LT(left_frame.y0, left.y - 8);
  EXPECT_EQ(counts, (std::vector<std::size_t>{2, 1, 1, 2, 2, 2, 2}));
}

// The labels of the bar's menu \a name.
std::string labels_of(Session& session, std::string_view name) {
  std::string labels;
  session.run([&](TrackWindow& window) {
    auto* bar = dynamic_cast<widgets::Menu*>(window.find_view("bar"));
    widgets::Menu* menu = bar->find_item(name)->submenu();
    for (std::int32_t i = 0; i < menu->count_items(); i++) {
      labels += std::string(menu->item_at(i)->label()) + ",";
    }
  });
  return labels;
}

int by_label(const widgets::MenuItem* a, const widgets::MenuItem* b) {
  return a->label().compare(b->label());
}

TEST(MenuTrackingTest, MenusChangedWhileOpenStayUsable) {
  // What is tested: A focused view, then the bar's menu M (three items)
  // opened with a click; while it is open: "Added" put at index 1, items
  // 0 and 3 swapped, item 0 moved to 2, swaps and moves with index 99,
  // the items sorted by label; the focused view taken out of the window;
  // Escape. Then the menu Long (25 items, Item 20 marked, scrolled to the
  // end) opened and 20 of its items removed.
  // Success criteria: The changes are made in order (Added, Item 2, Item
  // 3, Item 1; sorted Added, Item 1, Item 2, Item 3), those with index 99
  // refused. After Escape no view has the focus: the menus do not give it
  // back to the view that is gone. Long stays open with its five items
  // scrolled back into view.
  // Why it matters: Applications change menus while they are open (Haiku
  // lays them out anew); the tracking must not hold on to a view that
  // left, nor show a menu scrolled past its end.
  //
  // Given
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered("M", "Item", 3));
  menus.push_back(numbered("Long", "Item", 25));
  menus.back()->item_at(19)->set_marked(true);
  Session session({300, 300}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                  std::make_unique<widgets::PopUpMenu>("popup"));
  View* focused = nullptr;
  session.run([&focused](TrackWindow& window) {
    focused = window.add_child(
        std::make_unique<View>(gfx::Rect{0, 100, 50, 120}, "focus",
                               follow_left_top, ViewFlag::navigable));
    focused->make_focus();
  });
  const auto bar_menu = [](TrackWindow& window, std::int32_t index) {
    auto* bar = dynamic_cast<widgets::Menu*>(window.find_view("bar"));
    return bar->item_at(index)->submenu();
  };

  // When
  session.click(session.middle_of({"M"}));
  std::vector<bool> results;
  session.run([&](TrackWindow& window) {
    widgets::Menu* menu = bar_menu(window, 0);
    results.push_back(menu->add_item(item("Added", 9), 1));
    results.push_back(menu->swap_items(0, 3));
    results.push_back(menu->move_item(0, 2));
    results.push_back(menu->swap_items(0, 99));
    results.push_back(menu->swap_items(99, 0));
    results.push_back(menu->move_item(99, 0));
    results.push_back(menu->move_item(0, 99));
  });
  const std::string changed = labels_of(session, "M");
  std::unique_ptr<View> removed;
  session.run([&](TrackWindow& window) {
    bar_menu(window, 0)->sort_items(by_label);
    removed = window.remove_child(focused);
  });
  const std::string sorted = labels_of(session, "M");
  session.key(keys::escape);
  bool no_focus = false;
  session.run([&no_focus](TrackWindow& window) {
    no_focus = window.current_focus() == nullptr;
  });
  session.click(session.middle_of({"Long"}));
  bool items_removed = false;
  session.run([&](TrackWindow& window) {
    items_removed = bar_menu(window, 1)->remove_items(5, 20);
  });
  const std::size_t still_open = session.popups().size();
  const float fifth = session.middle_of({"Long", "Item 5"}).y;
  session.key(keys::escape);

  // Then
  EXPECT_EQ(results,
            (std::vector<bool>{true, true, true, false, false, false, false}));
  EXPECT_EQ(changed, "Added,Item 2,Item 3,Item 1,");
  EXPECT_EQ(sorted, "Added,Item 1,Item 2,Item 3,");
  EXPECT_NE(removed, nullptr);
  EXPECT_TRUE(no_focus);
  EXPECT_TRUE(items_removed);
  EXPECT_EQ(still_open, 1U);
  EXPECT_GT(fifth, 17);
  EXPECT_LT(fifth, 120);
}

TEST(MenuTrackingTest, ItemsAddedToAnOpenMenuAreLaidOutWithTheOthers) {
  // What is tested: The bar's menu M, whose first item has a shortcut and
  // whose second a submenu, opened with a click; two items with shortcuts
  // added at its end while it is open; then the menu closed and opened
  // again.
  // Success criteria: The menu stays open, and with the new items it is as
  // wide as it is when opened again, when all four items are laid out anew.
  // Why it matters: Applications add items to a menu while it is open. The
  // new items were laid out from the frame of the item before them, which
  // held the room for the shortcuts already: the menu grew by that room
  // with each item added, until it was opened the next time.
  //
  // Given
  const auto with_shortcut = [](std::string_view label, char key) {
    return std::make_unique<widgets::MenuItem>(
        label, std::make_unique<Message>(1), key);
  };
  auto menu = std::make_unique<widgets::Menu>("M");
  menu->add_item(with_shortcut("First", 'F'));
  menu->add_item(numbered("Sub", "Item", 2));
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(std::move(menu));
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                  std::make_unique<widgets::PopUpMenu>("popup"));
  const auto menu_m = [](TrackWindow& window) {
    auto* bar = dynamic_cast<widgets::Menu*>(window.find_view("bar"));
    return bar->item_at(0)->submenu();
  };
  const auto width_of_m = [&] {
    float width = -1;
    session.run(
        [&](TrackWindow& window) { width = menu_m(window)->bounds().width(); });
    return width;
  };

  // When
  session.click(session.middle_of({"M"}));
  session.run([&](TrackWindow& window) {
    menu_m(window)->add_item(with_shortcut("Second", 'S'));
    menu_m(window)->add_item(with_shortcut("Third", 'T'));
  });
  const float while_open = width_of_m();
  const std::size_t open = session.popups().size();
  session.key(keys::escape);
  session.click(session.middle_of({"M"}));
  const float opened_again = width_of_m();
  session.key(keys::escape);

  // Then
  EXPECT_EQ(open, 1U);
  EXPECT_GT(opened_again, 0);
  EXPECT_EQ(while_open, opened_again);
}

TEST(MenuTrackingTest, AFieldOpensItsMenuAtAChoiceInASubmenu) {
  // What is tested: A menu field with A, B and the submenu More (C, Deep),
  // showing "Deep", opened with a click on its bar.
  // Success criteria: The menu opens so that More, the item that leads to
  // Deep, lies at the height of the field's bar.
  // Why it matters: Haiku's BMenuField opens its menu with the current
  // choice over the field; a choice in a submenu is found through the
  // item that leads to it.
  //
  // Given
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, {}),
                  std::make_unique<widgets::PopUpMenu>("popup"));
  widgets::MenuField* field = nullptr;
  session.run([&field](TrackWindow& window) {
    auto choices = std::make_unique<widgets::PopUpMenu>("choices");
    choices->add_item(item("A", 1));
    choices->add_item(item("B", 2));
    auto more = std::make_unique<widgets::Menu>("More");
    more->add_item(item("C", 3));
    more->add_item(item("Deep", 4));
    choices->add_item(std::move(more));
    field = dynamic_cast<widgets::MenuField*>(
        window.add_child(std::make_unique<widgets::MenuField>(
            gfx::Rect{20, 100, 220, 120}, "field",
            "Field:", std::move(choices))));
    field->menu_item()->set_label("Deep");
  });
  gfx::Point bar_item{};
  session.run([&](TrackWindow&) {
    const gfx::Rect frame = field->menu_item()->frame();
    bar_item = field->menu_bar()->convert_to_screen({frame.x0, frame.y0});
  });

  // When
  session.click({bar_item.x + 5, bar_item.y + 5});
  const bool opened = !session.popups().empty();
  gfx::Point more_at{};
  session.run([&](TrackWindow&) {
    widgets::Menu* menu = field->menu();
    const gfx::Rect frame = menu->find_item("More")->frame();
    more_at = menu->convert_to_screen({frame.x0, frame.y0});
  });
  session.key(keys::escape);

  // Then
  EXPECT_TRUE(opened);
  EXPECT_EQ(more_at.y, bar_item.y);
}

TEST(MenuTrackingTest, DisabledItemsAndTitlesTakeNothing) {
  // What is tested: A sticky pop-up menu whose items One and Two are both
  // disabled, triggers off: the mouse over One, Enter, Down, "o", Enter,
  // Escape. A bar with M and the
  // disabled menu Off: M opened with a click, the mouse over Off's title,
  // pressed and released there, then over M again; Escape.
  // Success criteria: In the pop-up menu the mouse selects nothing, Down
  // finds nothing to select,
  // "o" is no trigger, Enter chooses nothing: the menu stays open until
  // Escape, which ends it without a choice. Over Off M's menu closes and
  // Off's does not open, also not with the click; the menus stay sticky,
  // so that M's menu opens again under the mouse.
  // Why it matters: Disabled items and menus are shown but cannot be
  // chosen or opened, by keys or by the mouse (Haiku, ADR-117).
  //
  // Given
  auto popup = std::make_unique<widgets::PopUpMenu>("popup", false, false);
  popup->add_item(item("One", 1));
  popup->add_item(item("Two", 2));
  popup->item_at(0)->set_enabled(false);
  popup->item_at(1)->set_enabled(false);
  std::vector<std::unique_ptr<widgets::Menu>> menus;
  menus.push_back(numbered("M", "Item", 2));
  menus.push_back(numbered("Off", "Item", 1));
  menus.back()->set_enabled(false);
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, std::move(menus)),
                  std::move(popup));
  std::vector<std::size_t> counts;
  const auto note = [&] { counts.push_back(session.popups().size()); };

  // When
  session.go({50, 50});
  session.mouse(msg_mouse_moved, session.middle_of({"One"}, true), 0);
  session.key(keys::enter);
  session.key(keys::down_arrow);
  session.type("o");
  session.key(keys::enter);
  note();
  session.key(keys::escape);
  note();
  session.click(session.middle_of({"M"}));
  note();
  const gfx::Point off = session.middle_of({"Off"});
  session.mouse(msg_mouse_moved, off, 0);
  note();
  session.mouse(msg_mouse_down, off, 1);
  session.mouse(msg_mouse_up, off, 0);
  note();
  session.mouse(msg_mouse_moved, session.middle_of({"M"}), 0);
  note();
  session.key(keys::escape);
  note();

  // Then
  EXPECT_EQ(counts, (std::vector<std::size_t>{1, 0, 1, 0, 0, 1, 0}));
  EXPECT_EQ(session.log().all(), (std::vector<std::string>{"done none"}));
}

TEST(MenuTrackingTest, AClickAreaKeepsAPopUpOpenAndMenusCloseATip) {
  // What is tested: With the mouse pressed at (150, 150), a pop-up menu
  // opened (not sticky) with the click-to-open area (140, 140)-(160, 160);
  // after the click time the mouse released at (150, 150). Again, the
  // mouse released at (200, 200). Then a tooltip shown and the pop-up menu
  // opened.
  // Success criteria: Released in the area the menu stays open (sticky)
  // until Escape; released outside the area and the menu, it closes. Both
  // end without a choice. The tooltip closes when the menu opens: one
  // popup before and after.
  // Why it matters: Haiku's Go() with an open rectangle lets a press on
  // a button open its menu for a later click; a tooltip must not cover
  // open menus.
  //
  // Given
  auto popup = std::make_unique<widgets::PopUpMenu>("popup", false, false);
  popup->add_item(item("One", 1));
  Session session({800, 600}, {0, 0, 300, 300}, bar_of(300, {}),
                  std::move(popup));
  const auto go_pressed = [&session] {
    session.mouse(msg_mouse_moved, {150, 150}, 0);
    session.mouse(msg_mouse_down, {150, 150}, 1);
    Message message(msg_go);
    (void)message.add_point("where", {50, 50});
    (void)message.add_bool("keep_open", false);
    (void)message.add_rect("open_rect", {140, 140, 160, 160});
    session.post(message);
    (void)session.driver().advance(600ms);
  };
  std::vector<std::size_t> counts;
  const auto note = [&] { counts.push_back(session.popups().size()); };

  // When
  go_pressed();
  note();
  session.mouse(msg_mouse_up, {150, 150}, 0);
  note();
  session.key(keys::escape);
  go_pressed();
  session.mouse(msg_mouse_moved, {200, 200}, 1);
  session.mouse(msg_mouse_up, {200, 200}, 0);
  note();
  session.run([](TrackWindow& window) {
    widgets::ToolTipManager::show_tip(
        std::make_shared<widgets::TextToolTip>("Tip"), {100, 250},
        window.find_view("bar"));
  });
  note();
  session.go({50, 50});
  note();
  session.key(keys::escape);

  // Then
  EXPECT_EQ(counts, (std::vector<std::size_t>{1, 1, 0, 1, 1}));
  EXPECT_EQ(session.log().all(),
            (std::vector<std::string>{"done none", "done none", "done none"}));
}

}  // namespace
