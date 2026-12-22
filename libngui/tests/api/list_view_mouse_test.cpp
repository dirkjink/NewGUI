/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// How a ListView takes the mouse and the keys, and what it draws: items
// chosen and dragged, presses beyond the items or outside the window,
// keys at the ends, scripts that drive it, scroll bars and disabled
// items.

#include "api/list_view_items.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/property_info.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using namespace ngui::test::list_view;

// A window with a list of 100 × 50 (100 × 102 if item 2 is disabled, with
// room for all) and six items "Item 0" to "Item 5" (item 2 disabled if
// asked). It records the selection (msg_selected) and
// invocation (msg_invoked) messages as "s" or "i" followed by the indices,
// and answers msg_ask with them and the list's scroll offset.
class ListWindow : public Window {
 public:
  ListWindow(widgets::ListViewType type, bool disable_item2)
      : Window({0, 0, 200, 150}, "lists") {
    const float height = disable_item2 ? 102.0F : 50.0F;
    auto list = std::make_unique<widgets::ListView>(
        gfx::Rect{0, 0, 100, height}, "list", type);
    for (int i = 0; i < 6; i++) {
      auto item =
          std::make_unique<widgets::StringItem>("Item " + std::to_string(i));
      if (disable_item2 && i == 2) {
        item->set_enabled(false);
      }
      list->add_item(std::move(item));
    }
    list->set_selection_message(std::make_unique<Message>(msg_selected));
    list->set_invocation_message(std::make_unique<Message>(msg_invoked));
    list_ = dynamic_cast<widgets::ListView*>(add_child(std::move(list)));
    list_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == msg_selected || message->what == msg_invoked) {
      std::string record = message->what == msg_selected ? "s" : "i";
      for (std::int32_t i = 0; auto index = message->find_int32("index", i);
           i++) {
        record += std::to_string(*index);
      }
      received_.push_back(record);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (const std::string& record : received_) {
      (void)reply.add_string("received", record);
    }
    (void)reply.add_float("scroll", list_->bounds().y0);
    (void)message->send_reply(reply);
  }

 private:
  widgets::ListView* list_ = nullptr;
  std::vector<std::string> received_;
};

// A running ListWindow, activated, with a ManualClock and the fixed text
// system for the duration of a test.
class RunningList {
 public:
  explicit RunningList(widgets::ListViewType type, bool disable_item2 = false) {
    Clock::set_default(&clock_);
    text::TextSystem::set_default(&text_);
    window_ = *Looper::run(std::make_unique<ListWindow>(type, disable_item2));
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    EXPECT_TRUE(window_.send_message(activated).has_value());
  }

