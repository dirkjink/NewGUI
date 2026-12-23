/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/scoped_default.hpp"
#include "support/scoped_look.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/export_options.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/shape.hpp>
#include <libngui/gfx/svg_export_backend.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/label.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::text;

// The expected values come from the font files themselves, read with
// fontTools (hhea/OS/2 and hmtx): Noto Sans has 1000 units per em, an
// ascender of 1069 and a descender of 293; the advances are O 781, K 619,
// A 639, V 600 and "…" 791 (bold: O 791, K 664; mono: 600 each).
constexpr float tolerance = 1e-3F;

std::unique_ptr<FontTextSystem> bundled(float size = 12) {
  auto text = FontTextSystem::create_bundled(size);
  EXPECT_TRUE(text.has_value());
  return text.has_value() ? std::move(*text) : nullptr;
}

TEST(FontTextSystemTest, MetricsComeFromTheBundledFonts) {
  // What is tested: font_size(), height() and string_width() of the bundled
  // fonts at 12 px for the three roles, and at 24 px.
  // Success criteria: Ascent 12.828 and descent 3.516 (1069 and 293 units
  // at 12/1000 px), leading 0; "OK" is (781 + 619) · 0.012 = 16.8 wide in
  // Noto Sans, (791 + 664) · 0.012 = 17.46 in the bold face, 2 · 7.2 in
  // Noto Sans Mono; everything doubles at 24 px.
  // Why it matters: Labels are laid out and centered with these numbers
  // (the BeOS look, LayoutUtils::align_on_rect()); they must be the
  // font's, the same on every system (specification 20.3).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = bundled();
  const auto large = bundled(24);

  // When
  const text::FontHeight height = text->height(text::FontRole::plain);

  // Then
  EXPECT_EQ(text->font_size(text::FontRole::plain), 12);
  EXPECT_NEAR(height.ascent, 12.828F, tolerance);
  EXPECT_NEAR(height.descent, 3.516F, tolerance);
  EXPECT_NEAR(height.leading, 0, tolerance);
  EXPECT_NEAR(text->string_width("OK", text::FontRole::plain), 16.8F,
              tolerance);
  EXPECT_NEAR(text->string_width("OK", text::FontRole::bold), 17.46F,
              tolerance);
  EXPECT_NEAR(text->string_width("OK", text::FontRole::fixed), 14.4F,
              tolerance);
  EXPECT_NEAR(large->string_width("OK", text::FontRole::plain), 33.6F,
              tolerance);
  EXPECT_NEAR(large->height(text::FontRole::plain).ascent, 25.656F, tolerance);
  EXPECT_EQ(text->string_width("", text::FontRole::plain), 0);
  EXPECT_EQ(FontTextSystem::create_bundled(0).error().code,
            ErrorCode::invalid_argument);
}

TEST(FontTextSystemTest, ShapingGivesGlyphsPositionsAndClusters) {
  // What is tested: shape() of "OK", of "AV" and of "Aé".
  // Success criteria: "OK" has the glyphs 50 and 46 of the font at x 0
  // and 9.372 (781 · 0.012) on the baseline, the plain font's id and the
  // size; "AV" is narrower than its two advances (kerning); the clusters
  // of "Aé" are the byte offsets 0 and 1, and the text is kept.
  // Why it matters: The Canvas draws the glyph run as it is (specification
  // 10); the clusters let text views map glyphs back to the text (M21).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = bundled();

  // When
  const text::ShapedText ok = text->shape("OK", text::FontRole::plain);
  const text::ShapedText av = text->shape("AV", text::FontRole::plain);
  const text::ShapedText accent =
      text->shape("A\xC3\xA9", text::FontRole::plain);

  // Then
  EXPECT_EQ(ok.glyphs, (std::vector<std::uint32_t>{50, 46}));
  ASSERT_EQ(ok.positions.size(), 2U);
  EXPECT_NEAR(ok.positions[0].x, 0, tolerance);
  EXPECT_NEAR(ok.positions[1].x, 9.372F, tolerance);
  EXPECT_NEAR(ok.positions[1].y, 0, tolerance);
  EXPECT_EQ(ok.font, text->fonts()[0].id);
  EXPECT_EQ(ok.size_px, 12);
  EXPECT_NEAR(ok.advance, 16.8F, tolerance);
  EXPECT_LT(av.advance, ((639 + 600) * 0.012F) - 0.01F);
  EXPECT_EQ(accent.clusters, (std::vector<std::uint32_t>{0, 1}));
  EXPECT_EQ(accent.text, "A\u00e9");
}

