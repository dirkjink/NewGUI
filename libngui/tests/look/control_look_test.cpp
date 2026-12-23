/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "stub_look.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace ngui;

// A text system with fixed metrics, enough for looks that only measure.
class FixedTextSystem : public text::TextSystem {
 public:
  [[nodiscard]] float font_size(text::FontRole /*role*/) const override {
    return 12;
  }
  [[nodiscard]] text::FontHeight height(
      text::FontRole /*role*/) const override {
    return {.ascent = 9, .descent = 3, .leading = 1};
  }
  [[nodiscard]] float string_width(std::string_view text,
                                   text::FontRole /*role*/) const override {
    return 7.0F * static_cast<float>(text.size());
  }
  [[nodiscard]] std::string truncate(std::string_view text, float /*width*/,
                                     text::TruncationMode /*mode*/,
                                     text::FontRole /*role*/) const override {
    return std::string(text);
  }
  [[nodiscard]] text::ShapedText shape(std::string_view /*text*/,
                                       text::FontRole /*role*/) const override {
    return {};
  }
};

TEST(ControlLookTest, FramesShrinkTheRectangle) {
  // What is tested: A draw_…_frame() call followed by a draw_…_background()
  // call on the same rectangle, through a DrawContext.
  // Success criteria: Both methods are called in order; the frame shrinks
  // the rectangle, so the background gets the rest.
  // Why it matters: Rule L6: the frame consumes its border, the background
  // draws inside it; controls rely on this when they draw in two steps.
  //
  // Given (called through the base class, as controls do: the defaults
  // of the parameters and the non-virtual overloads live there)
  const test::StubLook stub;
  const look::ControlLook& look = stub;
  gfx::Canvas canvas({0, 0, 100, 30});
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  look::DrawContext context = {.canvas = canvas,
                               .caps = caps,
                               .palette = look::Palette::light(),
                               .text = text,
                               .scale = 1};
  gfx::Rect rect = {0, 0, 100, 30};
  const gfx::Color base =
      look::Palette::light().get(look::ColorRole::control_background);

  // When
  look.draw_button_frame(
      context, rect, base, base,
      look::ControlState::focused | look::ControlState::hover);
  look.draw_button_background(context, rect, base);

  // Then
  EXPECT_EQ(rect, (gfx::Rect{1, 1, 99, 29}));
  EXPECT_EQ(stub.calls(), (std::vector<std::string>{"DrawButtonFrame",
                                                    "DrawButtonBackground"}));
}

TEST(ControlLookTest, NonVirtualHelpersForward) {
  // What is tested: The non-virtual draw_label() with an icon and
  // frame_and_background_insets().
  // Success criteria: draw_label() forwards to the virtual overload with
  // the look's default alignment; the insets are the side-wise sum of
  // frame and background insets.
  // Why it matters: Both are fixed parts of BControlLook that controls call
  // directly; a look only implements the virtual methods.
  //
  // Given
  const test::StubLook stub;
  const look::ControlLook& look = stub;
  gfx::Canvas canvas({0, 0, 10, 10});
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  look::DrawContext context = {.canvas = canvas,
                               .caps = caps,
                               .palette = look::Palette::light(),
                               .text = text,
                               .scale = 1};

  // When
  look.draw_label(context, "OK", 0, {0, 0, 10, 10}, {0, 0, 0, 1}, {});
  const look::Insets insets = look.frame_and_background_insets(
      text, look::FrameType::button, look::BackgroundType::button, {});

  // Then
  EXPECT_EQ(stub.calls(), (std::vector<std::string>{"DrawLabel"}));
  EXPECT_EQ(insets, (look::Insets{2, 4, 6, 8}));
  EXPECT_EQ(look.info().id, "stub");
  EXPECT_EQ(look.default_item_spacing(text), 5);
}

// The stub look, keeping the radii each frame and background is asked for.
class RadiiLook : public test::StubLook {
 public:
  using Radii = std::optional<gfx::Radii>;

  mutable std::vector<Radii> frames;
  mutable std::vector<Radii> backgrounds;

 protected:
  void do_draw_button_frame(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                            const Radii& radii, const gfx::Color& /*base*/,
                            const gfx::Color& /*background*/,
                            look::ControlStateFlags /*flags*/,
                            look::BorderFlags /*borders*/) const override {
    frames.push_back(radii);
  }

  void do_draw_menu_field_frame(look::DrawContext& /*context*/,
                                gfx::Rect& /*rect*/, const Radii& radii,
                                const gfx::Color& /*base*/,
                                const gfx::Color& /*background*/,
                                look::ControlStateFlags /*flags*/,
                                look::BorderFlags /*borders*/) const override {
    frames.push_back(radii);
  }

  void do_draw_button_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/, const Radii& radii,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/,
      layout::Orientation /*orientation*/) const override {
    backgrounds.push_back(radii);
  }

  void do_draw_button_with_pop_up_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/, const Radii& radii,
      const gfx::Color& /*base*/, look::ControlStateFlags /*flags*/,
      look::BorderFlags /*borders*/,
      layout::Orientation /*orientation*/) const override {
    backgrounds.push_back(radii);
  }

  void do_draw_menu_field_background(
      look::DrawContext& /*context*/, gfx::Rect& /*rect*/, const Radii& radii,
      const gfx::Color& /*base*/, bool /*popup_indicator*/,
      look::ControlStateFlags /*flags*/) const override {
    backgrounds.push_back(radii);
  }
};

