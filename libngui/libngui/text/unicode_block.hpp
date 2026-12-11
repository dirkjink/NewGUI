/*
 * Copyright 2001-2016, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <array>
#include <cstdint>

namespace ngui::text {

/*! A set of Unicode blocks, as Haiku's unicode_block: a bit for each of
    the blocks below (Font::blocks()). It is Haiku's list from BeOS, which
    ends at U+FFFF and leaves out the blocks of newer Unicode versions;
    Font::includes_block() takes any range for those. */
class UnicodeBlock {
 public:
  constexpr UnicodeBlock() = default;
  /*!< No block. */
  constexpr UnicodeBlock(std::uint64_t high, std::uint64_t low)
      : low_(low), high_(high) {}
  /*!< The blocks of the bits of \a high and \a low, as
       Haiku's unicode_block(block2, block1). */

  constexpr bool includes(const UnicodeBlock& block) const {
    return (low_ & block.low_) == block.low_ &&
           (high_ & block.high_) == block.high_;
  }
  /*!< Whether it has all blocks of \a block. */
  constexpr UnicodeBlock operator&(const UnicodeBlock& block) const {
    return {high_ & block.high_, low_ & block.low_};
  }
  /*!< The blocks of both. */
  constexpr UnicodeBlock operator|(const UnicodeBlock& block) const {
    return {high_ | block.high_, low_ | block.low_};
  }
  /*!< The blocks of either. */
  constexpr bool operator==(const UnicodeBlock&) const = default;
  /*!< The same blocks. */

 private:
  std::uint64_t low_ = 0;
  std::uint64_t high_ = 0;
};

/*! The code points of a block, as Haiku's unicode_block_range: \a start
    to \a end, both included. */
struct UnicodeBlockRange {
  char32_t start;     /*!< The first code point. */
  char32_t end;       /*!< The last code point. */
  UnicodeBlock block; /*!< Its block. */

  constexpr std::uint32_t count() const {
    return static_cast<std::uint32_t>(end + 1 - start);
  }
  /*!< How many code points it has. */
};

