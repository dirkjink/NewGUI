/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "rendered.hpp"
#include "skia/record_tree.hpp"
#include "support/fake_platform.hpp"
#include "support/look_variants.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/channel_slider.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/control.hpp>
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
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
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
#if LIBNGUI_TEST_WITH_SVG
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#endif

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
    text::TextSystem::set_default(text.get());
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
    text::TextSystem::set_default(nullptr);
  }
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
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, name, variant_options(variant, scale, Tolerance::text()));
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
  // Why it matters: Styled text is laid out and drawn run by run
  // (Haiku's text_run_array).
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "TextViewStyled",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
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
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
      explicit RecordingAlert(const text::TextSystem& text_system)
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
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "Alert", variant_options(variant, scale, Tolerance::text()));
    }
    Message key(msg_key_down);
    (void)key.add_string("bytes", "\n");
    (void)messenger.send_message(key);
    (void)messenger.wait_for_looper_quit(5s);
    gfx::VectorIconRenderer::set_default(nullptr);
    text::TextSystem::set_default(nullptr);
  }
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
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "ToolTip",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, TextControlsMatchTheirSnapshots) {
  // What is tested: Text controls "Name:" with "Haiku" at a frame of
  // 200 wide in an active window: as is ("TextControl"), focused with the
  // caret after the text ("TextControlFocused"), disabled
  // ("TextControlDisabled") and marked invalid ("TextControlInvalid");
  // each recorded with its text view on the panel background, with the
  // bundled font, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the label left
  // of the divider, the field in the look's text control border with the
  // text on the document background; focused, the border in the focus
  // color and the caret; disabled, label, border and text dimmed and the
  // field on a mix of panel and document color; invalid, the field in
  // the failure color.
  // Why it matters: The text control is drawn by the control, its text
  // view and the look together; all must fit.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
    const std::array<const char*, 4> names = {
        "TextControl", "TextControlFocused", "TextControlDisabled",
        "TextControlInvalid"};
    for (std::size_t i = 0; i < controls.size(); i++) {
      const gfx::Rect bounds = controls.at(i)->bounds();
      Canvas canvas({0, 0, bounds.width(), bounds.height()});
      canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                       gfx::Paint{.color = scheme_palette().get(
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
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, names.at(i),
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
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
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "ListView",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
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
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "OutlineListView",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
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
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
      (void)made->set_field(std::make_unique<widgets::StringField>(row_name),
                            0);
      if (size != nullptr) {
        (void)made->set_field(std::make_unique<widgets::StringField>(size), 1);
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
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "ColumnListView",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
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
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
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
        std::make_unique<widgets::SizeColumn>(
            "Size", 90.0F, 20.0F, 300.0F, layout::HorizontalAlignment::right),
        1);
    list.add_column(
        std::make_unique<widgets::GraphColumn>("Done", 80.0F, 20.0F, 300.0F),
        2);
    list.add_column(
        std::make_unique<widgets::BitmapColumn>(
            "Icon", 40.0F, 20.0F, 300.0F, layout::HorizontalAlignment::center),
        3);
    auto square = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, 12, 12},
                                                gfx::ColorSpace::rgba32);
    for (std::size_t i = 0; i < square->bits_length(); i += 4) {
      const auto pixel = std::to_array<std::uint8_t>({200, 80, 40, 255});
      std::ranges::copy(
          pixel, square->bits().begin() + static_cast<std::ptrdiff_t>(i));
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
      (void)row->set_field(
          std::make_unique<widgets::IntegerField>(values.count), 0);
      (void)row->set_field(std::make_unique<widgets::SizeField>(values.size),
                           1);
      (void)row->set_field(std::make_unique<widgets::IntegerField>(values.done),
                           2);
      (void)row->set_field(std::make_unique<widgets::BitmapField>(
                               values.icon ? square : nullptr),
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
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "ColumnTypes",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
}

}  // namespace