TEST(ControlLookTest, TheOverloadsHandTheirRadiiToOneFunction) {
  // What is tested: The overloads without, with one (5) and with four radii
  // (1 left top, 2 right top, 3 left bottom, 4 right bottom) of a button's
  // and a menu field's frame and of the backgrounds of a button, a button with
  // a pop-up marker and a menu field, on a look that keeps the radii it gets.
  // Success criteria: Each of the five gets none, 5 at every corner, and 1, 2,
  // 4 and 3 clockwise from the left top.
  // Why it matters: A look implements each of them once (ADR-050); the
  // overloads name the corners row by row, gfx::Radii clockwise, so a mix-up
  // would round the wrong corner in every look.
  //
  // Given
  const RadiiLook recording;
  const look::ControlLook& look = recording;
  gfx::Canvas canvas({0, 0, 10, 10});
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  look::DrawContext context = {.canvas = canvas,
                               .caps = caps,
                               .palette = look::Palette::light(),
                               .text = text,
                               .scale = 1};
  gfx::Rect rect{0, 0, 10, 10};
  const gfx::Color base{0, 0, 0, 1};

  // When
  look.draw_button_frame(context, rect, base, base);
  look.draw_button_frame(context, rect, 5, base, base);
  look.draw_button_frame(context, rect, 1, 2, 3, 4, base, base);
  look.draw_menu_field_frame(context, rect, base, base);
  look.draw_menu_field_frame(context, rect, 5, base, base);
  look.draw_menu_field_frame(context, rect, 1, 2, 3, 4, base, base);
  look.draw_button_background(context, rect, base);
  look.draw_button_background(context, rect, 5, base);
  look.draw_button_background(context, rect, 1, 2, 3, 4, base);
  look.draw_button_with_pop_up_background(context, rect, base);
  look.draw_button_with_pop_up_background(context, rect, 5, base);
  look.draw_button_with_pop_up_background(context, rect, 1, 2, 3, 4, base);
  look.draw_menu_field_background(context, rect, base, true);
  look.draw_menu_field_background(context, rect, 5, base, true);
  look.draw_menu_field_background(context, rect, 1, 2, 3, 4, base, true);

  // Then
  const RadiiLook::Radii one = gfx::Radii::uniform(5);
  const RadiiLook::Radii four = gfx::Radii{.tl = 1, .tr = 2, .br = 4, .bl = 3};
  EXPECT_EQ(recording.frames,
            (std::vector<RadiiLook::Radii>{std::nullopt, one, four,
                                           std::nullopt, one, four}));
  EXPECT_EQ(recording.backgrounds, (std::vector<RadiiLook::Radii>{
                                       std::nullopt, one, four, std::nullopt,
                                       one, four, std::nullopt, one, four}));
}

TEST(ControlLookTest, VocabularyMatchesHaiku) {
  // What is tested: The bit values of ControlState and Border, the set
  // all_borders and the interface version.
  // Success criteria: The masks have Haiku's values (B_FOCUSED = 1,
  // B_BLEND_FRAME = 1 << 16, B_LEFT_BORDER = 1 …); all_borders holds all
  // four sides; the interface is version 26, since flags(),
  // create_window_decorator(), colors(), group_background(), tab_bar(), the
  // sizes and parts of 18.13, the switch, stepper and sizes of 18.14, the
  // overlay scroll bars of 18.15, the rounded menus, their shadow and the
  // items' margins and mark of 18.16, the list rows of 18.17 (also by the
  // kind of list, their height, text inset, the column titles and the row
  // dividers), the resize areas of a window frame of 18.9 and the text
  // selection and menu field label of 18.18 and the sidebars of 18.17
  // (their background, the text and latches by the kind of list) and the
  // layout of an outline list's rows of 18.17, the color well of 18.19, the
  // materials of 18.20, the focus room around a check box's box of 18.14 and
  // the joined list rows of 18.17 were added (L8); NewGUI's own
  // ControlState::selected_below lies between Haiku's bits.
  // Why it matters: The ported looks test these flags as Haiku's test its
  // constants (specification 17, L5); equal values keep the two comparable.
  //
  // When / Then
  static_assert(look::ControlStateFlags(look::ControlState::focused).raw() ==
                1U);
  static_assert(look::ControlStateFlags(look::ControlState::is_control).raw() ==
                1U << 10);
  static_assert(
      look::ControlStateFlags(look::ControlState::blend_frame).raw() ==
      1U << 16);
  static_assert(look::BorderFlags(look::Border::bottom).raw() == 8U);
  static_assert(look::all_borders.raw() == 0b1111U);
  static_assert(look::all_borders.has(look::Border::left) &&
                look::all_borders.has(look::Border::top));
  static_assert(
      look::ControlStateFlags(look::ControlState::selected_below).raw() ==
      1U << 12);
  EXPECT_EQ(look::ControlLook::interface_version, 26U);
}

}  // namespace