// The blocks, as Haiku's UnicodeBlockObjects.h (B_..._BLOCK).
inline constexpr UnicodeBlock basic_latin_block{0, 0x1};
/*!< B_BASIC_LATIN_BLOCK: U+0000–007F. */
inline constexpr UnicodeBlock latin1_supplement_block{0, 0x2};
/*!< B_LATIN1_SUPPLEMENT_BLOCK: U+0080–00FF. */
inline constexpr UnicodeBlock latin_extended_a_block{0, 0x4};
/*!< B_LATIN_EXTENDED_A_BLOCK: U+0100–017F. */
inline constexpr UnicodeBlock latin_extended_b_block{0, 0x8};
/*!< B_LATIN_EXTENDED_B_BLOCK: U+0180–024F. */
inline constexpr UnicodeBlock ipa_extensions_block{0, 0x10};
/*!< B_IPA_EXTENSIONS_BLOCK: U+0250–02AF. */
inline constexpr UnicodeBlock spacing_modifier_letters_block{0, 0x20};
/*!< B_SPACING_MODIFIER_LETTERS_BLOCK: U+02B0–02FF. */
inline constexpr UnicodeBlock combining_diacritical_marks_block{0, 0x40};
/*!< B_COMBINING_DIACRITICAL_MARKS_BLOCK: U+0300–036F. */
inline constexpr UnicodeBlock basic_greek_block{0, 0x80};
/*!< B_BASIC_GREEK_BLOCK: U+0370–03CF. */
inline constexpr UnicodeBlock greek_symbols_and_coptic_block{0, 0x100};
/*!< B_GREEK_SYMBOLS_AND_COPTIC_BLOCK: U+03D0–03FF. */
inline constexpr UnicodeBlock cyrillic_block{0, 0x200};
/*!< B_CYRILLIC_BLOCK: U+0400–04FF. */
inline constexpr UnicodeBlock armenian_block{0, 0x400};
/*!< B_ARMENIAN_BLOCK: U+0530–058F. */
inline constexpr UnicodeBlock basic_hebrew_block{0, 0x800};
/*!< B_BASIC_HEBREW_BLOCK: U+0590–05CF. */
inline constexpr UnicodeBlock hebrew_extended_block{0, 0x1000};
/*!< B_HEBREW_EXTENDED_BLOCK: U+05D0–05FF. */
inline constexpr UnicodeBlock basic_arabic_block{0, 0x2000};
/*!< B_BASIC_ARABIC_BLOCK: U+0600–0670. */
inline constexpr UnicodeBlock arabic_extended_block{0, 0x4000};
/*!< B_ARABIC_EXTENDED_BLOCK: U+0671–06FF. */
inline constexpr UnicodeBlock devanagari_block{0, 0x8000};
/*!< B_DEVANAGARI_BLOCK: U+0900–097F. */
inline constexpr UnicodeBlock bengali_block{0, 0x10000};
/*!< B_BENGALI_BLOCK: U+0980–09FF. */
inline constexpr UnicodeBlock gurmukhi_block{0, 0x20000};
/*!< B_GURMUKHI_BLOCK: U+0A00–0A7F. */
inline constexpr UnicodeBlock gujarati_block{0, 0x40000};
/*!< B_GUJARATI_BLOCK: U+0A80–0AFF. */
inline constexpr UnicodeBlock oriya_block{0, 0x80000};
/*!< B_ORIYA_BLOCK: U+0B00–0B7F. */
inline constexpr UnicodeBlock tamil_block{0, 0x100000};
/*!< B_TAMIL_BLOCK: U+0B80–0BFF. */
inline constexpr UnicodeBlock telugu_block{0, 0x200000};
/*!< B_TELUGU_BLOCK: U+0C00–0C7F. */
inline constexpr UnicodeBlock kannada_block{0, 0x400000};
/*!< B_KANNADA_BLOCK: U+0C80–0CFF. */
inline constexpr UnicodeBlock malayalam_block{0, 0x800000};
/*!< B_MALAYALAM_BLOCK: U+0D00–0D7F. */
inline constexpr UnicodeBlock thai_block{0, 0x1000000};
/*!< B_THAI_BLOCK: U+0E00–0E7F. */
inline constexpr UnicodeBlock lao_block{0, 0x2000000};
/*!< B_LAO_BLOCK: U+0E80–0EFF. */
inline constexpr UnicodeBlock basic_georgian_block{0, 0x4000000};
/*!< B_BASIC_GEORGIAN_BLOCK: U+10A0–10CF. */
inline constexpr UnicodeBlock georgian_extended_block{0, 0x8000000};
/*!< B_GEORGIAN_EXTENDED_BLOCK: U+10D0–10FF. */
inline constexpr UnicodeBlock hangul_jamo_block{0, 0x10000000};
/*!< B_HANGUL_JAMO_BLOCK: U+1100–11FF. */
inline constexpr UnicodeBlock latin_extended_additional_block{0, 0x20000000};
/*!< B_LATIN_EXTENDED_ADDITIONAL_BLOCK: U+1E00–1EFF. */
inline constexpr UnicodeBlock greek_extended_block{0, 0x40000000};
/*!< B_GREEK_EXTENDED_BLOCK: U+1F00–1FFF. */
inline constexpr UnicodeBlock general_punctuation_block{0, 0x80000000};
/*!< B_GENERAL_PUNCTUATION_BLOCK: U+2000–206F. */
inline constexpr UnicodeBlock superscripts_and_subscripts_block{0, 0x100000000};
/*!< B_SUPERSCRIPTS_AND_SUBSCRIPTS_BLOCK: U+2070–209F. */
inline constexpr UnicodeBlock currency_symbols_block{0, 0x200000000};
/*!< B_CURRENCY_SYMBOLS_BLOCK: U+20A0–20CF. */
inline constexpr UnicodeBlock combining_marks_for_symbols_block{0, 0x400000000};
/*!< B_COMBINING_MARKS_FOR_SYMBOLS_BLOCK: U+20D0–20FF. */
inline constexpr UnicodeBlock letterlike_symbols_block{0, 0x800000000};
/*!< B_LETTERLIKE_SYMBOLS_BLOCK: U+2100–214F. */
inline constexpr UnicodeBlock number_forms_block{0, 0x1000000000};
/*!< B_NUMBER_FORMS_BLOCK: U+2150–218F. */
inline constexpr UnicodeBlock arrows_block{0, 0x2000000000};
/*!< B_ARROWS_BLOCK: U+2190–21FF. */
inline constexpr UnicodeBlock mathematical_operators_block{0, 0x4000000000};
/*!< B_MATHEMATICAL_OPERATORS_BLOCK: U+2200–22FF. */
inline constexpr UnicodeBlock miscellaneous_technical_block{0, 0x8000000000};
/*!< B_MISCELLANEOUS_TECHNICAL_BLOCK: U+2300–23FF. */
inline constexpr UnicodeBlock control_pictures_block{0, 0x10000000000};
/*!< B_CONTROL_PICTURES_BLOCK: U+2400–243F. */
inline constexpr UnicodeBlock optical_character_recognition_block{
    0, 0x20000000000};
