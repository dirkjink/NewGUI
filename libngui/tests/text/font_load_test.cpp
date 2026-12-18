/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <algorithm>
#include <ios>
#include <libngui/text/font.hpp>
#include <string_view>
#include <utility>

#include <cstddef>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/error.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::text;
using ngui::test::FixedTextSystem;

// tests/data/fonts/README.md: a Hebrew font none of the bundled ones is, and
// a collection of two faces (0: Noto Sans CJK JP, 1: Noto Sans CJK KR).
const std::string hebrew =
    std::string(LIBNGUI_TEST_FONTS_DIR) + "/NotoSansHebrew-Subset.ttf";
const std::string collection =
    std::string(LIBNGUI_TEST_FONTS_DIR) + "/NotoSansCJK-Subset.ttc";

std::vector<std::byte> read_file(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  std::vector<char> bytes((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
  std::vector<std::byte> data(bytes.size());
  std::ranges::transform(bytes, data.begin(), [](char byte) {
    return static_cast<std::byte>(byte);
  });
  return data;
}

bool has_family(std::string_view family) {
  const std::vector<std::string> families = text::Font::families();
  return std::ranges::find(families, family) != families.end();
}

bool has_font_file(const text::TextSystem& text, gfx::FontId id) {
  const std::vector<text::FontFile> files = text.fonts();
  return std::ranges::any_of(
      files, [id](const text::FontFile& file) { return file.id == id; });
}

TEST(FontLoadTest, AFontFileIsLoadedAndUnloaded) {
  // What is tested: A BFont of size 20 loads the Hebrew test font from its
  // file, then unloads it; a second BFont has the loaded family meanwhile.
  // Success criteria: After loading, the font has the file's family and
  // style ("Noto Sans Hebrew", "Regular"), still size 20, families() lists
  // it, its font file is among fonts() and it has a glyph for alef. After
  // unloading it is the plain font at size 20, families() no longer lists
  // the family, the file is still among fonts() (text drawn in it stays
  // valid) and the second BFont measures in the plain font. Unloading again
  // gives not_found.
  // Why it matters: Haiku's programs bring fonts of their own
  // (Font::load_font()); they must be usable like the system's and go away
  // without breaking text already drawn.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  text::Font font;
  font.set_size(20);

  // When
  const auto loaded = font.load_font(hebrew);
  std::string family;
  std::string style;
  font.get_family_and_style(&family, &style);
  const text::Font other = font;
  const gfx::FontId id = font.spec().font;
  const bool listed = has_family("Noto Sans Hebrew");
  const bool file_listed = has_font_file(*text, id);
  const std::vector<bool> alef = font.get_has_glyphs("א", false);
  const auto unloaded = font.unload_font();
  const bool listed_after = has_family("Noto Sans Hebrew");
  const bool file_listed_after = has_font_file(*text, id);
  const gfx::FontId other_after = other.spec().font;
  const auto again = font.unload_font();
  text::Font plain = text::Font::plain();
  plain.set_size(20);
  const gfx::FontId plain_id = text::Font::plain().spec().font;
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(family, "Noto Sans Hebrew");
  EXPECT_EQ(style, "Regular");
  EXPECT_EQ(font.size(), 20);
  EXPECT_TRUE(listed);
  EXPECT_TRUE(file_listed);
  EXPECT_EQ(alef, std::vector<bool>{true});
  ASSERT_TRUE(unloaded.has_value());
  EXPECT_TRUE(font == plain);
  EXPECT_FALSE(listed_after);
  EXPECT_TRUE(file_listed_after);
  EXPECT_EQ(other_after, plain_id);
  ASSERT_FALSE(again.has_value());
  EXPECT_EQ(again.error().code, ErrorCode::not_found);
}

TEST(FontLoadTest, AFaceOfACollectionIsLoadedFromItsBytes) {
  // What is tested: load_font() with the bytes of the test collection and
  // index 1; the bytes are overwritten afterwards.
  // Success criteria: The font is "Noto Sans CJK KR" and has a glyph for
  // 한 also after the caller's bytes are gone; it is not monospaced and
  // regular.
  // Why it matters: Programs embed fonts and load them from memory (Haiku:
  // from an area); the text system must keep its own copy.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  std::vector<std::byte> data = read_file(collection);
  text::Font font;

  // When
  const auto loaded = font.load_font(data, 1);
  std::ranges::fill(data, std::byte{0});
  data.clear();
  data.shrink_to_fit();
  std::string family;
  font.get_family_and_style(&family, nullptr);
  const std::vector<bool> hangul = font.get_has_glyphs("한", false);
  const auto style = text->style(family, "Regular");
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(family, "Noto Sans CJK KR");
  EXPECT_EQ(hangul, std::vector<bool>{true});
  ASSERT_TRUE(style.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_FALSE(style->fixed);
  EXPECT_TRUE(style->face.has(text::FontFace::regular));
  // NOLINTEND(bugprone-unchecked-optional-access)
}

TEST(FontLoadTest, FontsThatCannotBeLoadedLeaveTheFont) {
  // What is tested: load_font() with a bundled font's file (its family and
  // style exist), the Hebrew font twice, a file that does not exist, bytes
  // that are no font, a face the collection does not have; unload_font() of
  // the plain font; load_font() with a text system that cannot add fonts.
  // Success criteria: already_exists for the existing family and style
  // and for the second Hebrew load, io_error for the missing file (API
  // consistency findings 55 and 56), bad_data
  // for the bytes and the face, not_found for unloading the plain font,
  // not_supported for the other text system; the font stays the plain font
  // of size 15 throughout.
  // Why it matters: A program's fonts come from files that may be missing
  // or broken; a failed load must not change the font.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  text::Font font;
  font.set_size(15);
  text::Font loaded;
  ASSERT_TRUE(loaded.load_font(hebrew).has_value());
  const std::vector<std::byte> garbage(256, std::byte{0x5a});

  // When
  const auto bundled = font.load_font(std::string(LIBNGUI_BUNDLED_FONTS_DIR) +
                                      "/NotoSans-Regular.ttf");
  const auto twice = font.load_font(hebrew);
  const auto missing =
      font.load_font(std::string(LIBNGUI_TEST_FONTS_DIR) + "/missing.ttf");
  const auto bytes = font.load_font(garbage);
  const auto face = font.load_font(collection, 5);
  const auto unload = font.unload_font();
  const text::Font after = font;
  const FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const auto unsupported = font.load_font(hebrew);
  text::TextSystem::set_default(text.get());
  text::Font plain = text::Font::plain();
  plain.set_size(15);
  const bool unchanged = after == plain;
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_FALSE(bundled.has_value());
  EXPECT_EQ(bundled.error().code, ErrorCode::already_exists);
  ASSERT_FALSE(twice.has_value());
  EXPECT_EQ(twice.error().code, ErrorCode::already_exists);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::io_error);
  ASSERT_FALSE(bytes.has_value());
  EXPECT_EQ(bytes.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(face.has_value());
  EXPECT_EQ(face.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(unload.has_value());
  EXPECT_EQ(unload.error().code, ErrorCode::not_found);
  ASSERT_FALSE(unsupported.has_value());
  EXPECT_EQ(unsupported.error().code, ErrorCode::not_supported);
  EXPECT_TRUE(unchanged);
}

}  // namespace
