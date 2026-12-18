/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/shape.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;

std::pair<std::string, std::string> family_and_style(const text::Font& font) {
  std::string family;
  std::string style;
  family = font.family();
  style = font.style();
  return {family, style};
}

TEST(FontTest, TheRolesHaveTheirFonts) {
  // What is tested: With the fixed text system (its default styles):
  // Font(), plain(), bold() and fixed(); families() and styles().
  // Success criteria: The plain font is "Default" "Regular" at 12, as
  // Font() is; the bold one "Default" "Bold" with the Bold face; the
  // fixed one "Default Mono" "Regular" and monospaced. There are two
  // families, "Default" with Regular and Bold, and "Default Mono".
  // Why it matters: be_plain_font, be_bold_font and be_fixed_font are
  // where applications start from; the lists are what a font menu shows.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);

  // When
  const text::Font plain = text::Font::plain();
  const text::Font bold = text::Font::bold();
  const text::Font mono = text::Font::fixed();

  // Then
  EXPECT_EQ(family_and_style(plain),
            (std::pair<std::string, std::string>{"Default", "Regular"}));
  EXPECT_EQ(plain.size(), 12);
  EXPECT_TRUE(text::Font() == plain);
  EXPECT_EQ(family_and_style(bold),
            (std::pair<std::string, std::string>{"Default", "Bold"}));
  EXPECT_TRUE(bold.face().has(text::FontFace::bold));
  EXPECT_FALSE(plain.is_fixed());
  EXPECT_EQ(family_and_style(mono),
            (std::pair<std::string, std::string>{"Default Mono", "Regular"}));
  EXPECT_TRUE(mono.is_fixed());
  EXPECT_EQ(text::Font::families(),
            (std::vector<std::string>{"Default", "Default Mono"}));
  EXPECT_EQ(text::Font::styles("Default"),
            (std::vector<std::string>{"Regular", "Bold"}));
  EXPECT_TRUE(text::Font::styles("Nope").empty());
  text::TextSystem::set_default(nullptr);
}

TEST(FontTest, FamilyStyleAndFaceAreChosen) {
  // What is tested: The plain font given the Bold face, then Italic (no
  // family has it); "Default Mono" with an empty style; an unknown family
  // and an unknown style; the Bold face asked of "Default Mono".
  // Success criteria: Bold chooses the family's Bold style; a face the
  // family lacks leaves the style. An empty style takes the regular one.
  // Unknown names and faces are not_found and change nothing.
  // Why it matters: Font menus and styled text pick fonts by name and
  // face, as with Haiku's BFont.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  text::Font font;

  // When
  const auto bold_face = font.set_face(text::FontFace::bold);
  const auto bold = family_and_style(font);
  const auto italic_face = font.set_face(text::FontFace::italic);
  const auto italic = family_and_style(font);
  const auto mono = font.set_family_and_style("Default Mono", "");
  const auto mono_names = family_and_style(font);
  const auto unknown_family = font.set_family_and_style("Nope", "Regular");
  const auto unknown_style = font.set_family_and_style("", "Black");
  const auto bold_mono = font.set_family_and_face("", text::FontFace::bold);

  // Then
  EXPECT_TRUE(bold_face.has_value());
  EXPECT_EQ(bold, (std::pair<std::string, std::string>{"Default", "Bold"}));
  EXPECT_EQ(italic_face.error().code, ErrorCode::not_found);
  EXPECT_EQ(italic, bold);
  EXPECT_TRUE(mono.has_value());
  EXPECT_EQ(mono_names,
            (std::pair<std::string, std::string>{"Default Mono", "Regular"}));
  ASSERT_FALSE(unknown_family.has_value());
  EXPECT_EQ(unknown_family.error().code, ErrorCode::not_found);
  EXPECT_FALSE(unknown_style.has_value());
  EXPECT_FALSE(bold_mono.has_value());
  EXPECT_EQ(family_and_style(font), mono_names);
  EXPECT_EQ(font.size(), 12);
  text::TextSystem::set_default(nullptr);
}

TEST(FontTest, SizesThatCannotBeLaidOutAreProgrammingErrors) {
  // What is tested: set_size() of a font of 12 with infinity, minus
  // infinity, NaN, 0 and -3, then with 30; set_false_bold_width() with
  // NaN and -1.
  // Success criteria: With assertions each impossible value stops the
  // program; without, the font keeps its size 12 and its width 0, and 30
  // makes it 30 (ADR-138, API consistency finding 60; the width became 0
  // before).
  // Why it matters: Text cannot be laid out in an infinite size (its
  // widths become infinite, their differences NaN); the sizes of
  // flattened run arrays of other programs are checked before they get
  // here.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  text::Font font;
  font.set_size(12);
  text::TextSystem::set_default(nullptr);

  // When / Then
  for (const float size :
       {std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::quiet_NaN(), 0.0F, -3.0F}) {
#ifdef NDEBUG
    font.set_size(size);
    EXPECT_EQ(font.size(), 12) << size;
#else
    EXPECT_DEATH(font.set_size(size), "set_size") << size;
#endif
  }
  for (const float width : {std::numeric_limits<float>::quiet_NaN(), -1.0F}) {
#ifdef NDEBUG
    font.set_false_bold_width(width);
    EXPECT_EQ(font.false_bold_width(), 0) << width;
#else
    EXPECT_DEATH(font.set_false_bold_width(width), "set_false_bold_width")
        << width;
#endif
  }
  font.set_size(30);
  EXPECT_EQ(font.size(), 30);
}