/*!< B_OPTICAL_CHARACTER_RECOGNITION_BLOCK: U+2440–245F. */
inline constexpr UnicodeBlock enclosed_alphanumerics_block{0, 0x40000000000};
/*!< B_ENCLOSED_ALPHANUMERICS_BLOCK: U+2460–24FF. */
inline constexpr UnicodeBlock box_drawing_block{0, 0x80000000000};
/*!< B_BOX_DRAWING_BLOCK: U+2500–257F. */
inline constexpr UnicodeBlock block_elements_block{0, 0x100000000000};
/*!< B_BLOCK_ELEMENTS_BLOCK: U+2580–259F. */
inline constexpr UnicodeBlock geometric_shapes_block{0, 0x200000000000};
/*!< B_GEOMETRIC_SHAPES_BLOCK: U+25A0–25FF. */
inline constexpr UnicodeBlock miscellaneous_symbols_block{0, 0x400000000000};
/*!< B_MISCELLANEOUS_SYMBOLS_BLOCK: U+2600–26FF. */
inline constexpr UnicodeBlock dingbats_block{0, 0x800000000000};
/*!< B_DINGBATS_BLOCK: U+2700–27BF. */
inline constexpr UnicodeBlock cjk_symbols_and_punctuation_block{
    0, 0x1000000000000};
/*!< B_CJK_SYMBOLS_AND_PUNCTUATION_BLOCK: U+3000–303F. */
inline constexpr UnicodeBlock hiragana_block{0, 0x2000000000000};
/*!< B_HIRAGANA_BLOCK: U+3040–309F. */
inline constexpr UnicodeBlock katakana_block{0, 0x4000000000000};
/*!< B_KATAKANA_BLOCK: U+30A0–30FF. */
inline constexpr UnicodeBlock bopomofo_block{0, 0x8000000000000};
/*!< B_BOPOMOFO_BLOCK: U+3100–312F. */
inline constexpr UnicodeBlock hangul_compatibility_jamo_block{0,
                                                              0x10000000000000};
/*!< B_HANGUL_COMPATIBILITY_JAMO_BLOCK: U+3130–318F. */
inline constexpr UnicodeBlock cjk_miscellaneous_block{0, 0x20000000000000};
/*!< B_CJK_MISCELLANEOUS_BLOCK: U+3190–319F. */
inline constexpr UnicodeBlock enclosed_cjk_letters_and_months_block{
    0, 0x40000000000000};
