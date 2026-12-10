/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/font_text_system.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/shape.hpp>
#include <libngui/gfx/svg_export_backend.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>

#include "support/scoped_look.hpp"

namespace {

using namespace ngui;
using namespace ngui::text;

// The expected values come from the font files themselves, read with
// fontTools (hhea/OS/2 and hmtx): Noto Sans has 1000 units per em, an
// ascender of 1069 and a descender of 293; the advances are O 781, K 619,
// A 639, V 600 and "…" 791 (bold: O 791, K 664; mono: 600 each).
constexpr float kTolerance = 1e-3f;

std::unique_ptr<FontTextSystem> Bundled(float size = 12) {
  auto text = FontTextSystem::CreateBundled(size);
  EXPECT_TRUE(text.has_value());
  return text.has_value() ? std::move(*text) : nullptr;
}

TEST(FontTextSystemTest, MetricsComeFromTheBundledFonts) {
  // What is tested: FontSize(), Height() and StringWidth() of the bundled
  // fonts at 12 px for the three roles, and at 24 px.
  // Success criteria: Ascent 12.828 and descent 3.516 (1069 and 293 units
  // at 12/1000 px), leading 0; "OK" is (781 + 619) · 0.012 = 16.8 wide in
  // Noto Sans, (791 + 664) · 0.012 = 17.46 in the bold face, 2 · 7.2 in
  // Noto Sans Mono; everything doubles at 24 px.
  // Why it matters: Labels are laid out and centered with these numbers
  // (the BeOS look, BLayoutUtils::AlignOnRect()); they must be the
  // font's, the same on every system (specification 20.3).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = Bundled();
  const auto large = Bundled(24);

  // When
  const FontHeight height = text->Height(FontRole::Plain);

  // Then
  EXPECT_EQ(text->FontSize(FontRole::Plain), 12);
  EXPECT_NEAR(height.ascent, 12.828f, kTolerance);
  EXPECT_NEAR(height.descent, 3.516f, kTolerance);
  EXPECT_NEAR(height.leading, 0, kTolerance);
  EXPECT_NEAR(text->StringWidth("OK", FontRole::Plain), 16.8f, kTolerance);
  EXPECT_NEAR(text->StringWidth("OK", FontRole::Bold), 17.46f, kTolerance);
  EXPECT_NEAR(text->StringWidth("OK", FontRole::Fixed), 14.4f, kTolerance);
  EXPECT_NEAR(large->StringWidth("OK", FontRole::Plain), 33.6f, kTolerance);
  EXPECT_NEAR(large->Height(FontRole::Plain).ascent, 25.656f, kTolerance);
  EXPECT_EQ(text->StringWidth("", FontRole::Plain), 0);
  EXPECT_EQ(FontTextSystem::CreateBundled(0).error().code,
            ErrorCode::InvalidArgument);
}

TEST(FontTextSystemTest, ShapingGivesGlyphsPositionsAndClusters) {
  // What is tested: Shape() of "OK", of "AV" and of "Aé".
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
  const auto text = Bundled();

  // When
  const ShapedText ok = text->Shape("OK", FontRole::Plain);
  const ShapedText av = text->Shape("AV", FontRole::Plain);
  const ShapedText accent = text->Shape("A\xC3\xA9", FontRole::Plain);

  // Then
  EXPECT_EQ(ok.glyphs, (std::vector<std::uint32_t>{50, 46}));
  ASSERT_EQ(ok.positions.size(), 2u);
  EXPECT_NEAR(ok.positions[0].x, 0, kTolerance);
  EXPECT_NEAR(ok.positions[1].x, 9.372f, kTolerance);
  EXPECT_NEAR(ok.positions[1].y, 0, kTolerance);
  EXPECT_EQ(ok.font, text->Fonts()[0].id);
  EXPECT_EQ(ok.sizePx, 12);
  EXPECT_NEAR(ok.advance, 16.8f, kTolerance);
  EXPECT_LT(av.advance, (639 + 600) * 0.012f - 0.01f);
  EXPECT_EQ(accent.clusters, (std::vector<std::uint32_t>{0, 1}));
  // gtest has no printer for char8_t strings; compared as a condition.
  EXPECT_TRUE(accent.text == u8"A\u00e9");
}

TEST(FontTextSystemTest, TruncationUsesTheCharactersAdvances) {
  // What is tested: Truncate() of "OK OK OK" at 20 px from the end, of a
  // text that fits, and the font files the system hands to backends.
  // Success criteria: With O 9.372, K 7.428, space 3.12 and "…" 9.492 px,
  // Haiku's algorithm keeps "O…" at 20 px; a text that fits stays; the
  // six bundled fonts come first, Noto's three with the ids 1 to 3 and
  // their roles, the BeOS look's Liberation fonts after them.
  // Why it matters: X5 asks for Haiku's truncation with the font's
  // metrics; backends need the same files to draw the glyphs (13.4).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = Bundled();

  // When / Then
  EXPECT_EQ(
      text->Truncate("OK OK OK", 20, TruncationMode::End, FontRole::Plain),
      "O…");
  EXPECT_EQ(text->Truncate("OK", 20, TruncationMode::End, FontRole::Plain),
            "OK");
  const auto fonts = text->Fonts();
  ASSERT_EQ(fonts.size(), 6u);
  EXPECT_EQ(fonts[0].id, 1u);
  EXPECT_EQ(fonts[1].role, FontRole::Bold);
  EXPECT_EQ(fonts[2].role, FontRole::Fixed);
  for (const FontFile& font : fonts) {
    EXPECT_GT(font.data.size(), 100000u);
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
  const auto text = Bundled();
  const float expected = text->StringWidth("Hello, NewGUI", FontRole::Plain);
  std::atomic<int> wrong = 0;

  // When
  std::vector<std::thread> threads;
  threads.reserve(4);
  for (int t = 0; t < 4; t++) {
    threads.emplace_back([&] {
      for (int i = 0; i < 500; i++) {
        if (text->StringWidth("Hello, NewGUI", FontRole::Plain) != expected) {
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
std::vector<std::size_t> With(const std::vector<TextBoundaryFlags>& flags,
                              TextBoundary kind) {
  std::vector<std::size_t> offsets;
  for (std::size_t i = 0; i < flags.size(); i++) {
    if (flags[i].Has(kind)) {
      offsets.push_back(i);
    }
  }
  return offsets;
}

TEST(FontTextSystemTest, BoundariesFollowUnicode) {
  // What is tested: Boundaries() of "e\u0301x" (e with a combining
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
  const auto text = Bundled();

  // When
  const auto combining = text->Boundaries("e\xCC\x81x");
  const auto emoji =
      text->Boundaries("\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB");
  const auto ideographs =
      text->Boundaries("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");
  const auto words = text->Boundaries("hello, world\nok");
  const auto malformed = text->Boundaries(
      "a\x80"
      "b");

  // Then
  EXPECT_EQ(With(combining, TextBoundary::Grapheme),
            (std::vector<std::size_t>{0, 3, 4}));
  EXPECT_EQ(With(emoji, TextBoundary::Grapheme),
            (std::vector<std::size_t>{0, 11}));
  EXPECT_EQ(With(ideographs, TextBoundary::Line),
            (std::vector<std::size_t>{3, 6}));
  EXPECT_EQ(With(words, TextBoundary::Word),
            (std::vector<std::size_t>{0, 5, 6, 7, 12, 13, 15}));
  EXPECT_EQ(With(words, TextBoundary::Line), (std::vector<std::size_t>{7, 13}));
  EXPECT_EQ(With(words, TextBoundary::MandatoryLine),
            (std::vector<std::size_t>{13}));
  EXPECT_EQ(With(malformed, TextBoundary::Grapheme),
            (std::vector<std::size_t>{0, 2, 3}));
}

TEST(FontTextSystemTest, ALineBreakAfterABrokenLeadByteStillBreaks) {
  // What is tested: Boundaries() and a TextLayout of "\xC3\nfoo": a UTF-8
  // lead byte without its continuation, a line break, then "foo".
  // Success criteria: A line must begin at "foo" (offset 2); the layout
  // has two lines, the second from 2 to 5 and as wide as "foo"; the caret
  // after "foo" stands where the line ends.
  // Why it matters: Open question Q3 of the defect analysis: if
  // libunibreak swallowed the line break into the broken character, the
  // text after it would get no segment, invisible and without carets.
  //
  // Given
  const auto text = Bundled();
  const std::string_view broken = "\xC3\nfoo";

  // When
  const auto boundaries = text->Boundaries(broken);
  const TextLayout layout(*text, broken, FontRole::Plain);
  const float foo = TextLayout(*text, "foo", FontRole::Plain).LineAt(0).width;

  // Then
  EXPECT_EQ(With(boundaries, TextBoundary::MandatoryLine),
            (std::vector<std::size_t>{2}));
  ASSERT_EQ(layout.CountLines(), 2);
  EXPECT_EQ(layout.LineAt(1).start, 2u);
  EXPECT_EQ(layout.LineAt(1).end, 5u);
  EXPECT_GT(foo, 0.0f);
  EXPECT_FLOAT_EQ(layout.LineAt(1).width, foo);
  EXPECT_FLOAT_EQ(layout.PointAt(5).x, std::round(foo));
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
  const auto text = Bundled();
  const std::string_view sentence = "The quick brown fox jumps";

  // When
  const TextLayout layout(*text, sentence, FontRole::Plain, {.width = 80});
  const std::vector<float> carets = text->CaretPositions("AV", FontRole::Plain);
  const ShapedText av = text->Shape("AV", FontRole::Plain);

  // Then
  ASSERT_GT(layout.CountLines(), 1);
  for (int32 i = 0; i < layout.CountLines(); i++) {
    const TextLayout::Line& line = layout.LineAt(i);
    EXPECT_TRUE(line.start == 0 || sentence[line.start - 1] == ' ') << i;
    std::size_t visibleEnd = line.end;
    while (visibleEnd > line.start && sentence[visibleEnd - 1] == ' ') {
      visibleEnd--;
    }
    EXPECT_LT(layout.PointAt(visibleEnd).x - layout.PointAt(line.start).x, 80)
        << i;
  }
  ASSERT_EQ(carets.size(), 3u);
  EXPECT_EQ(carets[0], 0);
  EXPECT_NEAR(carets[1], av.positions[1].x, kTolerance);
  EXPECT_NEAR(carets[2], av.advance, kTolerance);
}

TEST(FontTextSystemTest, FontsOfAnySizeAndTheirStyles) {
  // What is tested: The bundled text system at 12: its styles; Noto
  // Sans Bold as a BFont, at 12 and at 24: Spec(), the width and height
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
  // only the roles' (W7).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = Bundled();
  TextSystem::SetDefault(text.get());
  BFont font;
  ASSERT_TRUE(font.SetFamilyAndStyle("Noto Sans", "Bold").has_value());
  const float width12 = font.StringWidth("Haiku");
  FontHeight height12{};
  font.GetHeight(&height12);

  // When
  font.SetSize(24);
  const FontSpec spec = font.Spec();
  const float width24 = font.StringWidth("Haiku");
  FontHeight height24{};
  font.GetHeight(&height24);
  const ShapedText shaped = text->Shape("Haiku", spec);
  std::string truncated = "Haiku is here";
  font.TruncateString(&truncated, TruncationMode::End, 100);

  // Then
  const std::vector<FontFamilyStyle> styles = text->Styles();
  ASSERT_EQ(styles.size(), 6u);
  EXPECT_EQ(styles[0].family, "Noto Sans");
  EXPECT_EQ(styles[1].style, "Bold");
  EXPECT_EQ(styles[1].font, 2u);
  EXPECT_TRUE(styles[2].fixed);
  EXPECT_EQ(BFont::Families(),
            (std::vector<std::string>{"Noto Sans", "Noto Sans Mono",
                                      "Liberation Sans", "Liberation Mono"}));
  EXPECT_EQ(spec.font, 2u);
  EXPECT_EQ(spec.size, 24);
  EXPECT_FLOAT_EQ(width24, 2 * width12);
  EXPECT_FLOAT_EQ(height24.ascent, 2 * height12.ascent);
  EXPECT_FLOAT_EQ(height24.descent, 2 * height12.descent);
  EXPECT_EQ(shaped.font, 2u);
  EXPECT_EQ(shaped.sizePx, 24);
  EXPECT_FLOAT_EQ(shaped.advance, width24);
  EXPECT_EQ(truncated, text->Truncate("Haiku is here", 50, TruncationMode::End,
                                      FontRole::Bold));
  EXPECT_NE(truncated, "Haiku is here");
  TextSystem::SetDefault(nullptr);
}

TEST(FontTextSystemTest, GlyphOutlinesComeFromTheFont) {
  // What is tested: GlyphOutline() of "O" and of the space of Noto Sans
  // at 1000 px (one pixel per font unit), of a glyph beyond the font, and
  // of an unknown font; then "Hello" exported as SVG, as paths and as
  // text.
  // Success criteria: The O has two closed contours (outside and inside)
  // within its advance of 781 and between the baseline and about 714
  // units above it (y up in the font is y down here); the space has an
  // empty outline; the others have none. The SVG has one path for each of
  // the four different glyphs and uses five; as text it names the family
  // "Noto Sans".
  // Why it matters: The SVG export draws glyphs from these outlines
  // (specification 19.3), so that the text looks the same everywhere.
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = Bundled();
  ASSERT_NE(text, nullptr);
  const ShapedText letters = text->Shape("O ", FontRole::Plain);
  ASSERT_EQ(letters.glyphs.size(), 2u);
  const gfx::FontId font = letters.font;
  gfx::Canvas canvas({0, 0, 100, 30});
  text->Shape("Hello", FontRole::Plain)
      .Draw(canvas, {5, 20}, {.color = {0, 0, 0, 1}});
  const gfx::DisplayListRef hello = canvas.Finish();

  // When
  const auto o = text->GlyphOutline(font, letters.glyphs[0], 1000);
  const auto space = text->GlyphOutline(font, letters.glyphs[1], 1000);
  const auto beyond = text->GlyphOutline(font, 1000000, 12);
  const auto unknown = text->GlyphOutline(999999, letters.glyphs[0], 12);
  const auto paths = gfx::ExportSvg(*hello, hello->Bounds(), {}, text.get());
  const auto words =
      gfx::ExportSvg(*hello, hello->Bounds(),
                     {.text = gfx::ExportOptions::TextMode::Text}, text.get());

  // Then
  ASSERT_TRUE(o.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_EQ(std::ranges::count(o->Verbs(), gfx::PathVerb::Move), 2);
  EXPECT_EQ(std::ranges::count(o->Verbs(), gfx::PathVerb::Close), 2);
  const gfx::Rect bounds = o->Bounds();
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
  EXPECT_TRUE(space->IsEmpty());
  EXPECT_FALSE(beyond.has_value());
  EXPECT_FALSE(unknown.has_value());
  ASSERT_TRUE(paths.has_value() && words.has_value());
  const auto count = [](const std::string& svg, std::string_view part) {
    std::size_t found = 0;
    for (std::size_t at = svg.find(part); at != std::string::npos;
         at = svg.find(part, at + 1)) {
      found++;
    }
    return found;
  };
  EXPECT_EQ(count(*paths, "<path id="), 4u) << *paths;
  EXPECT_EQ(count(*paths, "<use "), 5u);
  EXPECT_NE(words->find("font-family=\"Noto Sans\""), std::string::npos)
      << *words;
  EXPECT_NE(words->find(">Hello</text>"), std::string::npos);
}

TEST(FontTextSystemTest, TheBeOSLookDrawsInLiberation) {
  // What is tested: The bundled text system while the BeOS look is
  // current, then the Haiku look: the role fonts, BFont::Plain() and
  // Fixed(), the styles and fonts it offers; "a\u2031" (a per ten
  // thousand sign Liberation Sans lacks) shaped plain and bold, "a\u2501"
  // (a box drawing line only Noto Sans Mono has) shaped plain.
  // Success criteria: Under the BeOS look the roles are Liberation Sans
  // (font 4), Bold (font 5) and Liberation Mono (font 6), and
  // BFont::Plain() and Fixed() say so; the styles list both families,
  // Fonts() starts with the six bundled fonts. The sign comes from Noto
  // Sans (font 1) for the plain text and Noto Sans Bold (font 2) for the
  // bold, the line from Noto Sans Mono (font 3): Noto first, its role's
  // first. Under the Haiku look the roles are fonts 1 to 3 again.
  // Why it matters: The BeOS look draws in free fonts close to BeOS R5's
  // (specification 24 point 9); what they lack must look the same on every
  // machine, so it comes from the bundled Noto before the system's fonts.
  //
  // Given
  const test::ScopedLook be("be");
  const auto text = Bundled();
  TextSystem::SetDefault(text.get());
  const auto runFonts = [](const ShapedText& shaped) {
    std::vector<gfx::FontId> fonts;
    fonts.reserve(shaped.fontRuns.size());
    for (const ShapedFontRun& run : shaped.fontRuns) {
      fonts.push_back(run.font);
    }
    return fonts;
  };

  // When
  const FontSpec plain = text->RoleFont(FontRole::Plain);
  const FontSpec bold = text->RoleFont(FontRole::Bold);
  const FontSpec fixed = text->RoleFont(FontRole::Fixed);
  std::string plainFamily;
  std::string fixedFamily;
  BFont::Plain().GetFamilyAndStyle(&plainFamily, nullptr);
  BFont::Fixed().GetFamilyAndStyle(&fixedFamily, nullptr);
  const std::optional<FontFamilyStyle> sans =
      text->Style("Liberation Sans", "Regular");
  const std::vector<FontFile> files = text->Fonts();
  const ShapedText sign = text->Shape("a\u2031", FontRole::Plain);
  const ShapedText boldSign = text->Shape("a\u2031", FontRole::Bold);
  const ShapedText line = text->Shape("a\u2501", FontRole::Plain);
  FontSpec haikuPlain{};
  {
    const test::ScopedLook haiku("haiku");
    haikuPlain = text->RoleFont(FontRole::Plain);
  }

  // Then
  EXPECT_EQ(plain.font, 4u);
  EXPECT_EQ(bold.font, 5u);
  EXPECT_EQ(fixed.font, 6u);
  EXPECT_EQ(plainFamily, "Liberation Sans");
  EXPECT_EQ(fixedFamily, "Liberation Mono");
  ASSERT_TRUE(sans.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(sans->font, 4u);
  ASSERT_GE(files.size(), 6u);
  EXPECT_EQ(files[5].id, 6u);
  EXPECT_EQ(runFonts(sign), (std::vector<gfx::FontId>{4, 1}));
  EXPECT_EQ(runFonts(boldSign), (std::vector<gfx::FontId>{5, 2}));
  EXPECT_EQ(runFonts(line), (std::vector<gfx::FontId>{4, 3}));
  EXPECT_EQ(haikuPlain.font, 1u);
  TextSystem::SetDefault(nullptr);
}

TEST(FontTextSystemTest, CharactersAreMeasuredFromTheFont) {
  // What is tested: The measuring of BFont with the bundled Noto Sans at
  // 12 px: BoundingBox(); escapements of "OK é", also with a delta of 1.2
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
  const auto text = Bundled(12);
  TextSystem::SetDefault(text.get());
  BFont font = BFont::Plain();
  font.SetSize(12);
  const BEscapementDelta delta{1.2f, 2.4f};
  const std::vector<std::string_view> strings = {"OK"};

  // When
  const gfx::Rect box = font.BoundingBox();
  const std::vector<float> escapements = font.GetEscapements("OK \u00e9");
  const std::vector<float> spaced = font.GetEscapements("OK \u00e9", &delta);
  const std::vector<BEdgeInfo> edges = font.GetEdges("OK ");
  const std::vector<gfx::Rect> glyphs = font.GetBoundingBoxesAsGlyphs("OK");
  const std::vector<gfx::Rect> string = font.GetBoundingBoxesAsString("OK");
  const std::vector<gfx::Rect> whole = font.GetBoundingBoxesForStrings(strings);
  const auto shapes = font.GetGlyphShapes("O");
  const std::vector<bool> has = font.GetHasGlyphs("O\ue000");
  const std::vector<bool> hasHere = font.GetHasGlyphs("O\ue000", false);
  TextSystem::SetDefault(nullptr);

  // Then
  constexpr float kUnit = 0.012f;
  const auto expectRect = [](const gfx::Rect& actual,
                             const gfx::Rect& expected) {
    EXPECT_NEAR(actual.x0, expected.x0, kTolerance);
    EXPECT_NEAR(actual.y0, expected.y0, kTolerance);
    EXPECT_NEAR(actual.x1, expected.x1, kTolerance);
    EXPECT_NEAR(actual.y1, expected.y1, kTolerance);
  };
  expectRect(box, {-621 * kUnit, -1067 * kUnit, 2800 * kUnit, 389 * kUnit});
  ASSERT_EQ(escapements.size(), 4u);
  EXPECT_NEAR(escapements[0], 0.781f, kTolerance);
  EXPECT_NEAR(escapements[1], 0.619f, kTolerance);
  EXPECT_NEAR(escapements[2], 0.26f, kTolerance);
  EXPECT_NEAR(escapements[3], 0.564f, kTolerance);
  ASSERT_EQ(spaced.size(), 4u);
  EXPECT_NEAR(spaced[0], 0.881f, kTolerance);
  EXPECT_NEAR(spaced[2], 0.46f, kTolerance);
  ASSERT_EQ(edges.size(), 3u);
  EXPECT_NEAR(edges[0].left, 0.061f, kTolerance);
  EXPECT_NEAR(edges[0].right, -0.061f, kTolerance);
  EXPECT_NEAR(edges[1].left, 0.097f, kTolerance);
  EXPECT_NEAR(edges[1].right, 0, kTolerance);
  EXPECT_EQ(edges[2], (BEdgeInfo{0, 0}));
  ASSERT_EQ(glyphs.size(), 2u);
  const gfx::Rect o = {61 * kUnit, -725 * kUnit, 720 * kUnit, 10 * kUnit};
  expectRect(glyphs[0], o);
  expectRect(glyphs[1], {97 * kUnit, -714 * kUnit, 619 * kUnit, 0});
  ASSERT_EQ(string.size(), 2u);
  expectRect(string[1],
             {(781 + 97) * kUnit, -714 * kUnit, (781 + 619) * kUnit, 0});
  ASSERT_EQ(whole.size(), 1u);
  expectRect(whole[0], {o.x0, o.y0, (781 + 619) * kUnit, o.y1});
  ASSERT_EQ(shapes.size(), 1u);
  expectRect(shapes[0]->Bounds(), o);
  EXPECT_EQ(has, (std::vector<bool>{true, false}));
  EXPECT_EQ(hasHere, (std::vector<bool>{true, false}));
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
  const auto text = Bundled(12);
  TextSystem::SetDefault(text.get());
  BFont font = BFont::Plain();
  font.SetSize(12);
  const auto widthIn = [&font](BFontSpacing spacing, std::string_view string) {
    BFont spaced = font;
    spaced.SetSpacing(spacing);
    return spaced.StringWidth(string);
  };
  const auto glyphsIn = [&font, &text](BFontSpacing spacing,
                                       std::string_view string) {
    BFont spaced = font;
    spaced.SetSpacing(spacing);
    return text->Shape(string, spaced.Spec()).glyphs.size();
  };
  BFont bitmap = font;
  bitmap.SetSpacing(BFontSpacing::Bitmap);
  BFont bold = font;
  bold.SetFalseBoldWidth(0.75f);

  // When
  const float character = widthIn(BFontSpacing::Char, "AV");
  const float string = widthIn(BFontSpacing::String, "AV");
  const float whole = widthIn(BFontSpacing::Bitmap, "AV");
  const float fixed = widthIn(BFontSpacing::Fixed, "AV");
  const std::size_t ligature = glyphsIn(BFontSpacing::String, "fi");
  const std::size_t apart = glyphsIn(BFontSpacing::Char, "fi");
  const std::vector<float> escapements = bitmap.GetEscapements("AV");
  const ShapedText shaped = text->Shape("AV", bold.Spec());
  gfx::Canvas canvas({0, 0, 50, 20});
  shaped.Draw(canvas, {0, 15}, gfx::Paint{.color = {0, 0, 0, 1}});
  const gfx::DisplayListRef list = canvas.Finish();
  TextSystem::SetDefault(nullptr);

  // Then
  EXPECT_EQ(font.Spacing(), BFontSpacing::String);
  EXPECT_NEAR(character, 14.868f, kTolerance);
  EXPECT_LT(string, character - 0.1f);
  EXPECT_EQ(whole, 15);
  EXPECT_EQ(fixed, 15);
  EXPECT_EQ(apart, 2u);
  EXPECT_LE(ligature, apart);
  ASSERT_EQ(escapements.size(), 2u);
  EXPECT_NEAR(escapements[0], 8.0f / 12, kTolerance);
  EXPECT_NEAR(escapements[1], 7.0f / 12, kTolerance);
  EXPECT_EQ(shaped.falseBoldWidth, 0.75f);
  EXPECT_NEAR(shaped.advance, string, kTolerance);
  ASSERT_EQ(list->OpCount(), 1u);
  EXPECT_EQ((*list->Ops().begin()).FalseBoldWidth(), 0.75f);
  EXPECT_FALSE(font == bitmap);
  EXPECT_FALSE(font == bold);
}

}  // namespace
