/*
 * Copyright 2001-2016, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <array>
#include <cstdint>


namespace ngui {


/*!	A set of Unicode blocks, as Haiku's unicode_block: a bit for each of
	the blocks below (BFont::Blocks()). It is Haiku's list from BeOS, which
	ends at U+FFFF and leaves out the blocks of newer Unicode versions;
	BFont::IncludesBlock() takes any range for those. */
class BUnicodeBlock {
public:
	constexpr					BUnicodeBlock() = default;
									/*!< No block. */
	constexpr					BUnicodeBlock(std::uint64_t high, std::uint64_t low)
									:
									fLow(low),
									fHigh(high)
								{
								}
									/*!< The blocks of the bits of \a high and \a low, as
										Haiku's unicode_block(block2, block1). */

	constexpr	bool			Includes(const BUnicodeBlock& block) const
								{
									return (fLow & block.fLow) == block.fLow
										&& (fHigh & block.fHigh) == block.fHigh;
								}
									/*!< Whether it has all blocks of \a block. */
	constexpr	BUnicodeBlock	operator&(const BUnicodeBlock& block) const
								{
									return {fHigh & block.fHigh, fLow & block.fLow};
								}
									/*!< The blocks of both. */
	constexpr	BUnicodeBlock	operator|(const BUnicodeBlock& block) const
								{
									return {fHigh | block.fHigh, fLow | block.fLow};
								}
									/*!< The blocks of either. */
	constexpr	bool			operator==(const BUnicodeBlock&) const = default;
									/*!< The same blocks. */

private:
			std::uint64_t		fLow = 0;
			std::uint64_t		fHigh = 0;
};


/*!	The code points of a block, as Haiku's unicode_block_range: \a start
	to \a end, both included. */
struct BUnicodeBlockRange {
			char32_t			start;		/*!< The first code point. */
			char32_t			end;		/*!< The last code point. */
			BUnicodeBlock		block;		/*!< Its block. */

	constexpr	std::uint32_t	Count() const
								{
									return static_cast<std::uint32_t>(end + 1 - start);
								}
									/*!< How many code points it has. */
};


// The blocks, as Haiku's UnicodeBlockObjects.h (B_..._BLOCK).
inline constexpr BUnicodeBlock kBasicLatinBlock{0, 0x1};
									/*!< B_BASIC_LATIN_BLOCK: U+0000–007F. */
inline constexpr BUnicodeBlock kLatin1SupplementBlock{0, 0x2};
									/*!< B_LATIN1_SUPPLEMENT_BLOCK: U+0080–00FF. */
inline constexpr BUnicodeBlock kLatinExtendedABlock{0, 0x4};
									/*!< B_LATIN_EXTENDED_A_BLOCK: U+0100–017F. */
inline constexpr BUnicodeBlock kLatinExtendedBBlock{0, 0x8};
									/*!< B_LATIN_EXTENDED_B_BLOCK: U+0180–024F. */
inline constexpr BUnicodeBlock kIPAExtensionsBlock{0, 0x10};
									/*!< B_IPA_EXTENSIONS_BLOCK: U+0250–02AF. */
inline constexpr BUnicodeBlock kSpacingModifierLettersBlock{0, 0x20};
									/*!< B_SPACING_MODIFIER_LETTERS_BLOCK: U+02B0–02FF. */
inline constexpr BUnicodeBlock kCombiningDiacriticalMarksBlock{0, 0x40};
									/*!< B_COMBINING_DIACRITICAL_MARKS_BLOCK: U+0300–036F. */
inline constexpr BUnicodeBlock kBasicGreekBlock{0, 0x80};
									/*!< B_BASIC_GREEK_BLOCK: U+0370–03CF. */
inline constexpr BUnicodeBlock kGreekSymbolsAndCopticBlock{0, 0x100};
									/*!< B_GREEK_SYMBOLS_AND_COPTIC_BLOCK: U+03D0–03FF. */
inline constexpr BUnicodeBlock kCyrillicBlock{0, 0x200};
									/*!< B_CYRILLIC_BLOCK: U+0400–04FF. */
inline constexpr BUnicodeBlock kArmenianBlock{0, 0x400};
									/*!< B_ARMENIAN_BLOCK: U+0530–058F. */