  ~RunningList() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    text::TextSystem::set_default(nullptr);
    Clock::set_default(nullptr);
  }
  RunningList(const RunningList&) = delete;
  RunningList& operator=(const RunningList&) = delete;
  RunningList(RunningList&&) = delete;
  RunningList& operator=(RunningList&&) = delete;

  void key(std::string_view bytes, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    (void)add_modifiers(message, modifiers);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void mouse(std::uint32_t what, std::int32_t item, std::int32_t buttons,
             ModifierFlags modifiers = {}) {
    Message message(what);
    (void)message.add_point("where", {20, (static_cast<float>(item) * 17) + 8});
    (void)message.add_int32("buttons", buttons);
    (void)add_modifiers(message, modifiers);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(std::int32_t item, ModifierFlags modifiers = {}) {
    mouse(msg_mouse_down, item, 1, modifiers);
    mouse(msg_mouse_up, item, 0, modifiers);
    clock_.advance(1s);
  }

  // The records so far, and the scroll offset.
  std::vector<std::string> received(float* scroll = nullptr) {
    // the list posts its messages to the window: the first answer may
    // come before them
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    (void)window_.send_message(Message(msg_ask), &reply);
    std::vector<std::string> received;
    for (std::int32_t i = 0; auto record = reply.find_string("received", i);
         i++) {
      received.emplace_back(*record);
    }
    if (scroll != nullptr) {
      *scroll = reply.get_float("scroll", -1);
    }
    return received;
  }

  ManualClock& time() { return clock_; }

 private:
  ManualClock clock_;
  test::FixedTextSystem text_;
  Messenger window_;
};

TEST(ListViewMouseTest, OneItemIsSelectedWithMouseAndKeys) {
  // What is tested: In a single selection list of six items of 17 pixels
  // in 50 pixels: a click on item 1 and a second one at once; the mouse
  // pressed on item 0, moved to item 2 and released there; then Down,
  // Home, End and Enter.
  // Success criteria: The click selects item 1; the second click is a
  // double click and invokes. Pressing selects item 0, the selection
  // follows the mouse to item 2 and is reported there at once (ADR-140;
  // Haiku reported it at the release); the release on item 2 reports
  // nothing more. Down selects item 3 and scrolls it into view
  // (bottom 68 − 50 = 18); Home selects item 0 at the top, End item 5 at
  // the bottom (102 − 50 = 52); Enter invokes with item 5.
  // Why it matters: Choosing from a list with mouse and keyboard works as
  // in Haiku.
  //
  // Given
  RunningList list(widgets::ListViewType::single_selection);

  // When
  list.mouse(msg_mouse_down, 1, 1);
  list.mouse(msg_mouse_up, 1, 0);
  list.click(1);
  const std::vector<std::string> clicked = list.received();
  list.mouse(msg_mouse_down, 0, 1);
  list.mouse(msg_mouse_moved, 2, 1);
  const std::vector<std::string> pressed = list.received();
  list.mouse(msg_mouse_up, 2, 0);
  const std::vector<std::string> released = list.received();
  list.key(std::string(1, keys::down_arrow));
  float down = -1;
  const std::vector<std::string> keyed = list.received(&down);
  list.key(std::string(1, keys::home));
  float home = -1;
  (void)list.received(&home);
  list.key(std::string(1, keys::end));
  list.key(std::string(1, keys::enter));
  float end = -1;
  const std::vector<std::string> all = list.received(&end);

  // Then
  EXPECT_EQ(clicked, (std::vector<std::string>{"s1", "i1"}));
  EXPECT_EQ(pressed, (std::vector<std::string>{"s1", "i1", "s0", "s2"}));
  EXPECT_EQ(released, (std::vector<std::string>{"s1", "i1", "s0", "s2"}));
  EXPECT_EQ(keyed.back(), "s3");
  EXPECT_EQ(down, 18);
  EXPECT_EQ(home, 0);
  EXPECT_EQ(end, 52);
  EXPECT_EQ(all, (std::vector<std::string>{"s1", "i1", "s0", "s2", "s3", "s0",
                                           "s5", "i5"}));
}

TEST(ListViewMouseTest, SeveralItemsAreSelectedWithShiftAndCommand) {
  // What is tested: In a multiple selection list of six items with item 2
  // disabled, all visible: a click on item 0, Shift+click on item 3,
  // Command+click on item 1, a click on the disabled item 2; then Down,
  // Shift+Down twice, Shift+Up and Enter. Success criteria: Shift extends the
  // selection to item 3, leaving the disabled item out; Command toggles item 1;
  // a click on a disabled item deselects all. Down with nothing selected
  // selects the first item; Shift+Down extends past the disabled item, Shift+Up
  // takes the last one back. Enter invokes with all selected indices. Why it
  // matters: Selecting several items works as in Haiku.
  //
  // Given
  RunningList list(widgets::ListViewType::multiple_selection, true);

  // When
  list.click(0);
  list.click(3, Modifier::shift);
  list.click(1, Modifier::command);
  list.click(2);
  const std::vector<std::string> clicked = list.received();
  list.key(std::string(1, keys::down_arrow));
  list.key(std::string(1, keys::down_arrow), Modifier::shift);
  list.key(std::string(1, keys::down_arrow), Modifier::shift);
  list.key(std::string(1, keys::up_arrow), Modifier::shift);
  list.key(std::string(1, keys::enter));
  const std::vector<std::string> all = list.received();

  // Then
  EXPECT_EQ(clicked, (std::vector<std::string>{"s0", "s013", "s03", "s"}));
  EXPECT_EQ(all, (std::vector<std::string>{"s0", "s013", "s03", "s", "s0",
                                           "s01", "s013", "s01", "i01"}));
}

TEST(ListViewMouseTest, ShiftedKeysGrowAndShrinkTheSelection) {
  // What is tested: In a multiple selection list of six items of 17
  // pixels in 50 pixels: Page Down twice and Page Up twice; then a click
  // on item 1, Shift+Down, Shift+Up twice and Space; a click on item 2,
  // Shift+Home and Shift+End.
  // Success criteria: Page Down scrolls by the list's height (50), but
  // not past the last item (102 − 50 = 52); Page Up goes back by 50 and
  // not above 0, without changing the selection.
  // Shift+Down extends item 1 by item 2; the first Shift+Up takes item 2
  // back, the second extends upwards by item 0. Space invokes with the
  // selection. Shift+Home extends the selection from item 2 to the top,
  // Shift+End from there to the end.
  // Why it matters: Selecting ranges by keyboard and paging work as in
  // Haiku.
  //
  // Given
  RunningList list(widgets::ListViewType::multiple_selection);
  const auto scrolled = [&] {
    float scroll = -1;
    (void)list.received(&scroll);
    return scroll;
  };

  // When
  list.key(std::string(1, keys::page_down));
  const float page = scrolled();
  list.key(std::string(1, keys::page_down));
  const float last = scrolled();
  list.key(std::string(1, keys::page_up));
  const float back = scrolled();
  list.key(std::string(1, keys::page_up));
  const float top = scrolled();
  list.click(1);
  list.key(std::string(1, keys::down_arrow), Modifier::shift);
  list.key(std::string(1, keys::up_arrow), Modifier::shift);
  list.key(std::string(1, keys::up_arrow), Modifier::shift);
  list.key(std::string(1, keys::space));
  list.click(2);
  list.key(std::string(1, keys::home), Modifier::shift);
  list.key(std::string(1, keys::end), Modifier::shift);
  const std::vector<std::string> all = list.received();

  // Then
  EXPECT_EQ(page, 50);
  EXPECT_EQ(last, 52);
  EXPECT_EQ(back, 2);
  EXPECT_EQ(top, 0);
  EXPECT_EQ(all, (std::vector<std::string>{"s1", "s12", "s1", "s01", "i01",
                                           "s2", "s012", "s012345"}));
}

TEST(ListViewMouseTest, TheScrollBarCoversAllItems) {
  // What is tested: A list of 100 × 50 in a ScrollView with a vertical
  // scroll bar, six items of 17 pixels added after attaching; then the
  // list focused.
  // Success criteria: The scroll range is all items' height less the
  // list's, 102 − 50; the proportion is the visible part, the small step
  // an item and the large step a page. Focusing the list highlights the
  // scroll view's border.
  // Why it matters: A long list is scrolled through its scroll view.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Window window({0, 0, 200, 100}, "lists");
  auto owned =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "list");
  widgets::ListView& list = *owned;
  auto& scroll = dynamic_cast<widgets::ScrollView&>(
      *window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(owned), follow_left_top, ViewFlags{}, false,
          true)));

  // When
  for (int i = 0; i < 6; i++) {
    list.add_item(
        std::make_unique<widgets::StringItem>("Item " + std::to_string(i)));
  }
  list.make_focus(true);
  widgets::ScrollBar* bar = scroll.scroll_bar(layout::Orientation::vertical);
  ASSERT_NE(bar, nullptr);
  const float min = bar->range().min;
  const float max = bar->range().max;
  float small_step = -1;
  float large_step = -1;
  bar->get_steps(&small_step, &large_step);

  // Then
  EXPECT_EQ(list.bounds().height(), 50);
  EXPECT_EQ(min, 0);
  EXPECT_EQ(max, 102 - 50);
  EXPECT_FLOAT_EQ(bar->proportion(), 50.0F / 102);
  EXPECT_EQ(small_step, 17);
  EXPECT_EQ(large_step, 50);
  EXPECT_TRUE(scroll.is_border_highlighted());
  text::TextSystem::set_default(nullptr);
}

