/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief FontTextSystem: the text subsystem with fonts, shaping and line
/// breaks.

#include <libngui/error.hpp>
#include <libngui/export_text.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/text_system.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::text {

/// The text subsystem (library ngui_text): fonts,
/// shaping with HarfBuzz, line, word and grapheme boundaries with libunibreak,
/// metrics and truncation, without hinting (specification 13.4).
///
/// create_bundled() uses the six fonts that are embedded into the library
/// (data/fonts/), FontId 1 to 6 as styles() lists them: Noto Sans and Noto
/// Sans Bold for the plain and bold roles, Noto Sans Mono for the fixed one
/// (SIL Open Font License 1.1), the system font of Haiku; and Liberation Sans,
/// Liberation Sans Bold and Liberation Mono, which a look may name for its
/// roles (LookInfo::fonts; the BeOS look does). They give the same metrics on
/// every system, so layouts and tests do not depend on the machine
/// (specification 20.3).
///
/// Fallback: characters a font does not have come in another font,
/// a grapheme cluster (UAX #29) at a time: first in the other bundled fonts
/// (Noto Sans Mono has arrows and symbols that Noto Sans lacks), then in the
/// font a FontSource finds, which is loaded on first use and gets the next free
/// FontId (7, 8, ...). Without a font for it, a character stays in its font, as
/// its "missing" glyph. A shaped text then has several runs
/// (ShapedText::font_runs); fonts() grows by the loaded fonts.
///
/// Metrics as Haiku's BFont: height() from the font's ascender, descender and
/// line gap; string_width() is the advance of the shaped text, kerning
/// included; truncate() is Haiku's truncate_string() with the advances of the
/// single characters (escapements), each in the font it comes in. Thread-safe:
/// fonts are only added, and a loaded font is not changed.
class LIBNGUI_TEXT_EXPORT FontTextSystem final : public TextSystem {
 public:
  /// The size of all roles by default, in logical pixels: Haiku's 12.
  static constexpr float default_size = 12;

  /// The text system with the bundled fonts at \a size, without fonts of the
  /// system; invalid_argument for a size that is not positive and finite,
  /// bad_data if a font cannot be read.
  /// \param size The size of all roles, in logical pixels.
  /// \return The text system, owned by the caller; ErrorCode::invalid_argument
  /// or ErrorCode::bad_data as above.
  [[nodiscard]] static std::expected<std::unique_ptr<FontTextSystem>, Error>
  create_bundled(float size = default_size);
  /// create_bundled() with the fallback fonts \a fonts finds (none if nullptr).
  /// \param fonts Finds fallback fonts in the system, taken over; nullptr for
  /// none.
  /// \param size The size of all roles, in logical pixels.
  /// \return The text system, owned by the caller; ErrorCode::invalid_argument
  /// for a size that is not positive and finite, ErrorCode::bad_data if a
  /// bundled font cannot be read.
  [[nodiscard]] static std::expected<std::unique_ptr<FontTextSystem>, Error>
  create(std::unique_ptr<FontSource> fonts, float size = default_size);
  /// Frees the fonts.
  ~FontTextSystem() override;
  FontTextSystem(const FontTextSystem&) = delete;
  FontTextSystem& operator=(const FontTextSystem&) = delete;
  FontTextSystem(FontTextSystem&&) = delete;
  FontTextSystem& operator=(FontTextSystem&&) = delete;

  /// The size of \a role.
  /// \param role The font's role.
  /// \return The size, in logical pixels: the size the system was made with.
  [[nodiscard]] float font_size(FontRole role) const override;
  /// Ascent, descent and leading at that size.
  /// \param role The font's role.
  /// \return Ascent, descent and leading, in logical pixels.
  [[nodiscard]] FontHeight height(FontRole role) const override;
  /// The advance of \a text shaped.
  /// \param text The text, UTF-8.
  /// \param role The font's role.
  /// \return The width, in logical pixels, kerning included.
  [[nodiscard]] float string_width(std::string_view text,
                                   FontRole role) const override;
  /// Haiku's truncation with "…".
  /// \param text The text, UTF-8.
  /// \param width The width to fit, in logical pixels.
  /// \param mode Where the ellipsis goes.
  /// \param role The font's role.
  /// \return The shortened text, UTF-8.
  [[nodiscard]] std::string truncate(std::string_view text, float width,
                                     TruncationMode mode,
                                     FontRole role) const override;
  /// Glyphs, positions and clusters (byte offsets in \a text) of \a text, in
  /// left-to-right order.
  /// \param text The text, UTF-8.
  /// \param role The font's role.
  /// \return The shaped text, in logical pixels, in one run per font used.
  [[nodiscard]] ShapedText shape(std::string_view text,
                                 FontRole role) const override;
  /// Unicode's boundaries (libunibreak): lines after UAX #14, graphemes and
  /// words after UAX #29; malformed UTF-8 is broken at each code point start.
  /// \param text The text, UTF-8.
  /// \return text.size() + 1 sets of flags, one per byte offset; the one at i
  /// is the boundary before byte i.
  [[nodiscard]] std::vector<TextBoundaryFlags> boundaries(
      std::string_view text) const override;

