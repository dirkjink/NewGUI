/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/text_system.hpp>

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>

#include "support/scoped_look.hpp"

namespace {

using namespace ngui;
using namespace ngui::text;

const SourceFont* find(const std::vector<SourceFont>& fonts,
                       std::string_view family, std::string_view style) {
  for (const SourceFont& font : fonts) {
    if (font.family == family && font.style == style) {
      return &font;
    }
  }
  return nullptr;
}

TEST(CoreTextSourceTest, ItListsAndFindsTheSystemsFonts) {
  // What is tested: The CoreText source over the fonts macOS brings:
  // list(); fallback() for "A" like Helvetica, for 日 and for م like Noto
  // Sans, which macOS does not have, and for U+10FFFD, which no font has.
  // Skipped on other systems.
  // Success criteria: The list has Helvetica Regular and Bold, both in
  // Helvetica.ttc as different faces, Bold with the Bold face; Menlo as
  // monospaced; each family and style once, none of the system's own
  // (".SF ..."). "A" like Helvetica is Helvetica Regular's file and face;
  // 日 and م are in a font of the system; U+10FFFD in none (not the font
  // LastResort, which shows every character as its code).
  // Why it matters: Under macOS the system's fonts come through CoreText,
  // with macOS's own fallback (module X1); without it, characters the
  // bundled fonts lack were boxes (the macOS look's desktop test,
  // 2026-12-04).
  //
  // Given
  auto source = create_core_text_source();
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;
  const text::FontFamilyStyle helvetica{.family = "Helvetica",
                                        .style = "Regular",
                                        .font = 1,
                                        .face = text::FontFace::regular,
                                        .fixed = false};
  const text::FontFamilyStyle sans{.family = "Noto Sans",
                                   .style = "Regular",
                                   .font = 1,
                                   .face = text::FontFace::regular,
                                   .fixed = false};

  // When
  const std::vector<SourceFont> fonts = (*source)->list();
  const std::optional<FontLocation> latin =
      (*source)->fallback(U'A', helvetica);
  const std::optional<FontLocation> han = (*source)->fallback(U'日', sans);
  const std::optional<FontLocation> arabic = (*source)->fallback(U'م', sans);
  const std::optional<FontLocation> none =
      (*source)->fallback(U'\U0010FFFD', sans);

  // Then
  const SourceFont* regular = find(fonts, "Helvetica", "Regular");
  const SourceFont* bold = find(fonts, "Helvetica", "Bold");
  const SourceFont* menlo = find(fonts, "Menlo", "Regular");
  ASSERT_NE(regular, nullptr);
  ASSERT_NE(bold, nullptr);
  ASSERT_NE(menlo, nullptr);
  EXPECT_TRUE(regular->location.path.ends_with("/Helvetica.ttc"))
      << regular->location.path;
  EXPECT_EQ(bold->location.path, regular->location.path);
  EXPECT_NE(bold->location.face_index, regular->location.face_index);
  EXPECT_TRUE(bold->face.has(text::FontFace::bold));
  EXPECT_FALSE(regular->face.has(text::FontFace::bold));
  EXPECT_TRUE(menlo->fixed);
  EXPECT_FALSE(regular->fixed);
  std::set<std::pair<std::string, std::string>> seen;
  for (const SourceFont& font : fonts) {
    EXPECT_TRUE(seen.emplace(font.family, font.style).second) << font.family;
    EXPECT_FALSE(font.family.starts_with(".")) << font.family;
  }
  ASSERT_TRUE(latin.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_EQ(*latin, regular->location);
  ASSERT_TRUE(han.has_value());
  EXPECT_FALSE(han->path.empty());
  ASSERT_TRUE(arabic.has_value());
  EXPECT_FALSE(arabic->path.empty());
  // NOLINTEND(bugprone-unchecked-optional-access)
  // Only streamed if none holds a value.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_FALSE(none.has_value()) << none->path;
}

TEST(CoreTextSourceTest, ATextSystemUsesTheSystemsFonts) {
  // What is tested: A FontTextSystem over the CoreText source: "a日" in
  // the plain role; a BFont set to Helvetica Bold, with the text system as
  // default. Skipped on other systems.
  // Success criteria: 日 comes from a font of the system (a FontId of its
  // own after the six bundled ones, a real glyph), "a" stays in Noto
  // Sans. Helvetica Bold is among the styles, and the BFont measures "A"
  // with it: 0.722 em at 12 px, 8.664 px (Noto Sans: 7.668).
  // Why it matters: Text that the bundled fonts cannot show is drawn with
  // the system's fonts, and applications can choose them (module X1).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  auto source = create_core_text_source();
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;
  const auto text = std::move(*FontTextSystem::create(std::move(*source)));

  // When
  const text::ShapedText shaped = text->shape("a日", text::FontRole::plain);
  text::TextSystem::set_default(text.get());
  text::Font font;
  const bool chosen =
      font.set_family_and_style("Helvetica", "Bold").has_value();
  const float width = font.string_width("A");
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_EQ(shaped.font_runs.size(), 2U);
  EXPECT_EQ(shaped.font_runs[0].font, 1U);
  EXPECT_GE(shaped.font_runs[1].font, 7U);
  ASSERT_EQ(shaped.glyphs.size(), 2U);
  EXPECT_NE(shaped.glyphs[1], 0U);
  EXPECT_TRUE(text->style("Helvetica", "Bold").has_value());
  EXPECT_TRUE(chosen);
  EXPECT_NEAR(width, 0.722F * 12, 0.02F);
}

}  // namespace