TEST(FontTextSystemTest, TruncationUsesTheCharactersAdvances) {
  // What is tested: truncate() of "OK OK OK" at 20 px from the end, of a
  // text that fits, and the font files the system hands to backends.
  // Success criteria: With O 9.372, K 7.428, space 3.12 and "…" 9.492 px,
  // Haiku's algorithm keeps "O…" at 20 px; a text that fits stays; the
  // six bundled fonts come first, Noto's three with the ids 1 to 3 and
  // their roles, the BeOS look's Liberation fonts after them.
  // Why it matters: Truncation is Haiku's, with the font's
  // metrics; backends need the same files to draw the glyphs (13.4).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = bundled();

  // When / Then
  EXPECT_EQ(text->truncate("OK OK OK", 20, text::TruncationMode::end,
                           text::FontRole::plain),
            "O…");
  EXPECT_EQ(text->truncate("OK", 20, text::TruncationMode::end,
                           text::FontRole::plain),
            "OK");
  // Three stray continuation bytes, each a U+FFFD of its own, belong to the
  // character before them. They do not take the place of the characters
  // after them: a text a little too wide is cut (defect analysis
  // 2026-12-21T19-00-10, finding 14).
  const std::string_view stray = "iii\x80\x80\x80OOO";
  const float almost = text->string_width(stray, text::FontRole::plain) - 5;
  const std::string cut = text->truncate(
      stray, almost, text::TruncationMode::end, text::FontRole::plain);
  EXPECT_TRUE(cut.ends_with("…")) << cut;
  EXPECT_LE(text->string_width(cut, text::FontRole::plain), almost);
  const auto fonts = text->fonts();
  ASSERT_EQ(fonts.size(), 6U);
  EXPECT_EQ(fonts[0].id, 1U);
  EXPECT_EQ(fonts[1].role, text::FontRole::bold);
  EXPECT_EQ(fonts[2].role, text::FontRole::fixed);
  for (const text::FontFile& font : fonts) {
    EXPECT_GT(font.data.size(), 100000U);
  }
}

TEST(FontTextSystemTest, ATextThatFitsByItsWidthIsNotTruncated) {
  // What is tested: truncate() of usual labels at exactly their
  //   string_width(), in every mode, with the fonts of the three looks, plain
  //   and bold.
  // Success criteria: Every label stays whole.
  // Why it matters: Controls measure their label with string_width() and the
  //   looks draw it truncated to that width; the kerning, which the sum of
  //   the single advances lacks, cut "Show hidden files" short.
  //
  // Given
  const auto labels = std::to_array<std::string_view>(
      {"Show hidden files", "Show extensions of some files", "Word wrap",
       "Tab width", "AVAVAV", "To: Vera"});

  for (const char* const look : {"be", "haiku", "flat"}) {
    const test::ScopedLook scoped(look);
    const auto text = bundled();
    for (const std::string_view label : labels) {
      for (const text::FontRole role :
           {text::FontRole::plain, text::FontRole::bold}) {
        for (const text::TruncationMode mode :
             {text::TruncationMode::beginning, text::TruncationMode::middle,
              text::TruncationMode::end}) {
          // When
          const std::string shown = text->truncate(
              label, text->string_width(label, role), mode, role);

          // Then
          EXPECT_EQ(shown, label) << look;
        }
      }
    }
  }
}

TEST(FontTextSystemTest, ItIsSafeFromManyThreads) {
  // What is tested: Four threads shape and measure with one text system at
  // once, 500 times each.
  // Success criteria: Every result equals the one of a single thread.
  // Why it matters: Windows lay out and draw on threads of their own,
  // all with the one text system of the process.
  //
  // Given
  const auto text = bundled();
  const float expected =
      text->string_width("Hello, NewGUI", text::FontRole::plain);
  std::atomic<int> wrong = 0;

  // When
  std::vector<std::thread> threads;
  threads.reserve(4);
  for (int t = 0; t < 4; t++) {
    threads.emplace_back([&] {
      for (int i = 0; i < 500; i++) {
        if (text->string_width("Hello, NewGUI", text::FontRole::plain) !=
            expected) {
          wrong++;
        }
      }
    });
  }
  for (std::thread& thread : threads) {
    thread.join();
  }

  // Then
  EXPECT_EQ(wrong, 0);
}

