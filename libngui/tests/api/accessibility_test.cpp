/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/lint.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_saved = four_char_code("SAVD");

// A settings window with one of each kind of view: a box of options, a
// slider, text fields, a status bar, a menu field, a list, a static text
// view, a hidden button and an unnamed one.
class SettingsWindow : public Window {
 public:
  SettingsWindow()
      : Window({100, 100, 500, 500}, "Settings", WindowLook::titled) {
    auto box = std::make_unique<widgets::GroupBox>(gfx::Rect{10, 10, 390, 110},
                                                   "options");
    box->set_label("Options");
    auto save = std::make_unique<widgets::CheckBox>(
        gfx::Rect{10, 20, 200, 40}, "save", "Save automatically",
        std::make_unique<Message>(msg_saved));
    save->set_value(widgets::control_on);
    box->add_child(std::move(save));
    // a plain view (as layout containers are) is left out, its children
    // are not
    auto group = std::make_unique<View>(gfx::Rect{10, 50, 310, 90}, "group",
                                        follow_left_top, ViewFlags());
    group->add_child(std::make_unique<widgets::RadioButton>(
        gfx::Rect{0, 0, 140, 20}, "small", "Small", nullptr));
    auto large = std::make_unique<widgets::RadioButton>(
        gfx::Rect{150, 0, 290, 20}, "large", "Large", nullptr);
    large->set_value(widgets::control_on);
    group->add_child(std::move(large));
    box->add_child(std::move(group));
    add_child(std::move(box));

    auto volume = std::make_unique<widgets::Slider>(
        gfx::Rect{10, 120, 390, 160}, "volume", "Volume", nullptr, 0, 100);
    volume->set_value(30);
    volume->set_key_increment_value(5);
    add_child(std::move(volume));
    add_child(std::make_unique<widgets::TextField>(
        gfx::Rect{10, 170, 390, 190}, "name", "Name:", "Ada", nullptr));
    auto password = std::make_unique<widgets::TextField>(
        gfx::Rect{10, 200, 390, 220}, "password", "Password:", "", nullptr);
    password->text_view()->hide_typing(true);
    password->set_text("secret");
    add_child(std::move(password));
    auto progress = std::make_unique<widgets::StatusBar>(
        gfx::Rect{10, 230, 390, 270}, "progress", "Copying");
    progress->set_to(40, "4 of 10");
    add_child(std::move(progress));
    auto sizes = std::make_unique<widgets::PopUpMenu>("sizes");
    for (const char* size : {"Small", "Medium"}) {
      sizes->add_item(std::make_unique<widgets::MenuItem>(size, nullptr));
    }
    sizes->item_at(1)->set_marked(true);
    add_child(std::make_unique<widgets::MenuField>(
        gfx::Rect{10, 280, 210, 304}, "size", "Size:", std::move(sizes), true));
    auto fruits = std::make_unique<widgets::ListView>(
        gfx::Rect{10, 310, 190, 360}, "fruits");
    fruits->set_accessible_name("Fruits");
    add_child(std::move(fruits));
    auto note = std::make_unique<widgets::TextView>(
        gfx::Rect{200, 310, 390, 330}, "note", gfx::Rect{0, 0, 190, 20});
    note->set_text("Changes apply at once.");
    note->make_editable(false);
    note->make_selectable(false);
    add_child(std::move(note));
    auto hidden = std::make_unique<widgets::Button>(
        gfx::Rect{10, 365, 90, 390}, "hidden", "Hidden", nullptr);
    hidden->hide();
    add_child(std::move(hidden));
    auto ok = std::make_unique<widgets::Button>(
        gfx::Rect{300, 365, 390, 390}, "ok", "OK",
        std::make_unique<Message>(msg_saved));
    ok->set_tool_tip("Closes the window");
    widgets::Button* ok_button =
        dynamic_cast<widgets::Button*>(add_child(std::move(ok)));
    set_default_button(ok_button);
    auto off = std::make_unique<widgets::Button>(gfx::Rect{200, 365, 290, 390},
                                                 "off", "", nullptr);
    off->set_enabled(false);
    add_child(std::move(off));
  }

  void message_received(Message* message) override {
    if (message->what == msg_saved) {
      saved_++;
      return;
    }
    Window::message_received(message);
  }

 private:
  int saved_ = 0;
};

// The application with a window of \a TestWindow (titled \a title),
// headless.
template <typename TestWindow>
class WindowApp {
 public:
  explicit WindowApp(std::string title)
      : app_("application/x-vnd.ngui-accessibility-test"),
        driver_(app_),
        title_(std::move(title)) {
    text::TextSystem::set_default(&text_);
    auto window = std::make_unique<TestWindow>();
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_.wait_for_idle();
  }

  ~WindowApp() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    text::TextSystem::set_default(nullptr);
  }
  WindowApp(const WindowApp&) = delete;
  WindowApp& operator=(const WindowApp&) = delete;
  WindowApp(WindowApp&&) = delete;
  WindowApp& operator=(WindowApp&&) = delete;

  Driver& drive() { return driver_; }

  WindowRef window() { return driver_.window(title_); }

  Messenger messenger() const { return window_; }

 private:
  TestEnvironment environment_;
  FixedTextSystem text_;
  Application app_;
  Driver driver_;
  std::string title_;
  Messenger window_;
};

// The settings window's application.
class SettingsApp : public WindowApp<SettingsWindow> {
 public:
  SettingsApp() : WindowApp("Settings") {}
};

std::uint64_t id_of(const accessibility::AccessibleTree& tree,
                    std::string_view name) {
  const accessibility::AccessibleNode* node = tree.find_by_name(name);
  return node != nullptr ? node->id : 0;
}

