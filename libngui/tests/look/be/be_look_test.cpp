/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <cmath>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/look_calls.hpp>

#include "support/fixed_text_system.hpp"
#include "support/look_variants.hpp"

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

  std::string dump() { return gfx::dump_text(*canvas_.finish()); }

 private:
  gfx::Canvas canvas_;
  const gfx::extension::Caps caps_;
  const FixedTextSystem text_;
  look::DrawContext context_;
};

const gfx::Color panel =
    look::Palette::get_default().get(look::ColorRole::panel_background);

// The palette of \a scheme, "light" or "dark".
const look::Palette& palette_of(std::string_view scheme) {
  return scheme == "dark" ? look::Palette::dark()
                          : look::Palette::get_default();
}

TEST(BeLookTest, InfoAndMetricsAreHaikus) {
  // What is tested: info(), the label alignment and spacings, the scroll
  // bar width, and the frame and background insets of every type.
  // Success criteria: id "be" at level C1; left and vertically centered
  // labels; with font size 12 a label spacing of ceil(12 / 2) = 6 and an
  // item spacing of ceil(12 * 0.85) = 11; scroll bars 14 wide; the insets of
  // BeControlLook::GetFrameInsets() and GetBackgroundInsets(), including
  // the default button (5) and the pop-up indicator (1 + 11 on the right).
  // Why it matters: The metrics drive the layout (specification 18.2); a
  // wrong mapping of FrameType or BackgroundType onto Haiku's enums would
  // show here as a swapped value.
  //
  // Given
  const auto look = look::create_be_look();
  const FixedTextSystem text;

  // When / Then
  EXPECT_EQ(look->info().id, "be");
  EXPECT_EQ(look->info().required, look::ConformanceLevel::c1);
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
  EXPECT_EQ(look->frame_and_background_insets(text, look::FrameType::button,
                                              look::BackgroundType::button, {}),
            (look::Insets{3, 3, 3, 3}));
}

TEST(BeLookTest, ButtonFrameIsHaikusBevel) {
  // What is tested: draw_button_frame() of an enabled button in the panel
  // color 216 on [0, 100) × [0, 24), recorded as a DisplayList.
  // Success criteria: The dump equals the snapshot
  // BeLookTest_ButtonFrame.be.light.dump.1x.txt: a ring in the
  // background color, then one line array of 16 lines: the dark border in
  // tint_color(216, B_DARKEN_4_TINT) = 96, the light bevel in
  // tint_color(216, B_LIGHTEN_1_TINT) + 1 = 232, white, the shadow in
  // B_DARKEN_2_TINT = 152, all through the pixel centers. The rectangle
  // comes back as [5, 95) × [4, 20), the part left for the background.
  // Why it matters: This is the BeOS button, line by line from Haiku's
  // _DrawButtonFrame(); the reference pins the conversion of inclusive
  // coordinates (17.1) and the rectangle passed back (L6). Haiku's source
  // comments darken2 as 158, a value of an older tint; the formula gives 152.
  // The same in the dark colors, on their panel color, pins
  // BeLookTest_ButtonFrame.be.dark.dump.1x.txt.
  //
  // Given
  const auto look = look::create_be_look();
  for (const std::string_view scheme : test::color_schemes) {
    const look::Palette& palette = palette_of(scheme);
    const gfx::Color base = palette.get(look::ColorRole::panel_background);
    Drawing drawing(palette);
    gfx::Rect rect{0, 0, 100, 24};

    // When
    look->draw_button_frame(drawing.context(), rect, base, base);

    // Then
    EXPECT_EQ(rect, (gfx::Rect{5, 4, 95, 20}));
    LIBNGUI_EXPECT_LIST_SNAPSHOT(*drawing.finish(), "ButtonFrame",
                                 {.look = "be", .scheme = std::string(scheme)});
  }
}

TEST(BeLookTest, PressedButtonIsDarkenedInsteadOfInverted) {
  // What is tested: draw_button_background() of a released and of a pressed
  // (activated) button.
  // Success criteria: Both fill the rectangle with
  // tint_color(216, B_LIGHTEN_1_TINT) = 231; the pressed one adds a
  // rectangle 3 px larger on every side in B_DARKEN_2_TINT = 152 at alpha
  // 128, and nothing in the list depends on B_OP_INVERT.
  // Why it matters: The core profile has no inversion (specification 16);
  // the replacement is the documented deviation of the BeOS look, with a
  // reference of its own (21).
  //
  // Given
  const auto look = look::create_be_look();
  Drawing released;
  Drawing pressed;
  gfx::Rect released_rect{5, 4, 95, 20};
  gfx::Rect pressed_rect = released_rect;

  // When
  look->draw_button_background(released.context(), released_rect, panel);
  look->draw_button_background(pressed.context(), pressed_rect, panel,
                               look::ControlState::activated);

  // Then
  const std::string fill =
      "FillRect rect=[5 4 95 20] color=(0.906 0.906 0.906 1)";
  EXPECT_NE(released.dump().find(fill), std::string::npos);
  const std::string dump = pressed.dump();
  EXPECT_NE(dump.find(fill), std::string::npos) << dump;
  EXPECT_NE(
      dump.find("FillRect rect=[2 1 98 23] color=(0.596 0.596 0.596 0.502)"),
      std::string::npos)
      << dump;
}