// An item that records the text color the list gives it.
class ColorItem : public widgets::StringItem {
 public:
  using widgets::StringItem::StringItem;

  void draw_item(View* owner, look::DrawContext& context, gfx::Rect frame,
                 const gfx::Color& text_color, bool complete) override {
    color = text_color;
    widgets::StringItem::draw_item(owner, context, frame, text_color, complete);
  }

  gfx::Color color{0, 0, 0, 0};
};

TEST(ListViewMouseTest, DisabledItemsAreDrawnFainter) {
  // What is tested: A list in a window with an enabled and a disabled item,
  //   drawn with Haiku's light colors and with the dark ones; the disabled
  //   item replaced by a plain item of another height.
  // Success criteria: On the light colors (dark text) a disabled item's
  //   text is lighter than an enabled one's, on the dark colors (light
  //   text) darker. The replacement of another height moves the vertical
  //   bar's range.
  // Why it matters: Haiku tints the text of disabled items toward the
  //   background, whichever the scheme.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Window window({0, 0, 200, 100}, "colors");
  auto owned =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 20}, "list");
  widgets::ListView& list = *owned;
  auto& scroll = dynamic_cast<widgets::ScrollView&>(
      *window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(owned), follow_left_top, ViewFlags{}, false,
          true)));
  auto enabled = std::make_unique<ColorItem>("on");
  const ColorItem& on = *enabled;
  auto disabled = std::make_unique<ColorItem>("off");
  disabled->set_enabled(false);
  const ColorItem& off = *disabled;
  list.add_item(std::move(enabled));
  list.add_item(std::move(disabled));
  const auto draw = [&list](const look::Palette& palette) {
    const gfx::extension::Caps caps;
    const test::FixedTextSystem text;
    list.invalidate();
    (void)list.record_tree(
        {.caps = caps, .palette = palette, .text = text, .scale = 1});
  };
  const auto brightness = [](const gfx::Color& color) {
    return color.r + color.g + color.b;
  };
  const float max_before =
      scroll.scroll_bar(layout::Orientation::vertical)->range().max;

  // When
  draw(look::Palette::light());
  const float light_on = brightness(on.color);
  const float light_off = brightness(off.color);
  draw(look::Palette::dark());
  const float dark_on = brightness(on.color);
  const float dark_off = brightness(off.color);
  (void)list.replace_item(1, std::make_unique<PlainItem>());
  const float max_after =
      scroll.scroll_bar(layout::Orientation::vertical)->range().max;
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_GT(light_off, light_on);
  EXPECT_LT(dark_off, dark_on);
  EXPECT_EQ(max_before, 34 - 20);
  EXPECT_EQ(max_after, 17 + list.look().list_row_height(13) - 20);
}

// The window "Lists" of a DrivenList: it records the selection and
// invocation messages of its list as ListWindow does.
class RecordingWindow : public Window {
 public:
  RecordingWindow()
      : Window({100, 100, 400, 300}, "Lists", WindowLook::titled) {}

  void message_received(Message* message) override {
    if (message->what != msg_selected && message->what != msg_invoked) {
      Window::message_received(message);
      return;
    }
    std::string record = message->what == msg_selected ? "s" : "i";
    for (std::int32_t i = 0; auto index = message->find_int32("index", i);
         i++) {
      record += std::to_string(*index);
    }
    received.push_back(record);
  }

  std::vector<std::string> received;
};

// A list that reports the drags it is asked to start, and starts them.
class DraggingList : public widgets::ListView {
 public:
  using widgets::ListView::ListView;

  bool initiate_drag(gfx::Point /*where*/, std::int32_t index,
                     bool was_selected) override {
    drags.push_back(std::to_string(index) + (was_selected ? "+" : "-"));
    return true;
  }

  std::vector<std::string> drags;
};