/*!< B_ENCLOSED_CJK_LETTERS_AND_MONTHS_BLOCK: U+3200–32FF. */
inline constexpr UnicodeBlock cjk_compatibility_block{0, 0x80000000000000};
/*!< B_CJK_COMPATIBILITY_BLOCK: U+3300–33FF. */
inline constexpr UnicodeBlock hangul_block{0, 0x100000000000000};
/*!< B_HANGUL_BLOCK: U+AC00–D7AF. */
inline constexpr UnicodeBlock high_surrogates_block{0, 0x200000000000000};
/*!< B_HIGH_SURROGATES_BLOCK: U+D800–DBFF. */
inline constexpr UnicodeBlock low_surrogates_block{0, 0x400000000000000};
/*!< B_LOW_SURROGATES_BLOCK: U+DC00–DFFF. */
inline constexpr UnicodeBlock cjk_unified_ideographs_block{0,
                                                           0x800000000000000};
/*!< B_CJK_UNIFIED_IDEOGRAPHS_BLOCK: U+4E00–9FFF. */
inline constexpr UnicodeBlock private_use_area_block{0, 0x1000000000000000};
/*!< B_PRIVATE_USE_AREA_BLOCK: U+E000–F8FF. */
inline constexpr UnicodeBlock cjk_compatibility_ideographs_block{
    0, 0x2000000000000000};
/*!< B_CJK_COMPATIBILITY_IDEOGRAPHS_BLOCK: U+F900–FAFF. */
inline constexpr UnicodeBlock alphabetic_presentation_forms_block{
    0, 0x4000000000000000};
/*!< B_ALPHABETIC_PRESENTATION_FORMS_BLOCK: U+FB00–FB4F. */
inline constexpr UnicodeBlock arabic_presentation_forms_a_block{
    0, 0x8000000000000000};
/*!< B_ARABIC_PRESENTATION_FORMS_A_BLOCK: U+FB50–FDFF. */
inline constexpr UnicodeBlock combining_half_marks_block{0x1, 0};
/*!< B_COMBINING_HALF_MARKS_BLOCK: U+FE20–FE2F. */
inline constexpr UnicodeBlock cjk_compatibility_forms_block{0x2, 0};
/*!< B_CJK_COMPATIBILITY_FORMS_BLOCK: U+FE30–FE4F. */
inline constexpr UnicodeBlock small_form_variants_block{0x4, 0};
/*!< B_SMALL_FORM_VARIANTS_BLOCK: U+FE50–FE6F. */
inline constexpr UnicodeBlock arabic_presentation_forms_b_block{0x8, 0};
/*!< B_ARABIC_PRESENTATION_FORMS_B_BLOCK: U+FE70–FEFE. */
inline constexpr UnicodeBlock halfwidth_and_fullwidth_forms_block{0x10, 0};
/*!< B_HALFWIDTH_AND_FULLWIDTH_FORMS_BLOCK: U+FF00–FFEF. */
inline constexpr UnicodeBlock specials_block{0x20, 0};
/*!< B_SPECIALS_BLOCK: U+FEFF and FFF0–FFFF. */
inline constexpr UnicodeBlock tibetan_block{0x40, 0};
/*!< B_TIBETAN_BLOCK: U+0F00–0FBF. */

/*! The code points of the blocks, ascending (Haiku's kUnicodeBlockMap).
    As in Haiku, some blocks have no range here. */
