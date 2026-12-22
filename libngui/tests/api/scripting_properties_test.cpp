/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/property_info.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// What the list sends when it is invoked.
constexpr std::uint32_t msg_invoked = four_char_code("INVK");

// The window "Settings": a box "box" with a check box "check", a text
// control "name", a list "list" of four items, which sends msg_invoked to
// the window when invoked, and a password field "password" with "secret".
class SettingsWindow : public Window {
 public:
  SettingsWindow()
      : Window({100, 100, 400, 300}, "Settings", WindowLook::titled) {
    auto box =
        std::make_unique<widgets::GroupBox>(gfx::Rect{10, 10, 290, 190}, "box");
    box->add_child(std::make_unique<widgets::CheckBox>(
        gfx::Rect{10, 10, 200, 30}, "check", "Save automatically", nullptr));
    box->add_child(std::make_unique<widgets::TextField>(
        gfx::Rect{10, 40, 250, 60}, "name", "Name:", "Haiku", nullptr));
    auto list = std::make_unique<widgets::ListView>(
        gfx::Rect{10, 70, 250, 170}, "list",
        widgets::ListViewType::multiple_selection);
    for (const char* item : {"One", "Two", "Three", "Four"}) {
      list->add_item(std::make_unique<widgets::StringItem>(item));
    }
    list->set_invocation_message(std::make_unique<Message>(msg_invoked));
    box->add_child(std::move(list));
    auto password = std::make_unique<widgets::TextField>(
        gfx::Rect{10, 172, 250, 188}, "password", "Password:", "", nullptr);
    password->text_view()->hide_typing(true);
    password->set_text("secret");
    box->add_child(std::move(password));
    add_child(std::move(box));
  }
};

// A scripting message: \a command with the specifiers as a reader says
// them ("Value of View check of Window Settings" is {Value, View check,
// Window Settings}), added in that order: the last one added, the window,
// is resolved first.
struct Target {
  std::string_view property;
  std::string_view name = {};
  std::int32_t index = -1;
};

Message script(std::uint32_t command, const std::vector<Target>& path) {
  Message message(command);
  for (const auto& target : path) {
    if (!target.name.empty()) {
      (void)message.add_specifier(target.property, target.name);
    } else if (target.index >= 0) {
      (void)message.add_specifier(target.property, target.index);
    } else {
      (void)message.add_specifier(target.property);
    }
  }
  return message;
}

class Session {
 public:
  Session()
      : app_("application/x-vnd.ngui-scripting-test"),
        driver_(app_),
        app_messenger_(&app_) {
    text::TextSystem::set_default(&text_);
    auto window = std::make_unique<SettingsWindow>();
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_.wait_for_idle();
  }

  ~Session() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    text::TextSystem::set_default(nullptr);
  }
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;
  Session(Session&&) = delete;
  Session& operator=(Session&&) = delete;

  // \a message to the application, the reply.
  Message ask(const Message& message) {
    Message reply;
    EXPECT_TRUE(app_messenger_.send_message(message, &reply, 5s).has_value());
    return reply;
  }

  Message get(const std::vector<Target>& path) {
    return ask(script(msg_get_property, path));
  }

  template <typename Add>
  Message set(const std::vector<Target>& path, Add add) {
    Message message = script(msg_set_property, path);
    add(message);
    return ask(message);
  }

 private:
  TestEnvironment environment_;
  FixedTextSystem text_;
  Application app_;
  Driver driver_;
  Messenger app_messenger_;
  Messenger window_;
};

const Target settings{.property = "Window", .name = "Settings"};

