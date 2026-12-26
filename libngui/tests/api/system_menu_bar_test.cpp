// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The key menu bar in a menu bar of the system (macOS), on the
// headless platform acting as one that has it (Options::system_menu_bar).

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/sound_recorder.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_open = 0x6f70656e;       // 'open'
constexpr std::uint32_t msg_quit_item = 0x71756974;  // 'quit'

// A window "Menus" with the menu bar "bar": File (Open with Command+O, a
// separator, the submenu Recent with "a.txt" marked, Quit disabled) and
// Edit (Undo with Command+Shift+Z). menus_beginning() enables Quit.
class MenuWindow : public Window {
 public:
  MenuWindow(std::atomic<int>& opened, std::atomic<int>& beginnings,
             std::atomic<int>& endings)
      : Window({100, 100, 400, 300}, "Menus", WindowLook::titled),
        opened_(opened),
        beginnings_(beginnings),
        endings_(endings) {
    auto bar =
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 300, 20}, "bar");
    auto file = std::make_unique<widgets::Menu>("File");
    auto open = std::make_unique<widgets::MenuItem>(
        "Open", std::make_unique<Message>(msg_open));
    open->set_shortcut('O', {});
    file->add_item(std::move(open));
    file->add_item(std::make_unique<widgets::SeparatorItem>());
    auto recent = std::make_unique<widgets::Menu>("Recent");
    auto a = std::make_unique<widgets::MenuItem>("a.txt", nullptr);
    a->set_marked(true);
    recent->add_item(std::move(a));
    file->add_item(std::move(recent));
    auto quit = std::make_unique<widgets::MenuItem>(
        "Quit", std::make_unique<Message>(msg_quit_item));
    quit->set_enabled(false);
    quit_ = quit.get();
    file->add_item(std::move(quit));
    bar->add_item(std::move(file));
    auto edit = std::make_unique<widgets::Menu>("Edit");
    auto undo = std::make_unique<widgets::MenuItem>("Undo", nullptr);
    undo->set_shortcut('Z', Modifier::shift);
    edit->add_item(std::move(undo));
    bar->add_item(std::move(edit));
    add_child(std::move(bar));
  }

  void message_received(Message* message) override {
    if (message->what == msg_open) {
      opened_++;
      return;
    }
    Window::message_received(message);
  }

  void menus_beginning() override {
    beginnings_++;
    quit_->set_enabled(true);
  }

  void menus_ended() override { endings_++; }

 private:
  std::atomic<int>& opened_;
  std::atomic<int>& beginnings_;
  std::atomic<int>& endings_;
  widgets::MenuItem* quit_ = nullptr;
};

// The entry labeled \a label among \a items, or an empty one.
extension::SystemMenuItem entry(
    const std::vector<extension::SystemMenuItem>& items,
    const std::string& label) {
  for (const extension::SystemMenuItem& item : items) {
    if (item.label == label) {
      return item;
    }
  }
  return {};
}

