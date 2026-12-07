/*
 * Copyright 2005-2009, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/Error.hpp>
#include <libngui/Export.hpp>
#include <libngui/Flags.hpp>
#include <libngui/TextSystem.hpp>
#include <libngui/UnicodeBlock.hpp>


namespace ngui {


class BShape;


/*!	Which properties of a font a call sets, as Haiku's B_FONT_* mode
	flags (BTextView::SetFontAndColor()). NewGUI's fonts have only the
	family and style, the face and the size; the others are accepted and
	ignored. */
enum class BFontMode : std::uint32_t {
	FamilyAndStyle = 0x0001,	/*!< B_FONT_FAMILY_AND_STYLE */
	Size = 0x0002,				/*!< B_FONT_SIZE */
	Shear = 0x0004,				/*!< B_FONT_SHEAR */
	Rotation = 0x0008,			/*!< B_FONT_ROTATION */
	Spacing = 0x0010,			/*!< B_FONT_SPACING */
	Encoding = 0x0020,			/*!< B_FONT_ENCODING */
	Face = 0x0040,				/*!< B_FONT_FACE */
	Flags = 0x0080,				/*!< B_FONT_FLAGS */
	FalseBoldWidth = 0x0100		/*!< B_FONT_FALSE_BOLD_WIDTH */
};
NGUI_FLAG_ENUM(BFontMode)

/*!	A set of BFontMode. */
using BFontModeFlags = Flags<BFontMode>;

/*!	All of them (B_FONT_ALL). */
inline constexpr BFontModeFlags kFontAll = BFontModeFlags::FromRaw(0x01ff);


/*!	How far a character's glyph reaches beyond its escapement, in ems
	(Haiku's edge_info): \a left from the origin to the glyph's left edge,
	\a right from the escapement to its right edge (negative where the glyph
	ends before it). */
struct BEdgeInfo {
			float				left = 0;	/*!< The left edge from the origin. */
			float				right = 0;	/*!< The right edge from the escapement. */

			bool				operator==(const BEdgeInfo&) const = default;
									/*!< Both edges equal. */
};


/*!	Extra space after each character, in pixels (Haiku's escapement_delta):
	\a space after white space, \a nonspace after the others. */
struct BEscapementDelta {
			float				nonspace = 0;	/*!< After the other characters. */
			float				space = 0;		/*!< After white space. */
};


/*!	Metrics for the screen or for printing (Haiku's font_metric_mode); kept
	for ported code, both give the same (as in Haiku). */
enum class BFontMetricMode : std::uint8_t {
	Screen,		/*!< B_SCREEN_METRIC */
	Printing	/*!< B_PRINTING_METRIC */
};


/*!	A font: a family and style at a size (Haiku's BFont), a facade to the
	text system (TextSystem::Default()). It names its font; measuring
	resolves the name to the text system's font file (Spec()), so a BFont
	stays valid when the text system changes.

	The fonts of the roles: Plain(), Bold() and Fixed() (Haiku's
	be_plain_font, be_bold_font and be_fixed_font); the families and styles
	there are: Families() and Styles() (Haiku's count_font_families(),
	get_font_family() and the style counterparts).

	The measuring of characters (GetEscapements(), GetEdges(), the bounding
	boxes, GetGlyphShapes(), GetHasGlyphs()) lays them out one by one, each
	shaped alone with the text system's fallback fonts and without kerning,
	as Haiku's app_server did; "character" is a code point of UTF-8.

	Spacing (SetSpacing()) changes how text in the font is shaped, false
	bold (SetFalseBoldWidth()) how thick its glyphs are drawn; both go with
	Spec() to the text system and from there into the drawing.

	Differences to Haiku: no shear, rotation, encoding or flags (the text
	system draws neither slanted nor rotated text); the default spacing is
	BFontSpacing::String, which is how NewGUI always shaped (Haiku's is
	Bitmap); the results
	come back as vectors (Haiku filled arrays); escapements only as widths
	(Haiku's BPoint variants gave y 0 and offsets 0); BoundingBox() is the
	box in pixels at the size from the baseline origin (Haiku's was centered
	oddly);
	SetFamilyAndStyle() and SetFamilyAndFace() report an unknown family or
	style as NotFound (Haiku: B_ERROR) and leave the font as it was; a face
	the family has no style for leaves the style (Haiku asks the
	app_server, which picks the nearest). LoadFont() reads a file or its
	bytes (Haiku: a file or an area), without Haiku's variable font
	instance; the fonts it adds belong to the process (Haiku: to the
	application), and UnloadFont() leaves the file loaded until the process
	ends, so that text already drawn in it stays valid.
*/
class NGUI_EXPORT BFont {
public:
								BFont();
									/*!< The plain font (be_plain_font). */

	static	BFont				Plain();
									/*!< The font of labels and most controls
										(be_plain_font). */
	static	BFont				Bold();
									/*!< The font of titles (be_bold_font). */
	static	BFont				Fixed();
									/*!< The monospaced font (be_fixed_font). */
	static	BFont				OfRole(FontRole role);
									/*!< The font of \a role at its size. */