TEST(AccessibilityTest, TheTreeSaysWhatTheWindowShows) {
  // What is tested: The accessibility tree of the settings window: a box
  // with a check box that is on and, in a plain view, two radio
  // buttons; a slider at 30 of 0 to 100 by 5; a text field; a password
  // field with "secret"; a status bar at 40; a menu field with "Medium"
  // marked; a list named by set_accessible_name(); a text view that can be
  // neither edited nor selected; a hidden button; the default button
  // with a tooltip; a disabled button without a label (not navigable,
  // as Haiku's disabled controls).
  // Success criteria: The window is the root, named by its title; the
  // plain view is left out and its radio buttons are in the box; the hidden
  // button is not there; each node has its role, name, value and states
  // as the text shows (the password field without its text, the menu
  // field's bar and the text field's text view not as nodes of their
  // own); the tooltip is the OK button's description; bounds are in
  // window coordinates.
  // Why it matters: A screen reader reads the window as the user sees it,
  // and never a password.
  //
  // Given
  SettingsApp app;

  // When
  const accessibility::AccessibleTree tree = app.window().accessible_tree();

  // Then
  EXPECT_EQ(
      tree.text(),
      "window \"Settings\"\n"
      "  group \"Options\"\n"
      "    checkbox \"Save automatically\" [focusable, checked] {click, "
      "focus}\n"
      "    radiobutton \"Small\" [focusable] {click, focus}\n"
      "    radiobutton \"Large\" [focusable, checked] {click, focus}\n"
      "  slider \"Volume\" = 30 (0..100 by 5) [focusable] {focus, increment, "
      "decrement, "
      "setvalue}\n"
      "  textinput \"Name:\" = \"Ada\" selection 0:0..0:0 [focusable] {click, "
      "focus, "
      "setvalue, settextselection, replaceselectedtext}\n"
      "    textrun = \"Ada\" (3 characters, words at 0)\n"
      "  passwordinput \"Password:\" selection 0:0..0:0 [focusable] {click, "
      "focus, "
      "setvalue, settextselection, replaceselectedtext}\n"
      "    textrun = \"\u2022\u2022\u2022\u2022\u2022\u2022\" (6 characters)\n"
      "  progressindicator \"Copying\" = \"4 of 10\" = 40 (0..100)\n"
      "  combobox \"Size:\" = \"Medium\" [focusable] {click, focus}\n"
      "  list \"Fruits\" [focusable] {focus}\n"
      "  label \"Changes apply at once.\"\n"
      "  button \"OK\" \"Closes the window\" [focusable, default] {click, "
      "focus}\n"
      "  button [disabled]\n");
  ASSERT_FALSE(tree.nodes.empty());
  EXPECT_EQ(tree.focus, tree.nodes.front().id);
  const accessibility::AccessibleNode* large = tree.find_by_name("Large");
  ASSERT_NE(large, nullptr);
  EXPECT_EQ(large->bounds, (gfx::Rect{170, 60, 310, 80}));
  const accessibility::AccessibleNode* password =
      tree.find_by_name("Password:");
  ASSERT_NE(password, nullptr);
  EXPECT_TRUE(password->info.value.empty());
  EXPECT_EQ(tree.find_by_name("Hidden"), nullptr);
}