// The offsets with \a kind in \a flags.
std::vector<std::size_t> with(const std::vector<text::TextBoundaryFlags>& flags,
                              text::TextBoundary kind) {
  std::vector<std::size_t> offsets;
  for (std::size_t i = 0; i < flags.size(); i++) {
    if (flags[i].has(kind)) {
      offsets.push_back(i);
    }
  }
  return offsets;
}

TEST(FontTextSystemTest, BoundariesFollowUnicode) {
  // What is tested: boundaries() of "e\u0301x" (e with a combining
  // acute), of a woman technologist emoji (woman, ZWJ, laptop: 11 bytes),
  // of "日本語" and of "hello, world\nok", and of malformed UTF-8 ("a",
  // a lone continuation byte, "b").
  // Success criteria: The combining accent belongs to the e (graphemes at
  // 0, 3, 4); the emoji sequence is one grapheme; lines may break between
  // the ideographs (3, 6) but not after the last; "hello", ",", " ",
  // "world" are words and a line may begin at "world"; the line break is
  // mandatory. In malformed text every code point start is a grapheme
  // boundary; a lone continuation byte stays with the character before.
  // Why it matters: The caret moves by what users see as characters, and
  // lines break where Unicode allows (libunibreak, UAX #14 and #29).
  //
  // Given
  const auto text = bundled();

  // When
  const auto combining = text->boundaries("e\xCC\x81x");
  const auto emoji =
      text->boundaries("\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB");
  const auto ideographs =
      text->boundaries("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");
  const auto words = text->boundaries("hello, world\nok");
  const auto malformed = text->boundaries(
      "a\x80"
      "b");

  // Then
  EXPECT_EQ(with(combining, text::TextBoundary::grapheme),
            (std::vector<std::size_t>{0, 3, 4}));
  EXPECT_EQ(with(emoji, text::TextBoundary::grapheme),
            (std::vector<std::size_t>{0, 11}));
  EXPECT_EQ(with(ideographs, text::TextBoundary::line),
            (std::vector<std::size_t>{3, 6}));
  EXPECT_EQ(with(words, text::TextBoundary::word),
            (std::vector<std::size_t>{0, 5, 6, 7, 12, 13, 15}));
  EXPECT_EQ(with(words, text::TextBoundary::line),
            (std::vector<std::size_t>{7, 13}));
  EXPECT_EQ(with(words, text::TextBoundary::mandatory_line),
            (std::vector<std::size_t>{13}));
  EXPECT_EQ(with(malformed, text::TextBoundary::grapheme),
            (std::vector<std::size_t>{0, 2, 3}));
}

TEST(FontTextSystemTest, ALineBreakAfterABrokenLeadByteStillBreaks) {
  // What is tested: boundaries() and a TextLayout of "\xC3\nfoo": a UTF-8
  // lead byte without its continuation, a line break, then "foo".
  // Success criteria: A line must begin at "foo" (offset 2); the layout
  // has two lines, the second from 2 to 5 and as wide as "foo"; the caret
  // after "foo" stands where the line ends.
  // Why it matters: Open question Q3 of the defect analysis of 2026-11-30: if
  // libunibreak swallowed the line break into the broken character, the
  // text after it would get no segment, invisible and without carets.
  //
  // Given
  const auto text = bundled();
  const std::string_view broken = "\xC3\nfoo";

  // When
  const auto boundaries = text->boundaries(broken);
  const text::TextLayout layout(*text, broken, text::FontRole::plain);
  const float foo =
      text::TextLayout(*text, "foo", text::FontRole::plain).line_at(0).width;

  // Then
  EXPECT_EQ(with(boundaries, text::TextBoundary::mandatory_line),
            (std::vector<std::size_t>{2}));
  ASSERT_EQ(layout.count_lines(), 2);
  EXPECT_EQ(layout.line_at(1).start, 2U);
  EXPECT_EQ(layout.line_at(1).end, 5U);
  EXPECT_GT(foo, 0.0F);
  EXPECT_FLOAT_EQ(layout.line_at(1).width, foo);
  EXPECT_FLOAT_EQ(layout.point_at(5).x, std::round(foo));
}