TEST(ScriptingPropertiesTest, TheApplicationAndItsWindowsAnswer) {
  // What is tested: Scripting messages to the application: its "Name"
  // and its count of "Window"; "Title" and "Frame" of Window 0 and of
  // Window "Settings", setting the title and asking by the new one;
  // counting "View" of the window; "Name" of View 0 of the window;
  // "Hidden" of the window; a window that does not exist.
  // Success criteria: The name is the signature, there is 1 window; the
  // title is "Settings" by index and by name; the frame is its content
  // area; after setting "Title" to "Preferences" the window answers to
  // that name; it has 1 top view, named "box"; it is not hidden; Window
  // "Missing" is not_found, Window 5 out_of_range.
  // Why it matters: The application forwards a message for a window to
  // that window's looper with the reply still owed to the sender
  // (specification 20.7), the way hey reaches every window of an
  // application.
  //
  // Given
  Session session;

  // When
  const Message name = session.get({{.property = "Name"}});
  const Message count =
      session.ask(script(msg_count_properties, {{.property = "Window"}}));
  const Message by_index = session.get(
      {{.property = "Title"}, {.property = "Window", .name = {}, .index = 0}});
  const Message frame = session.get({{.property = "Frame"}, settings});
  const Message retitled =
      session.set({{.property = "Title"}, settings}, [](Message& message) {
        (void)message.add_string("data", "Preferences");
      });
  const Message by_new_name = session.get(
      {{.property = "Title"}, {.property = "Window", .name = "Preferences"}});
  const Message views = session.ask(script(
      msg_count_properties,
      {{.property = "View"}, {.property = "Window", .name = "Preferences"}}));
  const Message top_view =
      session.get({{.property = "Name"},
                   {.property = "View", .name = {}, .index = 0},
                   {.property = "Window", .name = "Preferences"}});
  const Message hidden = session.get(
      {{.property = "Hidden"}, {.property = "Window", .name = "Preferences"}});
  const Message missing = session.get(
      {{.property = "Title"}, {.property = "Window", .name = "Missing"}});
  const Message out_of_range = session.get(
      {{.property = "Title"}, {.property = "Window", .name = {}, .index = 5}});

  // Then
  EXPECT_EQ(name.get_string("result", ""),
            "application/x-vnd.ngui-scripting-test");
  EXPECT_EQ(count.get_int32("result", 0), 1);
  EXPECT_EQ(by_index.get_string("result", ""), "Settings");
  EXPECT_EQ(frame.get_rect("result", {}), (gfx::Rect{100, 100, 400, 300}));
  EXPECT_TRUE(scripting_result(retitled).has_value()) << retitled.to_string();
  EXPECT_EQ(by_new_name.get_string("result", ""), "Preferences");
  EXPECT_EQ(views.get_int32("result", 0), 1);
  EXPECT_EQ(top_view.get_string("result", ""), "box");
  EXPECT_FALSE(hidden.get_bool("result", true));
  EXPECT_EQ(scripting_result(missing).error().code, ErrorCode::not_found);
  EXPECT_EQ(scripting_result(out_of_range).error().code,
            ErrorCode::out_of_range);
}