TEST(AccessibilityTest, ActionsComeToTheViews) {
  // What is tested: Actions of assistive technology through the driver
  // (accessible_action): click on the check box; increment and set_value
  // 80 on the slider; SetValue "Grace" and Focus on the text field (with
  // the window active); SetValue on the password field; Click on the
  // disabled button, Increment on the OK button, SetValue on the slider
  // without a number, and a node that does not exist; then Click on the
  // menu field.
  // Success criteria: The check box is off and its window got its
  // message; the slider is at 35, then 80; the text field has "Grace"
  // and the focus (Focused, the tree's focus; its text view is not a
  // node); the password field has the new text, which the tree still
  // does not show. The disabled button and the Increment are
  // not_supported, the slider without a number invalid_argument, the
  // missing node not_found. The menu field's menu opens, called as its
  // marked item, which is checked.
  // Why it matters: Screen readers work controls as keyboards do; a
  // view says no to what it cannot do.
  //
  // Given
  SettingsApp app;
  Driver& driver = app.drive();
  const WindowRef window = app.window();
  const accessibility::AccessibleTree tree = window.accessible_tree();
  const std::uint64_t save = id_of(tree, "Save automatically");
  const std::uint64_t volume = id_of(tree, "Volume");
  const std::uint64_t name = id_of(tree, "Name:");
  const std::uint64_t password = id_of(tree, "Password:");
  const std::uint64_t ok = id_of(tree, "OK");
  Message eighty;
  (void)eighty.add_double("number", 80);
  Message grace;
  (void)grace.add_string("value", "Grace");
  Message hunter;
  (void)hunter.add_string("value", "hunter2");
  std::uint64_t off = 0;
  for (const accessibility::AccessibleNode& node : tree.nodes) {
    if (node.info.states.has(accessibility::AccessibleState::disabled)) {
      off = node.id;
    }
  }

  // When
  const auto clicked = driver.perform_accessible_action(
      window, save, accessibility::AccessibleAction::click);
  const auto stepped = driver.perform_accessible_action(
      window, volume, accessibility::AccessibleAction::increment);
  const std::optional<std::int32_t> after_step = window.find("volume").value();
  const auto set = driver.perform_accessible_action(
      window, volume, accessibility::AccessibleAction::set_value, eighty);
  (void)ngui::test::Driver::click_at(window, {395, 395});
  const auto named = driver.perform_accessible_action(
      window, name, accessibility::AccessibleAction::set_value, grace);
  const auto focused = driver.perform_accessible_action(
      window, name, accessibility::AccessibleAction::focus);
  const auto secret = driver.perform_accessible_action(
      window, password, accessibility::AccessibleAction::set_value, hunter);
  const auto disabled = driver.perform_accessible_action(
      window, off, accessibility::AccessibleAction::click);
  const auto unsupported = driver.perform_accessible_action(
      window, ok, accessibility::AccessibleAction::increment);
  const auto no_number = driver.perform_accessible_action(
      window, volume, accessibility::AccessibleAction::set_value);
  const auto missing = driver.perform_accessible_action(
      window, 999999, accessibility::AccessibleAction::click);
  const accessibility::AccessibleTree after = window.accessible_tree();
  const auto sizes = driver.perform_accessible_action(
      window, id_of(tree, "Size:"), accessibility::AccessibleAction::click);
  const std::string menu = window.accessible_tree().text();

  // Then
  EXPECT_TRUE(clicked.has_value()) << clicked.error().message;
  EXPECT_EQ(window.find("save").value(), 0);
  EXPECT_TRUE(stepped.has_value());
  EXPECT_EQ(after_step, 35);
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(window.find("volume").value(), 80);
  EXPECT_TRUE(named.has_value());
  EXPECT_EQ(window.find("name").text(), "Grace");
  EXPECT_TRUE(focused.has_value());
  EXPECT_EQ(after.focus, name);
  const accessibility::AccessibleNode* name_node = after.find(name);
  ASSERT_NE(name_node, nullptr);
  EXPECT_TRUE(
      name_node->info.states.has(accessibility::AccessibleState::focused));
  EXPECT_EQ(name_node->info.value, "Grace");
  EXPECT_TRUE(secret.has_value());
  EXPECT_EQ(window.find("password").text(), "hunter2");
  EXPECT_EQ(after.text().find("hunter2"), std::string::npos);
  EXPECT_EQ(disabled.error().code, ErrorCode::not_supported);
  EXPECT_EQ(unsupported.error().code, ErrorCode::not_supported);
  EXPECT_EQ(no_number.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(missing.error().code, ErrorCode::not_found);
  EXPECT_TRUE(sizes.has_value()) << sizes.error().message;
  EXPECT_NE(menu.find("  menu \"Medium\"\n"
                      "    menuitem \"Small\" {click}\n"
                      "    menuitem \"Medium\" [checked] {click}\n"),
            std::string::npos)
      << menu;
}

TEST(AccessibilityTest, TheLintWarnsOfControlsWithoutAName) {
  // What is tested: The layout lint of the settings window, whose
  // disabled button has no label; then with that button named by
  // set_accessible_name(); and with the check turned off.
  // Success criteria: One Unnamed warning, at the button, and no error
  // for it; none when it is named or the check is off.
  // Why it matters: A control without a name is a button a screen reader
  // can only call "button".
  //
  // Given
  SettingsApp app;
  const WindowRef window = app.window();
  const auto unnamed = [](const LintReport& report) {
    std::vector<LintFinding> found;
    for (const LintFinding& finding : report.findings) {
      if (finding.check == LintCheck::unnamed) {
        found.push_back(finding);
      }
    }
    return found;
  };

  // When
  const std::vector<LintFinding> before = unnamed(lint(window));
  LintOptions without_check;
  without_check.accessible_names = false;
  const std::vector<LintFinding> off = unnamed(lint(window, without_check));
  (void)window.find("off").run(
      [](View& view) { view.set_accessible_name("Reset"); });
  const std::vector<LintFinding> after = unnamed(lint(window));

  // Then
  ASSERT_EQ(before.size(), 1U);
  EXPECT_EQ(before[0].path, "off");
  EXPECT_EQ(before[0].severity, LintSeverity::warning);
  EXPECT_NE(before[0].message.find("button"), std::string::npos);
  EXPECT_TRUE(off.empty());
  EXPECT_TRUE(after.empty());
}

TEST(AccessibilityTest, TheWindowPassesItsTreeOnWhileSomeoneListens) {
  // What is tested: The settings window on the headless platform: before
  // assistive technology listens; after it begins (set_accessibility_active,
  // accessibility_requested); after a click on the check box; after an
  // update that changes nothing; after it stops and the check box is
  // clicked again.
  // Success criteria: Nothing is passed on before it listens; then the
  // whole tree, equal to the window's; after the click a tree in which
  // the check box is off; an update without a change passes nothing on;
  // after it stops, nothing more.
  // Why it matters: Screen readers learn of each change, and a window
  // nobody listens to builds no trees.
  //
  // Given
  SettingsApp app;
  Driver& driver = app.drive();
  const WindowRef window = app.window();
  platform::HeadlessWindow* platform_window = window.platform_window();
  ASSERT_NE(platform_window, nullptr);

  // When
  const std::size_t before = platform_window->count_accessible_updates();
  platform_window->set_accessibility_active(true);
  (void)driver.wait_for_idle();
  const std::size_t first = platform_window->count_accessible_updates();
  const std::optional<accessibility::AccessibleTree> initial =
      platform_window->last_accessible_tree();
  const accessibility::AccessibleTree current = window.accessible_tree();
  (void)driver.click(window.find("save"));
  (void)driver.wait_for_idle();
  const std::size_t clicked = platform_window->count_accessible_updates();
  const std::optional<accessibility::AccessibleTree> after_click =
      platform_window->last_accessible_tree();
  (void)window.find("note").run([](View& view) { view.invalidate(); });
  (void)driver.wait_for_idle();
  const std::size_t unchanged = platform_window->count_accessible_updates();
  platform_window->set_accessibility_active(false);
  (void)driver.click(window.find("save"));
  (void)driver.wait_for_idle();
  const std::size_t stopped = platform_window->count_accessible_updates();

  // Then
  EXPECT_EQ(before, 0U);
  EXPECT_EQ(first, 1U);
  ASSERT_TRUE(initial.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(initial->nodes, current.nodes);
  EXPECT_GT(clicked, first);
  ASSERT_TRUE(after_click.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTBEGIN(bugprone-unchecked-optional-access)
  const accessibility::AccessibleNode* save =
      after_click->find_by_name("Save automatically");
  // NOLINTEND(bugprone-unchecked-optional-access)
  ASSERT_NE(save, nullptr);
  EXPECT_FALSE(save->info.states.has(accessibility::AccessibleState::checked));
  EXPECT_EQ(unchanged, clicked);
  EXPECT_EQ(stopped, unchanged);
}

constexpr std::uint32_t msg_quit = four_char_code("QUIT");

// A window with a menu bar (File: Open, a separator, Quit; Edit: Copy), a
// list of two fruits with Banana selected, an outline of Fruit (with
// Apple under it) and Vegetables, and a tab view with General and
// Advanced. It counts msg_quit.
class ItemsWindow : public Window {
 public:
  ItemsWindow() : Window({100, 100, 500, 400}, "Items", WindowLook::titled) {
    auto bar =
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 400, 20}, "bar");
    auto file = std::make_unique<widgets::Menu>("File");
    (void)file->add_item(std::make_unique<widgets::MenuItem>("Open", nullptr));
    (void)file->add_item(std::make_unique<widgets::SeparatorItem>());
    (void)file->add_item(std::make_unique<widgets::MenuItem>(
        "Quit", std::make_unique<Message>(msg_quit)));
    (void)bar->add_item(std::make_unique<widgets::MenuItem>(std::move(file)));
    auto edit = std::make_unique<widgets::Menu>("Edit");
    (void)edit->add_item(std::make_unique<widgets::MenuItem>("Copy", nullptr));
    (void)bar->add_item(std::make_unique<widgets::MenuItem>(std::move(edit)));
    add_child(std::move(bar));

    auto fruits = std::make_unique<widgets::ListView>(
        gfx::Rect{10, 30, 190, 80}, "fruits");
    fruits->set_accessible_name("Fruits");
    (void)fruits->add_item(std::make_unique<widgets::StringItem>("Apple"));
    (void)fruits->add_item(std::make_unique<widgets::StringItem>("Banana"));
    fruits->select(1);
    add_child(std::move(fruits));
    auto outline = std::make_unique<widgets::OutlineListView>(
        gfx::Rect{200, 30, 390, 100}, "outline");
    outline->set_accessible_name("Food");
    (void)outline->add_item(std::make_unique<widgets::StringItem>("Fruit"));
    (void)outline->add_item(std::make_unique<widgets::StringItem>("Apple", 1));
    (void)outline->add_item(
        std::make_unique<widgets::StringItem>("Vegetables"));
    add_child(std::move(outline));
    auto tabs = std::make_unique<widgets::TabView>(gfx::Rect{10, 110, 390, 290},
                                                   "tabs");
    tabs->add_tab(std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "General",
                                         follow_all, ViewFlags()));
    tabs->add_tab(std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "Advanced",
                                         follow_all, ViewFlags()));
    add_child(std::move(tabs));
  }

  void message_received(Message* message) override {
    if (message->what == msg_quit) {
      quits++;
      return;
    }
    Window::message_received(message);
  }

  int quits = 0;
};

