/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/text_system.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>

#include "support/scoped_look.hpp"

namespace {

using namespace ngui;
using namespace ngui::text;

const std::string collection =
    std::string(LIBNGUI_TEST_FONTS_DIR) + "/NotoSansCJK-Subset.ttc";
const std::string spacing_mono =
    std::string(LIBNGUI_BUNDLED_FONTS_DIR) + "/NotoSansMono-Regular.ttf";

// A fontconfig configuration that knows only the test collection and the
// bundled Noto fonts, so that the tests do not depend on the machine's
// fonts; its cache in a directory of its own.
class TestConfig {
 public:
  TestConfig()
      : directory_(
            std::filesystem::temp_directory_path() /
            ("ngui-fontconfig-" +
             std::to_string(::testing::UnitTest::GetInstance()->random_seed()) +
             "-" +
             ::testing::UnitTest::GetInstance()->current_test_info()->name())) {
    std::filesystem::create_directories(directory_);
    std::ofstream out(file());
    out << "<?xml version=\"1.0\"?>\n"
        << "<!DOCTYPE fontconfig SYSTEM \"urn:fontconfig:fonts.dtd\">\n"
        << "<fontconfig>\n"
        << "  <dir>" << LIBNGUI_TEST_FONTS_DIR << "</dir>\n"
        << "  <dir>" << LIBNGUI_BUNDLED_FONTS_DIR << "</dir>\n"
        << "  <cachedir>" << (directory_ / "cache").string() << "</cachedir>\n"
        << "</fontconfig>\n";
  }

  ~TestConfig() {
    std::error_code ignored;
    std::filesystem::remove_all(directory_, ignored);
  }
  TestConfig(const TestConfig&) = delete;
  TestConfig& operator=(const TestConfig&) = delete;
  TestConfig(TestConfig&&) = delete;
  TestConfig& operator=(TestConfig&&) = delete;

  [[nodiscard]] std::string file() const {
    return (directory_ / "fonts.conf").string();
  }

