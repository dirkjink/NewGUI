/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief TextSystem: the interface of the text subsystem, and the fonts a look
/// draws with.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::gfx {
class Canvas;
struct Paint;
}  // namespace ngui::gfx

namespace ngui::text {

/// The fonts a look draws with, the counterparts of Haiku's be_plain_font,
/// be_bold_font and be_fixed_font.
enum class FontRole : std::uint8_t {
  plain,  ///< be_plain_font: labels, most controls.
  bold,   ///< be_bold_font: titles, default buttons in some looks.
  fixed   ///< be_fixed_font: monospaced.
};

/// How a face of a font looks, as Haiku's B_*_FACE flags. A text system offers
/// the faces it has fonts for; the bundled fonts have Regular and Bold.
enum class FontFace : std::uint16_t {
  italic = 0x0001,      ///< B_ITALIC_FACE
  underscore = 0x0002,  ///< B_UNDERSCORE_FACE
  negative = 0x0004,    ///< B_NEGATIVE_FACE
  outlined = 0x0008,    ///< B_OUTLINED_FACE
  strikeout = 0x0010,   ///< B_STRIKEOUT_FACE
  bold = 0x0020,        ///< B_BOLD_FACE
  regular = 0x0040,     ///< B_REGULAR_FACE
  condensed = 0x0080,   ///< B_CONDENSED_FACE
  light = 0x0100,       ///< B_LIGHT_FACE
  heavy = 0x0200        ///< B_HEAVY_FACE
};
LIBNGUI_FLAG_ENUM(FontFace)

/// A set of FontFace.
using FontFaceFlags = Flags<FontFace>;

/// A style of a font family that a text system has a font for (Haiku: a
/// font_family with a font_style, its face and B_IS_FIXED).
struct FontFamilyStyle {
  std::string family;  ///< The family, e.g. "Noto Sans".
  std::string style;   ///< The style, e.g. "Bold".
  gfx::FontId font{};  ///< The font file of the style.
  FontFaceFlags face;  ///< How it looks.
  bool fixed{};        ///< Monospaced.
};

/// How the characters of a font are spaced (Haiku's B_CHAR_SPACING ...).
enum class FontSpacing : std::uint8_t {
  /// B_CHAR_SPACING: each character's fractional advance, no kerning and no
  /// ligatures.
  character,
  /// B_STRING_SPACING: as the font shapes the string, with kerning and
  /// ligatures (NewGUI's default; Haiku's is bitmap).
  string,
  /// B_BITMAP_SPACING: advances rounded to whole pixels, no kerning and no
  /// ligatures.
  bitmap,
  /// B_FIXED_SPACING: as bitmap (as in Haiku, which never made it different).
  fixed
};

/// A font file at a size, with its spacing and false bold (Font::spec()): what
/// the text system measures and shapes.
struct FontSpec {
  gfx::FontId font{};  ///< The font file (FontFamilyStyle::font).
  float size{};        ///< In logical pixels.
  /// How the characters are spaced.
  FontSpacing spacing = FontSpacing::string;
  /// How far the glyphs are thickened on each side when drawn, in pixels; the
  /// advances stay.
  float false_bold_width = 0;
};

/// Vertical metrics of a font, as Haiku's font_height.
struct FontHeight {
  float ascent;   ///< Above the baseline.
  float descent;  ///< Below the baseline.
  float leading;  ///< Extra space between lines.
};

/// The boundaries in a text, for TextSystem::boundaries(): a flag
/// at offset i stands for the boundary before byte i.
enum class TextBoundary : std::uint8_t {
  /// A caret may stand here: between user-perceived characters (UAX #29), never
  /// inside a code point.
  grapheme = 1U << 0,
  line = 1U << 1,            ///< A line may begin here (UAX #14).
  mandatory_line = 1U << 2,  ///< A line must begin here: after a line break.
  /// A word, or the run between two words, begins or ends here (UAX #29).
  word = 1U << 3
};
LIBNGUI_FLAG_ENUM(TextBoundary)

/// A set of TextBoundary.
using TextBoundaryFlags = Flags<TextBoundary>;

/// The direction of a run of text.
enum class TextDirection : std::uint8_t {
  left_to_right,  ///< Latin, Greek, Cyrillic, CJK, numbers ...
  right_to_left   ///< Arabic, Hebrew ...
};

/// A stretch of a line in one direction (UAX #9): its byte offsets, in the
/// visual order of the line's runs.
struct DirectionRun {
  std::size_t start = 0;  ///< Offset of its first byte.
  std::size_t end = 0;    ///< Offset after its last byte.
  /// Its direction.
  TextDirection direction = TextDirection::left_to_right;

