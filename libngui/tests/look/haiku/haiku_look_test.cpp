/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/application.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/look_calls.hpp>

#include "support/fixed_text_system.hpp"
#include "support/look_variants.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// A Canvas of 100 × 40 and a DrawContext over it with the default palette
// and the fixed metrics (size 12, ascent 9, descent 3, 7 px per byte).
class Drawing {
 public:
  explicit Drawing(const look::Palette& palette = look::Palette::get_default())
      : canvas_({0, 0, 100, 40}),
        context_{.canvas = canvas_,
                 .caps = caps_,
                 .palette = palette,
                 .text = text_,
                 .scale = 1} {}

  look::DrawContext& context() { return context_; }

  gfx::DisplayListRef finish() { return canvas_.finish(); }

 private:
  gfx::Canvas canvas_;
  const gfx::extension::Caps caps_;
  const FixedTextSystem text_;
  look::DrawContext context_;
};

// The fixed metrics at another font size.
class SizedText : public FixedTextSystem {
 public:
  explicit SizedText(float size) : size_(size) {}

  [[nodiscard]] float font_size(text::FontRole /*unused*/) const override {
    return size_;
  }

 private:
  float size_;
};

const gfx::Color panel =
    look::Palette::get_default().get(look::ColorRole::panel_background);

// The palette of \a scheme, "light" or "dark".
const look::Palette& palette_of(std::string_view scheme) {
  return scheme == "dark" ? look::Palette::dark()
                          : look::Palette::get_default();
}

// How many recorded operations fill with a gradient.
std::size_t gradient_fills(const gfx::DisplayList& list) {
  const std::string dump = gfx::dump_text(list);
  std::size_t count = 0;
  for (std::size_t at = dump.find("gradient="); at != std::string::npos;
       at = dump.find("gradient=", at + 1)) {
    count++;
  }
  return count;
}

TEST(HaikuLookTest, InfoAndMetricsAreHaikus) {
  // What is tested: info(), the label alignment and spacings, the scroll
  // bar width, the frame and background insets of every type at font size
  // 12, and the frame insets at size 16; the default registry.
  // Success criteria: id "haiku" at level C2, registered by default; left
  // and vertically centered labels; label spacing 6 and item spacing 11
  // at size 12; scroll bars 14 wide; the insets of
  // HaikuControlLook::GetFrameInsets() and GetBackgroundInsets(), including
  // the default button (5) and the pop-up indicator (1 + 11 on the right).
  // At size 16 the frame insets grow by 16 / 12, rounded up: 3 for a
  // button, 7 for the default button, 4 for a group.
  // Why it matters: The metrics drive the layout (specification 18.2);
  // unlike the BeOS look, Haiku's frames grow with the font.
  //
  // Given
  const auto look = look::create_haiku_look();
  const FixedTextSystem text;
  const SizedText larger(16);

  // When / Then
  EXPECT_EQ(look->info().id, "haiku");
  EXPECT_EQ(look->info().required, look::ConformanceLevel::c2);
  const auto ids = look::LookRegistry::get_default().ids();
  EXPECT_NE(std::ranges::find(ids, "haiku"), ids.end());
  EXPECT_EQ(look->default_label_alignment(),
            (layout::Alignment{layout::HorizontalAlignment::left,
                               layout::VerticalAlignment::middle}));
  EXPECT_EQ(look->default_label_spacing(text), 6);
  EXPECT_EQ(look->default_item_spacing(text), 11);
  EXPECT_EQ(look->scroll_bar_width(text, layout::Orientation::vertical), 14);

  EXPECT_EQ(look->frame_insets(text, look::FrameType::button, {}),
            (look::Insets{2, 2, 2, 2}));
  EXPECT_EQ(look->frame_insets(text, look::FrameType::button,
                               look::ControlState::default_button),
            (look::Insets{5, 5, 5, 5}));
  EXPECT_EQ(look->frame_insets(text, look::FrameType::group, {}),
            (look::Insets{3, 3, 3, 3}));
  EXPECT_EQ(look->frame_insets(text, look::FrameType::menu_field, {}),
            (look::Insets{3, 3, 3, 3}));
  EXPECT_EQ(look->frame_insets(text, look::FrameType::scroll_view, {}),
            (look::Insets{2, 2, 2, 2}));
  EXPECT_EQ(look->frame_insets(text, look::FrameType::text_control, {}),
            (look::Insets{2, 2, 2, 2}));

  EXPECT_EQ(look->background_insets(text, look::BackgroundType::button, {}),
            (look::Insets{1, 1, 1, 1}));
  EXPECT_EQ(look->background_insets(
                text, look::BackgroundType::button_with_pop_up, {}),
            (look::Insets{1, 1, 12, 1}));
  EXPECT_EQ(look->background_insets(text, look::BackgroundType::menu_item, {}),
            (look::Insets{1, 1, 1, 1}));
  EXPECT_EQ(look->background_insets(
                text, look::BackgroundType::horizontal_scroll_bar, {}),
            (look::Insets{2, 0, 1, 0}));
  EXPECT_EQ(look->background_insets(
                text, look::BackgroundType::vertical_scroll_bar, {}),
            (look::Insets{0, 2, 0, 1}));
  EXPECT_EQ(look->frame_insets(larger, look::FrameType::button, {}),
            (look::Insets{3, 3, 3, 3}));
  EXPECT_EQ(look->frame_insets(larger, look::FrameType::button,
                               look::ControlState::default_button),
            (look::Insets{7, 7, 7, 7}));
  EXPECT_EQ(look->frame_insets(larger, look::FrameType::group, {}),
            (look::Insets{4, 4, 4, 4}));
}

