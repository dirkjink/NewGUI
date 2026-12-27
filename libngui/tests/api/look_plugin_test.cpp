// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/fixed_text_system.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/application.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace ngui;

// The file name extension of the test plugins: CMake's for MODULE libraries
// (.so also on macOS).
constexpr const char* extension = LIBNGUI_TEST_LOOK_PLUGIN_SUFFIX;

// A plugin of tests/plugin/test_look_plugin.cpp by its name.
std::filesystem::path plugin(const std::string& name) {
  return std::filesystem::path(LIBNGUI_TEST_LOOK_PLUGIN_DIR) /
         (name + extension);
}

// The rectangle \a look leaves of [0, 100) × [0, 40) after
// draw_button_frame() (the plugin's StubLook shrinks it by 1).
gfx::Rect frame_left(const look::ControlLook& look) {
  gfx::Canvas canvas({0, 0, 100, 40});
  const gfx::extension::Caps caps;
  const test::FixedTextSystem text;
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::light(),
                            .text = text,
                            .scale = 1};
  gfx::Rect rect{0, 0, 100, 40};
  const gfx::Color panel =
      look::Palette::light().get(look::ColorRole::panel_background);
  look.draw_button_frame(context, rect, panel, panel);
  return rect;
}

TEST(LookPluginTest, ADirectoryOfPluginsIsLoadedAndChecked) {
  // What is tested: load_plugins() of the test plugins' directory in a new
  // registry: a valid plugin of the look "plugin-look", one that declines
  // the interface version, one with another build key, a library without
  // the plugin functions, a second plugin of "plugin-look", and a text
  // file; then load_plugin() of a file that does not exist and of the
  // valid plugin again.
  // Success criteria: Only "plugin-look" is registered; its look draws
  // through the plugin's code (the frame shrinks by 1). Each refused
  // plugin gives a warning, in the order of the file names: the taken
  // id, no look plugin, declined version (L12), other build; the text
  // file is not tried. A missing file is io_error, the valid plugin a
  // second time already_exists (its id is taken; ADR-138).
  // Why it matters: A plugin is foreign code in the program; the loader
  // must take exactly the ones built for it and say why it refuses the
  // others (specification 18.6).
  //
  // Given
  look::LookRegistry registry;

  // When
  const look::LookPluginReport report =
      registry.load_plugins(LIBNGUI_TEST_LOOK_PLUGIN_DIR);
  const auto look = registry.find("plugin-look", registry.backend_caps());
  const auto missing = registry.load_plugin(plugin("test_look_plugin_missing"));
  const auto again = registry.load_plugin(plugin("test_look_plugin"));

  // Then
  EXPECT_EQ(report.ids, (std::vector<std::string>{"plugin-look"}));
  ASSERT_EQ(report.warnings.size(), 4U);
  const auto mentions = [&report](std::size_t index, const char* text) {
    return report.warnings[index].contains(text);
  };
  EXPECT_TRUE(mentions(0, "test_look_plugin_none")) << report.warnings[0];
  EXPECT_TRUE(mentions(0, "is no look plugin")) << report.warnings[0];
  EXPECT_TRUE(mentions(1, "test_look_plugin_old")) << report.warnings[1];
  EXPECT_TRUE(mentions(1, "declines the look interface version"))
      << report.warnings[1];
  EXPECT_TRUE(mentions(2, "test_look_plugin_other_build"))
      << report.warnings[2];
  EXPECT_TRUE(mentions(2, "ngui 0.0; another compiler")) << report.warnings[2];
  EXPECT_TRUE(mentions(3, "test_look_plugin_twin")) << report.warnings[3];
  EXPECT_TRUE(mentions(3, "is registered")) << report.warnings[3];
  ASSERT_TRUE(look.has_value()) << look.error().message;
  EXPECT_EQ((*look)->info().display_name, "Plugin look");
  EXPECT_EQ(frame_left(**look), (gfx::Rect{1, 1, 99, 39}));
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::io_error);
  ASSERT_FALSE(again.has_value());
  EXPECT_EQ(again.error().code, ErrorCode::already_exists);
}

TEST(LookPluginTest, ThePluginStaysLoadedWhileItsLookLives) {
  // What is tested: The look of the valid test plugin, taken from a
  // registry that is then destroyed, used afterwards; then released.
  // Success criteria: The look still answers info() and draws after its
  // registry is gone; releasing it destroys it in the plugin and unloads
  // the plugin without a crash or a sanitizer report.
  // Why it matters: The look's deleter holds the library (specification
  // 18.6); unloaded too early, its code would be gone while a window
  // still draws with it.
  //
  // Given
  std::shared_ptr<const look::ControlLook> kept;
  {
    look::LookRegistry registry;
    ASSERT_TRUE(registry.load_plugin(plugin("test_look_plugin")).has_value());
    kept = *registry.find("plugin-look", registry.backend_caps());
  }

  // When
  const std::string id(kept->info().id);
  const gfx::Rect left = frame_left(*kept);
  kept.reset();

  // Then
  EXPECT_EQ(id, "plugin-look");
  EXPECT_EQ(left, (gfx::Rect{1, 1, 99, 39}));
}