TEST(AccessibilityTest, ItemsAreNodesOfTheirViews) {
  // What is tested: The tree of the items window, then actions on items:
  // Click on Apple in the list; Collapse and Expand of Fruit; Click on
  // the Advanced tab; Click on the File menu of the bar, the tree with
  // the open menu; Click on Quit in it.
  // Success criteria: The items are nodes below their views, with ids of
  // the view's token times 2^32 plus index + 1: the bar's menus as menu
  // items (collapsed), the list's items with Banana selected, the outline's
  // with their levels and Fruit expanded, the tabs with General selected.
  // Clicking Apple selects it alone; Collapse hides Apple under Fruit,
  // Expand shows it again; Click selects the tab. Clicking File opens its
  // menu: the tree has it below the window, called File, its items with
  // the separator as splitter; the focus is on File, expanded (as Haiku
  // opens a menu on a click, no item selected). Clicking Quit invokes it
  // (the window counts it) and closes the menu.
  // Why it matters: Screen readers read and work lists, outlines, tabs
  // and menus item by item.
  //
  // Given
  WindowApp<ItemsWindow> app("Items");
  Driver& driver = app.drive();
  const WindowRef window = app.window();
  (void)ngui::test::Driver::click_at(window, {395, 395});
  const accessibility::AccessibleTree tree = window.accessible_tree();
  const accessibility::AccessibleNode* fruits = tree.find_by_name("Fruits");
  const accessibility::AccessibleNode* food = tree.find_by_name("Food");
  const accessibility::AccessibleNode* bar = nullptr;
  const accessibility::AccessibleNode* tabs = nullptr;
  for (const accessibility::AccessibleNode& node : tree.nodes) {
    if (node.info.role == accessibility::AccessibleRole::menu_bar) {
      bar = &node;
    }
    if (node.info.role == accessibility::AccessibleRole::tab_list) {
      tabs = &node;
    }
  }
  ASSERT_TRUE(fruits != nullptr && food != nullptr && bar != nullptr &&
              tabs != nullptr);
  const auto child = [&](const accessibility::AccessibleNode* node,
                         std::size_t index) {
    return index < node->children.size() ? node->children[index] : 0;
  };

  // When
  const auto apple = driver.perform_accessible_action(
      window, child(fruits, 0), accessibility::AccessibleAction::click);
  const auto collapsed = driver.perform_accessible_action(
      window, child(food, 0), accessibility::AccessibleAction::collapse);
  const std::size_t while_collapsed =
      window.accessible_tree().find(food->id)->children.size();
  const auto expanded = driver.perform_accessible_action(
      window, child(food, 0), accessibility::AccessibleAction::expand);
  const auto advanced = driver.perform_accessible_action(
      window, child(tabs, 1), accessibility::AccessibleAction::click);
  const auto opened = driver.perform_accessible_action(
      window, child(bar, 0), accessibility::AccessibleAction::click);
  const accessibility::AccessibleTree open = window.accessible_tree();
  const accessibility::AccessibleNode* menu = nullptr;
  for (const accessibility::AccessibleNode& node : open.nodes) {
    if (node.info.role == accessibility::AccessibleRole::menu) {
      menu = &node;
    }
  }
  ASSERT_NE(menu, nullptr);
  const std::uint64_t quit = child(menu, 2);
  const auto chosen = driver.perform_accessible_action(
      window, quit, accessibility::AccessibleAction::click);
  const accessibility::AccessibleTree after = window.accessible_tree();
  int quits = -1;
  (void)window.find("bar").run([&](View& view) {
    quits = dynamic_cast<ItemsWindow*>(view.window())->quits;
  });

  // Then
  const std::uint64_t token = fruits->id;
  EXPECT_EQ(fruits->children,
            (std::vector<std::uint64_t>{(token << 32) | 1, (token << 32) | 2}));
  EXPECT_EQ(tree.text().substr(tree.text().find("  menubar")),
            "  menubar\n"
            "    menuitem \"File\" [collapsed] {click}\n"
            "    menuitem \"Edit\" [collapsed] {click}\n"
            "  list \"Fruits\" [focusable] {focus}\n"
            "    listitem \"Apple\" {click}\n"
            "    listitem \"Banana\" [selected] {click}\n"
            "  tree \"Food\" [focusable] {focus}\n"
            "    treeitem \"Fruit\" level 1 [expanded] {click, collapse}\n"
            "    treeitem \"Apple\" level 2 {click}\n"
            "    treeitem \"Vegetables\" level 1 {click}\n"
            "  tablist [focusable] {focus}\n"
            "    tab \"General\" [selected] {click}\n"
            "    tab \"Advanced\" {click}\n")
      << tree.text();
  EXPECT_TRUE(apple.has_value()) << apple.error().message;
  EXPECT_TRUE(collapsed.has_value());
  EXPECT_EQ(while_collapsed, 2U);
  EXPECT_TRUE(expanded.has_value());
  EXPECT_TRUE(advanced.has_value());
  EXPECT_TRUE(opened.has_value()) << opened.error().message;
  EXPECT_NE(open.text().find("  menu \"File\"\n"
                             "    menuitem \"Open\" {click}\n"
                             "    splitter\n"
                             "    menuitem \"Quit\" {click}\n"),
            std::string::npos)
      << open.text();
  EXPECT_EQ(open.focus, child(bar, 0));
  EXPECT_NE(open.text().find("menuitem \"File\" [focused, selected, expanded]"),
            std::string::npos);
  EXPECT_TRUE(chosen.has_value()) << chosen.error().message;
  EXPECT_EQ(quits, 1);
  EXPECT_EQ(after.text().find("  menu \"File\""), std::string::npos);
  const accessibility::AccessibleTree& final = after;
  const accessibility::AccessibleNode* final_fruits =
      final.find_by_name("Fruits");
  ASSERT_NE(final_fruits, nullptr);
  EXPECT_NE(final.text().find("    listitem \"Apple\" [selected] {click}\n"
                              "    listitem \"Banana\" {click}\n"),
            std::string::npos);
  EXPECT_NE(final.text().find("    tab \"General\" {click}\n"
                              "    tab \"Advanced\" [selected] {click}\n"),
            std::string::npos);
  EXPECT_NE(final.text().find("treeitem \"Fruit\" level 1 [expanded]"),
            std::string::npos);
}