inline constexpr BUnicodeBlock kBasicHebrewBlock{0, 0x800};
									/*!< B_BASIC_HEBREW_BLOCK: U+0590–05CF. */
inline constexpr BUnicodeBlock kHebrewExtendedBlock{0, 0x1000};
									/*!< B_HEBREW_EXTENDED_BLOCK: U+05D0–05FF. */
inline constexpr BUnicodeBlock kBasicArabicBlock{0, 0x2000};
									/*!< B_BASIC_ARABIC_BLOCK: U+0600–0670. */
inline constexpr BUnicodeBlock kArabicExtendedBlock{0, 0x4000};
									/*!< B_ARABIC_EXTENDED_BLOCK: U+0671–06FF. */
inline constexpr BUnicodeBlock kDevanagariBlock{0, 0x8000};
									/*!< B_DEVANAGARI_BLOCK: U+0900–097F. */
inline constexpr BUnicodeBlock kBengaliBlock{0, 0x10000};
									/*!< B_BENGALI_BLOCK: U+0980–09FF. */
inline constexpr BUnicodeBlock kGurmukhiBlock{0, 0x20000};
									/*!< B_GURMUKHI_BLOCK: U+0A00–0A7F. */
inline constexpr BUnicodeBlock kGujaratiBlock{0, 0x40000};
									/*!< B_GUJARATI_BLOCK: U+0A80–0AFF. */
inline constexpr BUnicodeBlock kOriyaBlock{0, 0x80000};
									/*!< B_ORIYA_BLOCK: U+0B00–0B7F. */
inline constexpr BUnicodeBlock kTamilBlock{0, 0x100000};
									/*!< B_TAMIL_BLOCK: U+0B80–0BFF. */
inline constexpr BUnicodeBlock kTeluguBlock{0, 0x200000};
									/*!< B_TELUGU_BLOCK: U+0C00–0C7F. */
inline constexpr BUnicodeBlock kKannadaBlock{0, 0x400000};
									/*!< B_KANNADA_BLOCK: U+0C80–0CFF. */
inline constexpr BUnicodeBlock kMalayalamBlock{0, 0x800000};
									/*!< B_MALAYALAM_BLOCK: U+0D00–0D7F. */
inline constexpr BUnicodeBlock kThaiBlock{0, 0x1000000};
									/*!< B_THAI_BLOCK: U+0E00–0E7F. */
inline constexpr BUnicodeBlock kLaoBlock{0, 0x2000000};
									/*!< B_LAO_BLOCK: U+0E80–0EFF. */
inline constexpr BUnicodeBlock kBasicGeorgianBlock{0, 0x4000000};
									/*!< B_BASIC_GEORGIAN_BLOCK: U+10A0–10CF. */
inline constexpr BUnicodeBlock kGeorgianExtendedBlock{0, 0x8000000};
									/*!< B_GEORGIAN_EXTENDED_BLOCK: U+10D0–10FF. */
inline constexpr BUnicodeBlock kHangulJamoBlock{0, 0x10000000};
									/*!< B_HANGUL_JAMO_BLOCK: U+1100–11FF. */
inline constexpr BUnicodeBlock kLatinExtendedAdditionalBlock{0, 0x20000000};
									/*!< B_LATIN_EXTENDED_ADDITIONAL_BLOCK: U+1E00–1EFF. */
inline constexpr BUnicodeBlock kGreekExtendedBlock{0, 0x40000000};
									/*!< B_GREEK_EXTENDED_BLOCK: U+1F00–1FFF. */
inline constexpr BUnicodeBlock kGeneralPunctuationBlock{0, 0x80000000};
									/*!< B_GENERAL_PUNCTUATION_BLOCK: U+2000–206F. */
inline constexpr BUnicodeBlock kSuperscriptsAndSubscriptsBlock{0, 0x100000000};
									/*!< B_SUPERSCRIPTS_AND_SUBSCRIPTS_BLOCK: U+2070–209F. */
inline constexpr BUnicodeBlock kCurrencySymbolsBlock{0, 0x200000000};
									/*!< B_CURRENCY_SYMBOLS_BLOCK: U+20A0–20CF. */