  /// UAX #9 with SheenBidi; one left-to-right run if the paragraph has no
  /// right-to-left characters. U+001C to U+001E inside the paragraph do not
  /// end it: they are ordered as U+001F, a segment separator.
  /// \param paragraph The paragraph, UTF-8.
  /// \param line_start The byte offset of the line's start in \a paragraph.
  /// \param line_end The byte offset after the line's end in \a paragraph.
  /// \return The runs, with offsets in \a paragraph, in visual order.
  [[nodiscard]] std::vector<DirectionRun> visual_runs(
      std::string_view paragraph, std::size_t line_start,
      std::size_t line_end) const override;
  /// UAX #9, rules P2 and P3, with SheenBidi; U+001C to U+001E do not end the
  /// paragraph, as for visual_runs().
  /// \param paragraph The paragraph, UTF-8.
  /// \return The direction of its first strong character; left to right
  /// without one.
  [[nodiscard]] TextDirection paragraph_direction(
      std::string_view paragraph) const override;
  /// visual_runs() and paragraph_direction() for all lines of \a paragraph,
  /// which SheenBidi analyzes once.
  /// \param paragraph The paragraph, UTF-8; it must outlive the result.
  /// \return The order of its lines, never nullptr.
  [[nodiscard]] std::unique_ptr<ParagraphOrder> order_paragraph(
      std::string_view paragraph) const override;

  /// "Noto Sans" Regular (font 1) and Bold (font 2), "Noto Sans Mono" Regular
  /// (font 3), "Liberation Sans" Regular (font 4) and Bold (font 5),
  /// "Liberation Mono" Regular (font 6), then the system's.
  /// \return The families and styles, the bundled ones first.
  [[nodiscard]] std::vector<FontFamilyStyle> styles() const override;
  /// The style from styles(), looked up by name.
  /// \param family The family, e.g. "Noto Sans"; compared exactly.
  /// \param style The style, e.g. "Bold"; compared exactly.
  /// \return The style; std::nullopt if it has no font for it.
  [[nodiscard]] std::optional<FontFamilyStyle> style(
      std::string_view family, std::string_view style) const override;
  /// The style from styles() with \a font, found without copying the list.
  /// \param font The font's id.
  /// \return Its entry in styles(); std::nullopt if it has none.
  [[nodiscard]] std::optional<FontFamilyStyle> style_of(
      gfx::FontId font) const override;
  /// The current look's font of \a role if it names a bundled one
  /// (LookInfo::fonts; the BeOS look's are Liberation Sans, Bold and Mono,
  /// fonts 4 to 6), else font 1, 2 or 3 (Noto); at the size of the text system.
  /// What a Liberation font lacks comes from Noto (its role's first), then from
  /// the system's fonts.
  /// \param role The font's role.
  /// \return The font of \a role at the text system's size.
  [[nodiscard]] FontSpec role_font(FontRole role) const override;
  /// The glyph's outline from HarfBuzz (hb_font_draw_glyph()), quadratic curves
  /// as cubic ones.
  /// \param id The font file.
  /// \param glyph The glyph index in the font file.
  /// \param size_px The font size, in logical pixels.
  /// \return The outline, in logical pixels from the glyph's origin, y down;
  /// std::nullopt for an unknown font or glyph.
  [[nodiscard]] std::optional<gfx::Path> glyph_outline(
      gfx::FontId id, std::uint32_t glyph, float size_px) const override;
  /// The six bundled fonts, ids 1 to 6, then the fonts loaded so far
  /// (fallbacks and add_font()'s), in the order they were loaded.
  /// \return The font files, the bundled ones first.
  [[nodiscard]] std::vector<FontFile> fonts() const override;
  /// From the font's cmap; std::nullopt for an unknown font, which it cannot
  /// tell (NewGUI: the plain font's were given).
  /// \param font The font file.
  /// \return The ranges of code points with a glyph, ascending.
  [[nodiscard]] std::optional<std::vector<CodePointRange>> code_points(
      gfx::FontId font) const override;
  [[nodiscard]] std::expected<FontFamilyStyle, Error> add_font(
      const std::filesystem::path& file,
      std::uint32_t face_index = 0) const override;
  [[nodiscard]] std::expected<FontFamilyStyle, Error> add_font(
      std::span<const std::byte> data,
      std::uint32_t face_index = 0) const override;
  /// Takes a font that add_font() added out of styles(); its file stays
  /// loaded. not_found for any other font.
  /// \param family The family of the font add_font() added.
  /// \param style Its style.
  /// \return Nothing once the font is out of styles(); ErrorCode::not_found
  /// for a bundled font or one that was not added.
  [[nodiscard]] std::expected<void, Error> remove_font(
      std::string_view family, std::string_view style) const override;