  /// The same stretch and direction.
  /// \return true if start, end and direction are all equal, false otherwise.
  bool operator==(const DirectionRun&) const = default;
};

/// The order of a paragraph's lines (UAX #9), asked for line by line: what is
/// found once for all of the paragraph is kept here. TextSystem makes it
/// (TextSystem::order_paragraph()).
class LIBNGUI_EXPORT ParagraphOrder {
 public:
  ParagraphOrder() = default;
  virtual ~ParagraphOrder();
  ParagraphOrder(const ParagraphOrder&) = delete;
  ParagraphOrder& operator=(const ParagraphOrder&) = delete;
  ParagraphOrder(ParagraphOrder&&) = delete;
  ParagraphOrder& operator=(ParagraphOrder&&) = delete;

  /// The runs of a line of the paragraph, as TextSystem::visual_runs().
  /// \param start The byte offset of the line's start in the paragraph.
  /// \param end The byte offset after the line's end in the paragraph.
  /// \return The runs, with offsets in the paragraph, in visual order.
  [[nodiscard]] virtual std::vector<DirectionRun> line(
      std::size_t start, std::size_t end) const = 0;
  /// The paragraph's direction, as TextSystem::paragraph_direction().
  /// \return Its direction.
  [[nodiscard]] virtual TextDirection direction() const = 0;
};

/// Where TextSystem::truncate() cuts, as Haiku's B_TRUNCATE_* modes.
enum class TruncationMode : std::uint8_t {
  end,        ///< B_TRUNCATE_END: "Long te…"
  beginning,  ///< B_TRUNCATE_BEGINNING: "…ong text"
  middle      ///< B_TRUNCATE_MIDDLE: "Lon…ext"
};

/// Code points from first to last, both included.
struct CodePointRange {
  char32_t first;  ///< The first code point.
  char32_t last;   ///< The last code point.
};

/// A font file of a text system, for the backends that draw its glyph runs: a
/// backend makes its own font from the same file (specification 13.4,
/// Backend::add_font()). Window hands the fonts of TextSystem::get_default() to
/// its backend before the first frame.
struct FontFile {
  gfx::FontId id{};  ///< The font of the glyph runs.
  FontRole role{};   ///< The role it serves.
  /// The font file; valid as long as the text system.
  std::span<const std::byte> data;
  /// The face in a collection (.ttc), 0 otherwise; the upper 16 bits are the
  /// named instance of a variable font, from 1, 0 for the default one.
  std::uint32_t face_index = 0;
};

/// A stretch of the glyphs of a ShapedText in one font.
struct ShapedFontRun {
  gfx::FontId font = 0;  ///< The font of the stretch.
  /// The glyph after it; it begins where the stretch before it ends.
  std::size_t end = 0;
};

/// Shaped text that owns its glyphs, positions, text and clusters; runs() views
/// it as the GlyphRuns the Canvas draws, one per font, and draw() draws them.
/// Characters the font asked for does not have come in the fonts of a fallback.
/// The glyphs are in visual order, left to right; in right-to-left
/// parts the clusters decrease.
struct LIBNGUI_EXPORT ShapedText {
  /// The font asked for; the glyphs are in it unless #font_runs says otherwise.
  gfx::FontId font = 0;
  float size_px = 0;  ///< Font size in logical pixels.
  /// Glyph indices of the font file.
  std::vector<std::uint32_t> glyphs;
  /// Baseline position of each glyph, relative to the origin.
  std::vector<gfx::Point> positions;
  /// The shaped text, UTF-8 (std::string, as all text the API takes).
  std::string text;
  /// Per glyph the byte offset of its cluster in #text.
  std::vector<std::uint32_t> clusters;
  /// Width of the whole text.
  float advance = 0;
  /// The fonts of the glyphs, in order, if not all are in #font; empty if they
  /// are.
  std::vector<ShapedFontRun> font_runs;
  /// FontSpec::false_bold_width of the font shaped in (shape(), shape_run());
  /// the runs draw with it.
  float false_bold_width = 0;