TEST(FontTest, MetricsFollowTheSize) {
  // What is tested: With the fixed text system (7 px per byte, ascent 9,
  // descent 3, leading 1 at 12): the bold font at 24: its spec(), height,
  // the width of "abc", "abcdef" truncated to 50 pixels; the shaped run
  // of "ab" in its spec.
  // Success criteria: The spec is the bold font file (2) at 24; the
  // metrics are twice those at 12: height 18, 6, 2, width 42; truncation
  // keeps what fits at that size, 3 bytes; the run is 24 pixels with
  // positions 0 and 14.
  // Why it matters: A BFont is measured at its own size by the text
  // system, scaled linearly from the role where the text system knows
  // only that (specification 13.4: no hinting).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  text::Font font = text::Font::bold();
  font.set_size(24);

  // When
  const text::FontSpec spec = font.spec();
  text::FontHeight height{};
  height = font.height();
  const float width = font.string_width("abc");
  std::string truncated = "abcdef";
  truncated = font.truncate_string(truncated, text::TruncationMode::end, 50);
  const text::ShapedText shaped =
      text::TextSystem::get_default().shape("ab", spec);

  // Then
  EXPECT_EQ(spec.font, 2U);
  EXPECT_EQ(spec.size, 24);
  EXPECT_EQ(height.ascent, 18);
  EXPECT_EQ(height.descent, 6);
  EXPECT_EQ(height.leading, 2);
  EXPECT_EQ(width, 42);
  EXPECT_EQ(truncated, "abc");
  EXPECT_EQ(shaped.size_px, 24);
  ASSERT_EQ(shaped.positions.size(), 2U);
  EXPECT_EQ(shaped.positions[1].x, 14);
  text::TextSystem::set_default(nullptr);
}

TEST(FontTest, CharactersAreMeasuredOneByOne) {
  // What is tested: With the fixed text system (7 px per byte, ascent 9,
  // descent 3 at 12, no outlines): the plain font at 14: escapements of
  // "ab c", also with a delta of 1.4 after others and 2.8 after white
  // space; edges, boxes and shapes of "ab"; has-glyphs of "ab";
  // bounding_box(); the widths and truncations of two strings.
  // Success criteria: Each character is 7/12 em wide (7 px at 12, scaled),
  // with the delta (7/12 · 14 + 1.4) / 14 for letters and (7/12 · 14 +
  // 2.8) / 14 for the space; without outlines the
  // edges are 0, the boxes and shapes empty; both characters have glyphs;
  // the font's box falls back to one em from the ascent (10.5) to the
  // descent (3.5); the widths and truncations are string_width()'s and
  // truncate_string()'s.
  // Why it matters: Haiku's BFont measures characters for ported code
  // (text layout of their own, glyph tables); a text system without
  // outlines must still give sensible values.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  text::Font font = text::Font::plain();
  font.set_size(14);
  const text::EscapementDelta delta{.nonspace = 1.4F, .space = 2.8F};
  const std::vector<std::string_view> strings = {"abcdef", "ab"};

  // When
  const std::vector<float> plain = font.get_escapements("ab c");
  const std::vector<float> spaced = font.get_escapements("ab c", &delta);
  const std::vector<text::EdgeInfo> edges = font.get_edges("ab");
  const std::vector<gfx::Rect> boxes = font.get_bounding_boxes_as_string("ab");
  const auto shapes = font.get_glyph_shapes("ab");
  const std::vector<bool> has = font.get_has_glyphs("ab");
  const gfx::Rect box = font.bounding_box();
  const std::vector<float> widths = font.get_string_widths(strings);
  const std::vector<std::string> truncated =
      font.get_truncated_strings(strings, text::TruncationMode::end, 30);
  const std::vector<float> expected_widths = {font.string_width("abcdef"),
                                              font.string_width("ab")};
  std::string first = "abcdef";
  first = font.truncate_string(first, text::TruncationMode::end, 30);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_EQ(plain.size(), 4U);
  for (const float escapement : plain) {
    EXPECT_FLOAT_EQ(escapement, 7.0F / 12);
  }
  ASSERT_EQ(spaced.size(), 4U);
  EXPECT_FLOAT_EQ(spaced[0], (7.0F / 12 * 14 + 1.4F) / 14);
  EXPECT_FLOAT_EQ(spaced[2], (7.0F / 12 * 14 + 2.8F) / 14);
  EXPECT_EQ(edges, (std::vector<text::EdgeInfo>{{0, 0}, {0, 0}}));
  ASSERT_EQ(boxes.size(), 2U);
  EXPECT_TRUE(boxes[1].is_empty());
  ASSERT_EQ(shapes.size(), 2U);
  EXPECT_TRUE(shapes[0]->bounds().is_empty());
  EXPECT_EQ(has, (std::vector<bool>{true, true}));
  EXPECT_EQ(box, (gfx::Rect{0, -10.5F, 14, 3.5F}));
  EXPECT_EQ(widths, expected_widths);
  ASSERT_EQ(truncated.size(), 2U);
  EXPECT_EQ(truncated[0], first);
  EXPECT_EQ(truncated[1], "ab");
}

}  // namespace
