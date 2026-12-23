/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The edges of the text systems: what the base class answers without fonts,
// the placeholder's carets, the scripts that make a paragraph right to left,
// and fonts a source lists that are used before they are loaded.

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::text;

constexpr float tolerance = 1e-3F;

// A text system whose roles have no size: requests in a size cannot be
// scaled from them.
class SizelessTextSystem : public test::FixedTextSystem {
 public:
  [[nodiscard]] float font_size(FontRole /*role*/) const override { return 0; }
};

TEST(TextSystemEdgesTest, TheBaseClassAnswersWithoutFonts) {
  // What is tested: On the fixed test text system (the base class's
  //   defaults): paragraph_direction() of "abc" and of a Hebrew word;
  //   add_font() from a file and from bytes; remove_font(); style() of a
  //   family it lacks; caret_positions() of "" and of "ab" right to left;
  //   height() in 10 px of a text system whose roles have size 0.
  // Success criteria: Every paragraph is left to right; adding and
  //   removing fonts is not supported; the family is not found; "" has one
  //   caret at 0; "ab" right to left has its carets at 14, 7 and 0 (from
  //   string_width(), since the shaped glyphs have no clusters); without a
  //   role size the height is the role's, unscaled.
  // Why it matters: Text systems without fonts (the placeholder, test
  //   doubles) must answer every request of BFont and TextView sensibly.
  //
  // Given
  const test::FixedTextSystem text;
  const SizelessTextSystem sizeless;
  const std::vector<std::byte> bytes(4, std::byte{0});
  const FontSpec plain{.font = 1, .size = 12};

  // When
  const TextDirection latin = text.paragraph_direction("abc");
  const TextDirection hebrew = text.paragraph_direction("שלום");
  const auto from_file = text.add_font("font.ttf");
  const auto from_bytes = text.add_font(std::span<const std::byte>(bytes));
  const auto removed = text.remove_font("Default", "Regular");
  const std::optional<FontFamilyStyle> unknown = text.style("Nope", "Regular");
  const std::vector<float> empty = text.caret_positions("", FontRole::plain);
  const std::vector<float> right_to_left =
      text.caret_positions("ab", plain, TextDirection::right_to_left);
  const TextSystem& base = sizeless;
  const FontHeight height = base.height(FontSpec{.font = 1, .size = 10});

  // Then
  EXPECT_EQ(latin, TextDirection::left_to_right);
  EXPECT_EQ(hebrew, TextDirection::left_to_right);
  ASSERT_FALSE(from_file.has_value());
  EXPECT_EQ(from_file.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(from_bytes.has_value());
  EXPECT_EQ(from_bytes.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(removed.has_value());
  EXPECT_EQ(removed.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(unknown.has_value());
  EXPECT_EQ(empty, (std::vector<float>{0}));
  EXPECT_EQ(right_to_left, (std::vector<float>{14, 7, 0}));
  EXPECT_EQ(height.ascent, 9);
  EXPECT_EQ(height.descent, 3);
}

TEST(TextSystemEdgesTest, ThePlaceholderPlacesCaretsWithoutMeasuringEach) {
  // What is tested: The placeholder text system (the default without one
  //   set): caret_positions() of a lone continuation byte; of "ab" right
  //   to left; truncate() of "abcdef" to 20 px in a font of size 0, and
  //   at its beginning to 1 px.
  // Success criteria: The lone byte has no character: both carets at 0.
  //   Right to left, "ab" (7.2 px a character) has its carets at 14.4, 7.2
  //   and 0. A font of size 0 cannot be scaled to, so the width applies as
  //   in the role's size: two characters fit before the ellipsis, as for
  //   the plain role. In 1 px not even the ellipsis fits: nothing is
  //   left.
  // Why it matters: Until a text subsystem is set, every control measures
  //   with the placeholder; malformed text must not break it.
  //
  // Given
  const TextSystem* previous = &TextSystem::get_default();
  TextSystem::set_default(nullptr);
  const TextSystem& placeholder = TextSystem::get_default();
  const FontSpec plain{.font = 1, .size = 12};

  // When
  const std::vector<float> lone = placeholder.caret_positions("\x80", plain);
  const std::vector<float> right_to_left =
      placeholder.caret_positions("ab", plain, TextDirection::right_to_left);
  const std::string sizeless = placeholder.truncate(
      "abcdef", 20, TruncationMode::end, FontSpec{.font = 1, .size = 0});
  const std::string in_role =
      placeholder.truncate("abcdef", 20, TruncationMode::end, FontRole::plain);
  const std::string no_room = placeholder.truncate(
      "abcdef", 1, TruncationMode::beginning, FontRole::plain);
  TextSystem::set_default(previous);

  // Then
  EXPECT_EQ(lone, (std::vector<float>{0, 0}));
  ASSERT_EQ(right_to_left.size(), 3U);
  EXPECT_NEAR(right_to_left[0], 14.4F, tolerance);
  EXPECT_NEAR(right_to_left[1], 7.2F, tolerance);
  EXPECT_NEAR(right_to_left[2], 0, tolerance);
  EXPECT_EQ(sizeless, in_role);
  EXPECT_EQ(no_room, "");
}

TEST(TextSystemEdgesTest, ATruncationObserverMayReplaceItself) {
  // What is tested: An observer of truncations that, told of one, sets
  // another observer in its place and then uses what it captured; then a
  // second truncation.
  // Success criteria: The first observer finishes with its captured label
  // after it was replaced; the second truncation reaches the second
  // observer only.
  // Why it matters: An observer that ends or hands over its observation
  // from inside its call destroyed the function that was still running.
  //
  // Given
  const auto seen = std::make_shared<std::vector<std::string>>();
  TextSystem::set_truncation_observer(
      [seen, label = std::string("the first observer, kept on the heap")](
          std::string_view text, std::string_view /*shown*/) {
        TextSystem::set_truncation_observer(
            [seen](std::string_view later, std::string_view /*shown*/) {
              seen->push_back("the second observer: " + std::string(later));
            });
        seen->push_back(label + ": " + std::string(text));
      });

  // When
  TextSystem::report_truncation("one long label", "one");
  TextSystem::report_truncation("two long labels", "two");
  TextSystem::set_truncation_observer(nullptr);
  TextSystem::report_truncation("three long labels", "three");

  // Then
  EXPECT_EQ(*seen, (std::vector<std::string>{
                       "the first observer, kept on the heap: one long label",
                       "the second observer: two long labels"}));
}

// FixedTextSystem that shapes a cluster for each glyph, but one position
// for all of them.
class OnePositionTextSystem : public test::FixedTextSystem {
 public:
  [[nodiscard]] text::ShapedText shape(std::string_view text,
                                       text::FontRole role) const override {
    text::ShapedText shaped = test::FixedTextSystem::shape(text, role);
    for (std::size_t i = 0; i < shaped.glyphs.size(); i++) {
      shaped.clusters.push_back(static_cast<std::uint32_t>(i));
    }
    // a vector of its own: one that only shrank would keep the others
    shaped.positions = std::vector<gfx::Point>{{0, 0}};
    return shaped;
  }
};

TEST(TextSystemEdgesTest, GlyphsWithoutAPositionEachAreMeasured) {
  // What is tested: caret_positions() of 20 letters with a text system whose
  // shape() answers with 20 glyphs and 20 clusters, but one position.
  // Success criteria: The carets do not come from the clusters, which would
  // need a position for each glyph, but from string_width() of each
  // beginning: 7 pixels a letter, 21 values from 0 to 140.
  // Why it matters: An application may bring its own text system. The carets
  // took the position of every glyph that has a cluster, and with fewer
  // positions read past their end.
  //
  // Given
  const OnePositionTextSystem text;
  const std::string letters(20, 'x');

  // When
  const std::vector<float> carets =
      text.caret_positions(letters, text::FontRole::plain);

  // Then
  ASSERT_EQ(carets.size(), 21U);
  for (std::size_t i = 0; i < carets.size(); i++) {
    EXPECT_EQ(carets[i], 7.0F * static_cast<float>(i)) << i;
  }
}

TEST(TextSystemEdgesTest, RightToLeftScriptsAndMarksAreFound) {
  // What is tested: FontTextSystem::paragraph_direction() of a Samaritan
  //   letter (U+0800), a Phoenician (U+10900) and an Adlam one (U+1E900),
  //   each in 3 or 4 bytes; of RLM before "a"; of RLE, RLO and RLI before
  //   "a"; of Devanagari, an arrow, an emoji and a lead byte cut off at the
  //   end of the text.
  // Success criteria: The three letters and RLM make the paragraph right
  //   to left; RLE, RLO and RLI are no strong characters (UAX #9, P2 skips
  //   an isolate), so "a" makes it left to right; so do the others, which
  //   are no right-to-left characters.
  // Why it matters: The quick check that skips the bidirectional
  //   algorithm must not miss right-to-left scripts outside Hebrew and
  //   Arabic, nor the marks that turn a paragraph.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  // made of bytes at run time: compilers and clang-tidy warn of
  // bidirectional controls in the source
  const auto bytes = [](std::initializer_list<unsigned char> list) {
    std::string made;
    for (const unsigned char byte : list) {
      made.push_back(static_cast<char>(byte));
    }
    return made;
  };
  const std::vector<std::string> right_to_left = {
      bytes({0xe0, 0xa0, 0x80}),        // U+0800 SAMARITAN LETTER ALAF
      bytes({0xf0, 0x90, 0xa4, 0x80}),  // U+10900 PHOENICIAN LETTER ALF
      bytes({0xf0, 0x9e, 0xa4, 0x80}),  // U+1E900 ADLAM CAPITAL LETTER ALIF
      bytes({0xe2, 0x80, 0x8f, 'a'})};  // RLM
  const std::vector<std::string> left_to_right = {
      bytes({0xe2, 0x80, 0xab, 'a'}),   // RLE
      bytes({0xe2, 0x80, 0xae, 'a'}),   // RLO
      bytes({0xe2, 0x81, 0xa7, 'a'}),   // RLI
      bytes({0xe0, 0xa4, 0x80}),        // U+0900 DEVANAGARI SIGN INVERTED
                                        // CANDRABINDU
      bytes({0xe2, 0x86, 0x92}),        // U+2192 RIGHTWARDS ARROW
      bytes({0xf0, 0x9f, 0x98, 0x80}),  // U+1F600 GRINNING FACE
      bytes({'a', 0xe2})};              // a lead byte cut off

  // When
  std::vector<TextDirection> found_right;
  found_right.reserve(right_to_left.size());
  for (const std::string& paragraph : right_to_left) {
    found_right.push_back(text->paragraph_direction(paragraph));
  }
  std::vector<TextDirection> found_left;
  found_left.reserve(left_to_right.size());
  for (const std::string& paragraph : left_to_right) {
    found_left.push_back(text->paragraph_direction(paragraph));
  }

  // Then
  for (std::size_t i = 0; i < found_right.size(); i++) {
    EXPECT_EQ(found_right[i], TextDirection::right_to_left) << i;
  }
  for (std::size_t i = 0; i < found_left.size(); i++) {
    EXPECT_EQ(found_left[i], TextDirection::left_to_right) << i;
  }
}

// A source that lists the Hebrew test font, the first face of the test
// collection, a file that does not exist and Noto Sans Regular again; it
// finds no fallbacks.
class ListingSource : public FontSource {
 public:
  [[nodiscard]] std::optional<FontLocation> fallback(
      char32_t /*code_point*/, const FontFamilyStyle& /*like*/) const override {
    return std::nullopt;
  }

  [[nodiscard]] std::vector<SourceFont> list() const override {
    const std::string fonts = LIBNGUI_TEST_FONTS_DIR;
    return {{.location = {.path = fonts + "/NotoSansHebrew-Subset.ttf"},
             .family = "Listed Hebrew",
             .style = "Regular",
             .face = FontFace::regular,
             .fixed = false},
            {.location = {.path = fonts + "/NotoSansCJK-Subset.ttc"},
             .family = "Listed CJK",
             .style = "Regular",
             .face = FontFace::regular,
             .fixed = false},
            {.location = {.path = fonts + "/missing.ttf"},
             .family = "Listed Missing",
             .style = "Regular",
             .face = FontFace::regular,
             .fixed = false},
            {.location = {.path = fonts + "/NotoSansHebrew-Subset.ttf"},
             .family = "Noto Sans",
             .style = "Regular",
             .face = FontFace::regular,
             .fixed = false}};
  }
};

TEST(TextSystemEdgesTest, ListedFontsAreLoadedWhenFirstUsed) {
  // What is tested: A FontTextSystem over a source that lists two fonts, a
  //   missing file and Noto Sans Regular again: style() asked before
  //   styles(); glyph_outline() of glyph 1 of the listed Hebrew font and
  //   font_bounds() of the listed CJK font, neither loaded before;
  //   shape() and glyph_outline() in the missing font; font_bounds() and
  //   height() of a font id nobody has.
  // Success criteria: style() lists the fonts first and finds the Hebrew
  //   one, with a new font id; Noto Sans Regular stays the bundled font 1.
  //   The outline and the bounds come from the fonts, loaded on the spot
  //   (bounds with height). Text in the missing font is shaped in the
  //   bundled plain font (font 1); it has no outlines. An unknown font
  //   is measured as the plain one: its bounds span its ascent and descent.
  // Why it matters: BFont and the SVG export may use a family of the
  //   system before any text was shaped in it, and a font file may vanish.
  //
  // Given
  const auto text =
      std::move(*FontTextSystem::create(std::make_unique<ListingSource>()));

  // When
  const std::optional<FontFamilyStyle> hebrew =
      text->style("Listed Hebrew", "Regular");
  const std::optional<FontFamilyStyle> cjk =
      text->style("Listed CJK", "Regular");
  const std::optional<FontFamilyStyle> missing =
      text->style("Listed Missing", "Regular");
  const std::optional<FontFamilyStyle> noto =
      text->style("Noto Sans", "Regular");
  ASSERT_TRUE(hebrew.has_value());
  ASSERT_TRUE(cjk.has_value());
  ASSERT_TRUE(missing.has_value());
  ASSERT_TRUE(noto.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  const std::optional<gfx::Path> outline =
      text->glyph_outline(hebrew->font, 1, 12);
  const gfx::Rect bounds =
      text->font_bounds(FontSpec{.font = cjk->font, .size = 12});
  const ShapedText shaped =
      text->shape("a", FontSpec{.font = missing->font, .size = 12});
  const std::optional<gfx::Path> missing_outline =
      text->glyph_outline(missing->font, 1, 12);
  const FontSpec unknown{.font = 99, .size = 12};
  const gfx::Rect unknown_bounds = text->font_bounds(unknown);
  const FontHeight unknown_height = text->height(unknown);

  // Then
  EXPECT_GT(hebrew->font, 6U);
  EXPECT_EQ(noto->font, 1U);
  // NOLINTEND(bugprone-unchecked-optional-access)
  EXPECT_TRUE(outline.has_value());
  EXPECT_GT(bounds.height(), 0);
  EXPECT_EQ(shaped.font, 1U);
  EXPECT_FALSE(missing_outline.has_value());
  EXPECT_NEAR(unknown_bounds.y0, -unknown_height.ascent, tolerance);
  EXPECT_NEAR(unknown_bounds.y1, unknown_height.descent, tolerance);
}

TEST(TextSystemEdgesTest, FontsThatAreThereOrNoFontsAreNotAdded) {
  // What is tested: FontTextSystem::add_font() of no bytes and of the
  //   bytes of the bundled Noto Sans Bold (font 2) and Liberation Mono
  //   (font 6); remove_font() of the bundled Noto Sans Regular; face 5
  //   of a file and of bytes that have one face.
  // Success criteria: No bytes are bad data; the bundled fonts exist under
  //   their family and style (already exists); a bundled font is not
  //   removed (not found), and stays in styles(). A face the file or the
  //   bytes do not have is bad data.
  // Why it matters: Haiku's BFont::LoadFont() may be handed any file; the fonts
  //   every control draws in must stay.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  const std::vector<FontFile> files = text->fonts();
  ASSERT_GE(files.size(), 6U);

  // When
  const auto none = text->add_font(std::span<const std::byte>());
  const auto bold = text->add_font(files[1].data);
  const auto mono = text->add_font(files[5].data);
  const auto removed = text->remove_font("Noto Sans", "Regular");
  const std::string hebrew =
      std::string(LIBNGUI_TEST_FONTS_DIR) + "/NotoSansHebrew-Subset.ttf";
  const auto beyond_file = text->add_font(hebrew, 5);
  const auto beyond_bytes = text->add_font(files[0].data, 5);

  // Then
  ASSERT_FALSE(none.has_value());
  EXPECT_EQ(none.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(bold.has_value());
  EXPECT_EQ(bold.error().code, ErrorCode::already_exists);
  ASSERT_FALSE(mono.has_value());
  EXPECT_EQ(mono.error().code, ErrorCode::already_exists);
  ASSERT_FALSE(removed.has_value());
  EXPECT_EQ(removed.error().code, ErrorCode::not_found);
  EXPECT_TRUE(text->style("Noto Sans", "Regular").has_value());
  ASSERT_FALSE(beyond_file.has_value());
  EXPECT_EQ(beyond_file.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(beyond_bytes.has_value());
  EXPECT_EQ(beyond_bytes.error().code, ErrorCode::bad_data);
}

// The big-endian number of \a size bytes at \a at of \a data.
std::uint32_t read_be(std::span<const std::byte> data, std::size_t at,
                      std::size_t size) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < size; i++) {
    value = (value << 8U) | std::to_integer<std::uint32_t>(data[at + i]);
  }
  return value;
}

// The offset and length of the table \a tag of the font \a data (0, 0 if
// it has none).
std::pair<std::size_t, std::size_t> table(std::span<const std::byte> data,
                                          std::string_view tag) {
  const std::uint32_t tables = read_be(data, 4, 2);
  for (std::size_t i = 0; i < tables; i++) {
    const std::size_t record = 12 + (i * 16);
    bool same = true;
    for (std::size_t k = 0; k < 4; k++) {
      same = same && std::to_integer<char>(data[record + k]) == tag[k];
    }
    if (same) {
      return {read_be(data, record + 8, 4), read_be(data, record + 12, 4)};
    }
  }
  return {0, 0};
}

// A copy of the font \a data with the OS/2 weight \a weight, its italic
// bit set when \a italic, its italic angle \a slant degrees (in its post
// table), and every "Regular" of its names (in UTF-16 and in ASCII)
// renamed \a style, of the same length.
std::vector<std::byte> restyled(std::span<const std::byte> data,
                                std::uint16_t weight, bool italic,
                                std::uint8_t slant, std::string_view style) {
  std::vector<std::byte> copy(data.begin(), data.end());
  const auto [os2, os2_length] = table(data, "OS/2");
  if (os2_length >= 64) {
    copy[os2 + 4] = static_cast<std::byte>(weight >> 8U);
    copy[os2 + 5] = static_cast<std::byte>(weight & 0xffU);
    if (italic) {
      copy[os2 + 63] |= std::byte{0x01};
    }
  }
  const auto [post, post_length] = table(data, "post");
  if (slant != 0 && post_length >= 8) {
    // a negative angle (leaning right) in 16.16 fixed point
    copy[post + 4] = std::byte{0xff};
    copy[post + 5] = static_cast<std::byte>(0x100U - slant);
  }
  const auto [names, names_length] = table(data, "name");
  const std::string_view regular = "Regular";
  for (std::size_t at = names; at + 14 <= names + names_length; at++) {
    bool ascii = true;
    bool wide = true;
    for (std::size_t k = 0; k < regular.size(); k++) {
      ascii = ascii && std::to_integer<char>(copy[at + k]) == regular[k];
      wide = wide && copy[at + (2 * k)] == std::byte{0} &&
             std::to_integer<char>(copy[at + (2 * k) + 1]) == regular[k];
    }
    for (std::size_t k = 0; k < regular.size(); k++) {
      if (ascii) {
        copy[at + k] = static_cast<std::byte>(style[k]);
      } else if (wide) {
        copy[at + (2 * k) + 1] = static_cast<std::byte>(style[k]);
      }
    }
  }
  return copy;
}

TEST(TextSystemEdgesTest, AFontsWeightAndSlantGiveItsFace) {
  // What is tested: add_font() of the bundled Noto Sans Regular with its
  //   OS/2 weight set to 900 and its style renamed "Heavy01"; with weight
  //   300, its italic bit set, renamed "Light02"; with weight 400, no
  //   italic bit but an italic angle of -12 degrees, renamed "Slant03"; with
  //   weight 600, renamed "Semi04", and with 800, renamed "Extra05".
  // Success criteria: The first is heavy, the second light and italic, the
  //   third italic only (its slant alone makes it italic, it is not
  //   regular); each is added under its new style. Semibold is regular and
  //   extra bold is bold, as from the system's fonts.
  // Why it matters: Fonts a program loads are told apart by how they look
  //   (Haiku's B_HEAVY_FACE, B_LIGHT_FACE, B_ITALIC_FACE), so that a face
  //   asked for finds them.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  const std::vector<FontFile> files = text->fonts();
  ASSERT_FALSE(files.empty());
  const std::vector<std::byte> heavy_bytes =
      restyled(files[0].data, 900, false, 0, "Heavy01");
  const std::vector<std::byte> light_bytes =
      restyled(files[0].data, 300, true, 0, "Light02");
  const std::vector<std::byte> slant_bytes =
      restyled(files[0].data, 400, false, 12, "Slant03");

  // When
  const auto heavy = text->add_font(heavy_bytes);
  const auto light = text->add_font(light_bytes);
  const auto slant = text->add_font(slant_bytes);
  const auto semi =
      text->add_font(restyled(files[0].data, 600, false, 0, "Semi04"));
  const auto extra =
      text->add_font(restyled(files[0].data, 800, false, 0, "Extra05"));

  // Then
  ASSERT_TRUE(heavy.has_value()) << heavy.error().message;
  ASSERT_TRUE(light.has_value()) << light.error().message;
  ASSERT_TRUE(slant.has_value()) << slant.error().message;
  ASSERT_TRUE(semi.has_value()) << semi.error().message;
  ASSERT_TRUE(extra.has_value()) << extra.error().message;
  // NOLINTBEGIN(bugprone-unchecked-optional-access): asserted above
  EXPECT_EQ(heavy->style, "Heavy01");
  EXPECT_EQ(heavy->face, FontFaceFlags(FontFace::heavy));
  EXPECT_EQ(light->style, "Light02");
  EXPECT_EQ(light->face, FontFaceFlags(FontFace::light) | FontFace::italic);
  EXPECT_EQ(slant->face, FontFaceFlags(FontFace::italic));
  EXPECT_EQ(semi->face, FontFaceFlags(FontFace::regular));
  EXPECT_EQ(extra->face, FontFaceFlags(FontFace::bold));
  // NOLINTEND(bugprone-unchecked-optional-access)
}

// A copy of the font \a data whose names \a first and \a second (name IDs)
// are gone: their records get the unused ID 300.
std::vector<std::byte> without_names(std::span<const std::byte> data,
                                     std::uint8_t first, std::uint8_t second) {
  std::vector<std::byte> copy(data.begin(), data.end());
  const std::size_t names = table(data, "name").first;
  const std::uint32_t count = read_be(data, names + 2, 2);
  for (std::size_t i = 0; i < count; i++) {
    const std::size_t record = names + 6 + (i * 12);
    const std::uint32_t id = read_be(data, record + 6, 2);
    if (id == first || id == second) {
      copy[record + 6] = std::byte{0x01};
      copy[record + 7] = std::byte{0x2c};
    }
  }
  return copy;
}

TEST(TextSystemEdgesTest, AFontWithoutNamesIsRefusedOrRegular) {
  // What is tested: add_font() of the bundled Noto Sans Regular without
  //   its family names (IDs 1 and 16), and without its style names (IDs 2
  //   and 17).
  // Success criteria: Without a family it is bad data; without a style it
  //   is "Regular", so Noto Sans Regular, which exists (already exists).
  // Why it matters: A font must have a family to be found by; a style is
  //   only how it looks, and a missing one is the plain style.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  const std::vector<FontFile> files = text->fonts();
  ASSERT_FALSE(files.empty());
  const std::vector<std::byte> no_family = without_names(files[0].data, 1, 16);
  const std::vector<std::byte> no_style = without_names(files[0].data, 2, 17);

  // When
  const auto familyless = text->add_font(no_family);
  const auto styleless = text->add_font(no_style);

  // Then
  ASSERT_FALSE(familyless.has_value());
  EXPECT_EQ(familyless.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(styleless.has_value());
  EXPECT_EQ(styleless.error().code, ErrorCode::already_exists);
}

// A text system whose roles use font 9, which none of its styles has, and
// whose only family, "Only Bold", has no regular style.
class OddStyles : public test::FixedTextSystem {
 public:
  [[nodiscard]] FontSpec role_font(FontRole /*role*/) const override {
    return {.font = 9, .size = 12};
  }
  [[nodiscard]] std::vector<FontFamilyStyle> styles() const override {
    return {{.family = "Only Bold",
             .style = "Bold",
             .font = 2,
             .face = FontFace::bold,
             .fixed = false}};
  }
};

TEST(TextSystemEdgesTest, FontsCopeWithOddStyles) {
  // What is tested: With a text system whose role fonts are in no style
  //   and whose only family has just a bold style: Font::plain(), its
  //   family(); set_family_and_style("Only Bold", "") on it, then its
  //   style().
  // Success criteria: The plain font has no family, but the role's size
  //   (12). Without a style the family's first style is taken (Bold), as
  //   it has no regular one.
  // Why it matters: Fonts come from families of the system of any shape
  //   (the out-parameters that took nullptr are return values since API
  //   consistency analysis 2026-12-16T15-02-14, finding 71).
  //
  // Given
  const OddStyles odd;
  const test::ScopedDefault<TextSystem> scoped_text(&odd);

  // When
  Font plain = Font::plain();
  const std::string family = plain.family();
  const auto set = plain.set_family_and_style("Only Bold", "");
  const std::string style = plain.style();

  // Then
  EXPECT_EQ(family, "");
  EXPECT_EQ(plain.size(), 12);
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(style, "Bold");
}

// \a c in UTF-8.
std::string utf8(char32_t c) {
  std::string bytes;
  const auto byte = [&bytes](char32_t value) {
    bytes.push_back(static_cast<char>(static_cast<unsigned char>(value)));
  };
  if (c < 0x80) {
    byte(c);
  } else if (c < 0x800) {
    byte(0xc0 | (c >> 6));
    byte(0x80 | (c & 0x3f));
  } else if (c < 0x10000) {
    byte(0xe0 | (c >> 12));
    byte(0x80 | ((c >> 6) & 0x3f));
    byte(0x80 | (c & 0x3f));
  } else {
    byte(0xf0 | (c >> 18));
    byte(0x80 | ((c >> 12) & 0x3f));
    byte(0x80 | ((c >> 6) & 0x3f));
    byte(0x80 | (c & 0x3f));
  }
  return bytes;
}

TEST(TextSystemEdgesTest, ShapingAndOutlinesAtTheEdges) {
  // What is tested: The bundled text system: glyph_outline() of glyph 1
  //   at size 0 and of a glyph beyond the font's; shape_run() of no text;
  //   caret_positions() of "x" with a combining acute accent (two glyphs,
  //   one cluster); paragraph_direction() of "a" before Hebrew.
  // Success criteria: No outline at size 0 or for a glyph the font lacks;
  //   no text shapes into no glyphs and no advance. The accent shares the
  //   cluster of its "x": the caret inside the cluster stands within it
  //   (between the first and the last caret), the last caret at the
  //   advance. The first strong character "a" makes the paragraph left to
  //   right although Hebrew follows.
  // Why it matters: The SVG export, the layout and the caret ask for
  //   these with whatever they have.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  const FontSpec plain = text->role_font(FontRole::plain);
  // U+0301 COMBINING ACUTE ACCENT, U+05D0 HEBREW LETTER ALEF
  const std::string accented = "x" + utf8(0x301);
  const std::string mixed = "a " + utf8(0x5d0);

  // When
  const std::optional<gfx::Path> sizeless = text->glyph_outline(1, 1, 0);
  const std::optional<gfx::Path> beyond = text->glyph_outline(1, 1000000, 12);
  const ShapedText nothing =
      text->shape_run("", plain, TextDirection::left_to_right);
  const ShapedText shaped = text->shape(accented, plain);
  const std::vector<float> carets = text->caret_positions(accented, plain);
  const TextDirection direction = text->paragraph_direction(mixed);

  // Then
  EXPECT_FALSE(sizeless.has_value());
  EXPECT_FALSE(beyond.has_value());
  EXPECT_TRUE(nothing.glyphs.empty());
  EXPECT_EQ(nothing.advance, 0);
  ASSERT_EQ(shaped.glyphs.size(), 2U);
  EXPECT_EQ(shaped.clusters[0], shaped.clusters[1]);
  ASSERT_EQ(carets.size(), 4U);
  EXPECT_GT(carets[1], carets[0]);
  EXPECT_LT(carets[1], carets[3]);
  EXPECT_NEAR(carets[3], shaped.advance, tolerance);
  EXPECT_EQ(direction, TextDirection::left_to_right);
}

TEST(TextSystemEdgesTest, InvisibleCharactersNeedNoOtherFont) {
  // What is tested: The bundled text system shaping "a", a character and
  //   "b" in the plain role, for the first and last character of each
  //   range of characters a font need not have (controls, the soft
  //   hyphen, joiners, fillers, variation selectors, format characters,
  //   tags, ...), and for the character after each range.
  // Success criteria: No invisible character takes the text to another
  //   font: all of it stays in Noto Sans (font 1). The characters after
  //   the ranges are shaped too, in whatever font has them.
  // Why it matters: A font lacks these characters by design; looking for
  //   another font for each would split the text into runs of fonts for
  //   nothing.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  const std::vector<char32_t> invisible = {
      0x01,   0x1f,   0x7f,    0x9f,    0xad,    0x34f,   0x61c,   0x115f,
      0x1160, 0x17b4, 0x17b5,  0x180b,  0x180f,  0x200b,  0x200f,  0x202a,
      0x202e, 0x2060, 0x206f,  0x3164,  0xfe00,  0xfe0f,  0xfeff,  0xffa0,
      0xfff0, 0xfff8, 0x1bca0, 0x1bca3, 0x1d173, 0x1d17a, 0xe0000, 0xe0fff};
  const std::vector<char32_t> after = {0xa0,   0x1161,  0x17b6,  0x1810,
                                       0x2010, 0x202f,  0x2070,  0xfe10,
                                       0xfff9, 0x1bca4, 0x1d17b, 0xe1000};

  // When
  std::vector<bool> in_plain;
  in_plain.reserve(invisible.size());
  for (const char32_t c : invisible) {
    const ShapedText shaped = text->shape("a" + utf8(c) + "b", FontRole::plain);
    in_plain.push_back(std::ranges::all_of(
        shaped.font_runs,
        [](const ShapedFontRun& run) { return run.font == 1; }));
  }
  std::size_t shaped_after = 0;
  for (const char32_t c : after) {
    if (!text->shape("a" + utf8(c) + "b", FontRole::plain).glyphs.empty()) {
      shaped_after++;
    }
  }

  // Then
  for (std::size_t i = 0; i < invisible.size(); i++) {
    EXPECT_TRUE(in_plain[i])
        << std::hex << static_cast<std::uint32_t>(invisible[i]);
  }
  EXPECT_EQ(shaped_after, after.size());
}

}  // namespace