  /// Views of this text as GlyphRuns, one per stretch in a font (none without
  /// glyphs); valid as long as this object is not changed. Clusters stay
  /// offsets in the whole #text.
  /// \return The runs, pointing into this object's glyphs, positions, text and
  /// clusters; empty if there are no glyphs.
  [[nodiscard]] std::vector<gfx::GlyphRun> runs() const;
  /// Draws all runs at \a origin (the start of the baseline).
  /// \param canvas The canvas to draw on.
  /// \param origin The start of the baseline, in the canvas's coordinates.
  /// \param paint How to fill the glyphs.
  void draw(gfx::Canvas& canvas, gfx::Point origin,
            const gfx::Paint& paint) const;
  /// The font of glyph \a glyph.
  /// \param glyph The index of the glyph in #glyphs, from 0.
  /// \return Its font: the one of its stretch in #font_runs, otherwise #font
  /// (also for an index past the last stretch).
  [[nodiscard]] gfx::FontId font_of(std::size_t glyph) const;
};

/// What a look needs from the text subsystem (specification 10 and 18.3):
/// metrics, widths, truncation, and shaping into glyph runs. Shaping, BiDi,
/// kerning and line breaking all happen behind this interface; a look and the
/// Canvas never see code points.
///
/// Implemented by the text subsystem, FontTextSystem (whose block names the
/// libraries it uses), and, for deterministic tests, by a test implementation
/// with fixed metrics.
/// Thread-safe: several window threads use it at once. That is what `const`
/// means here: get_default() hands out a `const TextSystem&`, and every member
/// may be called through it from any thread. add_font() and remove_font() are
/// `const` for that reason, although they change what styles() returns.
///
/// An application may implement it too. Its answers are then the program's
/// own code, not data from outside, and are used as they are documented here.
/// Where TextLayout and caret_positions() index them, an answer of another
/// shape cannot make them read outside it: boundaries() of another length is
/// cut or filled with offsets that are no boundary, visual_runs() outside the
/// line are not used, and glyphs without a cluster or a position each are
/// measured instead.
class LIBNGUI_EXPORT TextSystem {
 public:
  TextSystem() = default;
  virtual ~TextSystem() = default;
  TextSystem(const TextSystem&) = delete;
  TextSystem& operator=(const TextSystem&) = delete;
  TextSystem(TextSystem&&) = delete;
  TextSystem& operator=(TextSystem&&) = delete;

