/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/look_calls.hpp>

#include "support/fixed_text_system.hpp"
#include "support/look_variants.hpp"

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// What \a draw records on a Canvas of 100 × 40 with the default palette and
// the fixed metrics, as text, and the rectangle it leaves.
std::string record_of(const test::LookCall& call, look::ControlStateFlags state,
                      gfx::Rect* left = nullptr) {
  gfx::Canvas canvas({0, 0, 100, 40});
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  gfx::Rect rect{0, 0, 100, 40};
  call.draw(context, rect, state);
  if (left != nullptr) {
    *left = rect;
  }
  return gfx::dump_text(*canvas.finish());
}

const gfx::Color panel =
    look::Palette::get_default().get(look::ColorRole::panel_background);

// The palette of \a scheme, "light" or "dark".
const look::Palette& palette_of(std::string_view scheme) {
  return scheme == "dark" ? look::Palette::dark()
                          : look::Palette::get_default();
}

// The drawing methods FlatControlLook overrides (FlatControlLook.h), by the
// names of test::every_look_call() (draw_tabs draws the active tab).
const std::set<std::string> overridden = {"DrawButtonFrame",
                                          "DrawButtonBackground",
                                          "DrawMenuBarBackground",
                                          "DrawMenuFieldFrame",
                                          "DrawMenuFieldBackground",
                                          "DrawMenuBackground",
                                          "DrawMenuItemBackground",
                                          "DrawScrollBarBackground",
                                          "DrawScrollViewFrame",
                                          "DrawSliderBar",
                                          "DrawSliderThumb",
                                          "DrawTabs",
                                          "DrawSplitter",
                                          "DrawBorder",
                                          "DrawRaisedBorder",
                                          "DrawGroupFrame",
                                          "DrawTextControlBorder",
                                          "DrawButtonWithPopUpBackground",
                                          "DrawScrollBarButton",
                                          "DrawScrollBarThumb",
                                          "DrawScrollBarBorder"};

TEST(FlatLookTest, InfoAndMetricsAreTheHaikuLooks) {
  // What is tested: info(); the default registry; the label alignment and
  // spacings, the scroll bar width and the insets of every frame and
  // background type, at font size 12 and 16, with and without the default
  // button state, compared with the Haiku look.
  // Success criteria: id "flat", named "Flat", at level C2, registered by
  // default and available on a backend of the core profile; every metric
  // equals the Haiku look's, from which the flat look derives without
  // changing them.
  // Why it matters: Switching between the Haiku and the flat look must not
  // move a single view (specification 18.2).
  //
  // Given
  const auto flat = look::create_flat_look();
  const auto haiku = look::create_haiku_look();
  const FixedTextSystem text;
  class Larger : public FixedTextSystem {
   public:
    [[nodiscard]] float font_size(text::FontRole /*unused*/) const override {
      return 16;
    }
  } larger;

  // When / Then
  EXPECT_EQ(flat->info().id, "flat");
  EXPECT_EQ(flat->info().display_name, "Flat");
  EXPECT_EQ(flat->info().required, look::ConformanceLevel::c2);
  const auto ids = look::LookRegistry::get_default().ids();
  EXPECT_NE(std::ranges::find(ids, "flat"), ids.end());
  const auto available = look::LookRegistry::get_default().available();
  EXPECT_TRUE(std::ranges::any_of(
      available, [](const look::LookInfo& info) { return info.id == "flat"; }));
  EXPECT_EQ(flat->default_label_alignment(), haiku->default_label_alignment());
  for (const text::TextSystem* metrics :
       {static_cast<const text::TextSystem*>(&text),
        static_cast<const text::TextSystem*>(&larger)}) {
    EXPECT_EQ(flat->default_label_spacing(*metrics),
              haiku->default_label_spacing(*metrics));
    EXPECT_EQ(flat->default_item_spacing(*metrics),
              haiku->default_item_spacing(*metrics));
    for (const layout::Orientation orientation :
         {layout::Orientation::horizontal, layout::Orientation::vertical}) {
      EXPECT_EQ(flat->scroll_bar_width(*metrics, orientation),
                haiku->scroll_bar_width(*metrics, orientation));
    }
    for (const look::ControlStateFlags state :
         {look::ControlStateFlags{},
          look::ControlStateFlags{look::ControlState::default_button}}) {
      for (const look::FrameType type :
           {look::FrameType::button, look::FrameType::group,
            look::FrameType::menu_field, look::FrameType::scroll_view,
            look::FrameType::text_control}) {
        EXPECT_EQ(flat->frame_insets(*metrics, type, state),
                  haiku->frame_insets(*metrics, type, state))
            << static_cast<int>(type);
      }
      for (const look::BackgroundType type :
           {look::BackgroundType::button,
            look::BackgroundType::button_with_pop_up,
            look::BackgroundType::menu, look::BackgroundType::menu_bar,
            look::BackgroundType::menu_field, look::BackgroundType::menu_item,
            look::BackgroundType::horizontal_scroll_bar,
            look::BackgroundType::vertical_scroll_bar}) {
        EXPECT_EQ(flat->background_insets(*metrics, type, state),
                  haiku->background_insets(*metrics, type, state))
            << static_cast<int>(type);
      }
    }
  }
}

