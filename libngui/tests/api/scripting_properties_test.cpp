/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/property_info.hpp>

#include <chrono>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// What the list sends when it is invoked.
constexpr std::uint32_t kInvoked = four_char_code("INVK");

// The window "Settings": a box "box" with a check box "check", a text
// control "name", a list "list" of four items, which sends kInvoked to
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
    list->set_invocation_message(std::make_unique<Message>(kInvoked));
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

Message Script(std::uint32_t command, std::vector<Target> path) {
  Message message(command);
  for (auto target = path.begin(); target != path.end(); ++target) {
    if (!target->name.empty()) {
      (void)message.add_specifier(target->property, target->name);
    } else if (target->index >= 0) {
      (void)message.add_specifier(target->property, target->index);
    } else {
      (void)message.add_specifier(target->property);
    }
  }
  return message;
}

class Session {
 public:
  Session()
      : app_("application/x-vnd.ngui-scripting-test"),
        fDriver(app_),
        fAppMessenger(&app_) {
    text::TextSystem::set_default(&fText);
    auto window = std::make_unique<SettingsWindow>();
    window->show();
    fWindow = *Looper::run(std::move(window));
    (void)fDriver.wait_for_idle();
  }

  ~Session() {
    (void)fWindow.send_message(msg_quit_requested);
    (void)fWindow.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
  }

  // \a message to the application, the reply.
  Message Ask(const Message& message) {
    Message reply;
    EXPECT_TRUE(fAppMessenger.send_message(message, &reply, 5s).has_value());
    return reply;
  }

  Message Get(std::vector<Target> path) {
    return Ask(Script(msg_get_property, std::move(path)));
  }

  template <typename Add>
  Message Set(std::vector<Target> path, Add add) {
    Message message = Script(msg_set_property, std::move(path));
    add(message);
    return Ask(message);
  }

 private:
  TestEnvironment fEnvironment;
  FixedTextSystem fText;
  Application app_;
  Driver fDriver;
  Messenger fAppMessenger;
  Messenger fWindow;
};

