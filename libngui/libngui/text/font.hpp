/*
 * Copyright 2005-2009, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/Font.h (commit b1d497bb69)
 */
#pragma once

/// \file
/// \brief Font: a font family, style and size, and how text is drawn with it.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/text/unicode_block.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::gfx {
class Shape;
}

namespace ngui::text {

/// Which properties of a font a call sets, as Haiku's B_FONT_* mode flags
/// (View::set_font(), widgets::TextView::set_font_and_color()). Each call says
/// which flags it applies; the others it accepts and ignores, since NewGUI's
/// fonts have no shear, rotation, encoding or flags.
enum class FontMode : std::uint32_t {
  family_and_style = 0x0001,  ///< B_FONT_FAMILY_AND_STYLE
  size = 0x0002,              ///< B_FONT_SIZE
  shear = 0x0004,             ///< B_FONT_SHEAR
  rotation = 0x0008,          ///< B_FONT_ROTATION
  spacing = 0x0010,           ///< B_FONT_SPACING
  encoding = 0x0020,          ///< B_FONT_ENCODING
  face = 0x0040,              ///< B_FONT_FACE
  flags = 0x0080,             ///< B_FONT_FLAGS
  false_bold_width = 0x0100   ///< B_FONT_FALSE_BOLD_WIDTH
};
LIBNGUI_FLAG_ENUM(FontMode)

/// A set of FontMode.
using FontModeFlags = Flags<FontMode>;

/// All of them (B_FONT_ALL).
inline constexpr FontModeFlags font_all =
    FontMode::family_and_style | FontMode::size | FontMode::shear |
    FontMode::rotation | FontMode::spacing | FontMode::encoding |
    FontMode::face | FontMode::flags | FontMode::false_bold_width;

/// How far a character's glyph reaches beyond its escapement, in ems (Haiku's
/// edge_info): left from the origin to the glyph's left edge, right from the
/// escapement to its right edge (negative where the glyph ends before it).
struct EdgeInfo {
  float left = 0;   ///< The left edge from the origin.
  float right = 0;  ///< The right edge from the escapement.

  /// Both edges equal.
  /// \param other The edges to compare with.
  /// \return true if both left and right are equal.
  bool operator==(const EdgeInfo& other) const = default;
};

/// Extra space after each character, in pixels (Haiku's escapement_delta):
/// space after white space, nonspace after the others.
struct EscapementDelta {
  float nonspace = 0;  ///< After the other characters.
  float space = 0;     ///< After white space.
};

/// Metrics for the screen or for printing (Haiku's font_metric_mode); kept for
/// ported code, both give the same (as in Haiku).
enum class FontMetricMode : std::uint8_t {
  screen,   ///< B_SCREEN_METRIC
  printing  ///< B_PRINTING_METRIC
};

/// A font: a family and style at a size (Haiku's BFont), a facade to the text
/// system (TextSystem::get_default()). It names its font; measuring resolves
/// the name to the text system's font file (spec()), so a Font stays valid
/// when the text system changes.
///
/// The fonts of the roles: plain(), bold() and fixed() (Haiku's be_plain_font,
/// be_bold_font and be_fixed_font); the families and styles there are:
/// families() and styles() (Haiku's count_font_families(), get_font_family()
/// and the style counterparts).
///
/// The measuring of characters (get_escapements(), get_edges(), the bounding
/// boxes, get_glyph_shapes(), get_has_glyphs()) lays them out one by one, each
/// shaped alone with the text system's fallback fonts and without kerning, as
/// Haiku's app_server did; "character" is a code point of UTF-8.
///
/// Spacing (set_spacing()) changes how text in the font is shaped, false bold
/// (set_false_bold_width()) how thick its glyphs are drawn; both go with spec()
/// to the text system and from there into the drawing.
///
/// Differences to Haiku: no shear, rotation, encoding or flags (the text system
/// draws neither slanted nor rotated text); the default spacing is
/// FontSpacing::string, which is how NewGUI always shaped (Haiku's is bitmap);
/// the results come back as vectors (Haiku filled arrays); escapements only as
/// widths (Haiku's BPoint variants gave y 0 and offsets 0); bounding_box() is
/// the box in pixels at the size from the baseline origin (Haiku's was centered
/// oddly); set_family_and_style() and set_family_and_face() report an unknown
/// family or style as not_found (Haiku: B_ERROR) and leave the font as it was;
/// a face the family has no style for leaves the style (Haiku asks the
/// app_server, which picks the nearest). load_font() reads a file or its bytes
/// (Haiku: a file or an area), without Haiku's variable font instance; the
/// fonts it adds belong to the process (Haiku: to the application), and
/// unload_font() leaves the file loaded until the process ends, so that text
/// already drawn in it stays valid.
class LIBNGUI_EXPORT Font {
 public:
  /// The plain font (be_plain_font).
  Font();