  /// Size of the font in logical pixels, as Font::size().
  /// \param role The font's role.
  /// \return The size, in logical pixels.
  [[nodiscard]] virtual float font_size(FontRole role) const = 0;
  /// Vertical metrics, as Font::height().
  /// \param role The font's role.
  /// \return Ascent, descent and leading, in logical pixels.
  [[nodiscard]] virtual FontHeight height(FontRole role) const = 0;
  /// Width of \a text (UTF-8), as Font::string_width().
  /// \param text The text, UTF-8.
  /// \param role The font's role.
  /// \return The width, in logical pixels; 0 for an empty text.
  [[nodiscard]] virtual float string_width(std::string_view text,
                                           FontRole role) const = 0;
  /// \a text shortened with an ellipsis so that it fits \a width, as
  /// Font::truncate_string().
  /// \param text The text, UTF-8.
  /// \param width The width to fit, in logical pixels.
  /// \param mode Where the ellipsis goes.
  /// \param role The font's role.
  /// \return The shortened text, UTF-8.
  [[nodiscard]] virtual std::string truncate(std::string_view text, float width,
                                             TruncationMode mode,
                                             FontRole role) const = 0;
  /// \a text shaped into glyphs, positions relative to the start of the
  /// baseline.
  /// \param text The text, UTF-8.
  /// \param role The font's role.
  /// \return The shaped text, in logical pixels; without glyphs if the text
  /// system shapes nothing (the placeholder).
  [[nodiscard]] virtual ShapedText shape(std::string_view text,
                                         FontRole role) const = 0;
  /// The boundaries of \a text (UTF-8): text.size() + 1 flags, the first and
  /// last with grapheme and word. By default simple rules: a grapheme per code
  /// point, lines after spaces and tabs, mandatory after "\n", words of ASCII
  /// letters, digits, "_" and non-ASCII characters. The text subsystem follows
  /// Unicode (UAX #14 and #29, libunibreak).
  /// \param text The text, UTF-8.
  /// \return text.size() + 1 sets of flags, one per byte offset; the one at i
  /// is the boundary before byte i.
  [[nodiscard]] virtual std::vector<TextBoundaryFlags> boundaries(
      std::string_view text) const;
  /// The x of a caret before each byte of \a text and after it (text.size() + 1
  /// values), relative to the start, left to right: from the clusters of
  /// shape(), shared evenly by the code points of a cluster; without clusters
  /// from string_width() of each beginning. A byte inside a code point has the
  /// value of its start.
  /// \param text The text, UTF-8.
  /// \param role The font's role.
  /// \return text.size() + 1 x positions, in logical pixels.
  [[nodiscard]] std::vector<float> caret_positions(std::string_view text,
                                                   FontRole role) const;
  /// The families and styles it has fonts for, as Haiku's get_font_family() and
  /// get_font_style(). By default the three roles: "Default" (Regular, font 1;
  /// Bold, font 2) and "Default Mono" (Regular, font 3).
  /// \return The families and styles; empty if it has none.
  [[nodiscard]] virtual std::vector<FontFamilyStyle> styles() const;
  /// The style \a style of \a family, if it has a font for it; by default from
  /// styles(). For Font, which looks its font up for every measurement.
  /// \param family The family, e.g. "Noto Sans"; compared exactly.
  /// \param style The style, e.g. "Bold"; compared exactly.
  /// \return The style; std::nullopt if it has no font for it.
  [[nodiscard]] virtual std::optional<FontFamilyStyle> style(
      std::string_view family, std::string_view style) const;
  /// The family and style of \a font; by default from styles(). For
  /// Font::of_role(), which every view asks for its font.
  /// \param font The font's id.
  /// \return Its entry in styles(); std::nullopt if it has none.
  [[nodiscard]] virtual std::optional<FontFamilyStyle> style_of(
      gfx::FontId font) const;
  /// The font of \a role at its size. By default font 1, 2 or 3 at font_size().
  /// \param role The font's role.
  /// \return The font file of \a role at font_size(), with string spacing and
  /// no false bold.
  [[nodiscard]] virtual FontSpec role_font(FontRole role) const;
  /// Vertical metrics of \a font (do_height()).
  /// \param font The font at its size.
  /// \return Ascent, descent and leading, in logical pixels.
  [[nodiscard]] FontHeight height(const FontSpec& font) const;
  /// Width of \a text in \a font (do_string_width()).
  /// \param text The text, UTF-8.
  /// \param font The font at its size.
  /// \return The width, in logical pixels; 0 for an empty text.
  [[nodiscard]] float string_width(std::string_view text,
                                   const FontSpec& font) const;
  /// truncate() in \a font (do_truncate()).
  /// \param text The text, UTF-8.
  /// \param width The width to fit, in logical pixels.
  /// \param mode Where the ellipsis goes.
  /// \param font The font at its size.
  /// \return The shortened text, UTF-8.
  [[nodiscard]] std::string truncate(std::string_view text, float width,
                                     TruncationMode mode,
                                     const FontSpec& font) const;
  /// \a text shaped in \a font (do_shape()).
  /// \param text The text, UTF-8.
  /// \param font The font at its size; its false bold goes into the result.
  /// \return The shaped text, in logical pixels.
  [[nodiscard]] ShapedText shape(std::string_view text,
                                 const FontSpec& font) const;
  /// caret_positions() in \a font.
  /// \param text The text, UTF-8.
  /// \param font The font at its size.
  /// \return text.size() + 1 x positions, in logical pixels.
  [[nodiscard]] std::vector<float> caret_positions(std::string_view text,
                                                   const FontSpec& font) const;
  /// The box every glyph of \a font fits in, at its size, the origin on the
  /// baseline, y down (do_font_bounds()).
  /// \param font The font at its size.
  /// \return The box, in logical pixels relative to the origin on the baseline
  /// (top negative).
  [[nodiscard]] gfx::Rect font_bounds(const FontSpec& font) const;