TEST(FlatLookTest, OnlyTheOverriddenMethodsDrawDifferently) {
  // What is tested: Every drawing method of the flat and the Haiku look in
  // all states of test::look_states(), the recorded operations compared.
  // Success criteria: The 21 methods FlatControlLook overrides draw
  // differently from the Haiku look in some state; the 7 it inherits (the
  // status bar, check box, radio button, arrow, slider triangle, hash
  // marks and label) draw exactly the same in every state.
  // Why it matters: The flat look is a subclass of the ported Haiku look;
  // this shows that every override reaches the adapter and that nothing
  // else changed on the way.
  //
  // Given
  const auto flat = look::create_flat_look();
  const auto haiku = look::create_haiku_look();
  const std::vector<test::LookCall> flat_calls = test::every_look_call(*flat);
  const std::vector<test::LookCall> haiku_calls = test::every_look_call(*haiku);
  ASSERT_EQ(flat_calls.size(), haiku_calls.size());

  // When
  std::set<std::string> different;
  std::set<std::string> same;
  for (std::size_t i = 0; i < flat_calls.size(); i++) {
    bool differs = false;
    for (const look::ControlStateFlags state : test::look_states()) {
      differs = differs || record_of(flat_calls[i], state) !=
                               record_of(haiku_calls[i], state);
    }
    (differs ? different : same).insert(flat_calls[i].name);
  }

  // Then
  EXPECT_EQ(different, overridden);
  EXPECT_EQ(same, (std::set<std::string>{"DrawStatusBar", "DrawCheckBox",
                                         "DrawRadioButton", "DrawArrowShape",
                                         "DrawSliderTriangle",
                                         "DrawSliderHashMarks", "DrawLabel"}));
}

TEST(FlatLookTest, EveryMethodDraws) {
  // What is tested: Every drawing method of the flat look, each in every
  // state of test::look_states().
  // Success criteria: Each call records at least one operation and leaves
  // a rectangle with finite edges; nothing crashes.
  // Why it matters: The port has 2,200 lines of Haiku code behind the
  // adapter; this exercises every path from the public interface into it.
  //
  // Given
  const auto look = look::create_flat_look();

  for (const test::LookCall& call : test::every_look_call(*look)) {
    for (const look::ControlStateFlags state : test::look_states()) {
      // When
      gfx::Rect rect{};
      const std::string recorded = record_of(call, state, &rect);

      // Then
      EXPECT_FALSE(recorded.empty()) << call.name << " flags " << state.raw();
      EXPECT_TRUE(std::isfinite(rect.x0) && std::isfinite(rect.y0) &&
                  std::isfinite(rect.x1) && std::isfinite(rect.y1))
          << call.name << " flags " << state.raw();
    }
  }
}

TEST(FlatLookTest, ButtonIsFlat) {
  // What is tested: draw_button_frame() and draw_button_background() of an
  // enabled button in the panel color 216 on [0, 100) × [0, 24), recorded
  // as a DisplayList.
  // Success criteria: The dump equals the snapshot
  // FlatLookTest_Button.flat.light.dump.1x.txt; frame and background leave the
  // same rectangles as the Haiku look's ([2, 98) × [2, 22), then
  // [3, 97) × [3, 21)).
  // Why it matters: The button is the flat look's most visible change;
  // the reference pins every operation of the port. The same in the dark
  // colors, on their panel color, pins
  // FlatLookTest_Button.flat.dark.dump.1x.txt.
  //
  // Given
  const auto look = look::create_flat_look();
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  for (const std::string_view scheme : test::color_schemes) {
    const look::Palette& palette = palette_of(scheme);
    const gfx::Color base = palette.get(look::ColorRole::panel_background);
    gfx::Canvas canvas({0, 0, 100, 40});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = palette,
                              .text = text,
                              .scale = 1};
    gfx::Rect rect{0, 0, 100, 24};

    // When
    look->draw_button_frame(context, rect, base, base);
    const gfx::Rect frame = rect;
    look->draw_button_background(context, rect, base);
    const gfx::DisplayListRef list = canvas.finish();

    // Then
    EXPECT_EQ(frame, (gfx::Rect{2, 2, 98, 22}));
    EXPECT_EQ(rect, (gfx::Rect{3, 3, 97, 21}));
    LIBNGUI_EXPECT_LIST_SNAPSHOT(
        *list, "Button", {.look = "flat", .scheme = std::string(scheme)});
  }
}

TEST(FlatLookTest, SliderBarColorFollowsTheBase) {
  // What is tested: slider_bar_color() with a light base (the panel color)
  // and a dark one, with the default palette.
  // Success criteria: The panel color tinted by 1.05 for a light base and
  // by 0.95 for a dark one, as FlatControlLook::SliderBarColor() does.
  // Why it matters: Unlike the Haiku look, the flat look's bar depends on
  // the base color, so sliders stay visible in dark palettes.
  //
  // Given
  const auto look = look::create_flat_look();

  // When / Then
  EXPECT_EQ(look->slider_bar_color(look::Palette::get_default(), panel),
            look::tint_color(panel, 1.05F));
  EXPECT_EQ(look->slider_bar_color(look::Palette::get_default(),
                                   gfx::Color::from_rgba8(40, 40, 40, 255)),
            look::tint_color(panel, 0.95F));
}

}  // namespace