// A window with a column list "Files" (Name and Size, sorted by Name):
// Documents (collapsed, with Notes.md of 300 bytes) and README of 12 bytes;
// the list has the focus.
class TableWindow : public Window {
 public:
  TableWindow() : Window({100, 100, 500, 400}, "Table", WindowLook::titled) {
    auto list = std::make_unique<widgets::ColumnListView>(
        gfx::Rect{10, 10, 390, 200}, "files", follow_left_top,
        ViewFlag::navigable);
    list->set_accessible_name("Files");
    auto name =
        std::make_unique<widgets::StringColumn>("Name", 150.0F, 20.0F, 300.0F);
    widgets::Column* name_column = name.get();
    list->add_column(std::move(name), 0);
    list->add_column(
        std::make_unique<widgets::SizeColumn>("Size", 80.0F, 20.0F, 300.0F), 1);
    list->set_sort_column(name_column, false, true);
    auto documents = std::make_unique<widgets::Row>();
    (void)documents->set_field(
        std::make_unique<widgets::StringField>("Documents"), 0);
    widgets::Row* folder = documents.get();
    list->add_row(std::move(documents));
    auto notes = std::make_unique<widgets::Row>();
    (void)notes->set_field(std::make_unique<widgets::StringField>("Notes.md"),
                           0);
    (void)notes->set_field(std::make_unique<widgets::SizeField>(300), 1);
    list->add_row(std::move(notes), folder);
    auto readme = std::make_unique<widgets::Row>();
    (void)readme->set_field(std::make_unique<widgets::StringField>("README"),
                            0);
    (void)readme->set_field(std::make_unique<widgets::SizeField>(12), 1);
    list->add_row(std::move(readme));
    add_child(std::move(list))->make_focus(true);
  }
};

TEST(AccessibilityTest, TablesAreRowsOfCells) {
  // What is tested: The tree of a window with a column list of Name and
  // Size, with Documents (collapsed, with Notes.md) and README; then actions
  // on its items: Expand on Documents; Click on the size cell of README;
  // Focus on Notes.md; Click on the column header Size; Collapse on
  // Documents; the layout lint with the list named and unnamed.
  // Success criteria: The list is a tree table with its rows (the titles'
  // too) and columns; its first item is the titles' row of column
  // headers, then a row for each shown row, with its level, Expanded or
  // Collapsed, and a cell for each column, named by the field's text
  // (an empty cell for a missing field). Expand shows Notes.md at level 2;
  // a click on a cell selects its row; Focus makes a row the focus row,
  // and the window's focus goes to it; the header sorts by Size (the row
  // without a size last); Collapse hides Notes.md again. The lint warns
  // of the table only once its name is taken away.
  // Why it matters: Screen readers read tables row by row and cell by
  // cell, with the column titles.
  //
  // Given
  WindowApp<TableWindow> app("Table");
  Driver& driver = app.drive();
  WindowRef window = app.window();
  (void)ngui::test::Driver::click_at(window, {395, 395});
  const accessibility::AccessibleTree tree = window.accessible_tree();
  const accessibility::AccessibleNode* files = tree.find_by_name("Files");
  ASSERT_NE(files, nullptr);
  // the rows (and their cells) by the name of their first cell
  const auto row = [](const accessibility::AccessibleTree& in,
                      std::string_view name) -> std::uint64_t {
    for (const accessibility::AccessibleNode& node : in.nodes) {
      if (node.info.role != accessibility::AccessibleRole::row ||
          node.children.empty()) {
        continue;
      }
      const accessibility::AccessibleNode* first =
          in.find(node.children.front());
      if (first != nullptr && first->info.name == name) {
        return node.id;
      }
    }
    return 0;
  };
  const auto table = [](const accessibility::AccessibleTree& in) {
    const std::string text = in.text();
    const std::size_t from = text.find("  treetable \"Files\"");
    return from == std::string::npos
               ? text
               : text.substr(from, text.find("    scrollbar", from) - from);
  };

  // When
  const auto expanded = driver.perform_accessible_action(
      window, row(tree, "Documents"), accessibility::AccessibleAction::expand);
  const accessibility::AccessibleTree open = window.accessible_tree();
  const accessibility::AccessibleNode* readme = open.find(row(open, "README"));
  ASSERT_NE(readme, nullptr);
  const auto clicked = driver.perform_accessible_action(
      window, readme->children.back(), accessibility::AccessibleAction::click);
  const auto focused = driver.perform_accessible_action(
      window, row(open, "Notes.md"), accessibility::AccessibleAction::focus);
  const accessibility::AccessibleTree focus = window.accessible_tree();
  const accessibility::AccessibleNode* titles =
      open.find(open.find(files->id)->children.front());
  ASSERT_NE(titles, nullptr);
  const auto sorted = driver.perform_accessible_action(
      window, titles->children.back(), accessibility::AccessibleAction::click);
  const accessibility::AccessibleTree by_size = window.accessible_tree();
  // items are counted by their place: Documents moved
  const auto collapsed = driver.perform_accessible_action(
      window, row(by_size, "Documents"),
      accessibility::AccessibleAction::collapse);
  const accessibility::AccessibleTree after = window.accessible_tree();
  const auto unnamed = [&window] {
    std::vector<std::string> found;
    for (const LintFinding& finding : lint(window).findings) {
      if (finding.check == LintCheck::unnamed) {
        found.push_back(finding.path + ": " + finding.message);
      }
    }
    return found;
  };
  const std::vector<std::string> named = unnamed();
  (void)window.find("files").run(
      [](View& view) { view.set_accessible_name(""); });
  const std::vector<std::string> nameless = unnamed();

  // Then
  EXPECT_EQ(
      table(tree),
      "  treetable \"Files\" rows 3 columns 2 [focusable, focused] {focus}\n"
      "    row row 0\n"
      "      columnheader \"Name\" row 0 column 0 {click}\n"
      "      columnheader \"Size\" row 0 column 1 {click}\n"
      "    row level 1 row 1 [collapsed] {click, focus, expand}\n"
      "      cell \"Documents\" row 1 column 0\n"
      "      cell row 1 column 1\n"
      "    row level 1 row 2 {click, focus}\n"
      "      cell \"README\" row 2 column 0\n"
      "      cell \"12 bytes\" row 2 column 1\n");
  EXPECT_EQ(files->children.front(), (files->id << 32) | 1);
  EXPECT_TRUE(expanded.has_value());
  EXPECT_NE(table(open).find("    row level 2 row 2 {click, focus}\n"
                             "      cell \"Notes.md\" row 2 column 0\n"
                             "      cell \"300 bytes\" row 2 column 1\n"),
            std::string::npos)
      << table(open);
  EXPECT_NE(table(open).find("rows 4 columns 2"), std::string::npos);
  EXPECT_TRUE(clicked.has_value());
  EXPECT_TRUE(focused.has_value());
  EXPECT_EQ(focus.focus, row(focus, "Notes.md"));
  EXPECT_NE(
      table(focus).find("    row level 2 row 2 [focused] {click, focus}\n"),
      std::string::npos)
      << table(focus);
  EXPECT_NE(
      table(focus).find("    row level 1 row 3 [selected] {click, focus}\n"
                        "      cell \"README\""),
      std::string::npos)
      << table(focus);
  EXPECT_TRUE(sorted.has_value());
  EXPECT_NE(
      table(by_size).find("    row level 1 row 1 [selected] {click, focus}\n"
                          "      cell \"README\""),
      std::string::npos)
      << table(by_size);
  EXPECT_TRUE(collapsed.has_value());
  EXPECT_NE(table(after).find(
                "    row level 1 row 2 [focused, collapsed] {click, focus, "
                "expand}\n      cell \"Documents\""),
            std::string::npos)
      << table(after);
  EXPECT_EQ(table(after).find("Notes.md"), std::string::npos);
  EXPECT_TRUE(named.empty());
  ASSERT_EQ(nameless.size(), 1U);
  EXPECT_EQ(nameless[0].substr(0, 18), "files: a treetable");
}