  /// \a text shaped as one run in \a direction, without the bidirectional
  /// algorithm (do_shape_run()): for a layout that orders its runs itself. The
  /// glyphs are in visual order, left to right; a right-to-left run's clusters
  /// decrease.
  /// \param text The run, UTF-8.
  /// \param font The font at its size; its false bold goes into the result.
  /// \param direction The run's direction.
  /// \return The shaped run, in logical pixels.
  [[nodiscard]] ShapedText shape_run(std::string_view text,
                                     const FontSpec& font,
                                     TextDirection direction) const;
  /// caret_positions() of the run shape_run() gives: x relative to the run's
  /// left edge. A caret before a character of a right-to-left run stands at its
  /// right edge, so the first value is the run's width and the last 0.
  /// \param text The run, UTF-8.
  /// \param font The font at its size.
  /// \param direction The run's direction.
  /// \return text.size() + 1 x positions, in logical pixels from the run's left
  /// edge.
  [[nodiscard]] std::vector<float> caret_positions(
      std::string_view text, const FontSpec& font,
      TextDirection direction) const;
  /// The runs of the line from \a line_start to \a line_end of \a paragraph
  /// (offsets in it), in visual order (UAX #9 with rule L1 and L2). By default
  /// one left-to-right run; the text subsystem follows Unicode with SheenBidi,
  /// the paragraph's direction from its first strong character.
  /// \param paragraph The paragraph, UTF-8. The information separators U+001C
  /// to U+001E inside it do not end it (a TextLayout ends a paragraph only
  /// where a line must end); the text subsystem orders them as U+001F, a
  /// segment separator.
  /// \param line_start The byte offset of the line's start in \a paragraph.
  /// \param line_end The byte offset after the line's end in \a paragraph.
  /// \return The runs, with offsets in \a paragraph, in visual order; by
  /// default the one run from \a line_start to \a line_end.
  [[nodiscard]] virtual std::vector<DirectionRun> visual_runs(
      std::string_view paragraph, std::size_t line_start,
      std::size_t line_end) const;
  /// The direction of \a paragraph: that of its first strong character (UAX #9,
  /// rules P2 and P3), left to right without one. By default left to right.
  /// \param paragraph The paragraph, UTF-8.
  /// \return Its direction.
  [[nodiscard]] virtual TextDirection paragraph_direction(
      std::string_view paragraph) const;
  /// The order of \a paragraph for all of its lines, which a TextLayout asks
  /// for once: visual_runs() is given the whole paragraph again for each line.
  /// By default it asks visual_runs() and paragraph_direction(); the text
  /// subsystem analyzes the paragraph once.
  /// \param paragraph The paragraph, UTF-8, as for visual_runs(). It and the
  /// text system must outlive the result.
  /// \return The order. A TextLayout takes nullptr for one left-to-right run.
  [[nodiscard]] virtual std::unique_ptr<ParagraphOrder> order_paragraph(
      std::string_view paragraph) const;
  /// The outline of \a glyph of \a font at \a size_px, in logical pixels from
  /// the glyph's origin on the baseline, y down (specification 19.3: glyphs as
  /// paths in the SVG export); an empty path for a glyph without one (a space).
  /// nullopt for an unknown font or glyph, and by default.
  /// \param font The font file.
  /// \param glyph The glyph index in the font file.
  /// \param size_px The font size, in logical pixels.
  /// \return The outline; std::nullopt as described above.
  [[nodiscard]] virtual std::optional<gfx::Path> glyph_outline(
      gfx::FontId font, std::uint32_t glyph, float size_px) const;
  /// The font files of the glyph runs of shape(), for the backends; none by
  /// default, for text systems whose runs are not drawn (the placeholder, test
  /// doubles). A text system may load fonts while shaping (a fallback); it only
  /// appends them, so a caller that has handed the first n to a backend hands
  /// the rest.
  /// \return The font files in the order they were loaded; empty by default.
  [[nodiscard]] virtual std::vector<FontFile> fonts() const;
  /// The code points \a font has a glyph for (its cmap), ascending; for
  /// Font::blocks() and includes_block(). nullopt if the text system cannot
  /// tell, by default.
  /// \param font The font file.
  /// \return The ranges, ascending; std::nullopt if the text system cannot
  /// tell.
  [[nodiscard]] virtual std::optional<std::vector<CodePointRange>> code_points(
      gfx::FontId font) const;
  /// Adds the font \a face_index of \a file (a collection has several) for the
  /// process (Haiku's BFont::LoadFont(); Font::load_font() comes here): its
  /// family and style from its name table, now in styles(). already_exists if
  /// a font of that family and style exists, io_error if the file cannot be
  /// read, bad_data if it is no font; not_supported by default.
  /// \param file The font file.
  /// \param face_index The font in a collection, from 0; 0 for a single font.
  /// \return The family and style added; or the errors named above.
  [[nodiscard]] virtual std::expected<FontFamilyStyle, Error> add_font(
      const std::filesystem::path& file, std::uint32_t face_index = 0) const;
  /// As above, from the bytes of a font file (copied).
  /// \param data The bytes of the font file; copied.
  /// \param face_index The font in a collection, from 0; 0 for a single font.
  /// \return The family and style added; or the errors named above.
  [[nodiscard]] virtual std::expected<FontFamilyStyle, Error> add_font(
      std::span<const std::byte> data, std::uint32_t face_index = 0) const;
  /// Takes a font that add_font() added out of styles() (Haiku's
  /// BFont::UnloadFont()); the file stays loaded, since glyph runs and backends
  /// may still draw it. not_found for any other font; not_supported by default.
  /// \param family The family of the font add_font() added.
  /// \param style Its style.
  /// \return Nothing once the font is out of styles(); ErrorCode::not_found or
  /// ErrorCode::not_supported as named above.
  [[nodiscard]] virtual std::expected<void, Error> remove_font(
      std::string_view family, std::string_view style) const;