TEST(HaikuLookTest, ButtonIsHaikusGradientBevel) {
  // What is tested: draw_button_frame() and draw_button_background() of an
  // enabled button in the panel color 216 on [0, 100) × [0, 24), recorded
  // as a DisplayList.
  // Success criteria: The dump equals the snapshot
  // HaikuLookTest_Button.haiku.light.dump.1x.txt; the frame leaves [2, 98) ×
  // [2, 22) for the background, which leaves [3, 97) × [3, 21) for the
  // label; the background has gradients.
  // Why it matters: This is Haiku's button, line by line from
  // _DrawButtonFrame() and _DrawButtonBackground() with their rounded
  // corners and gradients; the reference pins every operation. The same
  // in the dark colors, on their panel color, pins
  // HaikuLookTest_Button.haiku.dark.dump.1x.txt.
  //
  // Given
  const auto look = look::create_haiku_look();
  for (const std::string_view scheme : test::color_schemes) {
    const look::Palette& palette = palette_of(scheme);
    const gfx::Color base = palette.get(look::ColorRole::panel_background);
    Drawing drawing(palette);
    gfx::Rect rect{0, 0, 100, 24};

    // When
    look->draw_button_frame(drawing.context(), rect, base, base);
    const gfx::Rect frame = rect;
    look->draw_button_background(drawing.context(), rect, base);
    const gfx::DisplayListRef list = drawing.finish();

    // Then
    EXPECT_EQ(frame, (gfx::Rect{2, 2, 98, 22}));
    EXPECT_EQ(rect, (gfx::Rect{3, 3, 97, 21}));
    EXPECT_GT(gradient_fills(*list), 0U);
    LIBNGUI_EXPECT_LIST_SNAPSHOT(
        *list, "Button", {.look = "haiku", .scheme = std::string(scheme)});
  }
}

TEST(HaikuLookTest, EveryMethodDraws) {
  // What is tested: Every drawing method of the look, each with no flags
  // and with all states that change the drawing (disabled, activated,
  // focused, default button, hover, partially activated).
  // Success criteria: Each call records at least one operation and returns
  // a rectangle with finite edges; nothing crashes.
  // Why it matters: The port has 3,900 lines of Haiku code behind the
  // adapter; this exercises every path from the public interface into it
  // at least once.
  //
  // Given
  const auto look = look::create_haiku_look();
  const std::vector<test::LookCall> calls = test::every_look_call(*look);
  const std::vector<look::ControlStateFlags> states = test::look_states();

  for (const test::LookCall& call : calls) {
    for (const look::ControlStateFlags state : states) {
      // When
      Drawing drawing;
      gfx::Rect rect{0, 0, 100, 40};
      call.draw(drawing.context(), rect, state);
      const gfx::DisplayListRef list = drawing.finish();

      // Then
      EXPECT_GT(list->op_count(), 0U) << call.name << " flags " << state.raw();
      EXPECT_TRUE(std::isfinite(rect.x0) && std::isfinite(rect.y0) &&
                  std::isfinite(rect.x1) && std::isfinite(rect.y1))
          << call.name << " flags " << state.raw();
    }
  }
}

TEST(HaikuLookTest, SliderBarColorDarkensThePanel) {
  // What is tested: slider_bar_color() with the default palette and with a
  // palette whose panel color is 200.
  // Success criteria: tint_color(panel, B_DARKEN_1_TINT): 184 for 216 and
  // 170 for 200, whatever the base color.
  // Why it matters: Haiku's look reads the panel color through ui_color();
  // here that is the palette the caller passes (L3).
  //
  // Given
  const auto look = look::create_haiku_look();
  look::Palette darker = look::Palette::get_default();
  darker.set(look::ColorRole::panel_background,
             gfx::Color::from_rgba8(200, 200, 200, 255));

  // When / Then
  EXPECT_EQ(look->slider_bar_color(look::Palette::get_default(), panel),
            gfx::Color::from_rgba8(184, 184, 184, 255));
  EXPECT_EQ(look->slider_bar_color(darker, {1, 0, 0, 1}),
            gfx::Color::from_rgba8(170, 170, 170, 255));
}

TEST(HaikuLookTest, TheSettingChoosesTheLookAtStart) {
  // What is tested: A Application made with NGUI_CONTROL_LOOK set to
  // "haiku", then to a look that does not exist, then unset.
  // Success criteria: "haiku" becomes current; an unknown look falls back
  // to "be"; without the variable the current look stays as it is.
  // Why it matters: The look is the user's setting ngui.controlLook
  // (specification 18.4); until there are settings, the environment
  // variable lets a user start any program in the Haiku look.
  //
  // Given
  look::LookRegistry& registry = look::LookRegistry::get_default();
  std::string chosen;
  std::string unknown;
  std::string kept;

  // When
  {
    const test::ScopedEnvironment variable("NGUI_CONTROL_LOOK", "haiku");
    const Application app("application/x-vnd.ngui-haiku-look-test");
    chosen = std::string(registry.current()->info().id);
  }
  {
    const test::ScopedEnvironment variable("NGUI_CONTROL_LOOK", "nonexistent");
    const Application app("application/x-vnd.ngui-haiku-look-test");
    unknown = std::string(registry.current()->info().id);
  }
  ASSERT_TRUE(registry.set_current("haiku").has_value());
  {
    const Application app("application/x-vnd.ngui-haiku-look-test");
    kept = std::string(registry.current()->info().id);
  }
  ASSERT_TRUE(registry.set_current("be").has_value());

  // Then
  EXPECT_EQ(chosen, "haiku");
  EXPECT_EQ(unknown, "be");
  EXPECT_EQ(kept, "haiku");
}

}  // namespace