TEST(AccessibilityTest, AnnouncementsAreNodesOfTheirOwn) {
  // What is tested: The settings window with assistive technology
  // listening (headless): the static note made a polite live region;
  // Window::announce("Saved") on the window's thread; announce "Saved"
  // again from the test's thread; an assertive "Disk full"; an empty
  // announcement; the caret of the name field moved by set_text_selection.
  // Success criteria: The note is "live polite". After the first
  // announcement the window's last child is a label "Saved", live polite,
  // with the id window token times 2^32 plus 1; the second has the same
  // text but a new id (plus 2), so that it is announced again; the third
  // is "live assertive" and the only announcement node; after the empty
  // one there is none. Each announcement is passed on to the platform.
  // Moving the caret of the unfocused name field (set_text_selection), which
  // draws nothing anew, passes the tree with the new caret on as well.
  // Why it matters: Screen readers announce what a program says without
  // a view of its own, and changes of status lines.
  //
  // Given
  SettingsApp app;
  Driver& driver = app.drive();
  WindowRef window = app.window();
  platform::HeadlessWindow* platform_window = window.platform_window();
  ASSERT_NE(platform_window, nullptr);
  platform_window->set_accessibility_active(true);
  (void)window.find("note").run([](View& view) {
    view.set_live_region(accessibility::AccessibleLive::polite);
    view.invalidate();
  });
  (void)driver.wait_for_idle();
  const std::size_t before = platform_window->count_accessible_updates();
  const auto announce = [&](const char* text,
                            accessibility::AccessibleLive live) {
    Message message(accessibility::announce);
    (void)message.add_string("text", text);
    (void)message.add_int32("live", static_cast<std::int32_t>(live));
    (void)app.messenger().send_message(message);
    (void)driver.wait_for_idle();
    return window.accessible_tree();
  };

  // When
  (void)window.find("note").run(
      [](View& view) { view.window()->announce("Saved"); });
  (void)driver.wait_for_idle();
  const accessibility::AccessibleTree first = window.accessible_tree();
  const std::size_t after_first = platform_window->count_accessible_updates();
  const accessibility::AccessibleTree second =
      announce("Saved", accessibility::AccessibleLive::polite);
  const std::size_t after_second = platform_window->count_accessible_updates();
  const accessibility::AccessibleTree third =
      announce("Disk full", accessibility::AccessibleLive::assertive);
  const accessibility::AccessibleTree cleared =
      announce("", accessibility::AccessibleLive::polite);
  // an action that draws nothing anew still passes the tree on
  const std::size_t before_select = platform_window->count_accessible_updates();
  Message caret;
  (void)caret.add_int32("anchorItem", 0);
  (void)caret.add_int32("anchorCharacter", 2);
  (void)caret.add_int32("focusItem", 0);
  (void)caret.add_int32("focusCharacter", 2);
  const auto moved = driver.perform_accessible_action(
      window, id_of(cleared, "Name:"),
      accessibility::AccessibleAction::set_text_selection, caret);
  const std::optional<accessibility::AccessibleTree> pushed =
      platform_window->last_accessible_tree();

  // Then
  const std::uint64_t window_id = first.nodes.front().id;
  const auto last = [](const accessibility::AccessibleTree& tree) {
    return tree.find(tree.nodes.front().children.back());
  };
  EXPECT_NE(first.text().find("label \"Changes apply at once.\" live polite"),
            std::string::npos)
      << first.text();
  ASSERT_NE(last(first), nullptr);
  EXPECT_EQ(last(first)->id, (window_id << 32) | 1);
  EXPECT_EQ(last(first)->info.name, "Saved");
  EXPECT_EQ(last(first)->info.live, accessibility::AccessibleLive::polite);
  EXPECT_GT(after_first, before);
  ASSERT_NE(last(second), nullptr);
  EXPECT_EQ(last(second)->id, (window_id << 32) | 2);
  EXPECT_EQ(last(second)->info.name, "Saved");
  EXPECT_GT(after_second, after_first);
  EXPECT_NE(third.text().find("  label \"Disk full\" live assertive\n"),
            std::string::npos);
  EXPECT_EQ(third.text().find("\"Saved\""), std::string::npos);
  EXPECT_EQ(cleared.text().find("Disk full"), std::string::npos);
  EXPECT_TRUE(moved.has_value()) << moved.error().message;
  EXPECT_GT(platform_window->count_accessible_updates(), before_select);
  ASSERT_TRUE(pushed.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  const accessibility::AccessibleNode* name = pushed->find_by_name("Name:");
  ASSERT_NE(name, nullptr);
  EXPECT_EQ(name->info.text_selection,
            (accessibility::AccessibleTextSelection{{0, 2}, {0, 2}}));
}

// A window with an editable text view "editor" (no wrapping) and a read-only
// one "notes".
class TextWindow : public Window {
 public:
  TextWindow() : Window({100, 100, 500, 400}, "Text", WindowLook::titled) {
    auto editor = std::make_unique<widgets::TextView>(
        gfx::Rect{10, 10, 390, 200}, "editor", gfx::Rect{0, 0, 380, 190});
    editor->set_accessible_name("Editor");
    editor->set_word_wrap(false);
    add_child(std::move(editor));
    auto notes = std::make_unique<widgets::TextView>(
        gfx::Rect{10, 210, 390, 290}, "notes", gfx::Rect{0, 0, 380, 80});
    notes->set_accessible_name("Notes");
    notes->set_text("Fixed");
    notes->make_editable(false);
    add_child(std::move(notes));
  }
};

TEST(AccessibilityTest, TextHasRunsAndASelection) {
  // What is tested: The editor with "Hello w\xC3\xB6rld\nSecond line" ("ö" two
  // bytes), "\xC3\xB6r" selected with the caret at its end; with 300 times "a";
  // with "end\n" and the caret at the end; then set_text_selection of
  // "Second", also backwards, replace_selected_text by "First", and both on the
  // read-only notes or with a place that is not there. Success criteria: A run
  // per line, the line break at the end of the first: 12 characters (the "ö"
  // two bytes long), words at 0 and 6; positions at 7 pixels a byte from the
  // run's left edge (FixedTextSystem), the "ö" 14 wide, the line break 0; the
  // selection 0:7..0:9. 300 characters are two runs of 255 and 45. "end\n" has
  // an empty last run, and the caret is at its start. set_text_selection
  // selects bytes 13 to 19, backwards with the caret at the start;
  // replace_selected_text makes "Hello w\xC3\xB6rld\nFirst line", the caret
  // after "First" (byte 18). The
  // read-only notes do not replace (not_supported), a place past a run
  // is invalid_argument.
  // Why it matters: Screen readers read text by character, word and line
  // and follow the caret; AccessKit needs runs of at
  // most 255 characters.
  //
  // Given
  WindowApp<TextWindow> app("Text");
  Driver& driver = app.drive();
  WindowRef window = app.window();
  const auto set = [&](const char* text, std::int32_t from, std::int32_t to) {
    (void)window.find("editor").run([&](View& view) {
      auto& editor = dynamic_cast<widgets::TextView&>(view);
      editor.set_text(text);
      editor.select(from, to);
    });
    (void)driver.wait_for_idle();
    return window.accessible_tree();
  };
  const auto runs_of = [](const accessibility::AccessibleTree& tree,
                          std::string_view name) {
    std::vector<const accessibility::AccessibleNode*> runs;
    const accessibility::AccessibleNode* node = tree.find_by_name(name);
    if (node != nullptr) {
      for (const std::uint64_t child : node->children) {
        runs.push_back(tree.find(child));
      }
    }
    return runs;
  };

  // When
  const accessibility::AccessibleTree lines =
      set("Hello w\xC3\xB6rld\nSecond line", 7, 10);
  const accessibility::AccessibleTree long_line =
      set(std::string(300, 'a').c_str(), 0, 0);
  const accessibility::AccessibleTree ended = set("end\n", 4, 4);
  (void)set("Hello w\xC3\xB6rld\nSecond line", 0, 0);
  const std::uint64_t editor =
      window.accessible_tree().find_by_name("Editor")->id;
  Message second;
  (void)second.add_int32("anchorItem", 1);
  (void)second.add_int32("anchorCharacter", 0);
  (void)second.add_int32("focusItem", 1);
  (void)second.add_int32("focusCharacter", 6);
  const auto selected = driver.perform_accessible_action(
      window, editor, accessibility::AccessibleAction::set_text_selection,
      second);
  std::int32_t start = -1;
  std::int32_t end = -1;
  (void)window.find("editor").run([&](View& view) {
    dynamic_cast<widgets::TextView&>(view).get_selection(&start, &end);
  });
  Message backwards;
  (void)backwards.add_int32("anchorItem", 1);
  (void)backwards.add_int32("anchorCharacter", 6);
  (void)backwards.add_int32("focusItem", 1);
  (void)backwards.add_int32("focusCharacter", 0);
  const auto reversed = driver.perform_accessible_action(
      window, editor, accessibility::AccessibleAction::set_text_selection,
      backwards);
  const accessibility::AccessibleTree reversed_tree = window.accessible_tree();
  Message first;
  (void)first.add_string("value", "First");
  const auto replaced = driver.perform_accessible_action(
      window, editor, accessibility::AccessibleAction::replace_selected_text,
      first);
  const std::string text = window.find("editor").text();
  std::int32_t caret = -1;
  std::int32_t caret_end = -1;
  (void)window.find("editor").run([&](View& view) {
    dynamic_cast<widgets::TextView&>(view).get_selection(&caret, &caret_end);
  });
  const auto read_only = driver.perform_accessible_action(
      window, window.accessible_tree().find_by_name("Notes")->id,
      accessibility::AccessibleAction::replace_selected_text, first);
  Message past;
  (void)past.add_int32("anchorItem", 0);
  (void)past.add_int32("anchorCharacter", 40);
  (void)past.add_int32("focusItem", 0);
  (void)past.add_int32("focusCharacter", 40);
  const auto nowhere = driver.perform_accessible_action(
      window, editor, accessibility::AccessibleAction::set_text_selection,
      past);

  // Then
  const accessibility::AccessibleNode* node = lines.find_by_name("Editor");
  ASSERT_NE(node, nullptr);
  EXPECT_EQ(node->info.role,
            accessibility::AccessibleRole::multiline_text_input);
  EXPECT_EQ(node->info.text_selection,
            (accessibility::AccessibleTextSelection{{0, 7}, {0, 9}}));
  const std::vector<const accessibility::AccessibleNode*> runs =
      runs_of(lines, "Editor");
  ASSERT_EQ(runs.size(), 2U);
  ASSERT_TRUE(runs[0] != nullptr && runs[1] != nullptr);
  EXPECT_EQ(runs[0]->info.role, accessibility::AccessibleRole::text_run);
  EXPECT_EQ(runs[0]->info.value, "Hello w\xC3\xB6rld\n");
  EXPECT_EQ(runs[0]->info.character_lengths,
            (std::vector<std::uint8_t>{1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1}));
  EXPECT_EQ(runs[0]->info.word_starts, (std::vector<std::uint8_t>{0, 6}));
  ASSERT_EQ(runs[0]->info.character_positions.size(), 12U);
  EXPECT_EQ(runs[0]->info.character_positions[1], 7.0F);
  EXPECT_EQ(runs[0]->info.character_positions[7], 49.0F);
  EXPECT_EQ(runs[0]->info.character_widths[7], 14.0F);
  EXPECT_EQ(runs[0]->info.character_positions[8], 63.0F);
  EXPECT_EQ(runs[0]->info.character_widths[11], 0.0F);
  EXPECT_EQ(runs[1]->info.value, "Second line");
  EXPECT_EQ(runs[1]->info.word_starts, (std::vector<std::uint8_t>{0, 7}));
  EXPECT_GT(runs[1]->bounds.y0, runs[0]->bounds.y0);
  const std::vector<const accessibility::AccessibleNode*> long_runs =
      runs_of(long_line, "Editor");
  ASSERT_EQ(long_runs.size(), 2U);
  EXPECT_EQ(long_runs[0]->info.character_lengths.size(), 255U);
  EXPECT_EQ(long_runs[1]->info.character_lengths.size(), 45U);
  const std::vector<const accessibility::AccessibleNode*> ended_runs =
      runs_of(ended, "Editor");
  ASSERT_EQ(ended_runs.size(), 2U);
  EXPECT_EQ(ended_runs[1]->info.value, "");
  EXPECT_EQ(ended.find_by_name("Editor")->info.text_selection,
            (accessibility::AccessibleTextSelection{{1, 0}, {1, 0}}));
  EXPECT_TRUE(selected.has_value()) << selected.error().message;
  EXPECT_EQ(start, 13);
  EXPECT_EQ(end, 19);
  EXPECT_TRUE(reversed.has_value()) << reversed.error().message;
  EXPECT_EQ(reversed_tree.find_by_name("Editor")->info.text_selection,
            (accessibility::AccessibleTextSelection{{1, 6}, {1, 0}}));
  EXPECT_TRUE(replaced.has_value()) << replaced.error().message;
  EXPECT_EQ(text, "Hello w\xC3\xB6rld\nFirst line");
  EXPECT_EQ(caret, 18);
  EXPECT_EQ(caret_end, 18);
  EXPECT_EQ(read_only.error().code, ErrorCode::not_supported);
  EXPECT_EQ(nowhere.error().code, ErrorCode::invalid_argument);
}

TEST(AccessibilityTest, TheTreeMatchesItsSnapshot) {
  // What is tested: LIBNGUI_EXPECT_ACCESSIBILITY_SNAPSHOT of the settings
  // window. Success criteria: It matches its reference text (backend "a11y").
  // Why it matters: Applications pin what screen readers get as they pin
  // layouts.
  //
  // Given
  SettingsApp app;

  // When / Then
  LIBNGUI_EXPECT_ACCESSIBILITY_SNAPSHOT(app.window(), "AccessibilitySettings");
}

TEST(AccessibilityTest, EveryRoleHasAName) {
  // What is tested: accessible_role_name() of every role, and text() and
  // find() of an empty tree and of a tree without its children.
  // Success criteria: Each role but none has its own name; an empty tree
  // is no text and finds nothing; a child id without a node is skipped.
  // Why it matters: The snapshot names each role; a broken tree must not
  // crash it.
  //
  // Given
  std::vector<std::string> names;
  for (int role = 0;
       role <= static_cast<int>(accessibility::AccessibleRole::toggle_switch);
       role++) {
    names.emplace_back(accessibility::accessible_role_name(
        static_cast<accessibility::AccessibleRole>(role)));
  }
  accessibility::AccessibleTree broken;
  accessibility::AccessibleNode window;
  window.id = 1;
  window.info.role = accessibility::AccessibleRole::window;
  window.info.name = "W";
  window.bounds = {0, 0, 10, 10};
  window.children = {2};
  broken.nodes.push_back(window);

  // When
  const std::string text = broken.text();

  // Then
  EXPECT_EQ(names.front(), "none");
  for (std::size_t i = 1; i < names.size(); i++) {
    EXPECT_NE(names[i], "none") << i;
    for (std::size_t j = 0; j < i; j++) {
      EXPECT_NE(names[i], names[j]);
    }
  }
  EXPECT_EQ(accessibility::AccessibleTree().text(), "");
  EXPECT_EQ(accessibility::AccessibleTree().find(1), nullptr);
  EXPECT_EQ(text, "window \"W\"\n");
}

TEST(AccessibilityTest, EveryFieldMakesADifference) {
  // What is tested: Two AccessibleInfos that differ in one field each, for
  // every field; text positions that differ in item or character; items,
  // nodes and trees that differ in one member; the text of nodes with a
  // number and only a minimum, or only a maximum.
  // Success criteria: Each pair is unequal, and each is equal to a copy
  // of itself. The ranges show "?" for the bound that is missing.
  // Why it matters: A window passes its tree on only when it changed; a
  // change in any field that the comparison missed would never reach a
  // screen reader.
  //
  // Given
  using accessibility::AccessibleInfo;
  const AccessibleInfo base;
  std::vector<AccessibleInfo> changed(21, base);
  changed[0].role = accessibility::AccessibleRole::button;
  changed[1].name = "n";
  changed[2].description = "d";
  changed[3].value = "v";
  changed[4].numeric_value = 1;
  changed[5].minimum = 1;
  changed[6].maximum = 1;
  changed[7].step = 1;
  changed[8].states = accessibility::AccessibleState::focused;
  changed[9].actions = accessibility::AccessibleAction::click;
  changed[10].level = 1;
  changed[11].row_count = 1;
  changed[12].column_count = 1;
  changed[13].row_index = 1;
  changed[14].column_index = 1;
  changed[15].live = accessibility::AccessibleLive::polite;
  changed[16].text_selection = accessibility::AccessibleTextSelection{};
  changed[17].character_lengths = {1};
  changed[18].word_starts = {0};
  changed[19].character_positions = {1};
  changed[20].character_widths = {1};
  const accessibility::AccessibleTextPosition position{.item = 1,
                                                       .character = 2};
  const accessibility::AccessibleTextPosition other_item{.item = 2,
                                                         .character = 2};
  const accessibility::AccessibleTextPosition other_character{.item = 1,
                                                              .character = 3};
  const accessibility::AccessibleTextSelection selection{.anchor = position,
                                                         .focus = position};
  const accessibility::AccessibleTextSelection other_focus{.anchor = position,
                                                           .focus = other_item};
  const accessibility::AccessibleItem item;
  accessibility::AccessibleItem moved = item;
  moved.frame = {0, 0, 1, 1};
  accessibility::AccessibleItem nested = item;
  nested.parent = 0;
  const accessibility::AccessibleNode node;
  accessibility::AccessibleNode other_id = node;
  other_id.id = 1;
  accessibility::AccessibleNode other_bounds = node;
  other_bounds.bounds = {0, 0, 1, 1};
  accessibility::AccessibleNode other_children = node;
  other_children.children.push_back(1);
  const accessibility::AccessibleTree tree;
  accessibility::AccessibleTree focused = tree;
  focused.focus = 1;
  accessibility::AccessibleTree ranges;
  accessibility::AccessibleNode low;
  low.id = 1;
  low.info.role = accessibility::AccessibleRole::slider;
  low.info.numeric_value = 5;
  low.info.minimum = 0;
  low.children.push_back(2);
  accessibility::AccessibleNode high;
  high.id = 2;
  high.info.role = accessibility::AccessibleRole::slider;
  high.info.numeric_value = 5;
  high.info.maximum = 10;
  ranges.nodes = {low, high};

  // When
  const std::string text = ranges.text();

  // Then
  for (std::size_t i = 0; i < changed.size(); i++) {
    EXPECT_FALSE(changed[i] == base) << i;
    EXPECT_TRUE(changed[i] == AccessibleInfo(changed[i])) << i;
  }
  EXPECT_FALSE(position == other_item);
  EXPECT_FALSE(position == other_character);
  EXPECT_FALSE(selection == other_focus);
  EXPECT_FALSE(item == moved);
  EXPECT_FALSE(item == nested);
  accessibility::AccessibleItem renamed = item;
  renamed.info.name = "r";
  EXPECT_FALSE(item == renamed);
  EXPECT_FALSE(node == other_id);
  EXPECT_FALSE(node == other_bounds);
  EXPECT_FALSE(node == other_children);
  accessibility::AccessibleNode renamed_node = node;
  renamed_node.info.name = "r";
  EXPECT_FALSE(node == renamed_node);
  EXPECT_FALSE(tree == focused);
  EXPECT_FALSE(tree == ranges);
  EXPECT_NE(text.find("= 5 (0..?)"), std::string::npos) << text;
  EXPECT_NE(text.find("= 5 (?..10)"), std::string::npos) << text;
}

}  // namespace
