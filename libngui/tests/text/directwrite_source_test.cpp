/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/scoped_default.hpp"
#include "support/scoped_look.hpp"
#include <libngui/error.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::text;

// Whether \a path names the file \a name, in any case (Windows' file
// names).
bool ends_with(std::string path, std::string_view name) {
  std::ranges::transform(path, path.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return path.ends_with(std::string("\\") + std::string(name)) ||
         path.ends_with(std::string("/") + std::string(name));
}

const SourceFont* find(const std::vector<SourceFont>& fonts,
                       std::string_view family, std::string_view style) {
  for (const SourceFont& font : fonts) {
    if (font.family == family && font.style == style) {
      return &font;
    }
  }
  return nullptr;
}

TEST(DirectWriteSourceTest, ItListsAndFindsTheSystemsFonts) {
  // What is tested: The DirectWrite source over the fonts Windows brings:
  // list(); fallback() for "A" like Arial and for 日 like Noto Sans, which
  // Windows does not have. Skipped on other systems.
  // Success criteria: The list has Arial Regular (arial.ttf) and Bold
  // (with the Bold face), Courier New as monospaced, each family and
  // style once. "A" like Arial is in arial.ttf; 日 is in a font of the
  // system that has it, as its file and face.
  // Why it matters: Under Windows the system's fonts come through
  // DirectWrite, with Windows' own fallback.
  //
  // Given
  auto source = create_directwrite_source();
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;
  const text::FontFamilyStyle arial{.family = "Arial",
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
  const std::optional<FontLocation> latin = (*source)->fallback(U'A', arial);
  const std::optional<FontLocation> han = (*source)->fallback(U'日', sans);

  // Then
  const SourceFont* regular = find(fonts, "Arial", "Regular");
  const SourceFont* bold = find(fonts, "Arial", "Bold");
  const SourceFont* courier = find(fonts, "Courier New", "Regular");
  ASSERT_NE(regular, nullptr);
  ASSERT_NE(bold, nullptr);
  ASSERT_NE(courier, nullptr);
  EXPECT_TRUE(ends_with(regular->location.path, "arial.ttf"))
      << regular->location.path;
  EXPECT_EQ(regular->location.face_index, 0U);
  EXPECT_TRUE(bold->face.has(text::FontFace::bold));
  EXPECT_TRUE(courier->fixed);
  EXPECT_FALSE(regular->fixed);
  std::set<std::pair<std::string, std::string>> seen;
  for (const SourceFont& font : fonts) {
    EXPECT_TRUE(seen.emplace(font.family, font.style).second) << font.family;
  }
  ASSERT_TRUE(latin.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_TRUE(ends_with(latin->path, "arial.ttf")) << latin->path;
  ASSERT_TRUE(han.has_value());
  EXPECT_FALSE(han->path.empty());
  // NOLINTEND(bugprone-unchecked-optional-access)
}

TEST(DirectWriteSourceTest, TheInstancesOfAVariableFontAreFontsOfTheirOwn) {
  // What is tested: Bahnschrift, the variable font Windows 10 brings: Regular,
  // Bold and a condensed style in list(), and the width of a text in Regular
  // and the condensed style in a FontTextSystem. Skipped on other systems and
  // without that font.
  // Success criteria: All three are in the same file, with different instances.
  // The text is narrower in the condensed style. (Bold is as wide as Regular in
  // this font.)
  // Why it matters: Every style of a variable font was drawn as its regular
  // one.
  //
  // Given
  auto source = create_directwrite_source();
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;
  const std::vector<SourceFont> fonts = (*source)->list();
  const SourceFont* regular = find(fonts, "Bahnschrift", "Regular");
  const SourceFont* bold = find(fonts, "Bahnschrift", "Bold");
  if (regular == nullptr || bold == nullptr) {
    GTEST_SKIP() << "no Bahnschrift on this system";
  }

  const auto condensed =
      std::ranges::find_if(fonts, [](const SourceFont& font) {
        return font.family == "Bahnschrift" &&
               font.style.ends_with("Condensed");
      });
  std::string styles;
  for (const SourceFont& font : fonts) {
    if (font.family.starts_with("Bahnschrift")) {
      styles += font.family + "/" + font.style + "\n";
    }
  }
  ASSERT_NE(condensed, fonts.end()) << styles;

  // When
  const auto text = std::move(*FontTextSystem::create(std::move(*source)));
  const auto regular_style = text->style("Bahnschrift", "Regular");
  const auto condensed_style = text->style("Bahnschrift", condensed->style);
  ASSERT_TRUE(regular_style.has_value());
  ASSERT_TRUE(condensed_style.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  const float regular_width = text->string_width(
      "Hamburg", FontSpec{.font = regular_style->font, .size = 100});
  const float condensed_width = text->string_width(
      "Hamburg", FontSpec{.font = condensed_style->font, .size = 100});
  // NOLINTEND(bugprone-unchecked-optional-access)

  // Then
  EXPECT_EQ(bold->location.path, regular->location.path);
  EXPECT_EQ(condensed->location.path, regular->location.path);
  EXPECT_NE(bold->location.face_index, regular->location.face_index);
  EXPECT_NE(condensed->location.face_index, regular->location.face_index);
  EXPECT_NE(condensed->location.face_index, bold->location.face_index);
  EXPECT_LT(condensed_width, regular_width - 1) << condensed->style;
}

TEST(DirectWriteSourceTest, ATextSystemUsesTheSystemsFonts) {
  // What is tested: A FontTextSystem over the DirectWrite source: "a日" in
  // the plain role; a BFont set to Arial Bold, with the text system as
  // default. Skipped on other systems.
  // Success criteria: 日 comes from a font of the system (a FontId of its
  // own after the six bundled ones, a real glyph), "a" stays in Noto
  // Sans. Arial Bold is among the styles, and the BFont measures "A" with
  // it: 1479 of 2048 units at 12 px, 8.666 px (Noto Sans: 7.668).
  // Why it matters: Text that the bundled fonts cannot show is drawn with
  // the system's fonts, and applications can choose them.
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  auto source = create_directwrite_source();
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;
  const auto text = std::move(*FontTextSystem::create(std::move(*source)));

  // When
  const text::ShapedText shaped = text->shape("a日", text::FontRole::plain);
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  text::Font font;
  const bool chosen = font.set_family_and_style("Arial", "Bold").has_value();
  const float width = font.string_width("A");

  // Then
  ASSERT_EQ(shaped.font_runs.size(), 2U);
  EXPECT_EQ(shaped.font_runs[0].font, 1U);
  EXPECT_GE(shaped.font_runs[1].font, 7U);
  ASSERT_EQ(shaped.glyphs.size(), 2U);
  EXPECT_NE(shaped.glyphs[1], 0U);
  EXPECT_TRUE(text->style("Arial", "Bold").has_value());
  EXPECT_TRUE(chosen);
  EXPECT_NEAR(width, 1479.0F * 12 / 2048, 0.01F);
}

}  // namespace