  /// The text system of the process: the one the application installed with
  /// set_default(), otherwise the placeholder. The placeholder is what a
  /// process has that installs none (and what it has again after
  /// set_default(nullptr)): it measures a 12 px font approximately (0.6 em per
  /// character, ascent 0.75 em, descent 0.25 em) and shapes nothing, so such a
  /// process lays its views out but draws no text. Thread-safe.
  /// \return The default text system. The placeholder lives as long as the
  /// process; an installed one is owned by whoever installed it and lives as
  /// set_default() says. The reference is not kept valid by this call: a
  /// thread that holds it is not told when set_default() replaces the default.
  [[nodiscard]] static const TextSystem& get_default();
  /// Installs \a text as the default of the process; nullptr restores the
  /// placeholder. The application installs its text system once, before it
  /// creates windows and before Application::run(), and takes it out
  /// (nullptr) after run() has returned and before it destroys the object. In
  /// between every window thread measures, lays out and draws with it, and
  /// the windows' backends draw with the font files it handed them, so the
  /// object must live until no looper measures or draws any more: until the
  /// application has run. The call itself is thread-safe, but it does not
  /// reach what exists: views keep the sizes and the shaped text of the old
  /// default, and a thread in the middle of a call still uses it. Replace the
  /// default only while no window measures or draws (as the layout lint does
  /// between its configurations).
  /// \param text The new default, not owned; nullptr for the placeholder.
  static void set_default(const TextSystem* text);