TEST(FontTextSystemTest, TextIsLaidOutWithTheShapedWidths) {
  // What is tested: A TextLayout of "The quick brown fox jumps" in the
  // bundled plain font wrapped at 80 pixels, and the caret positions of
  // "AV".
  // Success criteria: The text takes several lines, each beginning at a
  // word and no wider than 79 without its trailing space; the carets of
  // "AV" are 0, the kerned position of V, and the run's advance; the
  // caret after the last character of a line is where its glyphs end.
  // Why it matters: The layout measures with the font's real (kerned)
  // advances, so carets sit between the drawn glyphs.
  //
  // Given
  const auto text = bundled();
  const std::string_view sentence = "The quick brown fox jumps";

  // When
  const text::TextLayout layout(*text, sentence, text::FontRole::plain,
                                {.width = 80});
  const std::vector<float> carets =
      text->caret_positions("AV", text::FontRole::plain);
  const text::ShapedText av = text->shape("AV", text::FontRole::plain);

  // Then
  ASSERT_GT(layout.count_lines(), 1);
  for (std::int32_t i = 0; i < layout.count_lines(); i++) {
    const text::TextLayout::Line& line = layout.line_at(i);
    EXPECT_TRUE(line.start == 0 || sentence[line.start - 1] == ' ') << i;
    std::size_t visible_end = line.end;
    while (visible_end > line.start && sentence[visible_end - 1] == ' ') {
      visible_end--;
    }
    EXPECT_LT(layout.point_at(visible_end).x - layout.point_at(line.start).x,
              80)
        << i;
  }
  ASSERT_EQ(carets.size(), 3U);
  EXPECT_EQ(carets[0], 0);
  EXPECT_NEAR(carets[1], av.positions[1].x, tolerance);
  EXPECT_NEAR(carets[2], av.advance, tolerance);
}

TEST(FontTextSystemTest, FontsOfAnySizeAndTheirStyles) {
  // What is tested: The bundled text system at 12: its styles; Noto
  // Sans Bold as a BFont, at 12 and at 24: spec(), the width and height
  // of "Haiku", the run of "Haiku" and the truncation of "Haiku is
  // here" to 100 pixels at 24.
  // Success criteria: "Noto Sans" has Regular (font 1) and Bold (font 2),
  // "Noto Sans Mono" Regular (font 3, monospaced), then the BeOS look's
  // "Liberation Sans" and "Liberation Mono" (fonts 4 to 6). At 24 the bold font
  // is font 2 at 24; its width and metrics are twice those at 12 and its
  // run says 24 pixels; truncation to 100 pixels at 24 cuts as to 50 at
  // 12.
  // Why it matters: BFont names the bundled fonts as Haiku names its
  // system fonts, and the text system measures and shapes any size, not
  // only the roles'.
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = bundled();
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  text::Font font;
  ASSERT_TRUE(font.set_family_and_style("Noto Sans", "Bold").has_value());
  const float width12 = font.string_width("Haiku");
  text::FontHeight height12{};
  height12 = font.height();

  // When
  font.set_size(24);
  const text::FontSpec spec = font.spec();
  const float width24 = font.string_width("Haiku");
  text::FontHeight height24{};
  height24 = font.height();
  const text::ShapedText shaped = text->shape("Haiku", spec);
  std::string truncated = "Haiku is here";
  truncated = font.truncate_string(truncated, text::TruncationMode::end, 100);

  // Then
  const std::vector<text::FontFamilyStyle> styles = text->styles();
  ASSERT_EQ(styles.size(), 6U);
  EXPECT_EQ(styles[0].family, "Noto Sans");
  EXPECT_EQ(styles[1].style, "Bold");
  EXPECT_EQ(styles[1].font, 2U);
  EXPECT_TRUE(styles[2].fixed);
  EXPECT_EQ(text::Font::families(),
            (std::vector<std::string>{"Noto Sans", "Noto Sans Mono",
                                      "Liberation Sans", "Liberation Mono"}));
  EXPECT_EQ(spec.font, 2U);
  EXPECT_EQ(spec.size, 24);
  EXPECT_FLOAT_EQ(width24, 2 * width12);
  EXPECT_FLOAT_EQ(height24.ascent, 2 * height12.ascent);
  EXPECT_FLOAT_EQ(height24.descent, 2 * height12.descent);
  EXPECT_EQ(shaped.font, 2U);
  EXPECT_EQ(shaped.size_px, 24);
  EXPECT_FLOAT_EQ(shaped.advance, width24);
  EXPECT_EQ(truncated,
            text->truncate("Haiku is here", 50, text::TruncationMode::end,
                           text::FontRole::bold));
  EXPECT_NE(truncated, "Haiku is here");
}