TEST(ScriptingPropertiesTest, WindowsAreShownHiddenMovedAndActivated) {
  // What is tested: Scripting "Active", "Hidden", "Frame" and "Title" of
  // Window "Settings": get and set, each set once without "data"; setting
  // "Hidden" to true twice and to false twice; "Suites" and
  // msg_get_supported_suites of the window and of the application; a
  // property the application does not have.
  // Success criteria: A set without "data" fails and changes nothing;
  // Hidden reads back as set, also after a repeated set; the frame moves
  // and resizes to what was set; the window reports the suites of a
  // window and the application those of an application, each with a
  // property table; the unknown property is bad_script_syntax.
  // Why it matters: hey and the remote control drive windows by these
  // properties (specification 20.7); a malformed message must be refused,
  // not half applied.
  //
  // Given
  Session session;
  const auto set_bool = [](bool value) {
    return [value](Message& message) { (void)message.add_bool("data", value); };
  };
  const auto nothing = [](Message& /*message*/) {};

  // When
  const Message activated =
      session.set({{.property = "Active"}, settings}, set_bool(true));
  const Message active = session.get({{.property = "Active"}, settings});
  const Message active_without =
      session.set({{.property = "Active"}, settings}, nothing);
  const Message hidden_once =
      session.set({{.property = "Hidden"}, settings}, set_bool(true));
  (void)session.set({{.property = "Hidden"}, settings}, set_bool(true));
  const Message hidden = session.get({{.property = "Hidden"}, settings});
  (void)session.set({{.property = "Hidden"}, settings}, set_bool(false));
  (void)session.set({{.property = "Hidden"}, settings}, set_bool(false));
  const Message shown = session.get({{.property = "Hidden"}, settings});
  const Message hidden_without =
      session.set({{.property = "Hidden"}, settings}, nothing);
  const Message moved =
      session.set({{.property = "Frame"}, settings}, [](Message& message) {
        (void)message.add_rect("data", {150, 160, 350, 300});
      });
  const Message frame = session.get({{.property = "Frame"}, settings});
  const Message frame_without =
      session.set({{.property = "Frame"}, settings}, nothing);
  const Message title_without =
      session.set({{.property = "Title"}, settings}, nothing);
  const Message title = session.get({{.property = "Title"}, settings});
  const Message window_suites = session.get({{.property = "Suites"}, settings});
  const Message app_suites = session.ask(script(msg_get_supported_suites, {}));
  const Message unknown = session.get({{.property = "Bogus"}});

  // Then
  EXPECT_TRUE(scripting_result(activated).has_value()) << activated.to_string();
  EXPECT_TRUE(active.has_bool("result"));
  EXPECT_EQ(scripting_result(active_without).error().code,
            ErrorCode::not_found);
  EXPECT_TRUE(scripting_result(hidden_once).has_value());
  EXPECT_TRUE(hidden.get_bool("result", false));
  EXPECT_FALSE(shown.get_bool("result", true));
  EXPECT_FALSE(scripting_result(hidden_without).has_value());
  EXPECT_TRUE(scripting_result(moved).has_value()) << moved.to_string();
  EXPECT_EQ(frame.get_rect("result", {}), (gfx::Rect{150, 160, 350, 300}));
  EXPECT_FALSE(scripting_result(frame_without).has_value());
  EXPECT_FALSE(scripting_result(title_without).has_value());
  EXPECT_EQ(title.get_string("result", ""), "Settings");
  EXPECT_EQ(window_suites.get_string("suites", ""), "suite/vnd.Be-window");
  EXPECT_TRUE(window_suites.has_message("messages"));
  EXPECT_EQ(app_suites.get_string("suites", ""), "suite/vnd.Be-application");
  EXPECT_TRUE(app_suites.has_message("messages"));
  EXPECT_EQ(scripting_result(unknown).error().code,
            ErrorCode::bad_script_syntax);
}

