/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <algorithm>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/control.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/channel_slider.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/decimal_spinner.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/option_pop_up.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/picture_button.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/separator.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#if LIBNGUI_TEST_WITH_SVG
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#endif
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/render.hpp>
#include <libngui/window.hpp>

#include "support/fake_platform.hpp"

#include "rendered.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"

namespace {

using namespace ngui;
using namespace ngui::gfx;
using namespace ngui::test;
using namespace std::chrono_literals;

// "OK" in the bundled plain font at 12 px, black, its baseline starting at
// (4, 16) in a list of 40 × 24.
DisplayListRef ok(const text::TextSystem& text) {
  const text::ShapedText shaped = text.shape("OK", text::FontRole::plain);
  Canvas canvas({0, 0, 40, 24});
  shaped.draw(canvas, {4, 16}, Paint{.color = {0, 0, 0, 1}});
  return canvas.finish();
}

// The darkness (255 minus the green channel) of each pixel.
struct Ink {
  int total = 0;
  int darkest = 0;
  int left = 1000;
  int right = -1;
  int top = 1000;
  int bottom = -1;
};

Ink measure(const Rendered& rendered, int width, int height) {
  Ink ink;
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      const int dark = 255 - rendered.at(x, y).g;
      if (dark < 16) {
        continue;
      }
      ink.total += dark;
      ink.darkest = std::max(ink.darkest, dark);
      ink.left = std::min(ink.left, x);
      ink.right = std::max(ink.right, x);
      ink.top = std::min(ink.top, y);
      ink.bottom = std::max(ink.bottom, y);
    }
  }
  return ink;
}

TEST(TextSkiaTest, GlyphRunsAreDrawnInTheTextSystemsFont) {
  // What is tested: "OK" shaped by the bundled text system (Noto Sans) and
  // rendered by Skia once with the text system's fonts added to the backend and
  // once without; add_font() with a real font file and with bytes that are
  // none. Success criteria: With the fonts the glyphs are drawn: full black in
  // their stems, inside the advance from x = 4 to 4 + 16.8, from about the
  // cap height (12 · 0.714 above the baseline) down to the baseline at
  // y = 16 (overshoot of the O at most a pixel). Without the fonts the run
  // is skipped and everything stays white. add_font() takes the font file
  // and refuses the other bytes.
  // Why it matters: The backend must draw with the same font file the text
  // subsystem shaped with (specification 13.4), and its baseline is where
  // the look put it (21.2: "positions of the baseline identical").
  //
  // Given
  // Noto's metrics: a look that names no fonts of its own
  const test::ScopedLook noto("haiku");
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  const DisplayListRef list = ok(*text);
  SkiaBackend backend;
  const std::array<std::byte, 4> junk{};

  // When
  const Rendered with_fonts(list, {40, 24}, 1, {0, 0}, text->fonts());
  const Rendered without_fonts(list, {40, 24});

  // Then
  const Ink ink = measure(with_fonts, 40, 24);
  EXPECT_GE(ink.darkest, 240);
  EXPECT_GE(ink.left, 4);
  EXPECT_LE(ink.right, 21);
  EXPECT_GE(ink.top, 6);
  EXPECT_LE(ink.top, 8);
  EXPECT_GE(ink.bottom, 15);
  EXPECT_LE(ink.bottom, 16);
  EXPECT_EQ(measure(without_fonts, 40, 24).total, 0);
  EXPECT_TRUE(backend.add_font(1, text->fonts()[0].data));
  EXPECT_FALSE(backend.add_font(2, junk));
}

// Han in face 0 and Hangul in face 1 of the test collection
// (tests/data/fonts/README.md).
class CollectionSource : public text::FontSource {
 public:
  [[nodiscard]] std::optional<text::FontLocation> fallback(
      char32_t code_point,
      const text::FontFamilyStyle& /*like*/) const override {
    const std::string path =
        std::string(LIBNGUI_TEST_FONTS_DIR) + "/NotoSansCJK-Subset.ttc";
    if (code_point >= 0x4e00 && code_point <= 0x9fff) {
      return text::FontLocation{.path = path, .face_index = 0};
    }
    if (code_point >= 0xac00 && code_point <= 0xd7af) {
      return text::FontLocation{.path = path, .face_index = 1};
    }
    return std::nullopt;
  }
};

TEST(TextSkiaTest, FallbackFontsAreDrawnWithTheirFaces) {
  // What is tested: "日한" shaped by a text system whose source finds the
  // test collection (日 in face 0, 한 in face 1), drawn at 24 px with
  // ShapedText::draw() and rendered with the text system's fonts.
  // Success criteria: Both glyphs are drawn: ink in the em of each (x 4 to
  // 28 and 28 to 52), full black in both. The backend got the faces by
  // their index: with every font handed over as face 0, 한 (its glyph
  // number taken from face 0) looks different in many pixels.
  // Why it matters: Fallback fonts reach the backend like the bundled
  // ones, collections (.ttc, common for CJK) included (module X1).
  //
  // Given
  const auto text = std::move(
      *text::FontTextSystem::create(std::make_unique<CollectionSource>(), 24));
  const text::ShapedText shaped =
      text->shape("\u65e5\ud55c", text::FontRole::plain);
  Canvas canvas({0, 0, 60, 32});
  shaped.draw(canvas, {4, 26}, Paint{.color = {0, 0, 0, 1}});
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {60, 32}, 1, {0, 0}, text->fonts());
  std::vector<text::FontFile> first_faces = text->fonts();
  for (text::FontFile& font : first_faces) {
    font.face_index = 0;
  }
  const Rendered wrong_face(list, {60, 32}, 1, {0, 0}, first_faces);

  // Then
  ASSERT_EQ(shaped.font_runs.size(), 2U);
  int left_darkest = 0;
  int right_darkest = 0;
  int differing = 0;
  for (int y = 0; y < 32; y++) {
    for (int x = 0; x < 60; x++) {
      const int dark = 255 - rendered.at(x, y).g;
      if (x >= 4 && x < 28) {
        left_darkest = std::max(left_darkest, dark);
      } else if (x >= 28 && x < 52) {
        right_darkest = std::max(right_darkest, dark);
      }
      if (std::abs(rendered.at(x, y).g - wrong_face.at(x, y).g) > 64) {
        differing++;
      }
    }
  }
  EXPECT_GE(left_darkest, 240);
  EXPECT_GE(right_darkest, 240);
  EXPECT_GT(differing, 20);
}

// Hebrew and Arabic from the test fonts (tests/data/fonts/README.md).
class RightToLeftSource : public text::FontSource {
 public:
  [[nodiscard]] std::optional<text::FontLocation> fallback(
      char32_t code_point,
      const text::FontFamilyStyle& /*like*/) const override {
    const std::string directory(LIBNGUI_TEST_FONTS_DIR);
    if (code_point >= 0x0590 && code_point <= 0x05ff) {
      return text::FontLocation{
          .path = directory + "/NotoSansHebrew-Subset.ttf", .face_index = 0};
    }
    if (code_point >= 0x0600 && code_point <= 0x06ff) {
      return text::FontLocation{
          .path = directory + "/NotoSansArabic-Subset.ttf", .face_index = 0};
    }
    return std::nullopt;
  }
};

TEST(TextSkiaTest, RightToLeftTextMatchesItsSnapshot) {
  // What is tested: Mixed text laid out by a TextLayout of 240 px and drawn
  // by Skia at scale 1 and 2 against the snapshots
  // TextSkiaTest_RightToLeft.none.skia.{1,2}x.png: a left-to-right line
  // "Hello שלום (123) world", a right-to-left line "مرحبا (abc)", and a
  // right-to-left line "שלום עולם!".
  // Success criteria: Within the text tolerance: the Hebrew word reads
  // right to left inside the Latin line, with "(123)" after it; the
  // Arabic letters are joined; in the right-to-left lines the brackets
  // are mirrored around "abc" and the "!" stands at the left end; all
  // lines start at the left (absolute alignment, as in Haiku).
  // Why it matters: The bidirectional algorithm, right-to-left shaping and
  // the fallback fonts together, as a user sees them (module X3).
  //
  // Given
  // Noto, as the reference shows it: a look that names no fonts of its own
  const test::ScopedLook noto("haiku");
  const auto text = std::move(
      *text::FontTextSystem::create(std::make_unique<RightToLeftSource>()));
  const text::TextLayout layout(
      *text,
      "Hello \u05e9\u05dc\u05d5\u05dd (123) world\n"
      "\u0645\u0631\u062d\u0628\u0627 (abc)\n"
      "\u05e9\u05dc\u05d5\u05dd \u05e2\u05d5\u05dc\u05dd!",
      text::FontRole::plain, {.width = 240});
  Canvas canvas({0, 0, 240, 60});
  layout.draw(canvas, {4, 2}, {0, 0, 0, 1});
  const DisplayListRef list = canvas.finish();

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data, font.face_index));
    }
    const auto image = render_to_image(backend, *list, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
        *image, "RightToLeft",
        {.backend = "skia", .scale = scale, .tolerance = Tolerance::text()});
  }
}

TEST(TextSkiaTest, TwiceTheScaleIsTwiceTheText) {
  // What is tested: The run of "OK" rendered at scale 2.
  // Success criteria: The ink spans about twice the device pixels of
  // scale 1: right edge at most 2 · 21 + 1, top between 12 and 16, the
  // baseline at device row 32.
  // Why it matters: Glyph runs are in logical pixels like everything
  // else; the backend applies the scale (specification 4.2), so text stays
  // sharp on HiDPI screens instead of being scaled as pixels.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());

  // When
  const Rendered rendered(ok(*text), {80, 48}, 2, {0, 0}, text->fonts());

  // Then
  const Ink ink = measure(rendered, 80, 48);
  EXPECT_GE(ink.left, 8);
  EXPECT_LE(ink.right, 43);
  EXPECT_GE(ink.top, 12);
  EXPECT_LE(ink.top, 16);
  EXPECT_GE(ink.bottom, 31);
  EXPECT_LE(ink.bottom, 32);
}

// A BeOS button of 100 × 24 labeled "Click me", drawn as Haiku's
// BButton::draw(): frame, background, then the label centered in the whole
// button in the control text color.
DisplayListRef labeled_button(const text::TextSystem& text,
                              look::ControlStateFlags flags) {
  const auto look = look::create_be_look();
  const gfx::extension::Caps caps;
  Canvas canvas({0, 0, 100, 24});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  const look::Palette& palette = look::Palette::get_default();
  const Color base = palette.get(look::ColorRole::control_background);
  const Color background = palette.get(look::ColorRole::panel_background);
  const Color text_color = palette.get(look::ColorRole::control_text);
  gfx::Rect rect{0, 0, 100, 24};
  look->draw_button_frame(context, rect, base, background, flags);
  look->draw_button_background(context, rect, base, flags);
  look->draw_label(
      context, "Click me", 0, rect, base, flags,
      layout::Alignment{.horizontal = layout::HorizontalAlignment::center,
                        .vertical = layout::VerticalAlignment::middle},
      &text_color);
  return canvas.finish();
}