inline constexpr BUnicodeBlock kCombiningMarksForSymbolsBlock{0, 0x400000000};
									/*!< B_COMBINING_MARKS_FOR_SYMBOLS_BLOCK: U+20D0–20FF. */
inline constexpr BUnicodeBlock kLetterlikeSymbolsBlock{0, 0x800000000};
									/*!< B_LETTERLIKE_SYMBOLS_BLOCK: U+2100–214F. */
inline constexpr BUnicodeBlock kNumberFormsBlock{0, 0x1000000000};
									/*!< B_NUMBER_FORMS_BLOCK: U+2150–218F. */
inline constexpr BUnicodeBlock kArrowsBlock{0, 0x2000000000};
									/*!< B_ARROWS_BLOCK: U+2190–21FF. */
inline constexpr BUnicodeBlock kMathematicalOperatorsBlock{0, 0x4000000000};
									/*!< B_MATHEMATICAL_OPERATORS_BLOCK: U+2200–22FF. */
inline constexpr BUnicodeBlock kMiscellaneousTechnicalBlock{0, 0x8000000000};
									/*!< B_MISCELLANEOUS_TECHNICAL_BLOCK: U+2300–23FF. */
inline constexpr BUnicodeBlock kControlPicturesBlock{0, 0x10000000000};
									/*!< B_CONTROL_PICTURES_BLOCK: U+2400–243F. */
inline constexpr BUnicodeBlock kOpticalCharacterRecognitionBlock{0, 0x20000000000};
									/*!< B_OPTICAL_CHARACTER_RECOGNITION_BLOCK: U+2440–245F. */
inline constexpr BUnicodeBlock kEnclosedAlphanumericsBlock{0, 0x40000000000};
									/*!< B_ENCLOSED_ALPHANUMERICS_BLOCK: U+2460–24FF. */
inline constexpr BUnicodeBlock kBoxDrawingBlock{0, 0x80000000000};
									/*!< B_BOX_DRAWING_BLOCK: U+2500–257F. */
inline constexpr BUnicodeBlock kBlockElementsBlock{0, 0x100000000000};
									/*!< B_BLOCK_ELEMENTS_BLOCK: U+2580–259F. */
inline constexpr BUnicodeBlock kGeometricShapesBlock{0, 0x200000000000};
									/*!< B_GEOMETRIC_SHAPES_BLOCK: U+25A0–25FF. */
inline constexpr BUnicodeBlock kMiscellaneousSymbolsBlock{0, 0x400000000000};
									/*!< B_MISCELLANEOUS_SYMBOLS_BLOCK: U+2600–26FF. */
inline constexpr BUnicodeBlock kDingbatsBlock{0, 0x800000000000};
									/*!< B_DINGBATS_BLOCK: U+2700–27BF. */
inline constexpr BUnicodeBlock kCJKSymbolsAndPunctuationBlock{0, 0x1000000000000};
									/*!< B_CJK_SYMBOLS_AND_PUNCTUATION_BLOCK: U+3000–303F. */
inline constexpr BUnicodeBlock kHiraganaBlock{0, 0x2000000000000};
									/*!< B_HIRAGANA_BLOCK: U+3040–309F. */
inline constexpr BUnicodeBlock kKatakanaBlock{0, 0x4000000000000};
									/*!< B_KATAKANA_BLOCK: U+30A0–30FF. */
inline constexpr BUnicodeBlock kBopomofoBlock{0, 0x8000000000000};
									/*!< B_BOPOMOFO_BLOCK: U+3100–312F. */
inline constexpr BUnicodeBlock kHangulCompatibilityJamoBlock{0, 0x10000000000000};
									/*!< B_HANGUL_COMPATIBILITY_JAMO_BLOCK: U+3130–318F. */
inline constexpr BUnicodeBlock kCJKMiscellaneousBlock{0, 0x20000000000000};
									/*!< B_CJK_MISCELLANEOUS_BLOCK: U+3190–319F. */
inline constexpr BUnicodeBlock kEnclosedCJKLettersAndMonthsBlock{0, 0x40000000000000};
									/*!< B_ENCLOSED_CJK_LETTERS_AND_MONTHS_BLOCK: U+3200–32FF. */