const Target kSettings{"Window", "Settings"};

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
  const Message name = session.Get({{"Name"}});
  const Message count = session.Ask(Script(msg_count_properties, {{"Window"}}));
  const Message byIndex = session.Get({{"Title"}, {"Window", {}, 0}});
  const Message frame = session.Get({{"Frame"}, kSettings});
  const Message retitled =
      session.Set({{"Title"}, kSettings}, [](Message& message) {
        (void)message.add_string("data", "Preferences");
      });
  const Message byNewName = session.Get({{"Title"}, {"Window", "Preferences"}});
  const Message views = session.Ask(
      Script(msg_count_properties, {{"View"}, {"Window", "Preferences"}}));
  const Message topView =
      session.Get({{"Name"}, {"View", {}, 0}, {"Window", "Preferences"}});
  const Message hidden = session.Get({{"Hidden"}, {"Window", "Preferences"}});
  const Message missing = session.Get({{"Title"}, {"Window", "Missing"}});
  const Message outOfRange = session.Get({{"Title"}, {"Window", {}, 5}});

  // Then
  EXPECT_EQ(name.get_string("result", ""),
            "application/x-vnd.ngui-scripting-test");
  EXPECT_EQ(count.get_int32("result", 0), 1);
  EXPECT_EQ(byIndex.get_string("result", ""), "Settings");
  EXPECT_EQ(frame.get_rect("result", {}), (gfx::Rect{100, 100, 400, 300}));
  EXPECT_TRUE(scripting_result(retitled).has_value()) << retitled.to_string();
  EXPECT_EQ(byNewName.get_string("result", ""), "Preferences");
  EXPECT_EQ(views.get_int32("result", 0), 1);
  EXPECT_EQ(topView.get_string("result", ""), "box");
  EXPECT_FALSE(hidden.get_bool("result", true));
  EXPECT_EQ(scripting_result(missing).error().code, ErrorCode::not_found);
  EXPECT_EQ(scripting_result(outOfRange).error().code, ErrorCode::out_of_range);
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
  const Target check{"View", "check"};
  const Target name{"View", "name"};

  // When
  const Message off = session.Get({{"Value"}, check, kSettings});
  (void)session.Set({{"Value"}, check, kSettings}, [](Message& message) {
    (void)message.add_int32("data", 1);
  });
  const Message on = session.Get({{"Value"}, check, kSettings});
  const Message label = session.Get({{"Label"}, check, kSettings});
  (void)session.Set({{"Enabled"}, check, kSettings}, [](Message& message) {
    (void)message.add_bool("data", false);
  });
  const Message enabled = session.Get({{"Enabled"}, check, kSettings});
  const Message text = session.Get({{"Text"}, name, kSettings});
  (void)session.Set({{"Value"}, name, kSettings}, [](Message& message) {
    (void)message.add_string("data", "NewGUI");
  });
  const Message changed = session.Get({{"Text"}, name, kSettings});
  const Message absent =
      session.Get({{"Value"}, {"View", "absent"}, kSettings});
  const char* const britishColor = "Colour";  // codespell:ignore colour
  const Message british = session.Get({{britishColor}, check, kSettings});
  const Message suites = session.Get({{"Suites"}, name, kSettings});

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
  const Target password{"View", "password"};

  // When
  const Message text = session.Get({{"Text"}, password, kSettings});
  const Message value = session.Get({{"Value"}, password, kSettings});
  const Message set = session.Set(
      {{"Value"}, password, kSettings},
      [](Message& message) { (void)message.add_string("data", "new"); });
  const Message after = session.Get({{"Text"}, password, kSettings});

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
  // beyond the list; a range of the largest int32 count from 1.
  // Success criteria: 4 items; after selecting 1 and 3 the selection is
  // {1, 3}, 2 items; after deselecting 1 it is {3}; executing Item 2
  // leaves {2}; the range of 2 from 0 extends that to {0, 1, 2}, as
  // Haiku's multiple selection list does; Item 7 and the long range are
  // out_of_range (the range's end is not computed: it would overflow).
  // Why it matters: ListView: Items, Selection (specification 20.7); a
  // test or a remote script picks entries the way a user does.
  //
  // Given
  Session session;
  const Target list{"View", "list"};
  const auto selection = [&] {
    const Message reply = session.Get({{"Selection"}, list, kSettings});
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
  const Message items =
      session.Ask(Script(msg_count_properties, {{"Item"}, list, kSettings}));
  (void)session.Set({{"Selection", {}, 1}, list, kSettings}, select(true));
  (void)session.Set({{"Selection", {}, 3}, list, kSettings}, select(true));
  const std::vector<std::int32_t> both = selection();
  const Message count = session.Ask(
      Script(msg_count_properties, {{"Selection"}, list, kSettings}));
  (void)session.Set({{"Selection", {}, 1}, list, kSettings}, select(false));
  const std::vector<std::int32_t> third = selection();
  const Message executed = session.Ask(
      Script(msg_execute_property, {{"Item", {}, 2}, list, kSettings}));
  const std::vector<std::int32_t> second = selection();
  Message range(msg_set_property);
  (void)range.add_specifier("Selection", 0, 2);
  (void)range.add_specifier("View", "list");
  (void)range.add_specifier("Window", "Settings");
  (void)range.add_bool("data", true);
  const Message ranged = session.Ask(range);
  const std::vector<std::int32_t> first = selection();
  const Message beyond = session.Ask(
      Script(msg_execute_property, {{"Item", {}, 7}, list, kSettings}));
  Message tooLong(msg_execute_property);
  (void)tooLong.add_specifier("Item", 1,
                              std::numeric_limits<std::int32_t>::max());
  (void)tooLong.add_specifier("View", "list");
  (void)tooLong.add_specifier("Window", "Settings");
  const Message overflowing = session.Ask(tooLong);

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
}

}  // namespace