TEST(SystemMenuBarTest, TheKeyMenuBarGoesIntoTheSystemMenuBar) {
  // What is tested: A window with a menu bar on a platform with a menu bar
  // of the system: the menus it passes on; the entry "Open" chosen there,
  // as a user does (menus open, entry chosen, menus close); an id that
  // names no item; then set_uses_system_menu_bar(false).
  // Success criteria: The menus are File and Edit; File has Open with the
  // shortcut O, a separator, Recent with "a.txt" marked, Quit disabled;
  // Edit has Undo with Z and Shift. The bar is hidden in the window.
  // Choosing Open sends its message once, menus_beginning() and
  // menus_ended() run once, and the menus passed on again have Quit
  // enabled (as menus_beginning() made it). An unknown id does nothing.
  // Without the system's menu bar the bar shows in the window again and
  // no menus are passed on.
  // Why it matters: Mac programs have their menus in the menu bar at the
  // top of the screen; the items must look and work as in the
  // window, and the program's hooks must run as for its own menus.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-system-menu-test");
  ASSERT_TRUE(
      app.use_platform(std::make_unique<HeadlessPlatform>(
                           HeadlessPlatform::Options{.system_menu_bar = true}))
          .has_value());
  Driver driver(app);
  std::atomic<int> opened = 0;
  std::atomic<int> beginnings = 0;
  std::atomic<int> endings = 0;
  auto owned = std::make_unique<MenuWindow>(opened, beginnings, endings);
  owned->show();
  const Messenger messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Menus");
  HeadlessWindow* platform = window.platform_window();
  ASSERT_NE(platform, nullptr);

  // When
  const std::vector<extension::SystemMenuItem> menus =
      platform->system_menu_bar();
  const bool bar_visible = window.find("bar").is_visible();
  const extension::SystemMenuItem open =
      entry(entry(menus, "File").items, "Open");
  ASSERT_TRUE(platform->choose_system_menu_item(open.id).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<extension::SystemMenuItem> after_opening =
      platform->system_menu_bar();
  ASSERT_TRUE(platform->choose_system_menu_item(4711).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const int opened_once = opened;
  (void)window.find("bar").run([](View& view) {
    dynamic_cast<widgets::MenuBar&>(view).set_uses_system_menu_bar(false);
  });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool bar_back = window.find("bar").is_visible();
  const std::vector<extension::SystemMenuItem> without =
      platform->system_menu_bar();
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_EQ(menus.size(), 2U);
  EXPECT_EQ(menus[0].label, "File");
  EXPECT_EQ(menus[1].label, "Edit");
  const std::vector<extension::SystemMenuItem>& file = menus[0].items;
  ASSERT_EQ(file.size(), 4U);
  EXPECT_EQ(file[0].label, "Open");
  EXPECT_EQ(file[0].shortcut, static_cast<std::uint32_t>('O'));
  EXPECT_TRUE(file[0].enabled);
  EXPECT_TRUE(file[1].separator);
  EXPECT_EQ(file[2].label, "Recent");
  ASSERT_EQ(file[2].items.size(), 1U);
  EXPECT_EQ(file[2].items[0].label, "a.txt");
  EXPECT_TRUE(file[2].items[0].marked);
  EXPECT_EQ(file[3].label, "Quit");
  EXPECT_FALSE(file[3].enabled);
  const extension::SystemMenuItem undo = entry(menus[1].items, "Undo");
  EXPECT_EQ(undo.shortcut, static_cast<std::uint32_t>('Z'));
  EXPECT_TRUE(undo.modifiers.has(Modifier::shift));
  EXPECT_FALSE(bar_visible);
  EXPECT_NE(open.id, 0U);
  EXPECT_EQ(opened_once, 1);
  EXPECT_EQ(beginnings, 2);
  EXPECT_EQ(endings, 2);
  EXPECT_TRUE(entry(entry(after_opening, "File").items, "Quit").enabled);
  EXPECT_TRUE(bar_back);
  EXPECT_TRUE(without.empty());
}

TEST(SystemMenuBarTest, AnEntryPlaysTheCueOfItsMessage) {
  // What is tested: The entry "Open" chosen in the system's menu bar, whose
  // message has the cue done.
  // Success criteria: done is played once.
  // Why it matters: On a Mac the same command must sound the same from the
  // menu bar at the top of the screen as from a button (ADR-163); that way
  // comes without a mouse or key event.
  //
  // Given
  if (!sound::is_available()) {
    GTEST_SKIP() << "built without sound";
  }
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-system-menu-sound-test");
  ASSERT_TRUE(
      app.use_platform(std::make_unique<HeadlessPlatform>(
                           HeadlessPlatform::Options{.system_menu_bar = true}))
          .has_value());
  Driver driver(app);
  std::atomic<int> opened = 0;
  std::atomic<int> beginnings = 0;
  std::atomic<int> endings = 0;
  auto owned = std::make_unique<MenuWindow>(opened, beginnings, endings);
  owned->show();
  const Messenger messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* platform = driver.window("Menus").platform_window();
  ASSERT_NE(platform, nullptr);
  const SoundRecorder heard;
  sound::assign(msg_open, sound::Cue::done);

  // When
  const extension::SystemMenuItem open =
      entry(entry(platform->system_menu_bar(), "File").items, "Open");
  const bool chosen = platform->choose_system_menu_item(open.id).has_value();
  (void)driver.wait_for_idle();
  sound::unassign(msg_open);
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_TRUE(chosen);
  EXPECT_EQ(opened, 1);
  EXPECT_EQ(heard.cues(), std::vector<sound::Cue>{sound::Cue::done});
}

TEST(SystemMenuBarTest, WithoutASystemMenuBarTheBarStaysInTheWindow) {
  // What is tested: The same window on a platform without a menu bar of
  // the system (Linux, Windows; the headless platform by default).
  // Success criteria: The bar shows in the window and no menus are passed
  // on.
  // Why it matters: Only macOS has such a menu bar; elsewhere the menus
  // must stay where the program put them.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-no-system-menu-test");
  Driver driver(app);
  std::atomic<int> opened = 0;
  std::atomic<int> beginnings = 0;
  std::atomic<int> endings = 0;
  auto owned = std::make_unique<MenuWindow>(opened, beginnings, endings);
  owned->show();
  const Messenger messenger = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Menus");
  const bool visible = window.find("bar").is_visible();
  const std::size_t updates =
      window.platform_window()->count_system_menu_bar_updates();
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_TRUE(visible);
  EXPECT_EQ(updates, 0U);
}

}  // namespace