  /// Told about each text a view cut to fit (the layout lint, specification
  /// 20.6): the text and what is shown of it.
  using TruncationObserver =
      std::function<void(std::string_view text, std::string_view shown)>;

  /// Observes the cuts on the calling thread (a window's); nullptr ends it.
  /// The observer may call this function from inside its call, to end the
  /// observation or to hand it to another observer.
  /// \param observer Called with each text and its shown part; an empty
  /// function ends the observation.
  static void set_truncation_observer(TruncationObserver observer);
  /// Tells the observer of the calling thread, if \a shown differs from
  /// \a text; called where views cut their labels (Label, StatusBar, MenuItem,
  /// Font::truncate_string()).
  /// \param text The whole text.
  /// \param shown What is shown of it.
  static void report_truncation(std::string_view text, std::string_view shown);

 protected:
  /// height() of a FontSpec. By default the metrics of the role of its font
  /// file, scaled to its size.
  /// \param font The font at its size.
  /// \return Ascent, descent and leading, in logical pixels.
  [[nodiscard]] virtual FontHeight do_height(const FontSpec& font) const;
  /// string_width() in a FontSpec; by default scaled from the role.
  /// \param text The text, UTF-8.
  /// \param font The font at its size.
  /// \return The width, in logical pixels.
  [[nodiscard]] virtual float do_string_width(std::string_view text,
                                              const FontSpec& font) const;
  /// truncate() in a FontSpec; by default by the role with the width scaled.
  /// \param text The text, UTF-8.
  /// \param width The width to fit, in logical pixels.
  /// \param mode Where the ellipsis goes.
  /// \param font The font at its size.
  /// \return The shortened text, UTF-8.
  [[nodiscard]] virtual std::string do_truncate(std::string_view text,
                                                float width,
                                                TruncationMode mode,
                                                const FontSpec& font) const;
  /// shape() in a FontSpec; by default the role's run, scaled.
  /// \param text The text, UTF-8.
  /// \param font The font at its size.
  /// \return The shaped text, in logical pixels; shape() adds the false bold.
  [[nodiscard]] virtual ShapedText do_shape(std::string_view text,
                                            const FontSpec& font) const;
  /// shape_run(); by default do_shape(), which is left to right in the
  /// defaults.
  /// \param text The run, UTF-8.
  /// \param font The font at its size.
  /// \param direction The run's direction; ignored by default.
  /// \return The shaped run, in logical pixels; shape_run() adds the false
  /// bold.
  [[nodiscard]] virtual ShapedText do_shape_run(std::string_view text,
                                                const FontSpec& font,
                                                TextDirection direction) const;
  /// font_bounds(); by default one em wide, from the ascent to the descent of
  /// do_height().
  /// \param font The font at its size.
  /// \return The box, in logical pixels relative to the origin on the baseline.
  [[nodiscard]] virtual gfx::Rect do_font_bounds(const FontSpec& font) const;
  /// The role of font 1, 2 or 3 (others: plain), for the defaults.
  /// \param font The font file.
  /// \return bold for font 2, fixed for font 3, plain for any other.
  [[nodiscard]] static FontRole role_of(gfx::FontId font);

 private:
  // shapes a piece once and takes both its glyphs and its carets
  friend class TextLayout;

  [[nodiscard]] std::vector<float> carets_of(std::string_view text,
                                             const ShapedText& shaped,
                                             bool right_to_left,
                                             const FontSpec& font) const;
};

}  // namespace ngui::text