			std::expected<void, Error> SetFamilyAndStyle(std::string_view family,
									std::string_view style);
									/*!< Family and style; an empty family keeps the
										family, an empty style takes the family's regular
										style (or its first). */
			std::expected<void, Error> SetFamilyAndFace(std::string_view family,
									BFontFaceFlags face);
									/*!< The style of \a family that has \a face; an empty
										family keeps the family. */
			void				SetSize(float size);
									/*!< In logical pixels; a size not above 0 or not
										finite is ignored. */
			void				SetSpacing(BFontSpacing spacing);
									/*!< How the characters are spaced (BFontSpacing). */
			BFontSpacing		Spacing() const;
									/*!< How the characters are spaced; String by
										default. */
			void				SetFalseBoldWidth(float width);
									/*!< Draws the glyphs thickened by \a width pixels on
										each side (0: not; below 0 or not finite: 0); the
										advances stay. */
			float				FalseBoldWidth() const;
									/*!< The false bold width; 0 by default. */
			void				SetFace(BFontFaceFlags face);
									/*!< The style of the family with \a face (only Bold
										and Italic choose; other flags are ignored). */

			void				GetFamilyAndStyle(std::string* family,
									std::string* style) const;
									/*!< Its family and style. */
			float				Size() const;
									/*!< Its size. */
			BFontFaceFlags		Face() const;
									/*!< The face of its style. */
			bool				IsFixed() const;
									/*!< Whether it is monospaced. */

			void				GetHeight(FontHeight* height) const;
									/*!< Ascent, descent and leading. */
			float				StringWidth(std::string_view string) const;
									/*!< The width of \a string (UTF-8). */
			void				TruncateString(std::string* inOut, TruncationMode mode,
									float width) const;
									/*!< Shortens \a inOut with an ellipsis to fit
										\a width. */

			gfx::Rect			BoundingBox() const;
									/*!< The box every glyph fits in, at the size: the
										origin on the baseline, y down. */
			std::vector<std::string> GetTruncatedStrings(
									std::span<const std::string_view> strings,
									TruncationMode mode, float width) const;
									/*!< TruncateString() of each. */
			std::vector<float>	GetStringWidths(std::span<const std::string_view> strings)
									const;
									/*!< StringWidth() of each. */
			std::vector<float>	GetEscapements(std::string_view characters,
									const BEscapementDelta* delta = nullptr) const;
									/*!< The width of each character in ems (its advance,
										with \a delta, divided by the size). */
			std::vector<BEdgeInfo> GetEdges(std::string_view characters) const;
									/*!< How far each character's glyph reaches beyond its
										escapement (0 for none). */
			std::vector<gfx::Rect> GetBoundingBoxesAsGlyphs(std::string_view characters,
									BFontMetricMode mode = BFontMetricMode::Screen) const;
									/*!< Each character's glyph box in pixels from its own
										origin (empty for none). */
			std::vector<gfx::Rect> GetBoundingBoxesAsString(std::string_view characters,
									BFontMetricMode mode = BFontMetricMode::Screen,
									const BEscapementDelta* delta = nullptr) const;
									/*!< Each character's glyph box in pixels from the
										string's origin. */
			std::vector<gfx::Rect> GetBoundingBoxesForStrings(
									std::span<const std::string_view> strings,
									BFontMetricMode mode = BFontMetricMode::Screen,
									std::span<const BEscapementDelta> deltas = {}) const;
									/*!< The box of each string's glyphs (with its delta, if
										given). */
			std::vector<std::unique_ptr<BShape>> GetGlyphShapes(
									std::string_view characters) const;
									/*!< Each character's outline at the size from its
										origin, y down (empty without one). */
			std::vector<bool>	GetHasGlyphs(std::string_view characters,
									bool useFallbacks = true) const;
									/*!< Whether there is a glyph for each character, in
										this font or, with \a useFallbacks, in the text
										system's fallback fonts. */

			BUnicodeBlock		Blocks() const;
									/*!< The blocks of kUnicodeBlockRanges that it has a
										glyph in (Haiku: those of its character map); all of
										them if the text system cannot tell, as Haiku's
										when the app_server cannot. */
			bool				IncludesBlock(char32_t start, char32_t end) const;
									/*!< Whether it has a glyph for a code point from \a
										start to \a end; false if the text system cannot
										tell. */

			std::expected<void, Error> LoadFont(const std::filesystem::path& file,
									std::uint32_t index = 0);
									/*!< Adds the font \a index of \a file (a collection has
										several) to the text system and becomes it, at its
										size: its family and style are the file's, and
										Families() lists them. InvalidArgument if a font of
										that family and style exists, NotFound or BadData if
										the file cannot be read or is no font, NotSupported
										if the text system cannot add fonts; the font stays
										as it was then. */
			std::expected<void, Error> LoadFont(std::span<const std::byte> data,
									std::uint32_t index = 0);
									/*!< As above, from the bytes of a font file; they are
										copied. */
			std::expected<void, Error> UnloadFont();
									/*!< Takes the font that LoadFont() added out of the
										text system and becomes the plain font, at its size
										(Haiku resets the family and style too). NotFound if
										this font was not loaded or is gone already. */

			FontSpec			Spec() const;
									/*!< The text system's font file and the size: what it
										measures and shapes. */

			bool				operator==(const BFont& other) const;
									/*!< Same family, style, size, spacing and false
										bold. */

	static	std::vector<std::string> Families();
									/*!< The font families, in the text system's order. */
	static	std::vector<std::string> Styles(std::string_view family);
									/*!< The styles of \a family. */

private:
								BFont(std::string family, std::string style, float size);

			std::string			fFamily;
			std::string			fStyle;
			float				fSize;
			BFontSpacing		fSpacing = BFontSpacing::String;
			float				fFalseBoldWidth = 0;
};


} // namespace ngui