 private:
  std::filesystem::path directory_;
};

const SourceFont* find(const std::vector<SourceFont>& fonts,
                       std::string_view family, std::string_view style) {
  for (const SourceFont& font : fonts) {
    if (font.family == family && font.style == style) {
      return &font;
    }
  }
  return nullptr;
}

TEST(FontconfigSourceTest, ItListsAndFindsTheFontsOfItsConfiguration) {
  // What is tested: A fontconfig source over a configuration with the test
  // collection and the bundled fonts: list(); fallback() for 日, 한, a Thai
  // letter, and "A" like Noto Sans Mono; a configuration file that does
  // not exist. Skipped where fontconfig is not there (Windows, a Linux
  // without libfontconfig.so.1).
  // Success criteria: The list has both faces of the collection (JP face
  // 0, KR face 1), "Noto Sans" "Bold" with the Bold face, and "Noto Sans
  // Mono" Regular. fallback() finds 日 in face 0 and 한 in face 1, no font
  // for Thai, and for "A" like Noto Sans Mono that file (fontconfig sorts
  // by the family first). The missing file is an io_error.
  // Why it matters: The system's fonts come through fontconfig under
  // Linux, with its configuration (module X1).
  //
  // Given
  const TestConfig config;
  auto source = create_fontconfig_source(config.file());
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;
  const text::FontFamilyStyle sans{.family = "Noto Sans",
                                   .style = "Regular",
                                   .font = 1,
                                   .face = text::FontFace::regular,
                                   .fixed = false};
  const text::FontFamilyStyle mono{.family = "Noto Sans Mono",
                                   .style = "Regular",
                                   .font = 3,
                                   .face = text::FontFace::regular,
                                   .fixed = true};

  // When
  const std::vector<SourceFont> fonts = (*source)->list();
  const auto han = (*source)->fallback(U'日', sans);
  const auto hangul = (*source)->fallback(U'한', sans);
  const auto thai = (*source)->fallback(U'ก', sans);
  const auto latin = (*source)->fallback(U'A', mono);
  const auto missing = create_fontconfig_source(config.file() + ".missing");

  // Then
  const SourceFont* jp = find(fonts, "Noto Sans CJK JP", "Regular");
  const SourceFont* kr = find(fonts, "Noto Sans CJK KR", "Regular");
  const SourceFont* bold = find(fonts, "Noto Sans", "Bold");
  const SourceFont* fixed = find(fonts, "Noto Sans Mono", "Regular");
  ASSERT_NE(jp, nullptr);
  ASSERT_NE(kr, nullptr);
  ASSERT_NE(bold, nullptr);
  ASSERT_NE(fixed, nullptr);
  EXPECT_EQ(jp->location, (FontLocation{collection, 0}));
  EXPECT_EQ(kr->location, (FontLocation{collection, 1}));
  EXPECT_TRUE(bold->face.has(text::FontFace::bold));
  EXPECT_TRUE(fixed->face.has(text::FontFace::regular));
  ASSERT_TRUE(han.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_EQ(*han, (FontLocation{collection, 0}));
  ASSERT_TRUE(hangul.has_value());
  EXPECT_EQ(*hangul, (FontLocation{collection, 1}));
  EXPECT_FALSE(thai.has_value());
  ASSERT_TRUE(latin.has_value());
  EXPECT_EQ(latin->path, spacing_mono);
  // NOLINTEND(bugprone-unchecked-optional-access)
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::io_error);
}

TEST(FontconfigSourceTest, ATextSystemOffersTheSystemsFamilies) {
  // What is tested: A FontTextSystem over that source: styles(), style()
  // of the KR face, its text shaped, "a日" in the plain role, and a BFont
  // set to the KR face with the text system as default. Skipped without
  // fontconfig.
  // Success criteria: styles() begins with the six bundled styles and
  // lists the CJK faces after them, the bundled "Noto Sans" "Regular" only
  // once. The KR face has a FontId of its own, loaded only when used: then
  // its text is one run in it (the Hangul glyph is no missing glyph) and
  // fonts() has it with face index 1. 日 falls back to the listed JP face,
  // the same FontId. The BFont measures 한 with the KR face: its 920
  // units, 11.04 px, as the shaped text.
  // Why it matters: Applications choose the system's fonts by family and
  // style, as with Haiku's get_font_family() and BFont (module X1).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const TestConfig config;
  auto source = create_fontconfig_source(config.file());
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;
  const auto text = std::move(*FontTextSystem::create(std::move(*source)));

  // When
  const std::vector<text::FontFamilyStyle> styles = text->styles();
  const std::optional<text::FontFamilyStyle> kr =
      text->style("Noto Sans CJK KR", "Regular");
  const std::optional<text::FontFamilyStyle> jp =
      text->style("Noto Sans CJK JP", "Regular");
  const std::size_t fonts_before = text->fonts().size();
  const text::ShapedText hangul = text->shape(
      "한", text::FontSpec{.font = kr.value_or(styles[0]).font, .size = 12});
  const text::ShapedText mixed = text->shape("a日", text::FontRole::plain);
  const std::vector<text::FontFile> fonts = text->fonts();
  text::TextSystem::set_default(text.get());
  text::Font font;
  const bool chosen =
      font.set_family_and_style("Noto Sans CJK KR", "Regular").has_value();
  const float width = font.string_width("한");
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_GE(styles.size(), 8U);
  EXPECT_EQ(styles[0].family, "Noto Sans");
  EXPECT_EQ(styles[2].family, "Noto Sans Mono");
  int sans_regular = 0;
  for (const text::FontFamilyStyle& style : styles) {
    if (style.family == "Noto Sans" && style.style == "Regular") {
      sans_regular++;
    }
  }
  EXPECT_EQ(sans_regular, 1);
  ASSERT_TRUE(kr.has_value());
  ASSERT_TRUE(jp.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_GE(kr->font, 7U);
  EXPECT_NE(kr->font, jp->font);
  EXPECT_EQ(fonts_before, 6U);
  EXPECT_EQ(hangul.font, kr->font);
  EXPECT_TRUE(hangul.font_runs.empty());
  ASSERT_EQ(hangul.glyphs.size(), 1U);
  EXPECT_NE(hangul.glyphs[0], 0U);
  ASSERT_EQ(mixed.font_runs.size(), 2U);
  EXPECT_EQ(mixed.font_runs[1].font, jp->font);
  ASSERT_EQ(fonts.size(), 8U);
  EXPECT_EQ(fonts[6].id, kr->font);
  // NOLINTEND(bugprone-unchecked-optional-access)
  EXPECT_EQ(fonts[6].face_index, 1U);
  EXPECT_TRUE(chosen);
  EXPECT_NEAR(width, 11.04F, 1e-3F);
  EXPECT_NEAR(width, hangul.advance, 1e-3F);
}

TEST(FontconfigSourceTest, FallbacksFollowTheWeightAndSlantAsked) {
  // What is tested: fallback() for "A" over the test configuration like
  //   Noto Sans Bold, Heavy, Light and Bold Italic, and like no family;
  //   system_font_source() and the system's configuration (an empty
  //   configuration file). Skipped without fontconfig.
  // Success criteria: Bold finds Noto Sans Bold, Light the regular Noto
  //   Sans (no lighter font is there); Heavy, Bold Italic and no family
  //   find some font with "A". The system's source lists fonts with a
  //   family, a style and a file each, and system_font_source() is
  //   fontconfig's (none where the system's configuration cannot be read).
  // Why it matters: A fallback should look like the text around it
  //   (fontconfig's matching by weight and slant, module X1).
  //
  // Given
  const TestConfig config;
  auto source = create_fontconfig_source(config.file());
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;
  const auto like = [](text::FontFaceFlags face) {
    return text::FontFamilyStyle{.family = "Noto Sans",
                                 .style = "Regular",
                                 .font = 1,
                                 .face = face,
                                 .fixed = false};
  };
  const std::string bundled = LIBNGUI_BUNDLED_FONTS_DIR;

  // When
  const auto bold = (*source)->fallback(U'A', like(text::FontFace::bold));
  const auto heavy = (*source)->fallback(U'A', like(text::FontFace::heavy));
  const auto light = (*source)->fallback(U'A', like(text::FontFace::light));
  const auto italic = (*source)->fallback(
      U'A', like(text::FontFace::bold | text::FontFace::italic));
  const auto any = (*source)->fallback(U'A', text::FontFamilyStyle{});
  const std::unique_ptr<FontSource> system = system_font_source();
  auto system_config = create_fontconfig_source();

  // Then
  ASSERT_TRUE(bold.has_value());
  ASSERT_TRUE(light.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_EQ(bold->path, bundled + "/NotoSans-Bold.ttf");
  EXPECT_EQ(light->path, bundled + "/NotoSans-Regular.ttf");
  // NOLINTEND(bugprone-unchecked-optional-access)
  EXPECT_TRUE(heavy.has_value());
  EXPECT_TRUE(italic.has_value());
  EXPECT_TRUE(any.has_value());
  // a system without a configuration of fontconfig has no source
  EXPECT_EQ(system != nullptr, system_config.has_value());
  if (system_config.has_value()) {
    for (const SourceFont& font : (*system_config)->list()) {
      EXPECT_FALSE(font.family.empty());
      EXPECT_FALSE(font.style.empty());
      EXPECT_FALSE(font.location.path.empty());
    }
  }
}

TEST(FontconfigSourceTest, AFamilyAndStyleIsListedOnce) {
  // What is tested: list() over a configuration of two directories that
  //   both hold Noto Sans Regular (a copy of the bundled file). Skipped
  //   without fontconfig.
  // Success criteria: "Noto Sans" "Regular" is listed once.
  // Why it matters: Systems often have a font twice (the distribution's
  //   and the user's copy); the font menus must not show it twice.
  //
  // Given
  const std::filesystem::path directory =
      std::filesystem::temp_directory_path() /
      ("ngui-fontconfig-twice-" +
       std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
  std::filesystem::create_directories(directory / "a");
  std::filesystem::create_directories(directory / "b");
  const std::string bundled = LIBNGUI_BUNDLED_FONTS_DIR;
  for (const char* copy : {"a", "b"}) {
    std::filesystem::copy_file(
        bundled + "/NotoSans-Regular.ttf",
        directory / copy / "NotoSans-Regular.ttf",
        std::filesystem::copy_options::overwrite_existing);
  }
  const std::filesystem::path file = directory / "fonts.conf";
  {
    std::ofstream out(file);
    out << "<?xml version=\"1.0\"?>\n"
        << "<!DOCTYPE fontconfig SYSTEM \"urn:fontconfig:fonts.dtd\">\n"
        << "<fontconfig>\n"
        << "  <dir>" << (directory / "a").string() << "</dir>\n"
        << "  <dir>" << (directory / "b").string() << "</dir>\n"
        << "  <cachedir>" << (directory / "cache").string() << "</cachedir>\n"
        << "</fontconfig>\n";
  }
  auto source = create_fontconfig_source(file.string());
  if (!source.has_value() && source.error().code == ErrorCode::not_supported) {
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    GTEST_SKIP() << source.error().message;
  }
  ASSERT_TRUE(source.has_value()) << source.error().message;

  // When
  const std::vector<SourceFont> fonts = (*source)->list();
  std::error_code ignored;
  std::filesystem::remove_all(directory, ignored);

  // Then
  std::size_t regular = 0;
  for (const SourceFont& font : fonts) {
    if (font.family == "Noto Sans" && font.style == "Regular") {
      regular++;
    }
  }
  EXPECT_EQ(regular, 1U);
}

}  // namespace