// An application with the window "Lists" (RecordingWindow) and a list "list"
// of 100 x \a height at 0, 0 with \a labels (items of 17 pixels; a label
// starting with "!" is disabled), on the test clock; a DraggingList if asked.
class DrivenList {
 public:
  DrivenList(widgets::ListViewType type, const std::vector<std::string>& labels,
             float height = 50, bool dragging = false)
      : app_("application/x-vnd.ngui-list-view-test"), driver_(app_) {
    text::TextSystem::set_default(&text_);
    auto window = std::make_unique<RecordingWindow>();
    std::unique_ptr<widgets::ListView> list =
        dragging ? std::make_unique<DraggingList>(gfx::Rect{0, 0, 100, height},
                                                  "list", type)
                 : std::make_unique<widgets::ListView>(
                       gfx::Rect{0, 0, 100, height}, "list", type);
    for (const std::string& label : labels) {
      auto item = std::make_unique<widgets::StringItem>(label);
      item->set_enabled(!label.starts_with("!"));
      list->add_item(std::move(item));
    }
    list->set_selection_message(std::make_unique<Message>(msg_selected));
    list->set_invocation_message(std::make_unique<Message>(msg_invoked));
    (void)window->add_child(std::move(list));
    window->show();
    messenger_ = *Looper::run(std::move(window));
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    window_ = driver_.window("Lists");
    window_.platform_window()->activate();
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  ~DrivenList() {
    (void)messenger_.send_message(msg_quit_requested);
    EXPECT_TRUE(messenger_.wait_for_looper_quit(5s).has_value());
    text::TextSystem::set_default(nullptr);
  }
  DrivenList(const DrivenList&) = delete;
  DrivenList& operator=(const DrivenList&) = delete;
  DrivenList(DrivenList&&) = delete;
  DrivenList& operator=(DrivenList&&) = delete;

  test::Driver& driver() { return driver_; }

  // \a work's result for the list, on the window's thread.
  template <typename Work>
  auto with(Work work) {
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    return window_.find<widgets::ListView>("list").with<widgets::ListView>(
        work);
  }

  // The selection and invocation messages so far ("s" or "i" and the
  // indices).
  std::vector<std::string> received() {
    return with([](widgets::ListView& list) {
             return dynamic_cast<RecordingWindow*>(list.window())->received;
           })
        .value_or(std::vector<std::string>{});
  }

  // The selected indices.
  std::vector<std::int32_t> selected() {
    return with([](widgets::ListView& list) { return selection(list); })
        .value_or(std::vector<std::int32_t>{});
  }

  // The list's scroll offset.
  float scroll() {
    return with([](widgets::ListView& list) { return list.bounds().y0; })
        .value_or(-1.0F);
  }

  // The mouse event \a what at \a where in the window.
  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons = 1,
             ModifierFlags modifiers = {}) {
    platform::HeadlessWindow* platform = window_.platform_window();
    ASSERT_NE(platform, nullptr);
    Message message(what);
    (void)message.add_int64("when", Clock::get_default().now().count());
    const gfx::Point offset = platform->frame_layout().content_offset;
    (void)message.add_point("where", {where.x + offset.x, where.y + offset.y});
    (void)message.add_int32("buttons", what == msg_mouse_up ? 0 : buttons);
    (void)add_modifiers(message, modifiers);
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    EXPECT_TRUE(platform->send(message).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // A click at \a where; the clock moves on by \a after.
  void click(gfx::Point where, ModifierFlags modifiers = {},
             Clock::Time after = 1s) {
    mouse(msg_mouse_down, where, 1, modifiers);
    mouse(msg_mouse_up, where, 0, modifiers);
    EXPECT_TRUE(driver_.advance(after).has_value());
  }

  // The key \a key with \a modifiers.
  void key(char key, ModifierFlags modifiers = {}) {
    EXPECT_TRUE(driver_.key(key, modifiers).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // Scripting: \a message to the list, the reply.
  Message script(Message message) {
    (void)message.add_specifier("View", "list");
    (void)message.add_specifier("Window", "Lists");
    Message reply;
    EXPECT_TRUE(Messenger(&app_).send_message(message, &reply, 5s).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    return reply;
  }

 private:
  test::TestEnvironment environment_;
  test::FixedTextSystem text_;
  Application app_;
  test::Driver driver_;
  Messenger messenger_;
  test::WindowRef window_;
};

// The labels "Item 0" to "Item \a count - 1"; those in \a disabled start
// with "!".
std::vector<std::string> numbered(int count,
                                  std::initializer_list<int> disabled = {}) {
  std::vector<std::string> labels;
  for (int i = 0; i < count; i++) {
    const bool off = std::ranges::find(disabled, i) != disabled.end();
    labels.push_back((off ? "!Item " : "Item ") + std::to_string(i));
  }
  return labels;
}

TEST(ListViewMouseTest, TheMouseBeyondTheListPicksTheEnds) {
  // What is tested: In a single selection list of six items of 17 pixels
  //   in 50: item 0 pressed, the mouse moved above the list, below all
  //   items, beside the list, above it again, and released below all items;
  //   then pressed twice on item 1 without a release in between and released.
  // Success criteria: Above the list the first item stays; below all items
  //   the selection follows to the last one (5) and the list scrolls to it
  //   (52), beside the list nothing changes; just above it again the
  //   selection follows to the item there (2) and the list scrolls up to it
  //   (34). Released off the items, the item pressed (0) is selected again,
  //   as in Haiku. Each of these changes sends the selection message once
  //   (0, 5, 2, 0). A second press while the first is held is not a new
  //   click: item 1 is selected once.
  // Why it matters: Dragging past the ends of a list scrolls it to them;
  //   releasing off the list takes the choice back.
  //
  // Given
  DrivenList list(widgets::ListViewType::single_selection, numbered(6));

  // When
  list.mouse(msg_mouse_down, {20, 8});
  list.mouse(msg_mouse_moved, {20, -10});
  const std::vector<std::int32_t> above = list.selected();
  list.mouse(msg_mouse_moved, {20, 150});
  const std::vector<std::int32_t> below = list.selected();
  const float scrolled = list.scroll();
  list.mouse(msg_mouse_moved, {150, 20});
  const std::vector<std::int32_t> beside = list.selected();
  list.mouse(msg_mouse_moved, {20, -10});
  const std::vector<std::int32_t> back_above = list.selected();
  const float back_at_top = list.scroll();
  list.mouse(msg_mouse_up, {20, 150});
  const std::vector<std::int32_t> released = list.selected();
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.with([](widgets::ListView& view) {
    view.scroll_to(gfx::Point{0, 0});
    return true;
  });
  list.mouse(msg_mouse_down, {20, 25});
  list.mouse(msg_mouse_down, {20, 25});
  list.mouse(msg_mouse_up, {20, 25});

  // Then
  EXPECT_EQ(above, std::vector<std::int32_t>{0});
  EXPECT_EQ(below, std::vector<std::int32_t>{5});
  EXPECT_EQ(scrolled, 52);
  EXPECT_EQ(beside, std::vector<std::int32_t>{5});
  EXPECT_EQ(back_above, std::vector<std::int32_t>{2});
  EXPECT_EQ(back_at_top, 34);
  EXPECT_EQ(released, std::vector<std::int32_t>{0});
  EXPECT_EQ(list.received(),
            (std::vector<std::string>{"s0", "s5", "s2", "s0", "s1"}));
}

TEST(ListViewMouseTest, TheSelectionIsNotifiedWhileItFollowsTheMouse) {
  // What is tested: In a single selection list of four items of 17 pixels
  //   with item 2 disabled: item 0 pressed, the mouse moved to item 1, moved
  //   within item 1, over the disabled item 2 and to item 3 and released
  //   there; item 0 pressed, the mouse moved to item 1 and back and released
  //   on item 0; item 1 pressed and released below all items.
  // Success criteria: The selection message is sent once for each item the
  //   selection reaches, when it reaches it (0, 1, 3); a move within an
  //   item, a move over the disabled item and the release on the item that
  //   is selected already send nothing. Back on the pressed item the
  //   messages are 0, 1, 0. Released off the items with the pressed item
  //   still selected, only the press sent a message (1).
  // Why it matters: ADR-140: a change of a list's selection always
  //   notifies, from user input too, and what changes nothing notifies
  //   nothing. The selection followed the mouse silently, so an application
  //   that mirrors it from the message saw it only at the release, and a
  //   release off the items reported a selection that had not changed.
  //
  // Given
  DrivenList list(widgets::ListViewType::single_selection, numbered(4, {2}),
                  102);

  // When
  list.mouse(msg_mouse_down, {20, 8});
  list.mouse(msg_mouse_moved, {20, 25});
  list.mouse(msg_mouse_moved, {20, 28});
  list.mouse(msg_mouse_moved, {20, 42});
  const std::vector<std::int32_t> over_disabled = list.selected();
  list.mouse(msg_mouse_moved, {20, 59});
  const std::vector<std::string> before_release = list.received();
  list.mouse(msg_mouse_up, {20, 59});
  const std::vector<std::string> followed = list.received();
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.mouse(msg_mouse_down, {20, 8});
  list.mouse(msg_mouse_moved, {20, 25});
  list.mouse(msg_mouse_moved, {20, 8});
  list.mouse(msg_mouse_up, {20, 8});
  const std::vector<std::string> back = list.received();
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.mouse(msg_mouse_down, {20, 25});
  list.mouse(msg_mouse_up, {20, 90});

  // Then
  EXPECT_EQ(over_disabled, std::vector<std::int32_t>{1});
  EXPECT_EQ(before_release, (std::vector<std::string>{"s0", "s1", "s3"}));
  EXPECT_EQ(followed, before_release);
  EXPECT_EQ(back,
            (std::vector<std::string>{"s0", "s1", "s3", "s0", "s1", "s0"}));
  EXPECT_EQ(list.received(), (std::vector<std::string>{"s0", "s1", "s3", "s0",
                                                       "s1", "s0", "s1"}));
  EXPECT_EQ(list.selected(), std::vector<std::int32_t>{1});
}

TEST(ListViewMouseTest, AListTakenOutOfItsWindowLetsGoOfThePress) {
  // What is tested: A single selection list a b c in a window (items of 17
  //   pixels): pressed on a, taken out of the window and added again
  //   without a release, the mouse then moved over c; after that a press on
  //   b.
  // Success criteria: a stays selected while the mouse moves; the new press
  //   selects b.
  // Why it matters: The window drops the mouse capture of a view that
  //   leaves, so the release never reaches it. The list kept the press: the
  //   selection followed a mouse that merely passed over it, and the next
  //   press was taken for a second button and ignored.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 200, 200}, "press");
  auto* list = dynamic_cast<widgets::ListView*>(
      window.add_child(std::make_unique<widgets::ListView>(
          gfx::Rect{0, 0, 100, 100}, "list",
          widgets::ListViewType::single_selection)));
  for (const char* label : {"a", "b", "c"}) {
    list->add_item(std::make_unique<widgets::StringItem>(label));
  }

  // When
  list->mouse_down({10, 5});
  const std::vector<std::int32_t> pressed = selection(*list);
  std::unique_ptr<View> taken = list->remove_self();
  (void)window.add_child(std::move(taken));
  list->mouse_moved({10, 40}, MouseTransit::inside, nullptr);
  const std::vector<std::int32_t> moved = selection(*list);
  list->mouse_down({10, 22});
  const std::vector<std::int32_t> pressed_again = selection(*list);
  list->mouse_up({10, 22});
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(pressed, std::vector<std::int32_t>{0});
  EXPECT_EQ(moved, std::vector<std::int32_t>{0});
  EXPECT_EQ(pressed_again, std::vector<std::int32_t>{1});
}

TEST(ListViewMouseTest, ClicksBelowTheItemsSelectNothing) {
  // What is tested: In a single selection list of two items in 50 pixels:
  //   a click below the items; pressed below them, moved there and released
  //   on item 0;
  //   pressed below them and released outside the list.
  // Success criteria: A click or a move below the items changes nothing;
  //   released on
  //   item 0 it selects item 0 (Haiku's MouseUp() selects where the mouse
  //   is released); released outside nothing more happens.
  // Why it matters: The empty part of a list is not an item.
  //
  // Given
  DrivenList list(widgets::ListViewType::single_selection, numbered(2));

  // When
  list.click({20, 45});
  const std::vector<std::string> below = list.received();
  list.mouse(msg_mouse_down, {20, 45});
  list.mouse(msg_mouse_moved, {20, 40});
  const std::vector<std::int32_t> moved_below = list.selected();
  list.mouse(msg_mouse_up, {20, 8});
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.mouse(msg_mouse_down, {20, 45});
  list.mouse(msg_mouse_up, {20, 120});

  // Then
  EXPECT_TRUE(below.empty());
  EXPECT_TRUE(moved_below.empty());
  EXPECT_EQ(list.received(), std::vector<std::string>{"s0"});
  EXPECT_EQ(list.selected(), std::vector<std::int32_t>{0});
}

TEST(ListViewMouseTest, ADoubleClickOnADisabledItemOnlyDeselects) {
  // What is tested: In a multiple selection list of four items with item 2
  //   disabled: item 0 clicked; item 2 clicked twice quickly; item 1
  //   clicked, then Command+clicked twice quickly; Shift+clicks on item 3,
  //   item 0 and item 1; in a single selection
  //   list, item 1 clicked and Command+clicked.
  // Success criteria: A click on the disabled item deselects all, the
  //   second one too and invokes nothing. Command+click toggles item 1 off;
  //   the quick second Command+click is no double click on a selected item
  //   (nothing is selected) and toggles it on again. Shift extends to item
  //   3 (leaving out the disabled item) and to item 0; Shift+click inside
  //   the selection cuts it back to item 1. In the single
  //   selection list Command+click deselects the selected item; its message
  //   names index -1, as Haiku's does.
  // Why it matters: A double click invokes only what is selected; disabled
  //   items never are.
  //
  // Given
  std::vector<std::string> multiple;
  std::vector<std::string> single;

  // When
  {
    DrivenList list(widgets::ListViewType::multiple_selection, numbered(4, {2}),
                    102);
    list.click({20, 8});
    list.click({20, 42}, {}, 100ms);
    list.click({20, 42});
    list.click({20, 25});
    list.click({20, 25}, Modifier::command, 100ms);
    list.click({20, 25}, Modifier::command);
    list.click({20, 59}, Modifier::shift);
    list.click({20, 8}, Modifier::shift);
    list.click({20, 25}, Modifier::shift);
    multiple = list.received();
  }
  {
    DrivenList list(widgets::ListViewType::single_selection, numbered(4));
    list.click({20, 25});
    list.click({20, 25}, Modifier::command);
    single = list.received();
  }

  // Then
  EXPECT_EQ(multiple, (std::vector<std::string>{"s0", "s", "s1", "s", "s1",
                                                "s13", "s013", "s01"}));
  EXPECT_EQ(single, (std::vector<std::string>{"s1", "s-1"}));
}

TEST(ListViewMouseTest, AListMayStartADragFromAnItem) {
  // What is tested: In a single selection list whose initiate_drag() starts
  //   drags: item 1 pressed, the mouse moved 3 pixels, then 10 pixels to
  //   item 2 and released there; item 2 pressed and moved 10 pixels.
  // Success criteria: A move of less than 5 pixels starts no drag; the
  //   move of 10 asks to drag item 1, which was not selected before the
  //   press ("1-"), once. While dragging the selection stays on item 1,
  //   and the release keeps it. The drag from item 2 says it was selected
  //   ("2+").
  // Why it matters: Lists are drag sources (Tracker, Mail's attachments);
  //   a drag must not change the selection.
  //
  // Given
  DrivenList list(widgets::ListViewType::single_selection, numbered(4), 50,
                  true);
  const auto drags = [&list] {
    return list
        .with([](widgets::ListView& view) {
          return dynamic_cast<DraggingList&>(view).drags;
        })
        .value_or(std::vector<std::string>{});
  };

  // When
  list.mouse(msg_mouse_down, {20, 25});
  list.mouse(msg_mouse_moved, {20, 28});
  const std::vector<std::string> small = drags();
  list.mouse(msg_mouse_moved, {20, 38});
  list.mouse(msg_mouse_moved, {20, 40});
  const std::vector<std::int32_t> dragging = list.selected();
  list.mouse(msg_mouse_up, {20, 40});
  const std::vector<std::int32_t> dropped = list.selected();
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.click({20, 42});
  list.mouse(msg_mouse_down, {20, 42});
  list.mouse(msg_mouse_moved, {30, 42});
  list.mouse(msg_mouse_up, {30, 42});

  // Then
  EXPECT_TRUE(small.empty());
  EXPECT_EQ(dragging, std::vector<std::int32_t>{1});
  EXPECT_EQ(dropped, std::vector<std::int32_t>{1});
  EXPECT_EQ(drags(), (std::vector<std::string>{"1-", "2+"}));
}

TEST(ListViewMouseTest, KeysAtTheEndsAndOtherKeysChangeNothing) {
  // What is tested: In a multiple selection list of six items with item 2
  //   disabled, all in view: item 3 clicked, Shift+Up three times (to
  //   item 0), Shift+Down twice; Up at the first item, Down at the last;
  //   the key "a". An empty list: Page Down.
  // Success criteria: Shift+Up extends past the disabled item: {0, 1, 3};
  //   at the top it does nothing more;
  //   Shift+Down then shrinks from the top, skipping the disabled item:
  //   {1, 3}, then {3}. Up at the first and Down at the last item keep
  //   them; "a" is not the list's and changes nothing. An empty list does
  //   not scroll.
  // Why it matters: Keyboard selection must stop at the ends and skip
  //   items that cannot be chosen.
  //
  // Given
  std::vector<std::string> received;
  std::vector<std::int32_t> first;
  std::vector<std::int32_t> last;
  float empty_scroll = -1;

  // When
  {
    DrivenList list(widgets::ListViewType::multiple_selection, numbered(6, {2}),
                    102);
    list.click({20, 59});
    list.key(keys::up_arrow, Modifier::shift);
    list.key(keys::up_arrow, Modifier::shift);
    list.key(keys::up_arrow, Modifier::shift);
    list.key(keys::down_arrow, Modifier::shift);
    list.key(keys::down_arrow, Modifier::shift);
    received = list.received();
    list.key(keys::home);
    list.key(keys::up_arrow);
    first = list.selected();
    list.key(keys::end);
    list.key(keys::down_arrow);
    list.key('a');
    last = list.selected();
  }
  {
    DrivenList list(widgets::ListViewType::single_selection, {});
    list.key(keys::page_down);
    empty_scroll = list.scroll();
  }

  // Then
  EXPECT_EQ(received,
            (std::vector<std::string>{"s3", "s13", "s013", "s13", "s3"}));
  EXPECT_EQ(first, std::vector<std::int32_t>{0});
  EXPECT_EQ(last, std::vector<std::int32_t>{5});
  EXPECT_EQ(empty_scroll, 0);
}

TEST(ListViewMouseTest, ScriptsSelectAndInvokeAWholeSelection) {
  // What is tested: Scripting a multiple selection list of four items:
  //   set "Selection" true (direct), execute "Selection", set it false; set
  //   "Selection" of the last item (reverse index 1) true; set "Selection"
  //   of item 1 and of all without data, and of item 9; get "Suites" and the
  //   supported suites. Then execute "Item" with a range of two in a single
  //   selection list.
  // Success criteria: All four are selected and invoked, then deselected;
  //   reverse index 1, counted from the end, selects item 3. Without data the
  //   reply is an error, item 9 is out_of_range. The suites begin with
  //   "suite/vnd.Be-list-view", then the view's. A range of two in a single
  //   selection list is invalid_argument.
  // Why it matters: Haiku's list scripting (specification 20.7) lets tests
  //   and remote scripts choose and invoke entries.
  //
  // Given
  std::vector<std::string> received;
  Message without_data;
  Message whole_without_data;
  Message beyond;
  Message suites;
  Message supported;
  Message two_in_single;
  std::vector<std::string> single_received;

  // When
  {
    DrivenList list(widgets::ListViewType::multiple_selection, numbered(4));
    const auto selection_set = [&list](bool on) {
      Message message(msg_set_property);
      (void)message.add_bool("data", on);
      (void)message.add_specifier("Selection");
      return list.script(message);
    };
    (void)selection_set(true);
    Message execute(msg_execute_property);
    (void)execute.add_specifier("Selection");
    (void)list.script(execute);
    (void)selection_set(false);
    Message reverse(reverse_index_specifier);
    (void)reverse.add_string("property", "Selection");
    (void)reverse.add_int32("index", 1);
    Message last(msg_set_property);
    (void)last.add_bool("data", true);
    (void)last.add_specifier(reverse);
    (void)list.script(last);
    Message no_data(msg_set_property);
    (void)no_data.add_specifier("Selection", 1);
    without_data = list.script(no_data);
    Message all_no_data(msg_set_property);
    (void)all_no_data.add_specifier("Selection");
    whole_without_data = list.script(all_no_data);
    Message nine(msg_set_property);
    (void)nine.add_bool("data", true);
    (void)nine.add_specifier("Selection", 9);
    beyond = list.script(nine);
    Message ask_suites(msg_get_property);
    (void)ask_suites.add_specifier("Suites");
    suites = list.script(ask_suites);
    supported = list.script(Message(msg_get_supported_suites));
    received = list.received();
  }
  {
    DrivenList list(widgets::ListViewType::single_selection, numbered(4));
    Message range(msg_execute_property);
    (void)range.add_specifier("Item", 0, 2);
    two_in_single = list.script(range);
    single_received = list.received();
  }

  // Then
  EXPECT_EQ(received, (std::vector<std::string>{"s0123", "i0123", "s", "s3"}));
  EXPECT_FALSE(scripting_result(without_data).has_value());
  EXPECT_FALSE(scripting_result(whole_without_data).has_value());
  ASSERT_FALSE(scripting_result(beyond).has_value());
  EXPECT_EQ(scripting_result(beyond).error().code, ErrorCode::out_of_range);
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Be-list-view");
  EXPECT_EQ(suites.find_string("suites", 1).value_or(""), "suite/vnd.Be-view");
  EXPECT_EQ(supported.get_string("suites", ""), "suite/vnd.Be-list-view");
  ASSERT_FALSE(scripting_result(two_in_single).has_value());
  EXPECT_EQ(scripting_result(two_in_single).error().code,
            ErrorCode::invalid_argument);
  EXPECT_TRUE(single_received.empty());
}

TEST(ListViewMouseTest, AHorizontalBarCoversTheWidestItem) {
  // What is tested: A list of 100 x 50 in a scroll view with both bars, in
  //   a window: two short items; then a long item of 30 characters (210
  //   pixels); then the scroll view made 50 pixels wider; then the list
  //   emptied.
  // Success criteria: With the short items the horizontal bar has no range;
  //   with the long one its range is the item's width less the bar's
  //   (210 - 101) and its proportion the visible part. Wider, the list is
  //   laid out anew and the range shrinks by 50. Empty, the bars have no
  //   range.
  // Why it matters: Wide items are reached by scrolling sideways, as in
  //   Haiku.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Window window({0, 0, 300, 200}, "wide");
  auto owned =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "list");
  widgets::ListView& list = *owned;
  auto& scroll = dynamic_cast<widgets::ScrollView&>(
      *window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(owned), follow_left_top, ViewFlags{}, true,
          true)));
  widgets::ScrollBar* bar = scroll.scroll_bar(layout::Orientation::horizontal);
  const auto range = [bar] {
    const float max = bar->range().max;
    return max;
  };
  list.set_resizing_mode(follow_all);

  // When
  list.add_item(std::make_unique<widgets::StringItem>("a"));
  list.add_item(std::make_unique<widgets::StringItem>("b"));
  const float short_items = range();
  list.add_item(std::make_unique<widgets::StringItem>(std::string(30, 'x')));
  const float long_item = range();
  const float bar_width = bar->bounds().width();
  scroll.resize_by(50, 0);
  const float wider = range();
  list.make_empty();
  const float emptied = range();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(short_items, 0);
  EXPECT_EQ(
      long_item,
      std::round(210 + list.look().default_label_spacing(fixed) - bar_width));
  EXPECT_EQ(wider, long_item - 50);
  EXPECT_EQ(emptied, 0);
}

// A list that notes the item a drag would begin with and lets none begin.
class NotingList : public widgets::ListView {
 public:
  NotingList()
      : ListView(gfx::Rect{0, 0, 100, 100}, "list",
                 widgets::ListViewType::single_selection) {}

  bool initiate_drag(gfx::Point /*where*/, std::int32_t index,
                     bool /*was_selected*/) override {
    dragged = index;
    return false;
  }

  std::int32_t dragged = -1;
};

TEST(ListViewMouseTest, AHeldPressFollowsItsItem) {
  // What is tested: A single selection list a b c: b pressed, a removed
  //   while the button is held and the mouse moved far enough for a drag;
  //   then the last item, c, pressed, removed while held, and the mouse
  //   moved again.
  // Success criteria: initiate_drag() gets the place b has by then, 0; it
  //   is not called for c, which is gone.
  // Why it matters: The list kept the index of the press while its items
  //   moved up, and took the next item for the pressed one (defect analysis
  //   2026-12-21T19-10-20, finding 13).
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> text_default(&text);
  Window window({0, 0, 200, 200}, "press");
  auto* list = dynamic_cast<NotingList*>(
      window.add_child(std::make_unique<NotingList>()));
  for (const char* label : {"a", "b", "c"}) {
    list->add_item(std::make_unique<widgets::StringItem>(label));
  }

  // When
  list->mouse_down({10, 22});
  (void)list->remove_item(0);
  list->mouse_moved({40, 22}, MouseTransit::inside, nullptr);
  const std::int32_t dragged = list->dragged;
  list->mouse_up({40, 22});
  list->dragged = -1;
  list->mouse_down({10, 22});
  (void)list->remove_item(1);
  list->mouse_moved({40, 22}, MouseTransit::inside, nullptr);
  const std::int32_t dragged_gone = list->dragged;
  list->mouse_up({40, 22});

  // Then
  EXPECT_EQ(dragged, 0);
  EXPECT_EQ(dragged_gone, -1);
  EXPECT_EQ(list->count_items(), 1);
}

}  // namespace