  using TextSystem::height;
  using TextSystem::shape;
  using TextSystem::string_width;
  using TextSystem::truncate;

 protected:
  /// The font's ascender, descender and line gap at the size.
  /// \param spec The font at its size.
  /// \return Ascent, descent and leading, in logical pixels.
  [[nodiscard]] FontHeight do_height(const FontSpec& spec) const override;
  /// The advance of \a text shaped.
  /// \param text The text, UTF-8.
  /// \param spec The font at its size.
  /// \return The width, in logical pixels.
  [[nodiscard]] float do_string_width(std::string_view text,
                                      const FontSpec& spec) const override;
  /// Haiku's truncation with "…".
  /// \param text The text, UTF-8.
  /// \param width The width to fit, in logical pixels.
  /// \param mode Where the ellipsis goes.
  /// \param spec The font at its size.
  /// \return The shortened text, UTF-8.
  [[nodiscard]] std::string do_truncate(std::string_view text, float width,
                                        TruncationMode mode,
                                        const FontSpec& spec) const override;
  /// Glyphs, positions and clusters at the size, in visual order: each
  /// paragraph's runs reordered by the bidirectional algorithm (UAX #9),
  /// right-to-left runs shaped right to left.
  /// \param text The text, UTF-8.
  /// \param spec The font at its size.
  /// \return The shaped text, in logical pixels.
  [[nodiscard]] ShapedText do_shape(std::string_view text,
                                    const FontSpec& spec) const override;
  /// One run in \a direction.
  /// \param text The run, UTF-8.
  /// \param spec The font at its size.
  /// \param direction The run's direction.
  /// \return The shaped run, in logical pixels.
  [[nodiscard]] ShapedText do_shape_run(std::string_view text,
                                        const FontSpec& spec,
                                        TextDirection direction) const override;
  /// The font's box from its "head" table.
  /// \param spec The font at its size.
  /// \return The box, in logical pixels relative to the origin on the
  /// baseline.
  [[nodiscard]] gfx::Rect do_font_bounds(const FontSpec& spec) const override;

 private:
  struct Font;

  FontTextSystem();

  [[nodiscard]] const Font& font(gfx::FontId id) const;
  // The font \a id, loaded if the source listed it; nullptr if unknown or
  // unreadable.
  [[nodiscard]] const Font* find_font(gfx::FontId id) const;
  [[nodiscard]] const Font* font_for(const Font& primary,
                                     std::span<const char32_t> cluster) const;
  [[nodiscard]] const Font* source_font(const Font& primary,
                                        char32_t code_point) const;
  struct Known;

  [[nodiscard]] std::expected<FontFamilyStyle, Error> add(
      std::unique_ptr<Font> font) const;
  [[nodiscard]] const Font* load(const FontLocation& location) const;
  [[nodiscard]] Known& known_locked(const FontLocation& location) const;
  [[nodiscard]] const Font* load_locked(Known& known) const;
  void list_locked(std::vector<SourceFont> listed) const;
  [[nodiscard]] std::vector<std::pair<std::size_t, const Font*>> itemize(
      std::string_view text, const Font& primary) const;
  void shape_range(ShapedText* shaped, std::vector<ShapedFontRun>* fonts,
                   std::string_view text, const DirectionRun& run,
                   const Font& primary, float* pen, FontSpacing spacing) const;
  static void set_font_runs(ShapedText* shaped,
                            std::vector<ShapedFontRun> fonts);

  mutable std::mutex lock_;
  // guarded by lock_; only appended
  mutable std::vector<std::unique_ptr<Font>> fonts_;
  // what the source found, 0 for nothing
  mutable std::map<std::pair<gfx::FontId, char32_t>, gfx::FontId> fallbacks_;
  // the fonts of the source, by location
  mutable std::vector<std::unique_ptr<Known>> known_;
  // the first after the bundled fonts, which are 1 to 6 (create() checks it)
  mutable gfx::FontId next_id_ = 7;
  // the bundled and the source's fonts, once listed
  mutable std::vector<FontFamilyStyle> styles_;
  mutable std::map<std::pair<std::string, std::string>, std::size_t>
      style_index_;
  mutable bool listed_ = false;
  // add_font()'s fonts still in styles_
  mutable std::vector<gfx::FontId> added_;
  std::unique_ptr<FontSource> source_;
  float size_ = default_size;
};

}  // namespace ngui::text