  /// The font of labels and most controls (be_plain_font).
  /// \return The plain role's font at its size.
  [[nodiscard]] static Font plain();
  /// The font of titles (be_bold_font).
  /// \return The bold role's font at its size.
  [[nodiscard]] static Font bold();
  /// The monospaced font (be_fixed_font).
  /// \return The fixed role's font at its size.
  [[nodiscard]] static Font fixed();
  /// The font of \a role at its size.
  /// \param role The role whose font to return.
  /// \return The text system's font of \a role, with its family, style and
  /// size.
  [[nodiscard]] static Font of_role(FontRole role);

  /// Family and style; an empty family keeps the family, an empty style takes
  /// the family's regular style (or its first).
  /// \param family The family; empty keeps the current one.
  /// \param style The style; empty for the family's regular or first style.
  /// \return Nothing on success; ErrorCode::not_found for an unknown family or
  /// style, which leaves the font unchanged.
  [[nodiscard]] std::expected<void, Error> set_family_and_style(
      std::string_view family, std::string_view style);
  /// The style of \a family that has \a face; an empty family keeps the family.
  /// \param family The family; empty keeps the current one.
  /// \param face The face the style must have.
  /// \return Nothing on success; ErrorCode::not_found if \a family is unknown
  /// or has no style of \a face, which leaves the font unchanged.
  [[nodiscard]] std::expected<void, Error> set_family_and_face(
      std::string_view family, FontFaceFlags face);
  /// In logical pixels. A size not above 0 or not finite is a programming
  /// error: asserted, then ignored (ADR-138).
  /// \param size The new size, in logical pixels; above 0 and finite.
  void set_size(float size);
  /// How the characters are spaced (FontSpacing).
  /// \param spacing The new spacing.
  void set_spacing(FontSpacing spacing);
  /// How the characters are spaced; string by default.
  /// \return The spacing.
  [[nodiscard]] FontSpacing spacing() const;
  /// Draws the glyphs thickened by \a width pixels on each side (0: not); the
  /// advances stay. A width below 0 or not finite is a programming error:
  /// asserted, then ignored (ADR-138).
  /// \param width The thickening on each side, in pixels; 0 or more, finite.
  void set_false_bold_width(float width);
  /// The false bold width; 0 by default.
  /// \return The thickening on each side, in pixels; 0 for none.
  [[nodiscard]] float false_bold_width() const;
  /// The style of the family with \a face (only Bold and Italic choose; other
  /// flags are ignored); set_family_and_face() with the font's family.
  /// \param face The face to pick a style for.
  /// \return Nothing on success; ErrorCode::not_found if the family has no
  /// style of that face, which leaves the font as it was (NewGUI: Haiku's
  /// SetFace() says nothing).
  [[nodiscard]] std::expected<void, Error> set_face(FontFaceFlags face);

  /// Its family (NewGUI: family() and style() return what
  /// Haiku's GetFamilyAndStyle() writes into out-parameters).
  /// \return The family; empty for a role font of a text system without one.
  [[nodiscard]] const std::string& family() const;
  /// Its style.
  /// \return The style, e.g. "Bold".
  [[nodiscard]] const std::string& style() const;
  /// Its size.
  /// \return The size, in logical pixels.
  [[nodiscard]] float size() const;
  /// The face of its style.
  /// \return The face; FontFace::regular if the text system does not have the
  /// font.
  [[nodiscard]] FontFaceFlags face() const;
  /// Whether it is monospaced.
  /// \return true if the font is monospaced; false also if the text system
  /// does not have it.
  [[nodiscard]] bool is_fixed() const;

