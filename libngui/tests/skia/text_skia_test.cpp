/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "rendered.hpp"
#include "support/look_variants.hpp"
#include "support/scoped_default.hpp"
#include "support/scoped_look.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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
  // ones, collections (.ttc, common for CJK) included.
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

// The system's fonts: two named instances of the variable test font.
class VariableSource : public text::FontSource {
 public:
  [[nodiscard]] std::optional<text::FontLocation> fallback(
      char32_t /*code_point*/,
      const text::FontFamilyStyle& /*like*/) const override {
    return std::nullopt;
  }
  [[nodiscard]] std::vector<text::SourceFont> list() const override {
    const std::string path =
        std::string(LIBNGUI_TEST_FONTS_DIR) + "/VariableTest-Subset.ttf";
    return {{.location = {.path = path, .face_index = 0},
             .family = "Variable",
             .style = "Regular",
             .face = text::FontFace::regular},
            {.location = {.path = path, .face_index = 7U << 16U},
             .family = "Variable",
             .style = "Bold",
             .face = text::FontFace::bold}};
  }
};

TEST(TextSkiaTest, AnInstanceOfAVariableFontIsDrawnAsItself) {
  // What is tested: "m" at 32 px in the styles Regular and Bold of a variable
  // font, two named instances of one file, drawn by Skia.
  // Success criteria: Both are drawn, and Bold has at least a fifth more ink
  // than Regular.
  // Why it matters: The backend opens the file anew: without the instance it
  // drew every style of Ubuntu's fonts as the regular one.
  //
  // Given
  const auto text = std::move(
      *text::FontTextSystem::create(std::make_unique<VariableSource>()));
  const auto drawn = [&text](const char* style) {
    const auto font = text->style("Variable", style);
    if (!font.has_value()) {
      return Ink{};
    }
    const text::ShapedText shaped =
        text->shape("m", text::FontSpec{.font = font->font, .size = 32});
    Canvas canvas({0, 0, 48, 40});
    shaped.draw(canvas, {4, 32}, Paint{.color = {0, 0, 0, 1}});
    return measure(
        Rendered(canvas.finish(), {48, 40}, 1, {0, 0}, text->fonts()), 48, 40);
  };

  // When
  const Ink regular = drawn("Regular");
  const Ink bold = drawn("Bold");

  // Then
  EXPECT_GT(regular.total, 0);
  EXPECT_GT(bold.total, regular.total * 6 / 5);
}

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
  // the fallback fonts together, as a user sees them.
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
  // the numbers are Noto's; other looks have fonts of their own
  const ScopedLook look("haiku");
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

TEST(TextSkiaTest, LabelHalosMatchTheirSnapshot) {
  // What is tested: The label "Desktop" of the current look
  // drawn with ControlState::label_halo on a dark blue and on a light gray
  // background, side by side ("LabelHalo"); with the bundled font, rendered
  // by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: on the dark
  // background white text with a thin black outline and a shadow one pixel
  // right and down; on the light one black text with a soft white glow
  // around it.
  // Why it matters: Haiku keeps labels on any desktop background readable
  // this way (false bold); it must look like a halo, not like bold text.
  // The BeOS look draws it with code of its own (BeControlLook), the
  // others with Haiku's.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    const gfx::Color dark = gfx::Color::from_rgba8(20, 40, 90);
    const gfx::Color light = gfx::Color::from_rgba8(216, 216, 216);
    const gfx::extension::Caps caps;

    {
      const auto look = look::LookRegistry::default_look();
      Canvas canvas({0, 0, 200, 30});
      canvas.fill_rect({0, 0, 100, 30}, gfx::Paint{.color = dark});
      canvas.fill_rect({100, 0, 200, 30}, gfx::Paint{.color = light});
      look::DrawContext context{.canvas = canvas,
                                .caps = caps,
                                .palette = scheme_palette(),
                                .text = *text,
                                .scale = 1};

      // When
      look->draw_label(context, "Desktop", dark, look::ControlState::label_halo,
                       gfx::Point{20, 20});
      look->draw_label(context, "Desktop", light,
                       look::ControlState::label_halo, gfx::Point{120, 20});
      const DisplayListRef list = canvas.finish();

      // Then
      for (const float scale : {1.0F, 2.0F}) {
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, "LabelHalo",
            variant_options(variant, scale, Tolerance::text()));
      }
    }
  }
}

TEST(TextSkiaTest, ViewFontsMatchTheirSnapshots) {
  // What is tested: On the panel background: a string
  // view in Liberation Mono at 18, a button in Noto Sans Bold at 16 and a
  // check box without a font of its own, laid out by their preferred
  // sizes; rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of
  // TextSkiaTest_ViewFonts.<look>.<scheme>.skia: the monospaced text, the bold
  // label inside a button grown to fit it, the check box's label in the plain
  // font as before.
  // Why it matters: Haiku's views draw their text and their controls'
  // labels in the view's font (View::set_font()); the look's draw_label()
  // takes it from the DrawContext.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    const ScopedDefault<text::TextSystem> scoped_text(text.get());
    View form({0, 0, 300, 120}, "form", follow_left_top, ViewFlag::will_draw);
    form.set_view_color(
        scheme_palette().get(look::ColorRole::panel_background));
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
                     gfx::Paint{.color = scheme_palette().get(
                                    look::ColorRole::panel_background)});
    // recorded as a window does (View::record_tree()), which gives each view
    // its font
    const gfx::extension::Caps caps;
    const DrawEnvironment environment{
        .caps = caps, .palette = scheme_palette(), .text = *text, .scale = 1};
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
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "ViewFonts",
          variant_options(variant, scale, Tolerance::text()));
    }
  }
}

}  // namespace