TEST(LookPluginTest, APluginsLookSuppliesItsOwnWindowFrame) {
  // What is tested: create_window_decorator() of the valid test plugin's
  // look, whose frame is the plugin's StubDecorator; the frame laid out
  // for a content of 200 x 100, then destroyed before the look.
  // Success criteria: The frame comes from the plugin: a title bar of 24
  // above the content ({0, -24, 200, 100}) with a minimize button at
  // {24, -20, 40, -4}; destroying it and then the look ends without a
  // crash or a sanitizer report.
  // Why it matters: Looks outside NewGUI, such as the macOS look, bring
  // their frame with them (specification 18.9, interface version 3); its
  // code lies in the plugin and must run there, through the vtable the
  // window calls.
  //
  // Given
  look::LookRegistry registry;
  ASSERT_TRUE(registry.load_plugin(plugin("test_look_plugin")).has_value());
  std::shared_ptr<const look::ControlLook> look =
      *registry.find("plugin-look", registry.backend_caps());
  const test::FixedTextSystem text;

  // When
  std::unique_ptr<look::WindowDecorator> frame =
      look->create_window_decorator(text);
  ASSERT_NE(frame, nullptr);
  frame->set_content_size({200, 100});
  const gfx::Rect bounds = frame->bounds();
  const gfx::Rect minimize =
      frame->button_rect(look::WindowDecorator::Region::minimize_button);
  frame.reset();
  look.reset();

  // Then
  EXPECT_EQ(bounds, (gfx::Rect{0, -24, 200, 100}));
  EXPECT_EQ(minimize, (gfx::Rect{24, -20, 40, -4}));
}

TEST(LookPluginTest, APluginsLookDrawsTheApplicationsIcons) {
  // What is tested: draw_label() of the valid test plugin's look, which passes
  // it to the plugin's copy of the Flat look, with an icon of 40 x 40 pixels
  // for 20 x 20 logical ones and no label, as a button of a tool bar.
  // Success criteria: The list draws the whole image once, 20 x 20 in size;
  // it holds a reference to the image as long as it lives.
  // Why it matters: The plugin has an ImageRegistry of its own, which does not
  // know the application's images: a look that asked it for the size drew no
  // icon, and tool bars were empty with every look from a plugin.
  //
  // Given
  look::LookRegistry registry;
  ASSERT_TRUE(registry.load_plugin(plugin("test_look_plugin")).has_value());
  const std::shared_ptr<const look::ControlLook> look =
      *registry.find("plugin-look", registry.backend_caps());
  const std::vector<std::uint8_t> pixels(std::size_t{40} * 40 * 4, 255);
  gfx::ImageRegistry& images = gfx::ImageRegistry::get_default();
  const gfx::ImageHandle icon =
      images
          .add({.width = 40, .height = 40, .stride = 160, .bytes = pixels},
               gfx::Size{20, 20})
          .value_or(0);
  ASSERT_NE(icon, 0U);
  gfx::Canvas canvas({0, 0, 30, 30});
  const gfx::extension::Caps caps;
  const test::FixedTextSystem text;
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::light(),
                            .text = text,
                            .scale = 2};

  // When
  look->draw_label(context, "", icon, {0, 0, 30, 30}, {}, {},
                   {.horizontal = layout::HorizontalAlignment::center,
                    .vertical = layout::VerticalAlignment::middle});
  gfx::DisplayListRef list = canvas.finish();
  const auto held = images.reference_count(icon);

  // Then
  ASSERT_EQ(list->op_count(), 1U);
  const gfx::Op op = *list->ops().begin();
  ASSERT_EQ(op.code(), gfx::OpCode::draw_image);
  const auto& record = op.as<gfx::ImageRecord>();
  EXPECT_EQ(record.image, icon);
  EXPECT_EQ(record.src, (gfx::Rect{0, 0, 40, 40}));
  EXPECT_EQ(record.dst.size(), (gfx::Size{20, 20}));
  EXPECT_EQ(held, 2U);
  list.reset();
  EXPECT_EQ(images.reference_count(icon), 1U);
  EXPECT_TRUE(images.release(icon).has_value());
}

TEST(LookPluginTest, TheEnvironmentNamesPluginDirectoriesAtStart) {
  // What is tested: A Application made with NGUI_LOOK_PATH naming a
  // directory that does not exist and the test plugins' directory, and
  // NGUI_CONTROL_LOOK naming the plugin's look.
  // Success criteria: The plugin's look is registered in the registry of
  // the process and is current: the plugins are loaded before the look
  // is chosen; the missing directory only gives a warning.
  // Why it matters: Users add looks without the program asking for them,
  // as decided for the plugins; nothing is loaded without the variable.
  //
  // Given
  look::LookRegistry& registry = look::LookRegistry::get_default();
  std::string current;
#if LIBNGUI_IS(OS_WINDOWS)
  const std::string path =
      std::string("C:\\nonexistent-ngui-looks;") + LIBNGUI_TEST_LOOK_PLUGIN_DIR;
#else
  const std::string path =
      std::string("/nonexistent-ngui-looks:") + LIBNGUI_TEST_LOOK_PLUGIN_DIR;
#endif

  // When
  {
    const test::ScopedEnvironment plugins("NGUI_LOOK_PATH", path.c_str());
    const test::ScopedEnvironment look("NGUI_CONTROL_LOOK", "plugin-look");
    const Application app("application/x-vnd.ngui-look-plugin-test");
    current = std::string(registry.current()->info().id);
  }
  ASSERT_TRUE(registry.set_current("be").has_value());

  // Then
  EXPECT_EQ(current, "plugin-look");
  const auto ids = registry.ids();
  EXPECT_NE(std::ranges::find(ids, "plugin-look"), ids.end());
}

}  // namespace