TEST(ScriptingPropertiesTest, ViewsAreMovedHiddenAndFoundByScript) {
  // What is tested: Scripting the view "box" of Window "Settings": get
  // and set "Frame", set "Hidden" to true and to false, each set once
  // without "data"; its children counted and found by index, by reverse
  // index and by name, and a missing child by each form; "Suites" of the
  // view; a property the view does not have.
  // Success criteria: The frame moves and resizes as set; Hidden reads
  // back as set; a set without "data" fails; the children are "check" at
  // index 0 and "password" at reverse index 1; a missing name is
  // not_found, a missing index out_of_range; the view reports the suites
  // of a view with a property table; the unknown property is
  // bad_script_syntax.
  // Why it matters: hey reaches every view of a window through these
  // specifiers (specification 20.7), as Haiku's BView answers them.
  //
  // Given
  Session session;
  const Target box{.property = "View", .name = "box"};
  const auto nothing = [](Message& /*message*/) {};

  // When
  const Message moved =
      session.set({{.property = "Frame"}, box, settings}, [](Message& message) {
        (void)message.add_rect("data", {5, 6, 285, 186});
      });
  const Message frame = session.get({{.property = "Frame"}, box, settings});
  const Message frame_without =
      session.set({{.property = "Frame"}, box, settings}, nothing);
  const Message hide = session.set(
      {{.property = "Hidden"}, box, settings},
      [](Message& message) { (void)message.add_bool("data", true); });
  const Message hidden = session.get({{.property = "Hidden"}, box, settings});
  (void)session.set(
      {{.property = "Hidden"}, box, settings},
      [](Message& message) { (void)message.add_bool("data", false); });
  const Message shown = session.get({{.property = "Hidden"}, box, settings});
  const Message hidden_without =
      session.set({{.property = "Hidden"}, box, settings}, nothing);
  const Message children = session.ask(
      script(msg_count_properties, {{.property = "View"}, box, settings}));
  const Message first =
      session.get({{.property = "Name"},
                   {.property = "View", .name = {}, .index = 0},
                   box,
                   settings});
  Message reverse = script(msg_get_property, {{.property = "Name"}});
  Message reverse_specifier(reverse_index_specifier);
  (void)reverse_specifier.add_string("property", "View");
  (void)reverse_specifier.add_int32("index", 1);
  (void)reverse.add_specifier(reverse_specifier);
  (void)reverse.add_specifier("View", "box");
  (void)reverse.add_specifier("Window", "Settings");
  const Message last = session.ask(reverse);
  const Message missing_name =
      session.get({{.property = "Name"},
                   {.property = "View", .name = "nothing"},
                   box,
                   settings});
  const Message missing_index =
      session.get({{.property = "Name"},
                   {.property = "View", .name = {}, .index = 9},
                   box,
                   settings});
  const Message suites = session.get({{.property = "Suites"}, box, settings});
  const Message unknown = session.get({{.property = "Bogus"}, box, settings});

  // Then
  EXPECT_TRUE(scripting_result(moved).has_value()) << moved.to_string();
  EXPECT_EQ(frame.get_rect("result", {}), (gfx::Rect{5, 6, 285, 186}));
  EXPECT_FALSE(scripting_result(frame_without).has_value());
  EXPECT_TRUE(scripting_result(hide).has_value());
  EXPECT_TRUE(hidden.get_bool("result", false));
  EXPECT_FALSE(shown.get_bool("result", true));
  EXPECT_FALSE(scripting_result(hidden_without).has_value());
  EXPECT_EQ(children.get_int32("result", 0), 4);
  EXPECT_EQ(first.get_string("result", ""), "check") << first.to_string();
  EXPECT_EQ(last.get_string("result", ""), "password") << last.to_string();
  EXPECT_EQ(scripting_result(missing_name).error().code, ErrorCode::not_found);
  EXPECT_EQ(scripting_result(missing_index).error().code,
            ErrorCode::out_of_range);
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Be-view");
  EXPECT_TRUE(suites.has_message("messages"));
  EXPECT_EQ(scripting_result(unknown).error().code,
            ErrorCode::bad_script_syntax);
}