  /// Ascent, descent and leading (NewGUI: returned; Haiku's GetHeight() writes
  /// them into an out-parameter).
  /// \return The metrics, in logical pixels.
  [[nodiscard]] FontHeight height() const;
  /// The width of \a string (UTF-8).
  /// \param string The text to measure, UTF-8.
  /// \return The width, in logical pixels.
  [[nodiscard]] float string_width(std::string_view string) const;
  /// \a text shortened with an ellipsis to fit \a width (NewGUI: returned;
  /// Haiku's TruncateString() replaces an in-out parameter).
  /// \param text The text, UTF-8.
  /// \param mode Where the ellipsis goes.
  /// \param width The width to fit, in logical pixels.
  /// \return The shortened text; \a text itself if it fits.
  [[nodiscard]] std::string truncate_string(std::string_view text,
                                            TruncationMode mode,
                                            float width) const;

  /// The box every glyph fits in, at the size: the origin on the baseline, y
  /// down.
  /// \return The box, in logical pixels.
  [[nodiscard]] gfx::Rect bounding_box() const;
  /// truncate_string() of each.
  /// \param strings The texts, UTF-8.
  /// \param mode Where the ellipsis goes.
  /// \param width The width to fit, in logical pixels.
  /// \return The shortened texts, in the order of \a strings.
  [[nodiscard]] std::vector<std::string> get_truncated_strings(
      std::span<const std::string_view> strings, TruncationMode mode,
      float width) const;
  /// string_width() of each.
  /// \param strings The texts to measure, UTF-8.
  /// \return The widths in logical pixels, in the order of \a strings.
  [[nodiscard]] std::vector<float> get_string_widths(
      std::span<const std::string_view> strings) const;
  /// The width of each character in ems (its advance, with \a delta, divided by
  /// the size).
  /// \param characters The characters, UTF-8.
  /// \param delta Extra space after each character, in pixels; nullptr for
  /// none.
  /// \return One width in ems per character; 0 each if the size is not above
  /// 0.
  [[nodiscard]] std::vector<float> get_escapements(
      std::string_view characters,
      const EscapementDelta* delta = nullptr) const;
  /// How far each character's glyph reaches beyond its escapement (0 for none).
  /// \param characters The characters, UTF-8.
  /// \return One EdgeInfo in ems per character; both 0 for a character
  /// without an outline.
  [[nodiscard]] std::vector<EdgeInfo> get_edges(
      std::string_view characters) const;
  /// Each character's glyph box in pixels from its own origin (empty for none).
  /// \param characters The characters, UTF-8.
  /// \param mode Ignored; both modes give the same.
  /// \return One box per character, y down.
  [[nodiscard]] std::vector<gfx::Rect> get_bounding_boxes_as_glyphs(
      std::string_view characters,
      FontMetricMode mode = FontMetricMode::screen) const;
  /// Each character's glyph box in pixels from the string's origin.
  /// \param characters The characters, UTF-8.
  /// \param mode Ignored; both modes give the same.
  /// \param delta Extra space after each character, in pixels; nullptr for
  /// none.
  /// \return One box per character, y down; empty for a character without a
  /// glyph.
  [[nodiscard]] std::vector<gfx::Rect> get_bounding_boxes_as_string(
      std::string_view characters, FontMetricMode mode = FontMetricMode::screen,
      const EscapementDelta* delta = nullptr) const;
  /// The box of each string's glyphs (with its delta, if given).
  /// \param strings The texts, UTF-8.
  /// \param mode Ignored; both modes give the same.
  /// \param deltas Extra space after each character, one per string; strings
  /// beyond its end get none.
  /// \return One box in pixels per string, from the string's origin, y down;
  /// `{0, 0, 0, 0}` for a string without glyphs.
  [[nodiscard]] std::vector<gfx::Rect> get_bounding_boxes_for_strings(
      std::span<const std::string_view> strings,
      FontMetricMode mode = FontMetricMode::screen,
      std::span<const EscapementDelta> deltas = {}) const;
  /// Each character's outline at the size from its origin, y down (empty
  /// without one).
  /// \param characters The characters, UTF-8.
  /// \return One shape per character, owned by the caller, in pixels.
  [[nodiscard]] std::vector<std::unique_ptr<gfx::Shape>> get_glyph_shapes(
      std::string_view characters) const;
  /// Whether there is a glyph for each character, in this font or, with
  /// \a use_fallbacks, in the text system's fallback fonts.
  /// \param characters The characters, UTF-8.
  /// \param use_fallbacks true to count glyphs of the fallback fonts too.
  /// \return One entry per character: true if it has a glyph.
  [[nodiscard]] std::vector<bool> get_has_glyphs(
      std::string_view characters, bool use_fallbacks = true) const;