inline constexpr BUnicodeBlock kCJKCompatibilityBlock{0, 0x80000000000000};
									/*!< B_CJK_COMPATIBILITY_BLOCK: U+3300–33FF. */
inline constexpr BUnicodeBlock kHangulBlock{0, 0x100000000000000};
									/*!< B_HANGUL_BLOCK: U+AC00–D7AF. */
inline constexpr BUnicodeBlock kHighSurrogatesBlock{0, 0x200000000000000};
									/*!< B_HIGH_SURROGATES_BLOCK: U+D800–DBFF. */
inline constexpr BUnicodeBlock kLowSurrogatesBlock{0, 0x400000000000000};
									/*!< B_LOW_SURROGATES_BLOCK: U+DC00–DFFF. */
inline constexpr BUnicodeBlock kCJKUnifiedIdeographsBlock{0, 0x800000000000000};
									/*!< B_CJK_UNIFIED_IDEOGRAPHS_BLOCK: U+4E00–9FFF. */
inline constexpr BUnicodeBlock kPrivateUseAreaBlock{0, 0x1000000000000000};
									/*!< B_PRIVATE_USE_AREA_BLOCK: U+E000–F8FF. */
inline constexpr BUnicodeBlock kCJKCompatibilityIdeographsBlock{0, 0x2000000000000000};
									/*!< B_CJK_COMPATIBILITY_IDEOGRAPHS_BLOCK: U+F900–FAFF. */
inline constexpr BUnicodeBlock kAlphabeticPresentationFormsBlock{0, 0x4000000000000000};
									/*!< B_ALPHABETIC_PRESENTATION_FORMS_BLOCK: U+FB00–FB4F. */
inline constexpr BUnicodeBlock kArabicPresentationFormsABlock{0, 0x8000000000000000};
									/*!< B_ARABIC_PRESENTATION_FORMS_A_BLOCK: U+FB50–FDFF. */
inline constexpr BUnicodeBlock kCombiningHalfMarksBlock{0x1, 0};
									/*!< B_COMBINING_HALF_MARKS_BLOCK: U+FE20–FE2F. */
inline constexpr BUnicodeBlock kCJKCompatibilityFormsBlock{0x2, 0};
									/*!< B_CJK_COMPATIBILITY_FORMS_BLOCK: U+FE30–FE4F. */
inline constexpr BUnicodeBlock kSmallFormVariantsBlock{0x4, 0};
									/*!< B_SMALL_FORM_VARIANTS_BLOCK: U+FE50–FE6F. */
inline constexpr BUnicodeBlock kArabicPresentationFormsBBlock{0x8, 0};
									/*!< B_ARABIC_PRESENTATION_FORMS_B_BLOCK: U+FE70–FEFE. */
inline constexpr BUnicodeBlock kHalfwidthAndFullwidthFormsBlock{0x10, 0};
									/*!< B_HALFWIDTH_AND_FULLWIDTH_FORMS_BLOCK: U+FF00–FFEF. */
inline constexpr BUnicodeBlock kSpecialsBlock{0x20, 0};
									/*!< B_SPECIALS_BLOCK: U+FEFF and FFF0–FFFF. */
inline constexpr BUnicodeBlock kTibetanBlock{0x40, 0};
									/*!< B_TIBETAN_BLOCK: U+0F00–0FBF. */


/*!	The code points of the blocks, ascending (Haiku's kUnicodeBlockMap).
	As in Haiku, some blocks have no range here. */