TEST(ScriptingPropertiesTest, ControlsAnswerTheirProperties) {
  // What is tested: The check box and the text control of the window,
  // named from the window down (View "check" is a grandchild): get and
  // set "Value", "Label" and "Enabled" of the check box; get and set the
  // text control's text as "Text" and as Haiku's "Value"; a view that
  // does not exist; a property no one has; the suites of the text
  // control.
  // Success criteria: The check box is off, then on after setting Value
  // 1; its label is "Save automatically"; it is disabled after setting
  // Enabled false. The text is "Haiku", then "NewGUI" after setting
  // "Value". View "absent" is not_found; the British spelling of Color is
  // bad_script_syntax. The suites name text control, control, view and
  // handler.
  // Why it matters: These are the standard properties of specification
  // 20.7 (Control: Value, Label; TextControl: Text) as Haiku's classes
  // have them; tests and remote control set and read controls through
  // them.
  //
  // Given
  Session session;
  const Target check{.property = "View", .name = "check"};
  const Target name{.property = "View", .name = "name"};

  // When
  const Message off = session.get({{.property = "Value"}, check, settings});
  (void)session.set(
      {{.property = "Value"}, check, settings},
      [](Message& message) { (void)message.add_int32("data", 1); });
  const Message on = session.get({{.property = "Value"}, check, settings});
  const Message label = session.get({{.property = "Label"}, check, settings});
  (void)session.set(
      {{.property = "Enabled"}, check, settings},
      [](Message& message) { (void)message.add_bool("data", false); });
  const Message enabled =
      session.get({{.property = "Enabled"}, check, settings});
  const Message text = session.get({{.property = "Text"}, name, settings});
  (void)session.set(
      {{.property = "Value"}, name, settings},
      [](Message& message) { (void)message.add_string("data", "NewGUI"); });
  const Message changed = session.get({{.property = "Text"}, name, settings});
  const Message absent = session.get({{.property = "Value"},
                                      {.property = "View", .name = "absent"},
                                      settings});
  const char* const british_color = "Colour";  // codespell:ignore colour
  const Message british =
      session.get({{.property = british_color}, check, settings});
  const Message suites = session.get({{.property = "Suites"}, name, settings});

  // Then
  EXPECT_EQ(off.get_int32("result", -1), 0);
  EXPECT_EQ(on.get_int32("result", -1), 1);
  EXPECT_EQ(label.get_string("result", ""), "Save automatically");
  EXPECT_FALSE(enabled.get_bool("result", true));
  EXPECT_EQ(text.get_string("result", ""), "Haiku");
  EXPECT_EQ(changed.get_string("result", ""), "NewGUI");
  EXPECT_EQ(scripting_result(absent).error().code, ErrorCode::not_found);
  EXPECT_EQ(scripting_result(british).error().code,
            ErrorCode::bad_script_syntax);
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Be-text-control");
  EXPECT_EQ(suites.find_string("suites", 1).value_or(""),
            "suite/vnd.Be-control");
  EXPECT_EQ(suites.find_string("suites", 2).value_or(""), "suite/vnd.Be-view");
  EXPECT_EQ(suites.find_string("suites", 3).value_or(""),
            "suite/vnd.Be-handler");
}

TEST(ScriptingPropertiesTest, HiddenTextCannotBeReadByScript) {
  // What is tested: The password field of the window (a text control
  // whose text view hides typing, with "secret"): get "Text" and "Value";
  // set "Value" to "new", get "Text" again.
  // Success criteria: Each get is not_supported, without the text in the
  // reply; setting works.
  // Why it matters: Remote control and scripts must not steal passwords
  // (Haiku's BTextView; specification 20.8, T5), but may fill them in.
  //
  // Given
  Session session;
  const Target password{.property = "View", .name = "password"};

  // When
  const Message text = session.get({{.property = "Text"}, password, settings});
  const Message value =
      session.get({{.property = "Value"}, password, settings});
  const Message set = session.set(
      {{.property = "Value"}, password, settings},
      [](Message& message) { (void)message.add_string("data", "new"); });
  const Message after = session.get({{.property = "Text"}, password, settings});

  // Then
  ASSERT_FALSE(scripting_result(text).has_value());
  EXPECT_EQ(scripting_result(text).error().code, ErrorCode::not_supported);
  EXPECT_FALSE(text.has_data("result"));
  EXPECT_EQ(scripting_result(value).error().code, ErrorCode::not_supported);
  EXPECT_TRUE(scripting_result(set).has_value());
  EXPECT_EQ(scripting_result(after).error().code, ErrorCode::not_supported);
}