TEST(TextSkiaTest, BeButtonLabelMatchesItsSnapshot) {
  // What is tested: A BeOS button labeled "Click me" in the bundled plain
  // font, released and pressed, rendered by Skia at scale 1 and 2 against
  // the snapshots TextSkiaTest_LabeledButton*.be.light.skia.{1,2}x.png.
  // Success criteria: Within the text tolerance of specification 21.2
  // (at most 3 % differing pixels); the label is centered as Haiku's
  // DrawLabel() does it.
  // Why it matters: This is the first control with text: look, text
  // subsystem, BFont port, glyph runs and Skia's typefaces together. The
  // snapshots pin it down (there are no references from Haiku, 21.3).
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());

  for (const bool pressed : {false, true}) {
    const DisplayListRef list = labeled_button(
        *text, pressed ? look::ControlStateFlags(look::ControlState::activated)
                       : look::ControlStateFlags());
    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, pressed ? "LabeledButtonPressed" : "LabeledButton",
          {.look = "be",
           .scheme = "light",
           .backend = "skia",
           .scale = scale,
           .tolerance = Tolerance::text()});
    }
  }
}

// A Button "Cancel" of 100 × 30 in \a state drawn by itself (draw()), as
// in a window, with the bundled font.
DisplayListRef button_in(const text::TextSystem& text, const char* state) {
  widgets::Button button({0, 0, 100, 30}, "button", "Cancel", nullptr);
  if (std::string_view(state) == "Default") {
    button.make_default(true);
  } else if (std::string_view(state) == "Disabled") {
    button.set_enabled(false);
  } else if (std::string_view(state) == "Pressed") {
    button.set_value(widgets::control_on);
  }
  button.resize_to(100, 30);
  button.move_to({0, 0});
  const gfx::extension::Caps caps;
  Canvas canvas({0, 0, 100, 30});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  button.draw(context);
  return canvas.finish();
}

TEST(TextSkiaTest, ButtonStatesMatchTheirSnapshots) {
  // What is tested: Button::draw() of a button "Cancel" of 100 × 30 as
  // an ordinary, a default, a disabled and a pressed button, rendered by
  // Skia at scale 1 and 2 against TextSkiaTest_Button<State>.be.light.skia.*.
  // Success criteria: Within the text tolerance of 21.2: the BeOS frame
  // (with the default button's extra ring), the background darkened when
  // pressed, the label centered, in the disabled color when disabled.
  // Why it matters: The first real control: its flags (ControlLook::
  // flags()) and drawing calls must give the look's pictures in every
  // state (21.3: all states at scale 1 and 2).
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());

  for (const char* state : {"Normal", "Default", "Disabled", "Pressed"}) {
    const DisplayListRef list = button_in(*text, state);
    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, std::string("Button") + state,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
}

// A check box or radio button of 120 × 24 labeled "Option" in \a state.
DisplayListRef choice_in(const text::TextSystem& text, std::string_view kind,
                         std::string_view state) {
  std::unique_ptr<widgets::Control> control;
  if (kind == "CheckBox") {
    control = std::make_unique<widgets::CheckBox>(gfx::Rect{0, 0, 120, 24}, "c",
                                                  "Option", nullptr);
  } else {
    control = std::make_unique<widgets::RadioButton>(gfx::Rect{0, 0, 120, 24},
                                                     "r", "Option", nullptr);
  }
  if (state == "On") {
    control->set_value(widgets::control_on);
  } else if (state == "Partial") {
    control->set_value(widgets::control_partially_on);
  } else if (state == "Disabled") {
    control->set_enabled(false);
  }
  const gfx::extension::Caps caps;
  Canvas canvas({0, 0, 120, 24});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  control->draw(context);
  return canvas.finish();
}

TEST(TextSkiaTest, ChoiceStatesMatchTheirSnapshots) {
  // What is tested: CheckBox::draw() off, on, partially on and disabled,
  // and RadioButton::draw() off and on, labeled "Option", 120 × 24, with
  // the bundled font as the default text system; rendered by Skia at
  // scale 1 and 2 against TextSkiaTest_<Kind><State>.be.light.skia.*.
  // Success criteria: Within the text tolerance of 21.2: the BeOS box or
  // knob 13 px from the top left at (0, 2), its mark for on and partially
  // on, the label left aligned after the label spacing, in the disabled
  // color when disabled.
  // Why it matters: The look's check box and radio button pictures in
  // every state (21.3), placed by the controls as in Haiku.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  auto cases = std::to_array<const std::pair<const char*, const char*>>(
      {{"CheckBox", "Off"},
       {"CheckBox", "On"},
       {"CheckBox", "Partial"},
       {"CheckBox", "Disabled"},
       {"RadioButton", "Off"},
       {"RadioButton", "On"}});
  for (const auto& [kind, state] : cases) {
    const DisplayListRef list = choice_in(*text, kind, state);
    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, std::string(kind) + state,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

// A slider in \a kind ("Horizontal", "Triangle", "Vertical"), at its
// preferred size along the cross axis, drawn by itself.
DisplayListRef slider_in(const text::TextSystem& text, std::string_view kind,
                         gfx::Size& size) {
  std::unique_ptr<widgets::Slider> slider;
  if (kind == "Vertical") {
    slider = std::make_unique<widgets::Slider>("s", "Vol", nullptr, 0, 100,
                                               layout::Orientation::vertical);
    slider->set_value(25);
    size = {slider->preferred_size().w, 120};
  } else if (kind == "Triangle") {
    slider = std::make_unique<widgets::Slider>("s", "Balance", nullptr, 0, 100,
                                               layout::Orientation::horizontal,
                                               widgets::ThumbStyle::triangle);
    const gfx::Color fill =
        look::Palette::get_default().get(look::ColorRole::keyboard_navigation);
    slider->use_fill_color(true, &fill);
    slider->set_value(70);
    size = {200, slider->preferred_size().h};
  } else {
    slider = std::make_unique<widgets::Slider>("s", "Volume", nullptr, 0, 100,
                                               layout::Orientation::horizontal);
    slider->set_limit_labels("Low", "High");
    slider->set_hash_marks(HashMarkLocation::both);
    slider->set_hash_mark_count(5);
    slider->set_value(30);
    size = {200, slider->preferred_size().h};
  }
  slider->resize_to(size.w, size.h);
  slider->set_value(slider->value() + 1);
  slider->set_value(slider->value() - 1);
  const gfx::extension::Caps caps;
  Canvas canvas({0, 0, size.w, size.h});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  slider->draw(context);
  return canvas.finish();
}

TEST(TextSkiaTest, SlidersMatchTheirSnapshots) {
  // What is tested: Slider::draw() of a horizontal slider with label,
  // limit labels and hash marks on both sides at 30; of a triangle thumb
  // with a fill color at 70; of a vertical slider at 25; with the bundled
  // font as the default text system, rendered by Skia at scale 1 and 2
  // against TextSkiaTest_Slider<Kind>.be.light.skia.*.
  // Success criteria: Within the text tolerance of 21.2: the BeOS bar
  // filled up to the thumb, the thumb at the value, hash marks, labels
  // where Haiku draws them.
  // Why it matters: The slider combines most of the look's slider methods
  // with its own geometry; both must match (21.3).
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* kind : {"Horizontal", "Triangle", "Vertical"}) {
    gfx::Size size{};
    const DisplayListRef list = slider_in(*text, kind, size);
    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, std::string("Slider") + kind,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, StatusBarsMatchTheirSnapshots) {
  // What is tested: StatusBar::draw() at 30 of 100 with label, text,
  // trailing text and trailing label, 200 wide ("StatusBar") and 120 wide
  // so that the texts are shortened ("StatusBarTruncated"); with the
  // bundled font, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the left text
  // and the right text above the BeOS bar, filled to 30 %; at 120 the
  // left text cut at its end, the right one whole.
  // Why it matters: The texts and the fill are where Haiku puts them.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const float width : {200.0F, 120.0F}) {
    widgets::StatusBar bar("bar", "Copying: ", " of 10");
    bar.set_to(30, "file.txt", "3");
    const gfx::Size size{width, bar.preferred_size().h};
    bar.resize_to(size.w, size.h);
    const gfx::extension::Caps caps;
    Canvas canvas({0, 0, size.w, size.h});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = look::Palette::get_default(),
                              .text = *text,
                              .scale = 1};
    bar.draw(context);
    const DisplayListRef list = canvas.finish();
    const std::string name = width > 150 ? "StatusBar" : "StatusBarTruncated";

    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, name,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, BoxesMatchTheirSnapshots) {
  // What is tested: GroupBox::draw() of a fancy box 140 × 60 with the label
  // "Options" ("BoxFancy"), a plain box 140 × 60 ("BoxPlain") and a fancy
  // box 140 × 2, a horizontal separator ("BoxSeparator"), each on its
  // view color; with the bundled font, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the BeOS group
  // frame starting half the label height down, interrupted by the bold
  // label at x 10; the plain light and shadow lines; one etched line.
  // Why it matters: Boxes frame most groups of controls; the label gap
  // is clipped out of the frame (Canvas::clip_out_rect()).
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* kind : {"Fancy", "Plain", "Separator"}) {
    const std::string_view name = kind;
    widgets::GroupBox box(
        name, ViewFlag::will_draw,
        name == "Plain" ? BorderStyle::plain : BorderStyle::fancy);
    if (name == "Fancy") {
      box.set_label("Options");
    }
    const gfx::Size size{140, name == "Separator" ? 2.0F : 60.0F};
    box.resize_to(size.w, size.h);
    const gfx::extension::Caps caps;
    Canvas canvas({0, 0, size.w, size.h});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = look::Palette::get_default(),
                              .text = *text,
                              .scale = 1};
    // the view color, as the window fills it
    const std::optional<gfx::Color> view_color = box.view_color();
    if (!view_color.has_value()) {
      FAIL() << kind << " has no view color";
    }
    canvas.fill_rect({0, 0, size.w, size.h}, gfx::Paint{.color = *view_color});
    box.draw(context);
    const DisplayListRef list = canvas.finish();

    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, std::string("Box") + kind,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

// \a view and its children as the window records them (BView::
// record_tree()): the view color, draw() in its bounds, then each child
// clipped to its frame, scrolled by its bounds' origin.
DisplayListRef record_tree(View& view, const text::TextSystem& text) {
  const gfx::Rect bounds = view.bounds();
  const gfx::extension::Caps caps;
  Canvas canvas(bounds);
  if (view.view_color().has_value()) {
    canvas.fill_rect(bounds, gfx::Paint{.color = *view.view_color()});
  }
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  view.draw(context);
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    View* child = view.child_at(i);
    const gfx::Rect frame = child->frame();
    const gfx::Rect child_bounds = child->bounds();
    canvas.save();
    canvas.clip_rect(frame);
    canvas.draw_list(record_tree(*child, text),
                     {frame.x0 - child_bounds.x0, frame.y0 - child_bounds.y0});
    canvas.restore();
  }
  return canvas.finish();
}