  /// The blocks of unicode_block_ranges that it has a glyph in (Haiku: those of
  /// its character map); all of them if the text system cannot tell, as Haiku's
  /// when the app_server cannot.
  /// \return The set of blocks; all bits set if the text system cannot tell.
  [[nodiscard]] UnicodeBlock blocks() const;
  /// Whether it has a glyph for a code point from \a start to \a end; false if
  /// the text system cannot tell.
  /// \param start The first code point of the range.
  /// \param end The last code point of the range, inclusive.
  /// \return true if the font has a glyph in `[start, end]`.
  [[nodiscard]] bool includes_block(char32_t start, char32_t end) const;

  /// Adds the font \a face_index of \a file (a collection has several) to the
  /// text system and becomes it, at its size: its family and style are the
  /// file's, and families() lists them. already_exists if a font of that family
  /// and style exists, io_error if the file cannot be read, bad_data if it is
  /// no font, not_supported if the text system cannot add fonts; the font stays
  /// as it was then.
  /// \param file The font file.
  /// \param face_index The font's index in a collection; 0 for a single font
  /// (named as TextSystem's).
  /// \return Nothing on success; ErrorCode::already_exists,
  /// ErrorCode::io_error, ErrorCode::bad_data or ErrorCode::not_supported as
  /// above.
  [[nodiscard]] std::expected<void, Error> load_font(
      const std::filesystem::path& file, std::uint32_t face_index = 0);
  /// As above, from the bytes of a font file; they are copied.
  /// \param data The bytes of a font file; copied.
  /// \param face_index The font's index in a collection; 0 for a single font.
  /// \return Nothing on success; the errors of the other overload, bad_data
  /// for bytes that are no font.
  [[nodiscard]] std::expected<void, Error> load_font(
      std::span<const std::byte> data, std::uint32_t face_index = 0);
  /// Takes the font that load_font() added out of the text system and becomes
  /// the plain font, at its size (Haiku resets the family and style too).
  /// not_found if this font was not loaded or is gone already.
  /// \return Nothing on success; otherwise the error of
  /// TextSystem::remove_font() of the default text system, which leaves the
  /// font unchanged: ErrorCode::not_found as above, ErrorCode::not_supported
  /// for a text system that cannot remove fonts.
  [[nodiscard]] std::expected<void, Error> unload_font();

  /// The text system's font file and the size: what it measures and shapes.
  /// \return The spec, with the spacing and false bold width; the text
  /// system's plain font if it does not have this family and style.
  [[nodiscard]] FontSpec spec() const;

  /// Same family, style, size, spacing and false bold.
  /// \param other The font to compare with.
  /// \return true if all five are equal.
  bool operator==(const Font& other) const = default;

  /// The font families, in the text system's order.
  /// \return The family names, each once.
  [[nodiscard]] static std::vector<std::string> families();
  /// The styles of \a family.
  /// \param family The family's name.
  /// \return The style names; empty for an unknown family.
  [[nodiscard]] static std::vector<std::string> styles(std::string_view family);

 private:
  Font(std::string family, std::string style, float size);

  std::string family_;
  std::string style_;
  float size_;
  FontSpacing spacing_ = FontSpacing::string;
  float false_bold_width_ = 0;
};

}  // namespace ngui::text