TEST(ScriptingPropertiesTest, ListsSelectAndInvokeByScript) {
  // What is tested: The multiple selection list "list" by Haiku's
  // properties: count "Item"; select items 1 and 3 (Selection by index,
  // data true); get and count the "Selection"; deselect item 1; execute
  // Item 2 (select it alone and invoke); select a range; an index
  // beyond the list; a range of the largest int32 count from 1; the range
  // of the last two items executed.
  // Success criteria: 4 items; after selecting 1 and 3 the selection is
  // {1, 3}, 2 items; after deselecting 1 it is {3}; executing Item 2
  // leaves {2}; the range of 2 from 0 extends that to {0, 1, 2}, as
  // Haiku's multiple selection list does; Item 7 and the long range are
  // out_of_range (the range's end is not computed: it would overflow). A range
  // may reach to the last item: {2, 3}. Why it matters: ListView: Items,
  // Selection (specification 20.7); a test or a remote script picks entries the
  // way a user does.
  //
  // Given
  Session session;
  const Target list{.property = "View", .name = "list"};
  const auto selection = [&] {
    const Message reply =
        session.get({{.property = "Selection"}, list, settings});
    std::vector<std::int32_t> indices;
    for (std::int32_t i = 0; reply.has_int32("result", i); i++) {
      indices.push_back(*reply.find_int32("result", i));
    }
    return indices;
  };
  const auto select = [](bool on) {
    return [on](Message& message) { (void)message.add_bool("data", on); };
  };

  // When
  const Message items = session.ask(
      script(msg_count_properties, {{.property = "Item"}, list, settings}));
  (void)session.set(
      {{.property = "Selection", .name = {}, .index = 1}, list, settings},
      select(true));
  (void)session.set(
      {{.property = "Selection", .name = {}, .index = 3}, list, settings},
      select(true));
  const std::vector<std::int32_t> both = selection();
  const Message count = session.ask(script(
      msg_count_properties, {{.property = "Selection"}, list, settings}));
  (void)session.set(
      {{.property = "Selection", .name = {}, .index = 1}, list, settings},
      select(false));
  const std::vector<std::int32_t> third = selection();
  const Message executed = session.ask(
      script(msg_execute_property,
             {{.property = "Item", .name = {}, .index = 2}, list, settings}));
  const std::vector<std::int32_t> second = selection();
  Message range(msg_set_property);
  (void)range.add_specifier("Selection", 0, 2);
  (void)range.add_specifier("View", "list");
  (void)range.add_specifier("Window", "Settings");
  (void)range.add_bool("data", true);
  const Message ranged = session.ask(range);
  const std::vector<std::int32_t> first = selection();
  const Message beyond = session.ask(
      script(msg_execute_property,
             {{.property = "Item", .name = {}, .index = 7}, list, settings}));
  Message too_long(msg_execute_property);
  (void)too_long.add_specifier("Item", 1,
                               std::numeric_limits<std::int32_t>::max());
  (void)too_long.add_specifier("View", "list");
  (void)too_long.add_specifier("Window", "Settings");
  const Message overflowing = session.ask(too_long);
  Message to_the_end(msg_execute_property);
  (void)to_the_end.add_specifier("Item", 2, 2);
  (void)to_the_end.add_specifier("View", "list");
  (void)to_the_end.add_specifier("Window", "Settings");
  const Message last_two = session.ask(to_the_end);
  const std::vector<std::int32_t> last = selection();

  // Then
  EXPECT_EQ(items.get_int32("result", 0), 4);
  EXPECT_EQ(both, (std::vector<std::int32_t>{1, 3}));
  EXPECT_EQ(count.get_int32("result", 0), 2);
  EXPECT_EQ(third, (std::vector<std::int32_t>{3}));
  EXPECT_TRUE(scripting_result(executed).has_value()) << executed.to_string();
  EXPECT_EQ(second, (std::vector<std::int32_t>{2}));
  EXPECT_TRUE(scripting_result(ranged).has_value()) << ranged.to_string();
  EXPECT_EQ(first, (std::vector<std::int32_t>{0, 1, 2}));
  EXPECT_EQ(scripting_result(beyond).error().code, ErrorCode::out_of_range);
  EXPECT_EQ(scripting_result(overflowing).error().code,
            ErrorCode::out_of_range);
  EXPECT_TRUE(scripting_result(last_two).has_value()) << last_two.to_string();
  EXPECT_EQ(last, (std::vector<std::int32_t>{2, 3}));
}