TEST(TextSkiaTest, ScrollViewsMatchTheirSnapshots) {
  // What is tested: A scroll view with both bars and a fancy border
  // around a target of 120 × 80, the vertical bar at 300 of 0 .. 1000 with
  // a proportion of 0.3 ("ScrollView"); and one with a plain border and
  // only a horizontal bar at 0 ("ScrollViewPlain"); recorded with their
  // children, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the BeOS frame
  // around target and bars, arrows at both ends of each bar, the thumbs
  // where the values put them, the corner between the bars.
  // Why it matters: The scroll bar draws itself from Haiku's geometry
  // with the look's pieces; both must fit (21.3).
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* kind : {"", "Plain"}) {
    const bool plain = std::string_view(kind) == "Plain";
    widgets::ScrollView scroll_view(
        "scroll",
        std::make_unique<View>(gfx::Rect{0, 0, 120, 80}, "target",
                               follow_left_top, ViewFlag::will_draw),
        follow_left_top, {}, true, !plain,
        plain ? BorderStyle::plain : BorderStyle::fancy);
    scroll_view.target()->set_view_color(gfx::Color::from_rgba8(255, 255, 255));
    if (!plain) {
      widgets::ScrollBar* vertical =
          scroll_view.scroll_bar(layout::Orientation::vertical);
      vertical->set_proportion(0.3F);
      vertical->set_value(300);
    }
    scroll_view.move_to({0, 0});
    const DisplayListRef list = record_tree(scroll_view, *text);

    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, std::string("ScrollView") + kind,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, SplitViewsMatchTheirSnapshots) {
  // What is tested: A horizontal split view 160 × 60 with two white panes
  // ("SplitView") and a vertical one 80 × 100 whose splitter is being
  // dragged ("SplitViewVertical"), laid out and recorded with their
  // children, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the BeOS splitter
  // with its grip between the panes, pressed while dragged; the spacing
  // on both sides in the view color.
  // Why it matters: The splitter is drawn by the look in the frame the
  // split layout gives it; both must fit.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* kind : {"", "Vertical"}) {
    const bool vertical = std::string_view(kind) == "Vertical";
    Window window({0, 0, 300, 200}, "split");
    auto* split = dynamic_cast<layout::SplitView*>(
        window.add_child(std::make_unique<layout::SplitView>(
            vertical ? layout::Orientation::vertical
                     : layout::Orientation::horizontal)));
    for (const char* name : {"first", "second"}) {
      auto pane = std::make_unique<View>(name);
      pane->set_view_color(gfx::Color::from_rgba8(255, 255, 255));
      split->add_child(std::move(pane), 1.0F);
    }
    split->resize_to(vertical ? 80.0F : 160.0F, vertical ? 100.0F : 60.0F);
    split->layout(true);
    if (vertical) {
      split->mouse_down({40, 50});
    }
    const DisplayListRef list = record_tree(*split, *text);

    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, std::string("SplitView") + kind,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, TabViewsMatchTheirSnapshots) {
  // What is tested: A tab view 260 × 110 for a layout with the tabs
  // "General", "Advanced" and "About", the second selected ("TabView");
  // and one with the tabs at the bottom, as wide as their labels, and a
  // plain border ("TabViewBottom"), there with the second tab selected
  // too ("TabViewBottomSecond"); 160 × 260 ones with the tabs on the
  // left and on the right, as long as their labels ("TabViewLeft",
  // "TabViewRight"); with the bundled font, laid out and recorded with
  // their children, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the BeOS tabs
  // with the selected one in front and joined to the box, the labels
  // centered, the frame around the page; on the left the labels read
  // from bottom to top, on the right from top to bottom, each within its
  // tab (as Haiku turned them).
  // Why it matters: The tab view combines the look's tab methods with
  // Haiku's tab geometry.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* kind : {"", "Bottom", "BottomSecond", "Left", "Right"}) {
    const bool bottom = std::string_view(kind).starts_with("Bottom");
    const bool left = std::string_view(kind) == "Left";
    const bool side = left || std::string_view(kind) == "Right";
    Window window({0, 0, 400, 300}, "tabs");
    auto* tabs = dynamic_cast<widgets::TabView*>(
        window.add_child(std::make_unique<widgets::TabView>(
            "tabs", bottom || side ? ButtonWidth::from_label
                                   : ButtonWidth::from_widest)));
    if (bottom) {
      tabs->set_tab_side(widgets::TabSide::bottom);
      tabs->set_border(BorderStyle::plain);
    }
    if (side) {
      tabs->set_tab_side(left ? widgets::TabSide::left
                              : widgets::TabSide::right);
    }
    for (const char* name : {"General", "Advanced", "About"}) {
      tabs->add_tab(std::make_unique<View>(name));
    }
    tabs->select(std::string_view(kind) == "Bottom" ? 0 : 1);
    if (side) {
      tabs->resize_to(160, 260);
    } else {
      tabs->resize_to(260, 110);
    }
    tabs->layout(true);
    const DisplayListRef list = record_tree(*tabs, *text);

    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, std::string("TabView") + kind,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, MenusMatchTheirSnapshots) {
  // What is tested: A column menu with "New" (Command+N), "Save as"
  // (Command+Shift+S), "Autosave" marked, "Revert" disabled, a separator,
  // a submenu "Recent" and "Quit" (Command+Q) ("MenuColumn"); and a row
  // with "File", "Edit" and "Help" with the triggers shown ("MenuRow");
  // with the bundled font, laid out and drawn, rendered by Skia at
  // scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the BeOS menu
  // background, the labels after the left margin, Haiku's check mark,
  // the disabled label lighter, the shortcut characters right aligned
  // with Haiku's "Alt" and "Shift" key symbols, the etched separator, the
  // submenu arrow; in the row the first letters underlined.
  // Why it matters: Menus draw most of their content themselves, from
  // Haiku's geometry and symbols.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const auto item = [](std::string_view label, std::uint32_t shortcut = 0,
                       ModifierFlags modifiers = {}) {
    return std::make_unique<widgets::MenuItem>(
        label, std::make_unique<Message>(1), shortcut, modifiers);
  };

  for (const char* kind : {"Column", "Row"}) {
    const bool row = std::string_view(kind) == "Row";
    widgets::Menu menu("menu", row ? widgets::MenuLayout::in_row
                                   : widgets::MenuLayout::in_column);
    if (row) {
      menu.add_item(item("File"));
      menu.add_item(item("Edit"));
      menu.add_item(item("Help"));
      menu.set_triggers_enabled(true);
    } else {
      menu.add_item(item("New", 'N', Modifier::command));
      menu.add_item(item("Save as", 'S', Modifier::command | Modifier::shift));
      menu.add_item(item("Autosave"));
      menu.item_at(2)->set_marked(true);
      menu.add_item(item("Revert"));
      menu.item_at(3)->set_enabled(false);
      menu.add_separator_item();
      auto recent = std::make_unique<widgets::Menu>("Recent");
      recent->add_item(item("a.txt"));
      menu.add_item(std::move(recent));
      menu.add_item(item("Quit", 'Q', Modifier::command));
    }
    menu.layout(true);
    const DisplayListRef list = record_tree(menu, *text);

    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, std::string("Menu") + kind,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, NarrowMenuBarsMatchTheirSnapshot) {
  // What is tested: A menu bar 150 pixels wide in a window with the menus
  // "File", "Edit", "View" and "Help" ("MenuBarOverflow"), with the
  // bundled font, recorded, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: "File", "Edit"
  // and "View" as in a wide bar, then "»" for "Help", which does not fit;
  // the rest of the bar empty.
  // Why it matters: NewGUI's overflow item keeps the menus of a narrow
  // bar reachable (Haiku cut them off); it must look like the other
  // titles.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 400, 100}, "menus");
  auto* bar = dynamic_cast<widgets::MenuBar*>(
      window.add_child(std::make_unique<widgets::MenuBar>("bar")));
  for (const char* name : {"File", "Edit", "View", "Help"}) {
    auto menu = std::make_unique<widgets::Menu>(name);
    menu->add_item(std::make_unique<widgets::MenuItem>(
        "Item", std::make_unique<Message>(1)));
    bar->add_item(std::move(menu));
  }
  bar->resize_to(150, 20);
  const DisplayListRef list = record_tree(*bar, *text);
  ASSERT_NE(bar->overflow_item(), nullptr);
  EXPECT_EQ(bar->overflow_item()->submenu()->count_items(), 1);

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *list, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "MenuBarOverflow",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, LabelHalosMatchTheirSnapshot) {
  // What is tested: The label "Desktop" of the Haiku and the BeOS look
  // drawn with ControlState::label_halo on a dark blue and on a light gray
  // background, side by side ("LabelHalo"); with the bundled font, rendered
  // by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: on the dark
  // background white text with a thin black outline and a shadow one pixel
  // right and down; on the light one black text with a soft white glow
  // around it.
  // Why it matters: Haiku keeps labels on any desktop background readable
  // this way (false bold); it must look like a halo, not like bold text.
  // The BeOS look draws it with code of its own (BeControlLook).
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  const gfx::Color dark = gfx::Color::from_rgba8(20, 40, 90);
  const gfx::Color light = gfx::Color::from_rgba8(216, 216, 216);
  const gfx::extension::Caps caps;

  for (const char* name : {"haiku", "be"}) {
    const auto look = std::string_view(name) == "be"
                          ? look::create_be_look()
                          : look::create_haiku_look();
    Canvas canvas({0, 0, 200, 30});
    canvas.fill_rect({0, 0, 100, 30}, gfx::Paint{.color = dark});
    canvas.fill_rect({100, 0, 200, 30}, gfx::Paint{.color = light});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = look::Palette::get_default(),
                              .text = *text,
                              .scale = 1};

    // When
    look->draw_label(context, "Desktop", dark, look::ControlState::label_halo,
                     gfx::Point{20, 20});
    look->draw_label(context, "Desktop", light, look::ControlState::label_halo,
                     gfx::Point{120, 20});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "LabelHalo",
                                    {.look = name,
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
}

TEST(TextSkiaTest, OpenMenusMatchTheirSnapshots) {
  // What is tested: A window with a menu bar "File" (New, Open, Recent >
  // a.txt, Quit) and "Edit": the mouse pressed on "File" and moved onto
  // "Recent"; the bar ("MenuBarOpen") and the File menu's popup
  // ("MenuPopup") recorded, with the bundled font, rendered by Skia at
  // scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the bar with
  // "File" highlighted; the popup with Haiku's one pixel border, the menu
  // background and "Recent" highlighted with its submenu arrow.
  // Why it matters: The tracking selects items, and the selection is
  // drawn by the look in the bar and in the popups.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const auto item = [](std::string_view label) {
    return std::make_unique<widgets::MenuItem>(label,
                                               std::make_unique<Message>(1));
  };
  Window window({0, 0, 300, 200}, "menus");
  auto* bar = dynamic_cast<widgets::MenuBar*>(window.add_child(
      std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 300, 20}, "bar")));
  auto file = std::make_unique<widgets::Menu>("File");
  file->add_item(item("New"));
  file->add_item(item("Open"));
  auto recent = std::make_unique<widgets::Menu>("Recent");
  recent->add_item(item("a.txt"));
  file->add_item(std::move(recent));
  file->add_item(item("Quit"));
  bar->add_item(std::move(file));
  bar->add_item(std::make_unique<widgets::Menu>("Edit"));
  window.layout(false);
  const auto mouse = [&](std::uint32_t what, gfx::Point where) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", 1);
    window.dispatch_message(&message, &window);
  };

  // When
  mouse(msg_mouse_down, {10, 8});
  const gfx::Point recent_on_screen = bar->submenu_at(0)->convert_to_screen(
      {20, bar->submenu_at(0)->item_at(2)->frame().y0 + 5});
  mouse(msg_mouse_moved, recent_on_screen);
  ASSERT_EQ(window.count_popups(), 2);
  const DisplayListRef bar_list = record_tree(*bar, *text);
  const DisplayListRef popup_list = record_tree(*window.popup_at(0), *text);

  // Then
  for (const auto& [name, list] : {std::pair{"MenuBarOpen", bar_list},
                                   std::pair{"MenuPopup", popup_list}}) {
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, name,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  mouse(msg_mouse_up, {290, 190});
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, MenuFieldsMatchTheirSnapshots) {
  // What is tested: Menu fields "Size:" at a frame of 180 × 24 with a
  // fixed bar showing "Medium": as is ("MenuField"), disabled
  // ("MenuFieldDisabled") and with its menu open after a click
  // ("MenuFieldOpen"); each recorded with its bar on the panel
  // background, with the bundled font, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the label left
  // of the divider; the bar in its sunken BeOS frame with "Medium" and
  // the pop-up marker at its right; disabled, all of it dimmed; open, the
  // label on the menu selection color and "Medium" highlighted.
  // Why it matters: The menu field is drawn by the field, its bar and the
  // look together; all three must fit.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const auto menu = [] {
    auto pop_up = std::make_unique<widgets::PopUpMenu>("size");
    for (const char* label : {"Small", "Medium", "Large"}) {
      pop_up->add_item(std::make_unique<widgets::MenuItem>(
          label, std::make_unique<Message>(1)));
    }
    pop_up->item_at(1)->set_marked(true);
    return pop_up;
  };
  Window window({0, 0, 300, 200}, "fields");
  std::array<widgets::MenuField*, 3> fields{};
  for (std::size_t i = 0; i < fields.size(); i++) {
    const float top = 10 + (40 * static_cast<float>(i));
    fields.at(i) = dynamic_cast<widgets::MenuField*>(window.add_child(
        std::make_unique<widgets::MenuField>(gfx::Rect{10, top, 190, top + 24},
                                             "field", "Size:", menu(), true)));
    fields.at(i)->set_divider(40);
  }
  fields[1]->set_enabled(false);
  window.layout(false);
  Message down(msg_mouse_down);
  (void)down.add_point("where", gfx::Point{120, 100});
  (void)down.add_int32("buttons", 1);
  window.dispatch_message(&down, &window);
  ASSERT_TRUE(fields[2]->menu_bar()->is_tracking());

  // When / Then
  const std::array<const char*, 3> names = {"MenuField", "MenuFieldDisabled",
                                            "MenuFieldOpen"};
  for (std::size_t i = 0; i < fields.size(); i++) {
    const gfx::Rect bounds = fields.at(i)->bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = look::Palette::get_default().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(*fields.at(i), *text), {0, 0});
    const DisplayListRef list = canvas.finish();
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, names.at(i),
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  Message up(msg_mouse_up);
  (void)up.add_point("where", gfx::Point{290, 190});
  (void)up.add_int32("buttons", 0);
  window.dispatch_message(&up, &window);
  window.dispatch_message(&down, &window);
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, MenuFieldFormMatchesItsSnapshot) {
  // What is tested: A view of 240 × 60 in a window, with a grid (spacing
  // 5, insets 5) built with add_menu_field(): "Size:" showing "Medium" and
  // "Orientation:" showing "Portrait"; laid out and recorded with its
  // children ("MenuFieldForm"), with the bundled font, rendered by Skia
  // at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: both labels in
  // the first column, both menu bars beginning at the same x in the
  // second and reaching to the right inset.
  // Why it matters: The field draws its label in the label item's frame
  // and its bar where the bar item put it; a form must line up.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const auto menu = [](std::initializer_list<const char*> labels, int marked) {
    auto pop_up = std::make_unique<widgets::PopUpMenu>("menu");
    for (const char* label : labels) {
      pop_up->add_item(std::make_unique<widgets::MenuItem>(
          label, std::make_unique<Message>(1)));
    }
    pop_up->item_at(marked)->set_marked(true);
    return pop_up;
  };
  Window window({0, 0, 300, 100}, "form");
  View& form = *window.add_child(std::make_unique<View>(
      gfx::Rect{0, 0, 240, 60}, "form", follow_left_top, ViewFlag::will_draw));
  layout::builder::Grid<>(&form, 5, 5)
      .set_insets(5)
      .add_menu_field(
          std::make_unique<widgets::MenuField>(
              "size", "Size:", menu({"Small", "Medium", "Large"}, 1)),
          0, 0)
      .add_menu_field(std::make_unique<widgets::MenuField>(
                          "orientation",
                          "Orientation:", menu({"Portrait", "Landscape"}, 0)),
                      0, 1);
  form.layout(false);

  // When
  const DisplayListRef list = record_tree(form, *text);

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *list, scale);
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "MenuFieldForm",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, SeparatorsAndOptionPopUpsMatchTheirSnapshots) {
  // What is tested: A view of 260 × 110 on the panel background in a
  // window, in each look (be, haiku, flat), its separators as high or
  // wide as they prefer: a fancy separator "Options" across the top, a
  // plain one
  // without a label below it, a pop-up "Size:" with Small, Medium (chosen)
  // and Large, a plain separator "Left" aligned left and a vertical fancy
  // one "V"; recorded with its children ("SeparatorsAndOptions"), with the
  // bundled fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the lines in the
  // middle of their views as the look draws a top (or left) border, broken
  // where the bold label is (centered, or 5 pixels from the left); the
  // pop-up as a menu field showing Medium after its label; the vertical
  // label upright on its line.
  // Why it matters: Haiku's BSeparatorView and OptionPopUp, drawn by each
  // look.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* look : {"be", "haiku", "flat"}) {
    const test::ScopedLook scoped(look);
    Window window({0, 0, 300, 150}, "separators");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 260, 110}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        look::Palette::get_default().get(look::ColorRole::panel_background));
    // at \a frame, as high (horizontal) or wide (vertical) as it prefers
    const auto add = [&form](std::unique_ptr<View> view, gfx::Rect frame) {
      const gfx::Size preferred = view->preferred_size();
      const bool horizontal = frame.width() > frame.height();
      view->move_to({frame.x0, frame.y0});
      view->resize_to(horizontal ? frame.width() : preferred.w,
                      horizontal ? preferred.h : frame.height());
      return form.add_child(std::move(view));
    };
    (void)add(std::make_unique<widgets::Separator>("Options"), {10, 4, 250, 5});
    (void)add(
        std::make_unique<widgets::Separator>(layout::Orientation::horizontal),
        {10, 25, 210, 26});
    auto pop_up = std::make_unique<widgets::OptionPopUp>(
        gfx::Rect{10, 32, 200, 56}, "size", "Size:", nullptr);
    for (const auto& [name, value] :
         {std::pair{"Small", 1}, std::pair{"Medium", 2},
          std::pair{"Large", 3}}) {
      (void)pop_up->add_option(name, value);
    }
    pop_up->set_value(2);
    (void)form.add_child(std::move(pop_up));
    (void)add(
        std::make_unique<widgets::Separator>(
            "Left", layout::Orientation::horizontal, BorderStyle::plain,
            layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                              .vertical = layout::VerticalAlignment::middle}),
        {10, 64, 200, 65});
    (void)add(std::make_unique<widgets::Separator>(
                  "V", layout::Orientation::vertical),
              {215, 30, 245, 106});
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = look::Palette::get_default().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "SeparatorsAndOptions",
                                    {.look = look,
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, SpinnersMatchTheirSnapshots) {
  // What is tested: A view of 260 × 155 on the panel background in a
  // window, in each look (be, haiku, flat), with spinners of 240 × 24:
  // "Count:" at 3 with plus and minus, "Vertical:" at 7 with up and down
  // arrows, "Horizontal:" at 2 with left and right arrows, "Disabled:"
  // disabled at 4, and a decimal spinner "Zoom:" at 1.5 in the "C" number
  // format ("Spinners"); recorded with their children, with the bundled
  // fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the label left,
  // the number right-aligned in the look's text field frame, two square
  // buttons at the right edge with their signs or arrows; disabled, all
  // of it dimmed; "1.50" with two digits.
  // Why it matters: Haiku's BAbstractSpinner draws its frame, label and
  // buttons through the look.
  //
  // Given
  const test::ScopedEnvironment numbers("LC_ALL", "C");
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* look : {"be", "haiku", "flat"}) {
    const test::ScopedLook scoped(look);
    Window window({0, 0, 300, 200}, "spinners");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 260, 155}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        look::Palette::get_default().get(look::ColorRole::panel_background));
    const auto spinner = [&form](const char* label, float top,
                                 std::int32_t value,
                                 widgets::SpinnerButtonStyle style) {
      auto made = std::make_unique<widgets::Spinner>(
          gfx::Rect{10, top, 250, top + 24}, label, label, nullptr);
      made->set_range(0, 10);
      made->set_value(value);
      made->set_button_style(style);
      return dynamic_cast<widgets::Spinner*>(form.add_child(std::move(made)));
    };
    (void)spinner("Count:", 5, 3, widgets::SpinnerButtonStyle::plus_minus);
    (void)spinner("Vertical:", 35, 7,
                  widgets::SpinnerButtonStyle::vertical_arrows);
    (void)spinner("Horizontal:", 65, 2,
                  widgets::SpinnerButtonStyle::horizontal_arrows);
    spinner("Disabled:", 95, 4, widgets::SpinnerButtonStyle::plus_minus)
        ->set_enabled(false);
    auto zoom = std::make_unique<widgets::DecimalSpinner>(
        gfx::Rect{10, 125, 250, 149}, "Zoom:", "Zoom:", nullptr);
    zoom->set_value(1.5);
    (void)form.add_child(std::move(zoom));
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = look::Palette::get_default().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "Spinners",
                                    {.look = look,
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, SwitchesMatchTheirSnapshots) {
  // What is tested: A view of 200 × 125 on the panel background in a
  //   window, in each look (be, haiku, flat), with switches of 180 × 24:
  //   "Wi-Fi" off, "Bluetooth" on, "Airplane mode" disabled and off,
  //   "Location" disabled and on ("Switches"); recorded with the bundled
  //   fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: each switch at
  //   the look's size (switch_size()) with its label after it; on, the
  //   knob is at the right on the filled track, off at the left; disabled,
  //   switch and label are dimmed.
  // Why it matters: Switch is NewGUI's own control (18.14), drawn by the
  //   shared draw_switch() from the slider of each look; no other test
  //   pins how it looks.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* look : {"be", "haiku", "flat"}) {
    const test::ScopedLook scoped(look);
    Window window({0, 0, 240, 160}, "switches");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 200, 125}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        look::Palette::get_default().get(look::ColorRole::panel_background));
    const auto add_switch = [&form](const char* label, float top,
                                    std::int32_t value, bool enabled) {
      auto made = std::make_unique<widgets::Switch>(
          gfx::Rect{10, top, 190, top + 24}, label, label, nullptr);
      made->set_value(value);
      made->set_enabled(enabled);
      (void)form.add_child(std::move(made));
    };
    add_switch("Wi-Fi", 5, widgets::control_off, true);
    add_switch("Bluetooth", 35, widgets::control_on, true);
    add_switch("Airplane mode", 65, widgets::control_off, false);
    add_switch("Location", 95, widgets::control_on, false);
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = look::Palette::get_default().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "Switches",
                                    {.look = look,
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

// An rgba32 icon of \a size × \a size pixels: an orange disc with a soft
// edge on transparency.
std::unique_ptr<gfx::Bitmap> disc_icon(std::int32_t size = 16) {
  const auto extent = static_cast<float>(size);
  auto icon = std::make_unique<gfx::Bitmap>(gfx::Rect{0, 0, extent, extent},
                                            gfx::ColorSpace::rgba32);
  for (std::int32_t y = 0; y < size; y++) {
    for (std::int32_t x = 0; x < size; x++) {
      const float dx = static_cast<float>(x) + 0.5F - (extent / 2);
      const float dy = static_cast<float>(y) + 0.5F - (extent / 2);
      const float coverage = std::clamp(
          (extent / 2) - 0.5F - std::sqrt((dx * dx) + (dy * dy)), 0.0F, 1.0F);
      const std::int32_t offset = (y * icon->bytes_per_row()) + (x * 4);
      const std::span<std::uint8_t> pixel =
          icon->bits().subspan(static_cast<std::size_t>(offset), 4);
      pixel[0] = 30;
      pixel[1] = 140;
      pixel[2] = 240;
      pixel[3] = static_cast<std::uint8_t>(coverage * 255);
    }
  }
  return icon;
}

TEST(TextSkiaTest, ControlIconsMatchTheirSnapshots) {
  // What is tested: A view of 300 × 120 on the panel background in a
  // window, in each look (be, haiku, flat), with a 16 × 16 icon (an
  // orange disc) on: buttons "Play" (off), "Record" (a toggle button, on)
  // and "Stop" (disabled), a button with the icon alone, a check box
  // "Loop" and a disabled radio button "Shuffle" ("ControlIcons");
  // recorded with their children, with the bundled fonts, rendered by
  // Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the icon left of
  // each label as the look places it (Haiku's DrawLabel()): darker on the
  // pressed toggle button, pale where disabled.
  // Why it matters: Haiku's controls show icons through SetIcon(); its
  // derived bitmaps mark the state.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const std::unique_ptr<gfx::Bitmap> icon = disc_icon();

  for (const char* look : {"be", "haiku", "flat"}) {
    const test::ScopedLook scoped(look);
    Window window({0, 0, 320, 160}, "icons");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 300, 120}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        look::Palette::get_default().get(look::ColorRole::panel_background));
    const auto add = [&form, &icon](std::unique_ptr<widgets::Control> control) {
      widgets::Control* added =
          dynamic_cast<widgets::Control*>(form.add_child(std::move(control)));
      EXPECT_TRUE(added->set_icon(icon.get()).has_value());
      return added;
    };
    (void)add(std::make_unique<widgets::Button>(gfx::Rect{5, 5, 95, 35}, "play",
                                                "Play", nullptr));
    auto* record =
        dynamic_cast<widgets::Button*>(add(std::make_unique<widgets::Button>(
            gfx::Rect{100, 5, 195, 35}, "record", "Record", nullptr)));
    record->set_behavior(widgets::Button::Behavior::toggle);
    record->set_value(widgets::control_on);
    add(std::make_unique<widgets::Button>(gfx::Rect{200, 5, 290, 35}, "stop",
                                          "Stop", nullptr))
        ->set_enabled(false);
    (void)add(std::make_unique<widgets::Button>(gfx::Rect{5, 45, 45, 75},
                                                "alone", "", nullptr));
    (void)add(std::make_unique<widgets::CheckBox>(gfx::Rect{60, 50, 160, 70},
                                                  "loop", "Loop", nullptr));
    add(std::make_unique<widgets::RadioButton>(gfx::Rect{170, 50, 290, 70},
                                               "shuffle", "Shuffle", nullptr))
        ->set_enabled(false);
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = look::Palette::get_default().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "ControlIcons",
                                    {.look = look,
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, SmallControlIconsMatchTheirSnapshot) {
  // What is tested: A view of 220 × 40 on the panel background in a
  // window, in the BeOS look, with an icon of 8 × 8 (an orange disc),
  // lower than the text, on a button "Play" and a check box "Loop"
  // ("SmallControlIcons"); recorded with their children, with the bundled
  // fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: each icon left of
  // its label and centered on the text's height, as the BeOS look places
  // it (Haiku's DrawLabel()).
  // Why it matters: ControlIconsMatchTheirSnapshots uses an icon higher
  // than the text; the BeOS look moves a lower one down by a branch of
  // its own.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const std::unique_ptr<gfx::Bitmap> icon = disc_icon(8);
  const test::ScopedLook scoped("be");
  Window window({0, 0, 240, 60}, "icons");
  View& form = *window.add_child(std::make_unique<View>(
      gfx::Rect{0, 0, 220, 40}, "form", follow_left_top, ViewFlag::will_draw));
  form.set_view_color(
      look::Palette::get_default().get(look::ColorRole::panel_background));
  std::vector<std::unique_ptr<widgets::Control>> controls;
  controls.push_back(std::make_unique<widgets::Button>(
      gfx::Rect{5, 5, 95, 35}, "play", "Play", nullptr));
  controls.push_back(std::make_unique<widgets::CheckBox>(
      gfx::Rect{110, 10, 210, 30}, "loop", "Loop", nullptr));
  for (std::unique_ptr<widgets::Control>& control : controls) {
    auto* added =
        dynamic_cast<widgets::Control*>(form.add_child(std::move(control)));
    ASSERT_TRUE(added->set_icon(icon.get()).has_value());
  }
  form.layout(false);

  // When
  const gfx::Rect bounds = form.bounds();
  Canvas canvas({0, 0, bounds.width(), bounds.height()});
  canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                   gfx::Paint{.color = look::Palette::get_default().get(
                                  look::ColorRole::panel_background)});
  canvas.draw_list(record_tree(form, *text), {0, 0});
  const DisplayListRef list = canvas.finish();

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *list, scale);
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "SmallControlIcons",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ViewFontsMatchTheirSnapshots) {
  // What is tested: In the look "be", on the panel background: a string
  // view in Liberation Mono at 18, a button in Noto Sans Bold at 16 and a
  // check box without a font of its own, laid out by their preferred
  // sizes; rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of
  // TextSkiaTest_ViewFonts.be.light.skia: the monospaced text, the bold label
  // inside a button grown to fit it, the check box's label in the plain
  // font as before.
  // Why it matters: Haiku's views draw their text and their controls'
  // labels in the view's font (View::set_font()); the look's draw_label()
  // takes it from the DrawContext.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const test::ScopedLook scoped("be");
  View form({0, 0, 300, 120}, "form", follow_left_top, ViewFlag::will_draw);
  form.set_view_color(
      look::Palette::get_default().get(look::ColorRole::panel_background));
  text::Font mono;
  ASSERT_TRUE(
      mono.set_family_and_style("Liberation Mono", "Regular").has_value());
  mono.set_size(18);
  text::Font bold;
  ASSERT_TRUE(bold.set_family_and_style("Noto Sans", "Bold").has_value());
  bold.set_size(16);
  auto* string = dynamic_cast<widgets::Label*>(
      form.add_child(std::make_unique<widgets::Label>(gfx::Rect{5, 5, 6, 6},
                                                      "string", "Mono 18")));
  string->set_font(mono);
  auto* button = dynamic_cast<widgets::Button*>(
      form.add_child(std::make_unique<widgets::Button>(
          gfx::Rect{5, 35, 6, 36}, "button", "Bold 16", nullptr)));
  button->set_font(bold);
  auto* check = dynamic_cast<widgets::CheckBox*>(
      form.add_child(std::make_unique<widgets::CheckBox>(
          gfx::Rect{5, 80, 6, 81}, "check", "Plain", nullptr)));
  for (View* view : {static_cast<View*>(string), static_cast<View*>(button),
                     static_cast<View*>(check)}) {
    view->resize_to_preferred();
  }

  // When
  const gfx::Rect bounds = form.bounds();
  Canvas canvas({0, 0, bounds.width(), bounds.height()});
  canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                   gfx::Paint{.color = look::Palette::get_default().get(
                                  look::ColorRole::panel_background)});
  // recorded as a window does (View::record_tree()), which gives each view
  // its font
  const gfx::extension::Caps caps;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::get_default(),
                                    .text = *text,
                                    .scale = 1};
  canvas.draw_list(form.record_tree(environment), {0, 0});
  const DisplayListRef list = canvas.finish();

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *list, scale);
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "ViewFonts",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ColorControlsMatchTheirSnapshots) {
  // What is tested: In each look (be, haiku, flat), on the panel
  // background in a window: a color control of 32 × 8 cells of 8 pixels
  // at (200, 100, 50) with the ramps ("ColorRamps"), the same disabled
  // ("ColorRampsDisabled"), and one in palette mode at index 35
  // ("ColorPalette"); recorded with their text fields, with the bundled
  // fonts, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the look's text
  // field frame around four ramps (gray, then red, green and blue with
  // the other components of the value), a white and black ring on the
  // red, green and blue ramps where the value is, the three fields with
  // 200, 100 and 50 beside them; disabled, the ramps flat in the value's
  // color and the fields dimmed; the palette as Haiku's 256 cells with a
  // light frame around the chosen one.
  // Why it matters: Haiku's BColorControl draws all of this itself; only
  // the frame and the fields come from the look.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* look : {"be", "haiku", "flat"}) {
    const test::ScopedLook scoped(look);
    for (const char* name :
         {"ColorRamps", "ColorRampsDisabled", "ColorPalette"}) {
      Window window({0, 0, 500, 200}, "colors");
      View& form = *window.add_child(
          std::make_unique<View>(gfx::Rect{0, 0, 400, 80}, "form",
                                 follow_left_top, ViewFlag::will_draw));
      form.set_view_color(
          look::Palette::get_default().get(look::ColorRole::panel_background));
      auto* control = dynamic_cast<widgets::ColorControl*>(
          form.add_child(std::make_unique<widgets::ColorControl>(
              gfx::Point{5, 5}, widgets::ColorControlLayout::cells32x8, 8.0F,
              "color")));
      control->set_value(gfx::Color::from_rgba8(200, 100, 50));
      if (std::string_view(name) == "ColorRampsDisabled") {
        control->set_enabled(false);
      }
      if (std::string_view(name) == "ColorPalette") {
        control->set_palette_mode(true);
        control->set_value(widgets::SystemPalette::color_for_index(35));
      }
      form.layout(false);

      // When
      const gfx::Rect bounds = form.bounds();
      Canvas canvas({0, 0, bounds.width(), bounds.height()});
      canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                       gfx::Paint{.color = look::Palette::get_default().get(
                                      look::ColorRole::panel_background)});
      canvas.draw_list(record_tree(form, *text), {0, 0});
      const DisplayListRef list = canvas.finish();

      // Then
      for (const float scale : {1.0F, 2.0F}) {
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, name,
                                      {.look = look,
                                       .scheme = "light",
                                       .backend = "skia",
                                       .scale = scale,
                                       .tolerance = Tolerance::text()});
      }
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ChannelSlidersMatchTheirSnapshots) {
  // What is tested: In each look (be, haiku, flat), on the panel
  // background in a window: horizontal sliders "Balance" of three
  // channels at 200 × 75 with the values 20, 50 and 80 and the limit
  // labels "L" and "R", beside vertical sliders "Volume" of four channels
  // at 80 × 210 at 0, 30, 60 and 100 with "min" and "max"
  // ("ChannelSliders"); with the bundled fonts, rendered by Skia at scale
  // 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the label
  // centered on top, the look's slider bar per channel with the look's
  // thumb where its value is, the limit labels at the ends (below the
  // horizontal ones, above and below the vertical ones).
  // Why it matters: Haiku's BChannelSlider draws its channels through the
  // look's slider bar and thumb.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());

  for (const char* look : {"be", "haiku", "flat"}) {
    const test::ScopedLook scoped(look);
    Window window({0, 0, 400, 300}, "channels");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 310, 225}, "form",
                               follow_left_top, ViewFlag::will_draw));
    form.set_view_color(
        look::Palette::get_default().get(look::ColorRole::panel_background));
    auto* balance = dynamic_cast<widgets::ChannelSlider*>(
        form.add_child(std::make_unique<widgets::ChannelSlider>(
            gfx::Rect{5, 5, 205, 80}, "balance", "Balance", nullptr, 3)));
    balance->set_limit_labels("L", "R");
    for (const auto& [channel, value] :
         {std::pair{0, 20}, std::pair{1, 50}, std::pair{2, 80}}) {
      (void)balance->set_value_for(channel, value);
    }
    auto* volume = dynamic_cast<widgets::ChannelSlider*>(
        form.add_child(std::make_unique<widgets::ChannelSlider>(
            gfx::Rect{220, 5, 300, 215}, "volume", "Volume", nullptr, 4)));
    volume->set_limit_labels("min", "max");
    for (const auto& [channel, value] : {std::pair{0, 0}, std::pair{1, 30},
                                         std::pair{2, 60}, std::pair{3, 100}}) {
      (void)volume->set_value_for(channel, value);
    }
    form.layout(false);

    // When
    const gfx::Rect bounds = form.bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = look::Palette::get_default().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(form, *text), {0, 0});
    const DisplayListRef list = canvas.finish();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "ChannelSliders",
                                    {.look = look,
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

// A picture of 32 × 32 for the picture buttons: a rounded square in
// \a fill with a dot in \a dot.
gfx::Picture lamp_picture(gfx::Color fill, gfx::Color dot) {
  Canvas canvas({0, 0, 32, 32});
  canvas.fill_rrect({.rect = {1, 1, 31, 31}, .radii = Radii::uniform(6)},
                    gfx::Paint{.color = fill});
  canvas.fill_ellipse({10, 10, 22, 22}, gfx::Paint{.color = dot});
  return gfx::Picture(canvas.finish());
}

TEST(TextSkiaTest, PictureButtonsMatchTheirSnapshots) {
  // What is tested: On the panel background: picture buttons of 32 × 32
  // with vector pictures (a rounded square with a dot: gray and dark when
  // off, green and light when on, pale ones while disabled), side by
  // side: one-state off, one-state on, two-state on, disabled off,
  // disabled on; then one of a bitmap of 32 × 32 pixels (red to the
  // right, green downwards) ("PictureButtons"); rendered by Skia at scale
  // 1 and 2.
  // Success criteria: Within the default tolerance: each button shows the
  // picture of its state, the bitmap's one its pixels scaled with the
  // window.
  // Why it matters: Haiku's BPictureButton shows its pictures as they
  // were drawn; NewGUI's pictures are DisplayLists of vectors and
  // bitmaps.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  const gfx::Picture off =
      lamp_picture({0.55F, 0.55F, 0.55F, 1}, {0.2F, 0.2F, 0.2F, 1});
  const gfx::Picture on =
      lamp_picture({0.1F, 0.6F, 0.2F, 1}, {0.9F, 1, 0.6F, 1});
  const gfx::Picture disabled_off =
      lamp_picture({0.8F, 0.8F, 0.8F, 1}, {0.6F, 0.6F, 0.6F, 1});
  const gfx::Picture disabled_on =
      lamp_picture({0.6F, 0.8F, 0.65F, 1}, {0.85F, 0.95F, 0.8F, 1});
  gfx::Bitmap bitmap({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
  ASSERT_TRUE(bitmap.init_check().has_value());
  {
    // B_RGBA32: blue, green, red, alpha
    const std::span<std::uint8_t> bits = bitmap.bits();
    for (std::int32_t y = 0; y < 32; y++) {
      for (std::int32_t x = 0; x < 32; x++) {
        const std::int32_t offset = (y * bitmap.bytes_per_row()) + (x * 4);
        const std::span<std::uint8_t> pixel =
            bits.subspan(static_cast<std::size_t>(offset), 4);
        pixel[0] = 40;
        pixel[1] = static_cast<std::uint8_t>(y * 8);
        pixel[2] = static_cast<std::uint8_t>(x * 8);
        pixel[3] = 255;
      }
    }
  }
  const gfx::Picture image(bitmap);

  Window window({0, 0, 300, 100}, "pictures");
  View& form = *window.add_child(std::make_unique<View>(
      gfx::Rect{0, 0, 250, 42}, "form", follow_left_top, ViewFlag::will_draw));
  form.set_view_color(
      look::Palette::get_default().get(look::ColorRole::panel_background));
  const auto add = [&form](float x, const gfx::Picture& off_picture,
                           const gfx::Picture& on_picture,
                           widgets::PictureButtonBehavior behavior) {
    auto* button = dynamic_cast<widgets::PictureButton*>(
        form.add_child(std::make_unique<widgets::PictureButton>(
            gfx::Rect{x, 5, x + 32, 37}, "lamp", off_picture, on_picture,
            nullptr, behavior)));
    return button;
  };
  (void)add(5, off, on, widgets::PictureButtonBehavior::one_state);
  add(45, off, on, widgets::PictureButtonBehavior::one_state)
      ->set_value(widgets::control_on);
  add(85, off, on, widgets::PictureButtonBehavior::two_state)
      ->set_value(widgets::control_on);
  for (const auto& [x, value] : {std::pair{125.0F, widgets::control_off},
                                 std::pair{165.0F, widgets::control_on}}) {
    widgets::PictureButton* disabled =
        add(x, off, on, widgets::PictureButtonBehavior::two_state);
    disabled->set_disabled_off(disabled_off);
    disabled->set_disabled_on(disabled_on);
    disabled->set_value(value);
    disabled->set_enabled(false);
  }
  (void)add(210, image, image, widgets::PictureButtonBehavior::one_state);

  // When
  const gfx::Rect bounds = form.bounds();
  Canvas canvas({0, 0, bounds.width(), bounds.height()});
  canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                   gfx::Paint{.color = look::Palette::get_default().get(
                                  look::ColorRole::panel_background)});
  canvas.draw_list(record_tree(form, *text), {0, 0});
  const DisplayListRef list = canvas.finish();

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    SkiaBackend backend;
    const auto rendered = render_to_image(backend, *list, scale);
    ASSERT_TRUE(rendered.has_value()) << rendered.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
        *rendered, "PictureButtons",
        {.look = "be", .scheme = "light", .backend = "skia", .scale = scale});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, TextViewsMatchTheirSnapshots) {
  // What is tested: A focused text view of 160 × 60 in an active window
  // with "The quick brown fox jumps over the lazy dog", wrapped after
  // "jumps ": with "quick brown fox jumps ov" selected across the two
  // lines ("TextViewSelection"),
  // with the caret after "quick" ("TextViewCaret"), with an input
  // method composing "compose" there, its "pose" selected
  // ("TextViewInline"), and not editable without focus
  // ("TextViewReadOnly"); recorded with the bundled font,
  // rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the text on the
  // document background, wrapped at the view's width less the insets;
  // the selection inverted (white on black) from "quick" to the right
  // edge, the next line from the left edge to "ov"; a one pixel caret
  // of the line's height; the composed text on Haiku's light blue, its
  // selected part on light red; read only, the background a shade
  // darker.
  // Why it matters: The selection and the caret are drawn as Haiku's
  // inversions; the text is laid out by TextLayout with the font's
  // widths.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 300, 200}, "text");
  auto* view = dynamic_cast<widgets::TextView*>(
      window.add_child(std::make_unique<widgets::TextView>(
          gfx::Rect{0, 0, 160, 60}, "view", gfx::Rect{0, 0, 160, 60})));
  view->set_text("The quick brown fox jumps over the lazy dog");
  view->make_focus(true);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);

  const auto snapshot = [&](const char* name) {
    const DisplayListRef list = record_tree(*view, *text);
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, name,
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  };

  // When / Then
  view->select(4, 28);
  snapshot("TextViewSelection");
  view->select(9, 9);
  snapshot("TextViewCaret");
  Message compose(msg_input_method_event);
  (void)compose.add_int32("be:opcode", input_method_changed);
  (void)compose.add_string("be:string", " compose");
  (void)compose.add_bool("be:confirmed", false);
  (void)compose.add_int32("be:selection", 4);
  (void)compose.add_int32("be:selection", 8);
  view->message_received(&compose);
  snapshot("TextViewInline");
  Message stop(msg_input_method_event);
  (void)stop.add_int32("be:opcode", input_method_stopped);
  view->message_received(&stop);
  view->make_focus(false);
  view->make_editable(false);
  snapshot("TextViewReadOnly");
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, HiddenTypingLooksLikeBullets) {
  // What is tested: A focused text view hiding its typing with
  // "p\xC3\xA4ssword" ("pässword": 9 bytes, 8 characters), the caret
  // after "päs"; beside it the same view showing "\u2022" eight times,
  // the caret after the third; both recorded with the bundled font and
  // rendered by Skia at scale 1 and 2.
  // Success criteria: The two images are identical, and not blank.
  // Why it matters: A password field draws bullets in the font's own
  // glyph and nothing of the password (Haiku's password mode); the caret
  // stands where its offset in the real text puts it.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 300, 200}, "text");
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  const auto field = [&](const char* name) {
    return dynamic_cast<widgets::TextView*>(
        window.add_child(std::make_unique<widgets::TextView>(
            gfx::Rect{0, 0, 160, 24}, name, gfx::Rect{0, 0, 160, 24})));
  };
  widgets::TextView* hidden = field("hidden");
  hidden->hide_typing(true);
  hidden->set_text("p\xC3\xA4ssword");
  std::string bullets;
  for (int i = 0; i < 8; i++) {
    bullets += "\u2022";
  }
  widgets::TextView* shown = field("shown");
  shown->set_text(bullets);

  const auto render = [&](widgets::TextView& view, std::int32_t caret,
                          float scale) {
    view.make_focus(true);
    view.select(caret, caret);
    const DisplayListRef list = record_tree(view, *text);
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      EXPECT_TRUE(backend.add_font(font.id, font.data));
    }
    auto image = render_to_image(backend, *list, scale);
    EXPECT_TRUE(image.has_value());
    return image.value_or(Image());
  };

  // When / Then
  for (const float scale : {1.0F, 2.0F}) {
    const Image password = render(*hidden, 4, scale);
    const Image dots = render(*shown, 9, scale);
    ASSERT_GT(password.width(), 0);
    EXPECT_TRUE(password == dots) << "scale " << scale;
    EXPECT_FALSE(password ==
                 Image(password.width(), password.height(), password.at(0, 0)));
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, StyledTextMatchesItsSnapshot) {
  // What is tested: A stylable, focused text view of 200 × 70 in an
  // active window with "Plain, bold, big and red text that wraps": "bold"
  // in Noto Sans Bold, "big" at 20 pixels, "red" in red, "text" in Noto
  // Sans Mono; "and red" selected; recorded with the bundled font,
  // rendered by Skia at scale 1 and 2 ("TextViewStyled").
  // Success criteria: Within the text tolerance of 21.2: each run in its
  // font, size and color on one baseline per line; the first line as
  // high as "big" needs, the wrapped one as high as the plain font; the
  // selection inverted, the red run in its inverse (cyan).
  // Why it matters: Styled text is laid out and drawn run by run (W5f,
  // Haiku's text_run_array).
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 300, 200}, "text");
  auto* view = dynamic_cast<widgets::TextView*>(
      window.add_child(std::make_unique<widgets::TextView>(
          gfx::Rect{0, 0, 200, 70}, "view", gfx::Rect{0, 0, 200, 70})));
  view->set_stylable(true);
  view->set_text("Plain, bold, big and red text that wraps");
  const text::Font bold = text::Font::bold();
  text::Font big = text::Font::plain();
  big.set_size(20);
  const text::Font mono = text::Font::fixed();
  const gfx::Color red = gfx::Color::from_rgba8(200, 0, 0);
  view->set_font_and_color(7, 11, &bold);
  view->set_font_and_color(13, 16, &big, text::FontMode::size);
  view->set_font_and_color(21, 24, nullptr, text::FontModeFlags{}, &red);
  view->set_font_and_color(25, 29, &mono);
  view->make_focus(true);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  view->select(17, 24);

  // When
  const DisplayListRef list = record_tree(*view, *text);

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *list, scale);
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "TextViewStyled",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, AlertMatchesItsSnapshot) {
  // What is tested: A warning alert "Save changes to the document
  // \"Untitled\" before closing?" with "Cancel", "Don't save" and "Save",
  // offset spacing, shown by go(); its window recorded on its own thread
  // with the bundled font and NewGUI's warning icon (lunasvg), rendered by
  // Skia at scale 1 and 2 ("Alert").
  // Success criteria: Within the text tolerance of 21.2: Haiku's layout:
  // the darker stripe on the left with the yellow warning triangle over
  // its edge, the text wrapped beside it on the panel background, the
  // buttons at the bottom right, "Cancel" apart from the others, "Save"
  // the default button with its frame.
  // Why it matters: Alerts are the most common dialog; they are laid out
  // from Haiku's constants.
  //
  // Given
#if LIBNGUI_TEST_WITH_SVG
  const svg::LunaSvgRenderer icons;
  gfx::VectorIconRenderer::set_default(&icons);
#else
  GTEST_SKIP() << "the alert's icon needs the vcpkg feature svg";
#endif
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  constexpr std::uint32_t msg_record = four_char_code("RCRD");
  class RecordingAlert : public widgets::Alert {
   public:
    RecordingAlert(const text::TextSystem& text_system)
        : widgets::Alert(
              "Alert",
              "Save changes to the document \"Untitled\" before closing?",
              "Cancel", "Don't save", "Save", ButtonWidth::as_usual,
              widgets::ButtonSpacing::offset, widgets::AlertType::warning),
          text_(text_system) {}

    void message_received(Message* message) override {
      if (message->what != msg_record) {
        widgets::Alert::message_received(message);
        return;
      }
      layout(false);
      recorded = record_tree(*root_view(), text_);
      (void)message->send_reply(Message(msg_reply));
    }

    DisplayListRef recorded;

   private:
    const text::TextSystem& text_;
  };
  auto owned = std::make_unique<RecordingAlert>(*text);
  RecordingAlert* alert = owned.get();
  const Messenger messenger =
      *widgets::Alert::go(std::move(owned), [](std::int32_t) {});

  // When
  Message reply;
  (void)messenger.send_message(Message(msg_record), &reply);
  const DisplayListRef list = alert->recorded;

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *list, scale);
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "Alert",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  Message key(msg_key_down);
  (void)key.add_string("bytes", "\n");
  (void)messenger.send_message(key);
  (void)messenger.wait_for_looper_quit(5s);
  gfx::VectorIconRenderer::set_default(nullptr);
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ToolTipMatchesItsSnapshot) {
  // What is tested: The text tooltip "Counts the clicks." / "Enter clicks
  // it too." of a view, shown in its window's popup; the popup recorded
  // with the bundled font, rendered by Skia at scale 1 and 2 ("ToolTip").
  // Success criteria: Within the text tolerance of 21.2: Haiku's tooltip:
  // both lines in black on the light yellow of the palette, with half the
  // item spacing around them and the one pixel border of a bordered
  // window.
  // Why it matters: Tooltips explain controls; they look like Haiku's.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({100, 100, 400, 300}, "tips");
  View* view = window.add_child(std::make_unique<View>(
      gfx::Rect{10, 10, 110, 40}, "view", ResizingMode{}, ViewFlags{}));
  view->set_tool_tip("Counts the clicks.\nEnter clicks it too.");

  // When
  view->show_tool_tip(view->tool_tip());
  ASSERT_EQ(window.count_popups(), 1);
  View* popup = window.popup_at(0);
  popup->layout(true);
  const DisplayListRef list = record_tree(*popup, *text);

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *list, scale);
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "ToolTip",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, TextControlsMatchTheirSnapshots) {
  // What is tested: Text controls "Name:" with "Haiku" at a frame of
  // 200 wide in an active window: as is ("TextControl"), focused with the
  // caret after the text ("TextControlFocused"), disabled
  // ("TextControlDisabled") and marked invalid ("TextControlInvalid");
  // each recorded with its text view on the panel background, with the
  // bundled font, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the label left
  // of the divider, the field in the BeOS text control border with the
  // text on the document background; focused, the border in the focus
  // color and the caret; disabled, label, border and text dimmed and the
  // field on a mix of panel and document color; invalid, the field in
  // the failure color.
  // Why it matters: The text control is drawn by the control, its text
  // view and the look together; all must fit.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 300, 200}, "controls");
  std::array<widgets::TextField*, 4> controls{};
  for (std::size_t i = 0; i < controls.size(); i++) {
    const float top = 10 + (40 * static_cast<float>(i));
    controls.at(i) = dynamic_cast<widgets::TextField*>(
        window.add_child(std::make_unique<widgets::TextField>(
            gfx::Rect{10, top, 210, top + 24}, "control", "Name:", "Haiku",
            nullptr)));
    controls.at(i)->set_divider(50);
  }
  controls[2]->set_enabled(false);
  controls[3]->mark_as_invalid(true);
  controls[1]->make_focus(true);
  controls[1]->text_view()->select(5, 5);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);

  // When / Then
  const std::array<const char*, 4> names = {"TextControl", "TextControlFocused",
                                            "TextControlDisabled",
                                            "TextControlInvalid"};
  for (std::size_t i = 0; i < controls.size(); i++) {
    const gfx::Rect bounds = controls.at(i)->bounds();
    Canvas canvas({0, 0, bounds.width(), bounds.height()});
    canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                     gfx::Paint{.color = look::Palette::get_default().get(
                                    look::ColorRole::panel_background)});
    canvas.draw_list(record_tree(*controls.at(i), *text), {0, 0});
    const DisplayListRef list = canvas.finish();
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, names.at(i),
                                    {.look = "be",
                                     .scheme = "light",
                                     .backend = "skia",
                                     .scale = scale,
                                     .tolerance = Tolerance::text()});
    }
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ListViewMatchesItsSnapshot) {
  // What is tested: A list view of 140 × 80 in a scroll view with a
  // vertical bar and a fancy border, in an active window, with six string
  // items; "Deskbar" selected, "Terminal" disabled; with the bundled
  // font, rendered by Skia at scale 1 and 2 ("ListView").
  // Success criteria: Within the text tolerance of 21.2: the items one
  // below the other on the list background, the label spacing left of
  // each text; the selected item on the selection background, the
  // disabled one's text lightened; the scroll bar's thumb shows the part
  // of the list that is visible.
  // Why it matters: The list, its items and the scroll view are drawn
  // together; all must fit.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 300, 200}, "lists");
  auto owned =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 140, 80}, "list");
  widgets::ListView& list = *owned;
  auto& scroll_view = dynamic_cast<widgets::ScrollView&>(
      *window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(owned), follow_left_top, ViewFlags{}, false,
          true)));
  for (const char* name : {"Tracker", "Deskbar", "Terminal", "StyledEdit",
                           "Icon-O-Matic", "People"}) {
    list.add_item(std::make_unique<widgets::StringItem>(name));
  }
  list.item_at(2)->set_enabled(false);
  list.select(1);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  scroll_view.move_to({0, 0});
  const DisplayListRef recorded = record_tree(scroll_view, *text);

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *recorded, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "ListView",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, OutlineListViewMatchesItsSnapshot) {
  // What is tested: An outline list view of 160 × 120 in a scroll view
  // with a vertical bar, in an active window: Kits (expanded) with
  // Interface (expanded, with BView and Window) and Storage (collapsed,
  // with BFile), then Apps; Window selected; with the bundled font,
  // rendered by Skia at scale 1 and 2 ("OutlineListView").
  // Success criteria: Within the text tolerance of 21.2: each level
  // indented by the item spacing; a latch pointing down left of Kits and
  // Interface, one pointing right left of Storage, none for the other
  // items, whose text still leaves room for it; Window on the selection
  // background from its text on; BFile hidden.
  // Why it matters: The latch, the indentation and the items are drawn
  // together; all must fit.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 300, 200}, "lists");
  auto owned = std::make_unique<widgets::OutlineListView>(
      gfx::Rect{0, 0, 160, 120}, "outline");
  widgets::OutlineListView& list = *owned;
  auto& scroll_view = dynamic_cast<widgets::ScrollView&>(
      *window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(owned), follow_left_top, ViewFlags{}, false,
          true)));
  auto items = std::to_array<const std::pair<const char*, std::uint32_t>>(
      {{"Kits", 0},
       {"Interface", 1},
       {"BView", 2},
       {"BWindow", 2},
       {"Storage", 1},
       {"BFile", 2},
       {"Apps", 0}});
  for (const auto& [name, level] : items) {
    list.add_item(std::make_unique<widgets::StringItem>(name, level));
  }
  list.collapse(list.full_list_item_at(4));
  list.select(3);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  scroll_view.move_to({0, 0});
  const DisplayListRef recorded = record_tree(scroll_view, *text);

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *recorded, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "OutlineListView",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ColumnListViewMatchesItsSnapshot) {
  // What is tested: A column list view of 260 × 140 with a plain border
  // and both scroll bars, focused in an active window: the columns Name
  // (130 pixels) and Size (70, right aligned), sorted by Name; the rows
  // Documents (expanded, with Letter.txt and Notes.md), Pictures
  // (collapsed, with Cat.png) and README; Notes.md selected and the focus
  // row; with the bundled font, rendered by Skia at scale 1 and 2
  // ("ColumnListView").
  // Success criteria: Within the text tolerance of 21.2: the titles on a
  // button background with separators, an arrow pointing up right of
  // Name; latches pointing down at Documents and right at Pictures, the
  // subrows indented by the latch width; sizes at the right edge of their
  // column; Notes.md on the selection background with the focus frame;
  // a light line below each row.
  // Why it matters: Titles, latches, indentation, fields and selection
  // are drawn by different parts; all must line up.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 300, 200}, "columns");
  auto& list = dynamic_cast<widgets::ColumnListView&>(
      *window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 260, 140}, "list", follow_left_top,
          ViewFlag::navigable, BorderStyle::plain)));
  auto name =
      std::make_unique<widgets::StringColumn>("Name", 130.0F, 40.0F, 300.0F);
  widgets::Column* name_column = name.get();
  list.add_column(std::move(name), 0);
  list.add_column(std::make_unique<widgets::StringColumn>(
                      "Size", 70.0F, 40.0F, 300.0F, text::TruncationMode::end,
                      layout::HorizontalAlignment::right),
                  1);
  auto row = [](const char* row_name, const char* size) {
    auto made = std::make_unique<widgets::Row>();
    made->set_field(std::make_unique<widgets::StringField>(row_name), 0);
    if (size != nullptr) {
      made->set_field(std::make_unique<widgets::StringField>(size), 1);
    }
    return made;
  };
  list.set_sort_column(name_column, false, true);
  list.add_row(row("README", "1 KB"));
  list.add_row(row("Pictures", nullptr));
  list.add_row(row("Documents", nullptr));
  widgets::Row* documents = list.row_at(0);
  widgets::Row* pictures = list.row_at(1);
  list.add_row(row("Notes.md", "3 KB"), documents);
  list.add_row(row("Letter.txt", "12 KB"), documents);
  list.add_row(row("Cat.png", "250 KB"), pictures);
  list.expand_or_collapse(documents, true);
  widgets::Row* notes = list.row_at(1, documents);
  list.set_focus_row(notes, true);
  list.make_focus(true);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  const DisplayListRef recorded = record_tree(list, *text);

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *recorded, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "ColumnListView",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ColumnTypesMatchTheirSnapshot) {
  // What is tested: A column list view of 300 × 100 without a border and
  // horizontal scroll bar, in an active window: an integer column
  // (right aligned), a size column (right aligned), a graph column and a
  // bitmap column (centered); rows with 42, 512 bytes, 75 % and a blue
  // square of 12 pixels; 7, 1000 bytes, 100 % (selected, not focused) and
  // the square; 999, 0 bytes, 0 % and no bitmap; with the bundled font,
  // rendered by Skia at scale 1 and 2 ("ColumnTypes"). The values are the
  // same in every locale.
  // Success criteria: Within the text tolerance of 21.2: the numbers and
  // sizes at the right edge of their columns; each bar framed in the text
  // color, filled as far as its value in the control highlight color, with the
  // value and "%" centered on it; the square centered in its column.
  // Why it matters: Each field type draws itself; all must fit the row.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  Window window({0, 0, 400, 200}, "columns");
  auto& list = dynamic_cast<widgets::ColumnListView&>(
      *window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 100}, "list", follow_left_top, ViewFlags{},
          BorderStyle::none, false)));
  list.add_column(
      std::make_unique<widgets::IntegerColumn>(
          "Count", 60.0F, 20.0F, 300.0F, layout::HorizontalAlignment::right),
      0);
  list.add_column(
      std::make_unique<widgets::SizeColumn>("Size", 90.0F, 20.0F, 300.0F,
                                            layout::HorizontalAlignment::right),
      1);
  list.add_column(
      std::make_unique<widgets::GraphColumn>("Done", 80.0F, 20.0F, 300.0F), 2);
  list.add_column(
      std::make_unique<widgets::BitmapColumn>(
          "Icon", 40.0F, 20.0F, 300.0F, layout::HorizontalAlignment::center),
      3);
  auto square = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, 12, 12},
                                              gfx::ColorSpace::rgba32);
  for (std::size_t i = 0; i < square->bits_length(); i += 4) {
    const auto pixel = std::to_array<std::uint8_t>({200, 80, 40, 255});
    std::ranges::copy(pixel,
                      square->bits().begin() + static_cast<std::ptrdiff_t>(i));
  }
  struct Values {
    std::int32_t count;
    std::uint64_t size;
    std::int32_t done;
    bool icon;
  };
  const auto rows = std::to_array<Values>(
      {{.count = 42, .size = 512, .done = 75, .icon = true},
       {.count = 7, .size = 1000, .done = 100, .icon = true},
       {.count = 999, .size = 0, .done = 0, .icon = false}});
  for (const auto& values : rows) {
    auto row = std::make_unique<widgets::Row>();
    row->set_field(std::make_unique<widgets::IntegerField>(values.count), 0);
    row->set_field(std::make_unique<widgets::SizeField>(values.size), 1);
    row->set_field(std::make_unique<widgets::IntegerField>(values.done), 2);
    row->set_field(
        std::make_unique<widgets::BitmapField>(values.icon ? square : nullptr),
        3);
    list.add_row(std::move(row));
  }
  list.add_to_selection(list.row_at(1));
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  const DisplayListRef recorded = record_tree(list, *text);

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *recorded, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "ColumnTypes",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