TEST(FontTextSystemTest, GlyphOutlinesComeFromTheFont) {
  // What is tested: glyph_outline() of "O" and of the space of Noto Sans
  // at 1000 px (one pixel per font unit), of a glyph beyond the font, and
  // of an unknown font, and the code points of the unknown font; then
  // "Hello" exported as SVG, as paths and as text.
  // Success criteria: The O has two closed contours (outside and inside)
  // within its advance of 781 and between the baseline and about 714
  // units above it (y up in the font is y down here); the space has an
  // empty outline; the others have none, and the unknown font has no code
  // points either, rather than the plain font's (API consistency analysis
  // 2026-12-16T15-02-14, finding 38). The SVG has one path for each of the four
  // different glyphs and uses five; as text it names the family "Noto Sans".
  // Why it matters: The SVG export draws glyphs from these outlines
  // (specification 19.3), so that the text looks the same everywhere.
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = bundled();
  ASSERT_NE(text, nullptr);
  const text::ShapedText letters = text->shape("O ", text::FontRole::plain);
  ASSERT_EQ(letters.glyphs.size(), 2U);
  const gfx::FontId font = letters.font;
  gfx::Canvas canvas({0, 0, 100, 30});
  text->shape("Hello", text::FontRole::plain)
      .draw(canvas, {5, 20}, {.color = {0, 0, 0, 1}});
  const gfx::DisplayListRef hello = canvas.finish();

  // When
  const auto o = text->glyph_outline(font, letters.glyphs[0], 1000);
  const auto space = text->glyph_outline(font, letters.glyphs[1], 1000);
  const auto beyond = text->glyph_outline(font, 1000000, 12);
  const auto unknown = text->glyph_outline(999999, letters.glyphs[0], 12);
  const auto unknown_code_points = text->code_points(999999);
  const auto paths = gfx::export_svg(*hello, hello->bounds(), {}, text.get());
  const auto words =
      gfx::export_svg(*hello, hello->bounds(),
                      {.text = gfx::ExportOptions::TextMode::text}, text.get());

  // Then
  ASSERT_TRUE(o.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_EQ(std::ranges::count(o->verbs(), gfx::PathVerb::move), 2);
  EXPECT_EQ(std::ranges::count(o->verbs(), gfx::PathVerb::close), 2);
  const gfx::Rect bounds = o->bounds();
  // NOLINTEND(bugprone-unchecked-optional-access)
  EXPECT_GT(bounds.x0, 0);
  EXPECT_LT(bounds.x1, 781);
  EXPECT_GT(bounds.y0, -760);
  EXPECT_LT(bounds.y0, -690);
  EXPECT_GT(bounds.y1, 0);
  EXPECT_LT(bounds.y1, 20);
  ASSERT_TRUE(space.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_TRUE(space->is_empty());
  EXPECT_FALSE(beyond.has_value());
  EXPECT_FALSE(unknown.has_value());
  EXPECT_FALSE(unknown_code_points.has_value());
  ASSERT_TRUE(paths.has_value() && words.has_value());
  const auto count = [](const std::string& svg, std::string_view part) {
    std::size_t found = 0;
    for (std::size_t at = svg.find(part); at != std::string::npos;
         at = svg.find(part, at + 1)) {
      found++;
    }
    return found;
  };
  EXPECT_EQ(count(*paths, "<path id="), 4U) << *paths;
  EXPECT_EQ(count(*paths, "<use "), 5U);
  EXPECT_NE(words->find("font-family=\"Noto Sans\""), std::string::npos)
      << *words;
  EXPECT_NE(words->find(">Hello</text>"), std::string::npos);
}

TEST(FontTextSystemTest, TheBeOSLookDrawsInLiberation) {
  // What is tested: The bundled text system while the BeOS look is
  // current, then the Haiku look: the role fonts, Font::plain() and
  // fixed(), the styles and fonts it offers; "a\u2031" (a per ten
  // thousand sign Liberation Sans lacks) shaped plain and bold, "a\u2501"
  // (a box drawing line only Noto Sans Mono has) shaped plain.
  // Success criteria: Under the BeOS look the roles are Liberation Sans
  // (font 4), Bold (font 5) and Liberation Mono (font 6), and
  // Font::plain() and fixed() say so; the styles list both families,
  // fonts() starts with the six bundled fonts. The sign comes from Noto
  // Sans (font 1) for the plain text and Noto Sans Bold (font 2) for the
  // bold, the line from Noto Sans Mono (font 3): Noto first, its role's
  // first. Under the Haiku look the roles are fonts 1 to 3 again.
  // Why it matters: The BeOS look draws in free fonts close to BeOS R5's
  // (specification 24 point 9); what they lack must look the same on every
  // machine, so it comes from the bundled Noto before the system's fonts.
  //
  // Given
  const test::ScopedLook be("be");
  const auto text = bundled();
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  const auto run_fonts = [](const text::ShapedText& shaped) {
    std::vector<gfx::FontId> fonts;
    fonts.reserve(shaped.font_runs.size());
    for (const text::ShapedFontRun& run : shaped.font_runs) {
      fonts.push_back(run.font);
    }
    return fonts;
  };

  // When
  const text::FontSpec plain = text->role_font(text::FontRole::plain);
  const text::FontSpec bold = text->role_font(text::FontRole::bold);
  const text::FontSpec fixed = text->role_font(text::FontRole::fixed);
  std::string plain_family;
  std::string fixed_family;
  plain_family = text::Font::plain().family();
  fixed_family = text::Font::fixed().family();
  const std::optional<text::FontFamilyStyle> sans =
      text->style("Liberation Sans", "Regular");
  const std::vector<text::FontFile> files = text->fonts();
  const text::ShapedText sign = text->shape("a\u2031", text::FontRole::plain);
  const text::ShapedText bold_sign =
      text->shape("a\u2031", text::FontRole::bold);
  const text::ShapedText line = text->shape("a\u2501", text::FontRole::plain);
  text::FontSpec haiku_plain{};
  {
    const test::ScopedLook haiku("haiku");
    haiku_plain = text->role_font(text::FontRole::plain);
  }

  // Then
  EXPECT_EQ(plain.font, 4U);
  EXPECT_EQ(bold.font, 5U);
  EXPECT_EQ(fixed.font, 6U);
  EXPECT_EQ(plain_family, "Liberation Sans");
  EXPECT_EQ(fixed_family, "Liberation Mono");
  ASSERT_TRUE(sans.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(sans->font, 4U);
  ASSERT_GE(files.size(), 6U);
  EXPECT_EQ(files[5].id, 6U);
  EXPECT_EQ(run_fonts(sign), (std::vector<gfx::FontId>{4, 1}));
  EXPECT_EQ(run_fonts(bold_sign), (std::vector<gfx::FontId>{5, 2}));
  EXPECT_EQ(run_fonts(line), (std::vector<gfx::FontId>{4, 3}));
  EXPECT_EQ(haiku_plain.font, 1U);
}

TEST(FontTextSystemTest, ALabelMeasuresItselfAnewInANewLooksFont) {
  // What is tested: With the bundled text system, a Label "Preferences of
  // the application" made while the BeOS look is current; then the Haiku
  // look made current and the label's layout invalidated, as a window does
  // on msg_look_changed; a second label with the same text made under the
  // Haiku look.
  // Success criteria: Liberation Sans and Noto Sans give the text other
  // widths; after the switch the first label prefers the width of the
  // second.
  // Why it matters: The label measured its width only when its text or
  // font was set, so after a look change at run time it kept the old
  // look's width: its text was cut off, or it took more room than it
  // needed, until the program restarted in the new look.
  //
  // Given
  const auto text = bundled();
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  constexpr std::string_view label_text = "Preferences of the application";
  float be_width = 0;
  float switched_width = 0;
  float fresh_width = 0;
  {
    const test::ScopedLook be("be");
    widgets::Label label("label", label_text);
    be_width = label.preferred_size().w;

    // When
    const test::ScopedLook haiku("haiku");
    label.invalidate_layout();
    switched_width = label.preferred_size().w;
    widgets::Label fresh("fresh", label_text);
    fresh_width = fresh.preferred_size().w;
  }

  // Then
  EXPECT_NE(be_width, fresh_width);
  EXPECT_EQ(switched_width, fresh_width);
}

TEST(FontTextSystemTest, CharactersAreMeasuredFromTheFont) {
  // What is tested: The measuring of BFont with the bundled Noto Sans at
  // 12 px: bounding_box(); escapements of "OK é", also with a delta of 1.2
  // after others and 2.4 after white space; edges of "O", "K" and " ";
  // the boxes of "OK" as glyphs, as a string and for the string; the
  // shape of "O"; has-glyphs of "O" and U+E000 (private use).
  // Success criteria: The values of the font file (head, hmtx, glyf, read
  // independently): the font's box is (-621, -1067, 2800, 389) units at
  // 12/1000 px, y down; escapements 0.781, 0.619, 0.26, 0.564 em, with
  // the delta 0.881 for O and 0.46 for the space; edges O (0.061,
  // -0.061), K (0.097, 0), the space none; the box of O (61, -725, 720,
  // 10) units, of K moved by O's advance in the string; the string's box
  // their union; the shape covers O's box; O has a glyph, U+E000 none.
  // Why it matters: Haiku's BFont gives these per character for ported
  // code; they must be the font's own, the same on every system.
  //
  // Given
  const test::ScopedLook noto("haiku");
  const auto text = bundled(12);
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  text::Font font = text::Font::plain();
  font.set_size(12);
  const text::EscapementDelta delta{.nonspace = 1.2F, .space = 2.4F};
  const std::vector<std::string_view> strings = {"OK"};

  // When
  const gfx::Rect box = font.bounding_box();
  const std::vector<float> escapements = font.get_escapements("OK \u00e9");
  const std::vector<float> spaced = font.get_escapements("OK \u00e9", &delta);
  const std::vector<text::EdgeInfo> edges = font.get_edges("OK ");
  const std::vector<gfx::Rect> glyphs = font.get_bounding_boxes_as_glyphs("OK");
  const std::vector<gfx::Rect> string = font.get_bounding_boxes_as_string("OK");
  const std::vector<gfx::Rect> whole =
      font.get_bounding_boxes_for_strings(strings);
  const auto shapes = font.get_glyph_shapes("O");
  const std::vector<bool> has = font.get_has_glyphs("O\ue000");
  const std::vector<bool> has_here = font.get_has_glyphs("O\ue000", false);

  // Then
  constexpr float unit = 0.012F;
  const auto expect_rect = [](const gfx::Rect& actual,
                              const gfx::Rect& expected) {
    EXPECT_NEAR(actual.x0, expected.x0, tolerance);
    EXPECT_NEAR(actual.y0, expected.y0, tolerance);
    EXPECT_NEAR(actual.x1, expected.x1, tolerance);
    EXPECT_NEAR(actual.y1, expected.y1, tolerance);
  };
  expect_rect(box, {-621 * unit, -1067 * unit, 2800 * unit, 389 * unit});
  ASSERT_EQ(escapements.size(), 4U);
  EXPECT_NEAR(escapements[0], 0.781F, tolerance);
  EXPECT_NEAR(escapements[1], 0.619F, tolerance);
  EXPECT_NEAR(escapements[2], 0.26F, tolerance);
  EXPECT_NEAR(escapements[3], 0.564F, tolerance);
  ASSERT_EQ(spaced.size(), 4U);
  EXPECT_NEAR(spaced[0], 0.881F, tolerance);
  EXPECT_NEAR(spaced[2], 0.46F, tolerance);
  ASSERT_EQ(edges.size(), 3U);
  EXPECT_NEAR(edges[0].left, 0.061F, tolerance);
  EXPECT_NEAR(edges[0].right, -0.061F, tolerance);
  EXPECT_NEAR(edges[1].left, 0.097F, tolerance);
  EXPECT_NEAR(edges[1].right, 0, tolerance);
  EXPECT_EQ(edges[2], (text::EdgeInfo{0, 0}));
  ASSERT_EQ(glyphs.size(), 2U);
  const gfx::Rect o = {61 * unit, -725 * unit, 720 * unit, 10 * unit};
  expect_rect(glyphs[0], o);
  expect_rect(glyphs[1], {97 * unit, -714 * unit, 619 * unit, 0});
  ASSERT_EQ(string.size(), 2U);
  expect_rect(string[1],
              {(781 + 97) * unit, -714 * unit, (781 + 619) * unit, 0});
  ASSERT_EQ(whole.size(), 1U);
  expect_rect(whole[0], {o.x0, o.y0, (781 + 619) * unit, o.y1});
  ASSERT_EQ(shapes.size(), 1U);
  expect_rect(shapes[0]->bounds(), o);
  EXPECT_EQ(has, (std::vector<bool>{true, false}));
  EXPECT_EQ(has_here, (std::vector<bool>{true, false}));
}

TEST(FontTextSystemTest, SpacingAndFalseBoldFollowTheFont) {
  // What is tested: "AV" and "fi" in the bundled Noto Sans at 12 px with
  // each spacing; escapements of "AV" with Bitmap spacing; "AV" shaped
  // with a false bold width of 0.75 and drawn on a canvas.
  // Success criteria: Char gives the advances of the font file, (639 +
  // 600) · 0.012 = 14.868 for "AV", and "fi" as two glyphs; String (the
  // default) kerns "AV" tighter than that; Bitmap and Fixed round each
  // advance to whole pixels: 8 + 7 = 15, escapements 8/12 and 7/12. The
  // false bold width goes with the shaped text into the glyph run's
  // operation (0.75, a multiple of 1/16) and leaves the advance alone.
  // Why it matters: Haiku's B_CHAR_SPACING ... decide how ported code's
  // text is spaced; its false bold thickens glyphs as drawn.
  //
  // Given
  const test::ScopedLook noto("haiku");
  const auto text = bundled(12);
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  text::Font font = text::Font::plain();
  font.set_size(12);
  const auto width_in = [&font](text::FontSpacing spacing,
                                std::string_view string) {
    text::Font spaced = font;
    spaced.set_spacing(spacing);
    return spaced.string_width(string);
  };
  const auto glyphs_in = [&font, &text](text::FontSpacing spacing,
                                        std::string_view string) {
    text::Font spaced = font;
    spaced.set_spacing(spacing);
    return text->shape(string, spaced.spec()).glyphs.size();
  };
  text::Font bitmap = font;
  bitmap.set_spacing(text::FontSpacing::bitmap);
  text::Font bold = font;
  bold.set_false_bold_width(0.75F);

  // When
  const float character = width_in(text::FontSpacing::character, "AV");
  const float string = width_in(text::FontSpacing::string, "AV");
  const float whole = width_in(text::FontSpacing::bitmap, "AV");
  const float fixed = width_in(text::FontSpacing::fixed, "AV");
  const std::size_t ligature = glyphs_in(text::FontSpacing::string, "fi");
  const std::size_t apart = glyphs_in(text::FontSpacing::character, "fi");
  const std::vector<float> escapements = bitmap.get_escapements("AV");
  const text::ShapedText shaped = text->shape("AV", bold.spec());
  gfx::Canvas canvas({0, 0, 50, 20});
  shaped.draw(canvas, {0, 15}, gfx::Paint{.color = {0, 0, 0, 1}});
  const gfx::DisplayListRef list = canvas.finish();

  // Then
  EXPECT_EQ(font.spacing(), text::FontSpacing::string);
  EXPECT_NEAR(character, 14.868F, tolerance);
  EXPECT_LT(string, character - 0.1F);
  EXPECT_EQ(whole, 15);
  EXPECT_EQ(fixed, 15);
  EXPECT_EQ(apart, 2U);
  EXPECT_LE(ligature, apart);
  ASSERT_EQ(escapements.size(), 2U);
  EXPECT_NEAR(escapements[0], 8.0F / 12, tolerance);
  EXPECT_NEAR(escapements[1], 7.0F / 12, tolerance);
  EXPECT_EQ(shaped.false_bold_width, 0.75F);
  EXPECT_NEAR(shaped.advance, string, tolerance);
  ASSERT_EQ(list->op_count(), 1U);
  EXPECT_EQ((*list->ops().begin()).false_bold_width(), 0.75F);
  EXPECT_FALSE(font == bitmap);
  EXPECT_FALSE(font == bold);
}

}  // namespace