inline constexpr std::array<UnicodeBlockRange, 69> unicode_block_ranges = {{
    {0x0000, 0x007f, basic_latin_block},
    {0x0080, 0x00ff, latin1_supplement_block},
    {0x0100, 0x017f, latin_extended_a_block},
    {0x0180, 0x024f, latin_extended_b_block},
    {0x0250, 0x02af, ipa_extensions_block},
    {0x02b0, 0x02ff, spacing_modifier_letters_block},
    {0x0300, 0x036f, combining_diacritical_marks_block},
    {0x0370, 0x03cf, basic_greek_block},
    {0x03d0, 0x03ff, greek_symbols_and_coptic_block},
    {0x0400, 0x04ff, cyrillic_block},
    {0x0530, 0x058f, armenian_block},
    {0x0590, 0x05cf, basic_hebrew_block},
    {0x05d0, 0x05ff, hebrew_extended_block},
    {0x0600, 0x0670, basic_arabic_block},
    {0x0671, 0x06ff, arabic_extended_block},
    {0x0900, 0x097f, devanagari_block},
    {0x0980, 0x09ff, bengali_block},
    {0x0a00, 0x0a7f, gurmukhi_block},
    {0x0a80, 0x0aff, gujarati_block},
    {0x0b00, 0x0b7f, oriya_block},
    {0x0b80, 0x0bff, tamil_block},
    {0x0c00, 0x0c7f, telugu_block},
    {0x0c80, 0x0cff, kannada_block},
    {0x0d00, 0x0d7f, malayalam_block},
    {0x0e00, 0x0e7f, thai_block},
    {0x0e80, 0x0eff, lao_block},
    {0x0f00, 0x0fff, tibetan_block},
    {0x10a0, 0x10ff, basic_georgian_block},
    {0x1100, 0x11ff, hangul_jamo_block},
    {0x1e00, 0x1eff, latin_extended_additional_block},
    {0x1f00, 0x1fff, greek_extended_block},
    {0x2000, 0x206f, general_punctuation_block},
    {0x2070, 0x209f, superscripts_and_subscripts_block},
    {0x20a0, 0x20cf, currency_symbols_block},
    {0x20d0, 0x20ff, combining_marks_for_symbols_block},
    {0x2100, 0x214f, letterlike_symbols_block},
    {0x2150, 0x218f, number_forms_block},
    {0x2190, 0x21ff, arrows_block},
    {0x2200, 0x22ff, mathematical_operators_block},
    {0x2300, 0x23ff, miscellaneous_technical_block},
    {0x2400, 0x243f, control_pictures_block},
    {0x2440, 0x245f, optical_character_recognition_block},
    {0x2460, 0x24ff, enclosed_alphanumerics_block},
    {0x2500, 0x257f, box_drawing_block},
    {0x2580, 0x259f, block_elements_block},
    {0x25a0, 0x25ff, geometric_shapes_block},
    {0x2600, 0x26ff, miscellaneous_symbols_block},
    {0x2700, 0x27bf, dingbats_block},
    {0x3000, 0x303f, cjk_symbols_and_punctuation_block},
    {0x3040, 0x309f, hiragana_block},
    {0x30a0, 0x30ff, katakana_block},
    {0x3100, 0x312f, bopomofo_block},
    {0x3130, 0x318f, hangul_compatibility_jamo_block},
    {0x3190, 0x319f, cjk_miscellaneous_block},
    {0x3200, 0x32ff, enclosed_cjk_letters_and_months_block},
    {0x3300, 0x33ff, cjk_compatibility_block},
    {0x4e00, 0x9fff, cjk_unified_ideographs_block},
    {0xd800, 0xdb7f, high_surrogates_block},
    {0xdc00, 0xdfff, low_surrogates_block},
    {0xe000, 0xf8ff, private_use_area_block},
    {0xf900, 0xfaff, cjk_compatibility_ideographs_block},
    {0xfb00, 0xfb4f, alphabetic_presentation_forms_block},
    {0xfb50, 0xfdff, arabic_presentation_forms_a_block},
    {0xfe20, 0xfe2f, combining_half_marks_block},
    {0xfe30, 0xfe4f, cjk_compatibility_forms_block},
    {0xfe50, 0xfe6f, small_form_variants_block},
    {0xfe70, 0xfeff, arabic_presentation_forms_b_block},
    {0xff00, 0xffef, halfwidth_and_fullwidth_forms_block},
    {0xfff0, 0xffff, specials_block},
}};

}  // namespace ngui::text