TEST(TextSkiaTest, ScrollingMenuMatchesItsSnapshot) {
  // What is tested: On a fake screen of 300 × 160, a pop-up menu of 20
  // items, kept open, opened at (40, 20) from a view of a window; the
  // mouse moved onto the lower scroller; the popup recorded, with the
  // bundled font, rendered by Skia at scale 1 and 2
  // ("MenuPopupScrolling").
  // Success criteria: Within the text tolerance of 21.2: the popup as
  // high as the screen (its border one pixel beyond), Haiku's scrollers
  // above and below the items on the darkened menu background, both
  // arrows black as both can scroll; the items scrolled by one item.
  // Why it matters: The scrollers are drawn from Haiku's geometry; the
  // menu between them shows the part it is scrolled to.
  //
  // Given
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  auto platform = std::make_unique<test::FakePlatform>();
  platform->screens = {
      {.frame = {0, 0, 300, 160}, .scale = 1, .primary = true}};
  Application app("application/x-vnd.ngui-scrolling-menu-snapshot");
  app.set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(app.use_platform(std::move(platform)).has_value());
  std::thread runner([&] { (void)app.run(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  ASSERT_NE(platform::extension::current(), nullptr);

  // A view that opens the long menu where the mouse is pressed.
  class OpeningView : public View {
   public:
    OpeningView()
        : View({0, 0, 300, 160}, "opening", {}, {}),
          menu_(std::make_unique<widgets::PopUpMenu>("long", false, false)) {
      for (int i = 0; i < 20; i++) {
        menu_->add_item(std::make_unique<widgets::MenuItem>(
            "Item " + std::to_string(i), std::make_unique<Message>(1)));
      }
    }

    void mouse_down(gfx::Point where) override {
      (void)menu_->go(convert_to_screen(where), {.keep_open = true});
    }

   private:
    std::unique_ptr<widgets::PopUpMenu> menu_;
  };

  DisplayListRef recorded;
  {
    Window window({0, 0, 300, 160}, "menus");
    window.add_child(std::make_unique<OpeningView>());
    const auto mouse = [&](std::uint32_t what, gfx::Point where,
                           std::int32_t buttons) {
      Message message(what);
      (void)message.add_point("where", where);
      (void)message.add_int32("buttons", buttons);
      window.dispatch_message(&message, &window);
    };

    // When
    mouse(msg_mouse_down, {40, 20}, 1);
    mouse(msg_mouse_up, {40, 20}, 0);
    mouse(msg_mouse_moved, {60, 155}, 0);
    ASSERT_EQ(window.count_popups(), 1);
    recorded = record_tree(*window.popup_at(0), *text);
    Message escape(msg_key_down);
    (void)escape.add_string("bytes", std::string(1, keys::escape));
    window.dispatch_message(&escape, &window);
  }
  (void)app_messenger().send_message(msg_quit_requested);
  runner.join();

  // Then
  for (const float scale : {1.0F, 2.0F}) {
    SkiaBackend backend;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
    }
    const auto image = render_to_image(backend, *recorded, scale);
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "MenuPopupScrolling",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::text()});
  }
  text::TextSystem::set_default(nullptr);
}

}  // namespace
