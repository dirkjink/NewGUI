/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/look/control_look.hpp>

#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/palette.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;

// A glyph run of a recording: its false bold width, color and origin.
struct LabelRun {
  float bold;
  gfx::Color color;
  gfx::Point origin;
};

// The glyph runs \a look draws for the label "Desk" at (10, 20) on \a base
// with \a flags (fixed text system), nested lists included.
std::vector<LabelRun> runs_of(const look::ControlLook& look, gfx::Color base,
                              look::ControlStateFlags flags) {
  const test::FixedTextSystem text;
  const gfx::extension::Caps caps;
  gfx::Canvas canvas({0, 0, 100, 40});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  look.draw_label(context, "Desk", base, flags, gfx::Point{10, 20});
  std::vector<LabelRun> runs;
  const auto collect = [&runs](const auto& self,
                               const gfx::DisplayList& list) -> void {
    for (const gfx::Op op : list.ops()) {
      if (op.code() == gfx::OpCode::draw_glyph_run) {
        const auto& record = op.as<gfx::GlyphRunRecord>();
        runs.push_back({op.false_bold_width(), record.color, record.origin});
      } else if (op.code() == gfx::OpCode::draw_list) {
        self(self, *list.children()[op.as<gfx::ListRecord>().child]);
      }
    }
  };
  collect(collect, *canvas.finish());
  return runs;
}

TEST(LabelHaloTest, LabelsGetHaikusHalo) {
  // What is tested: The label "Desk" drawn by the Haiku, BeOS and Flat
  // looks with ControlState::label_halo on a light (light gray) and on a
  // dark (dark blue) background color; with label_halo and ignore_outline;
  // and without label_halo.
  // Success criteria: As Haiku's DrawLabel() on its desktop: on the light
  // background black text over a white glow, drawn with false bold 2 at
  // alpha 30/255 and 1 at 65/255; on the dark one white text with a black
  // outline (false bold 1 at 30/255) and a black shadow one pixel right
  // and down (alpha 200/255). With ignore_outline only the text, in black
  // or white; without label_halo only the text in the panel text color, as
  // before.
  // Why it matters: Labels stay readable on any background image by this
  // halo (false bold), as Haiku's on its desktop; NewGUI draws it where
  // the caller asks for it.
  //
  // Given
  const gfx::Color light = gfx::Color::from_rgba8(216, 216, 216);
  const gfx::Color dark = gfx::Color::from_rgba8(20, 40, 90);
  const gfx::Color black = gfx::Color::from_rgba8(0, 0, 0);
  const gfx::Color white = gfx::Color::from_rgba8(255, 255, 255);
  const auto with_alpha = [](gfx::Color color, int alpha) {
    color.a = static_cast<float>(alpha) / 255;
    return color;
  };
  const auto expect_color = [](gfx::Color actual, gfx::Color expected) {
    EXPECT_NEAR(actual.r, expected.r, 1e-3F);
    EXPECT_NEAR(actual.g, expected.g, 1e-3F);
    EXPECT_NEAR(actual.b, expected.b, 1e-3F);
    EXPECT_NEAR(actual.a, expected.a, 1e-3F);
  };

  for (const auto& look : {look::create_haiku_look(), look::create_be_look(),
                           look::create_flat_look()}) {
    SCOPED_TRACE(std::string(look->info().id));

    // When
    const std::vector<LabelRun> glow =
        runs_of(*look, light, look::ControlState::label_halo);
    const std::vector<LabelRun> outline =
        runs_of(*look, dark, look::ControlState::label_halo);
    const std::vector<LabelRun> ignored = runs_of(
        *look, dark,
        look::ControlState::label_halo | look::ControlState::ignore_outline);
    const std::vector<LabelRun> plain = runs_of(*look, light, {});

    // Then
    ASSERT_EQ(glow.size(), 3U);
    EXPECT_EQ(glow[0].bold, 2.0F);
    expect_color(glow[0].color, with_alpha(white, 30));
    EXPECT_EQ(glow[1].bold, 1.0F);
    expect_color(glow[1].color, with_alpha(white, 65));
    EXPECT_EQ(glow[2].bold, 0.0F);
    expect_color(glow[2].color, black);
    EXPECT_EQ(glow[2].origin, glow[0].origin);

    ASSERT_EQ(outline.size(), 3U);
    EXPECT_EQ(outline[0].bold, 1.0F);
    expect_color(outline[0].color, with_alpha(black, 30));
    EXPECT_EQ(outline[1].bold, 0.0F);
    expect_color(outline[1].color, with_alpha(black, 200));
    EXPECT_EQ(outline[1].origin.x, outline[0].origin.x + 1);
    EXPECT_EQ(outline[1].origin.y, outline[0].origin.y + 1);
    expect_color(outline[2].color, white);

    ASSERT_EQ(ignored.size(), 1U);
    EXPECT_EQ(ignored[0].bold, 0.0F);
    ASSERT_EQ(plain.size(), 1U);
    EXPECT_EQ(plain[0].bold, 0.0F);
    expect_color(plain[0].color,
                 look::Palette::get_default().get(look::ColorRole::panel_text));
  }
}

}  // namespace