TEST(BeLookTest, LabelsSitOnHaikusBaseline) {
  // What is tested: draw_label() in a rectangle, enabled, disabled and
  // focused, with the default alignment.
  // Success criteria: In [5, 95) × [4, 20) the text block of height
  // ceil(9) + ceil(3) = 12 is centered with Haiku's integer truncation, so
  // the baseline is at 4 + 2 + 9 = 15; the text is black, disabled it is
  // disable_color(black, 216) = mix_color(…, 185) = 156; focused there is
  // an underline at the descent in the keyboard navigation color.
  // Why it matters: Labels go through the text subsystem, but where they
  // sit is Haiku's arithmetic (LayoutUtils::align_on_rect()); one pixel off
  // is visible on every button.
  //
  // Given
  const auto look = look::create_be_look();
  Drawing enabled;
  Drawing disabled;
  Drawing focused;
  const gfx::Rect rect{5, 4, 95, 20};

  // When
  look->draw_label(enabled.context(), "OK", rect, panel, {});
  look->draw_label(disabled.context(), "OK", rect, panel,
                   look::ControlState::disabled);
  look->draw_label(focused.context(), "OK", rect, panel,
                   look::ControlState::focused);

  // Then
  const std::string enabled_dump = enabled.dump();
  EXPECT_NE(enabled_dump.find(
                "DrawGlyphRun font=1 size=12 origin=(5 15) color=(0 0 0 1)"),
            std::string::npos)
      << enabled_dump;
  const std::string disabled_dump = disabled.dump();
  EXPECT_NE(disabled_dump.find("origin=(5 15) color=(0.612 0.612 0.612 1)"),
            std::string::npos)
      << disabled_dump;
  const gfx::Color navigation =
      look::Palette::get_default().get(look::ColorRole::keyboard_navigation);
  bool underlined = false;
  const gfx::DisplayListRef list = focused.finish();
  for (const gfx::Op op : list->ops()) {
    if (op.code() != gfx::OpCode::draw_lines) {
      continue;
    }
    const gfx::Line& line = op.lines()[0];
    underlined = line.p0 == gfx::Point{5.5F, 18.5F} &&
                 line.p1 == gfx::Point{19.5F, 18.5F} &&
                 line.color == navigation;
  }
  EXPECT_TRUE(underlined) << gfx::dump_text(*list);
}

TEST(BeLookTest, EveryMethodDraws) {
  // What is tested: Every drawing method of the look, each with no flags
  // and with all states that change the drawing (disabled, activated,
  // focused, default button, hover, partially activated).
  // Success criteria: Each call records at least one operation and returns
  // a rectangle with finite edges; nothing crashes.
  // Why it matters: The port has 3,000 lines of Haiku code behind a thin
  // adapter; this exercises every path from the public interface into it
  // at least once.
  //
  // Given
  const auto look = look::create_be_look();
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

TEST(BeLookTest, SliderBarColorDarkensThePanel) {
  // What is tested: slider_bar_color() with the default palette and with a
  // palette whose panel color is 200, each for two base colors.
  // Success criteria: tint_color(panel, B_DARKEN_1_TINT): 184 for 216 and
  // 170 for 200; the base color makes no difference.
  // Why it matters: The BeOS look takes the panel color through
  // ui_color() and ignores the base; here ui_color() is the palette the
  // caller passes, so a changed palette changes the slider bar (L3).
  //
  // Given
  const auto look = look::create_be_look();
  look::Palette darker = look::Palette::get_default();
  darker.set(look::ColorRole::panel_background,
             gfx::Color::from_rgba8(200, 200, 200, 255));

  // When / Then
  const gfx::Color expected = gfx::Color::from_rgba8(184, 184, 184, 255);
  EXPECT_EQ(look->slider_bar_color(look::Palette::get_default(), panel),
            expected);
  EXPECT_EQ(look->slider_bar_color(look::Palette::get_default(), {1, 0, 0, 1}),
            expected);
  const gfx::Color expected_darker = gfx::Color::from_rgba8(170, 170, 170, 255);
  EXPECT_EQ(look->slider_bar_color(darker, panel), expected_darker);
  EXPECT_EQ(look->slider_bar_color(darker, {1, 0, 0, 1}), expected_darker);
}

TEST(BeLookTest, ScrollBarsGrowWithTheFont) {
  // What is tested: scroll_bar_width() with the plain font at 12, 13 and 24.
  // Success criteria: Haiku's formula max(ceil(ceil(size * 0.85) * 1.272),
  // 14): 14 for 12 (11 * 1.272 = 13.99), 16 for 13 (12 * 1.272 = 15.26),
  // 27 for 24 (21 * 1.272 = 26.71).
  // Why it matters: Scroll bars are part of the layout; with a larger font
  // they must grow as in Haiku, which needs the text system (18.2).
  //
  // Given
  class SizedText : public FixedTextSystem {
   public:
    explicit SizedText(float size) : size_(size) {}

    [[nodiscard]] float font_size(text::FontRole /*unused*/) const override {
      return size_;
    }

   private:
    float size_;
  };
  const auto look = look::create_be_look();

  // When / Then
  EXPECT_EQ(
      look->scroll_bar_width(SizedText(12), layout::Orientation::vertical), 14);
  EXPECT_EQ(
      look->scroll_bar_width(SizedText(13), layout::Orientation::vertical), 16);
  EXPECT_EQ(
      look->scroll_bar_width(SizedText(24), layout::Orientation::horizontal),
      27);
}

}  // namespace