TEST(ScriptingPropertiesTest, SuitesFailOnFieldsOfAnotherType) {
  // What is tested: get_supported_suites() of a view, a window and an
  // application: with nullptr, with a message whose "suites" is an
  // int32, with one whose "messages" is an int32, and with an empty one.
  // Success criteria: nullptr is invalid_argument; the fields of another
  // type give an error (the type mismatch of add_string() and
  // add_message()); the empty message gets the object's suite first and
  // those of the classes it derives from after it.
  // Why it matters: A subclass adds its own suites and calls its base; an
  // error on the way must come back to the caller (ngui-hey) instead of
  // an answer that lacks suites without saying so.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-scripting-suites-test");
  Window window({0, 0, 100, 100}, "suites", WindowLook::titled);
  View view({0, 0, 10, 10}, "view", follow_left_top, ViewFlags());
  const auto taken = [](std::string_view field) {
    Message message;
    (void)message.add_int32(field, 1);
    return message;
  };
  const std::vector<Handler*> handlers = {&view, &window, &app};

  // When
  std::vector<bool> without;
  std::vector<bool> suites_taken;
  std::vector<bool> messages_taken;
  std::vector<std::string> first;
  std::vector<std::string> last;
  for (Handler* handler : handlers) {
    const auto none = handler->get_supported_suites(nullptr);
    without.push_back(!none.has_value() &&
                      none.error().code == ErrorCode::invalid_argument);
    Message suites = taken("suites");
    suites_taken.push_back(!handler->get_supported_suites(&suites).has_value());
    Message messages = taken("messages");
    messages_taken.push_back(
        !handler->get_supported_suites(&messages).has_value());
    Message all;
    (void)handler->get_supported_suites(&all);
    first.emplace_back(all.get_string("suites", ""));
    const std::int32_t count =
        all.get_info("suites")
            .transform([](const FieldInfo& info) { return info.count; })
            .value_or(0);
    last.emplace_back(all.find_string("suites", count - 1).value_or(""));
  }

  // Then
  EXPECT_EQ(without, (std::vector<bool>{true, true, true}));
  EXPECT_EQ(suites_taken, (std::vector<bool>{true, true, true}));
  EXPECT_EQ(messages_taken, (std::vector<bool>{true, true, true}));
  EXPECT_EQ(first, (std::vector<std::string>{"suite/vnd.Be-view",
                                             "suite/vnd.Be-window",
                                             "suite/vnd.Be-application"}));
  EXPECT_EQ(last, (std::vector<std::string>{"suite/vnd.Be-handler",
                                            "suite/vnd.Be-handler",
                                            "suite/vnd.Be-handler"}));
}

TEST(ScriptingPropertiesTest, TheApplicationPassesOnWhatItDoesNotKnow) {
  // What is tested: Scripting messages to the application: its "Suites";
  // a msg_get_property whose only specifier is "Handler" 0, which leaves
  // no specifier for the application; "Name" of the window 5 from the end
  // when there is one window.
  // Success criteria: The suites are the application's, then the
  // looper's; the message without a specifier left is not understood
  // (bad_script_syntax); the window from the end is out_of_range.
  // Why it matters: What the application does not answer itself goes to
  // its base classes, as in Haiku; ngui-hey must get an answer for each.
  //
  // Given
  Session session;
  Message no_property(msg_get_property);
  (void)no_property.add_specifier("Handler", 0);
  Message from_the_end = script(msg_get_property, {{.property = "Name"}});
  Message reverse(reverse_index_specifier);
  (void)reverse.add_string("property", "Window");
  (void)reverse.add_int32("index", 5);
  (void)from_the_end.add_specifier(reverse);

  // When
  const Message suites = session.get({{.property = "Suites"}});
  const Message nothing_left = session.ask(no_property);
  const Message too_far = session.ask(from_the_end);

  // Then
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Be-application");
  EXPECT_EQ(suites.find_string("suites", 1).value_or(""),
            "suite/vnd.Be-looper");
  EXPECT_EQ(scripting_result(nothing_left).error().code,
            ErrorCode::bad_script_syntax);
  EXPECT_EQ(scripting_result(too_far).error().code, ErrorCode::out_of_range);
}

}  // namespace