inline constexpr std::array<BUnicodeBlockRange, 69> kUnicodeBlockRanges = {{
	{0x0000, 0x007f, kBasicLatinBlock},
	{0x0080, 0x00ff, kLatin1SupplementBlock},
	{0x0100, 0x017f, kLatinExtendedABlock},
	{0x0180, 0x024f, kLatinExtendedBBlock},
	{0x0250, 0x02af, kIPAExtensionsBlock},
	{0x02b0, 0x02ff, kSpacingModifierLettersBlock},
	{0x0300, 0x036f, kCombiningDiacriticalMarksBlock},
	{0x0370, 0x03cf, kBasicGreekBlock},
	{0x03d0, 0x03ff, kGreekSymbolsAndCopticBlock},
	{0x0400, 0x04ff, kCyrillicBlock},
	{0x0530, 0x058f, kArmenianBlock},
	{0x0590, 0x05cf, kBasicHebrewBlock},
	{0x05d0, 0x05ff, kHebrewExtendedBlock},
	{0x0600, 0x0670, kBasicArabicBlock},
	{0x0671, 0x06ff, kArabicExtendedBlock},
	{0x0900, 0x097f, kDevanagariBlock},
	{0x0980, 0x09ff, kBengaliBlock},
	{0x0a00, 0x0a7f, kGurmukhiBlock},
	{0x0a80, 0x0aff, kGujaratiBlock},
	{0x0b00, 0x0b7f, kOriyaBlock},
	{0x0b80, 0x0bff, kTamilBlock},
	{0x0c00, 0x0c7f, kTeluguBlock},
	{0x0c80, 0x0cff, kKannadaBlock},
	{0x0d00, 0x0d7f, kMalayalamBlock},
	{0x0e00, 0x0e7f, kThaiBlock},
	{0x0e80, 0x0eff, kLaoBlock},
	{0x0f00, 0x0fff, kTibetanBlock},
	{0x10a0, 0x10ff, kBasicGeorgianBlock},
	{0x1100, 0x11ff, kHangulJamoBlock},
	{0x1e00, 0x1eff, kLatinExtendedAdditionalBlock},
	{0x1f00, 0x1fff, kGreekExtendedBlock},
	{0x2000, 0x206f, kGeneralPunctuationBlock},
	{0x2070, 0x209f, kSuperscriptsAndSubscriptsBlock},
	{0x20a0, 0x20cf, kCurrencySymbolsBlock},
	{0x20d0, 0x20ff, kCombiningMarksForSymbolsBlock},
	{0x2100, 0x214f, kLetterlikeSymbolsBlock},
	{0x2150, 0x218f, kNumberFormsBlock},
	{0x2190, 0x21ff, kArrowsBlock},
	{0x2200, 0x22ff, kMathematicalOperatorsBlock},
	{0x2300, 0x23ff, kMiscellaneousTechnicalBlock},
	{0x2400, 0x243f, kControlPicturesBlock},
	{0x2440, 0x245f, kOpticalCharacterRecognitionBlock},
	{0x2460, 0x24ff, kEnclosedAlphanumericsBlock},
	{0x2500, 0x257f, kBoxDrawingBlock},
	{0x2580, 0x259f, kBlockElementsBlock},
	{0x25a0, 0x25ff, kGeometricShapesBlock},
	{0x2600, 0x26ff, kMiscellaneousSymbolsBlock},
	{0x2700, 0x27bf, kDingbatsBlock},
	{0x3000, 0x303f, kCJKSymbolsAndPunctuationBlock},
	{0x3040, 0x309f, kHiraganaBlock},
	{0x30a0, 0x30ff, kKatakanaBlock},
	{0x3100, 0x312f, kBopomofoBlock},
	{0x3130, 0x318f, kHangulCompatibilityJamoBlock},
	{0x3190, 0x319f, kCJKMiscellaneousBlock},
	{0x3200, 0x32ff, kEnclosedCJKLettersAndMonthsBlock},
	{0x3300, 0x33ff, kCJKCompatibilityBlock},
	{0x4e00, 0x9fff, kCJKUnifiedIdeographsBlock},
	{0xd800, 0xdb7f, kHighSurrogatesBlock},
	{0xdc00, 0xdfff, kLowSurrogatesBlock},
	{0xe000, 0xf8ff, kPrivateUseAreaBlock},
	{0xf900, 0xfaff, kCJKCompatibilityIdeographsBlock},
	{0xfb00, 0xfb4f, kAlphabeticPresentationFormsBlock},
	{0xfb50, 0xfdff, kArabicPresentationFormsABlock},
	{0xfe20, 0xfe2f, kCombiningHalfMarksBlock},
	{0xfe30, 0xfe4f, kCJKCompatibilityFormsBlock},
	{0xfe50, 0xfe6f, kSmallFormVariantsBlock},
	{0xfe70, 0xfeff, kArabicPresentationFormsBBlock},
	{0xff00, 0xffef, kHalfwidthAndFullwidthFormsBlock},
	{0xfff0, 0xffff, kSpecialsBlock},
}};


} // namespace ngui
