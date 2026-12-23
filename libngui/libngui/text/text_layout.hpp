/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief TextLayout: text broken into lines and shaped into glyph runs.

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/text/text_system.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::gfx {
class Canvas;
}  // namespace ngui::gfx

namespace ngui::text {

/// A part of a TextLayout's text in one font and color: from its start to the
/// next run's start.
struct TextStyleRun {
  std::size_t start{};  ///< Byte offset where the run begins.
  FontSpec font;        ///< Its font at its size.
  /// Its color; none: the color draw() is given.
  std::optional<gfx::Color> color = std::nullopt;
};

/// How a TextLayout lays its text out.
struct TextLayoutOptions {
  /// The width of the text rectangle in pixels: the lines wrap within it (with
  /// #wrap), and #alignment places them in it.
  float width = 0;
  /// Whether lines wrap at #width (Haiku's SetWordWrap()); otherwise only after
  /// line breaks.
  bool wrap = true;
  /// The distance of tab stops (Haiku's SetTabWidth()).
  float tab_width = 28;
  /// left, center or right (Haiku's SetAlignment()).
  layout::HorizontalAlignment alignment = layout::HorizontalAlignment::left;
  /// Whether each character (code point) is measured and drawn as a bullet "•"
  /// (Haiku's password mode, BTextView::HideTyping()). Offsets stay those of
  /// the text; a caret stands between characters, and no other boundary (words,
  /// line breaks, right to left) tells what they are: a word is the whole text,
  /// and lines only wrap where they must.
  bool hide_text = false;
  /// With a function: asked at each caret position inside the text (not at
  /// mandatory breaks) whether a line may begin there, with UAX #14's answer as
  /// \a proposed; its answer counts instead (TextView::can_end_line()). Not
  /// with #hide_text.
  std::function<bool(std::size_t offset, bool proposed)> line_breaks = nullptr;
};

/// Text laid out in lines: where the lines break, where a caret
/// stands, which offset a point hits, where the caret moves; the ground of
/// TextView. Coordinates are relative to the top left corner of the text
/// rectangle; offsets are byte offsets into the UTF-8 text.
///
/// The lines follow Haiku's BTextView (_FindLineBreak()): a line ends at a line
/// break opportunity of TextSystem::boundaries() whose text reaches the width,
/// white space at the end hangs over, a word wider than a line is broken
/// between graphemes, and a line break ends a line. The next line begins at
/// ceil(top + ascent + descent) + 1, the descent with the leading; text ending
/// with a line break has an empty last line.
///
/// NewGUI: the boundaries come from the text system (Unicode's rules in the
/// text subsystem, Haiku: its own character classes), tab stops count from the
/// line's start (Haiku: from each measured piece), and the widths from shaping
/// each line. A line is drawn in the visual order of its runs (UAX #9):
/// each paragraph (up to a line feed, a carriage return, CR LF, NEL or
/// U+2029 after which a line must end; not up to U+001C to U+001E, after which
/// none does) takes the direction of its first strong character, right-to-left
/// runs are shaped right to left; the separator has no width, and the caret
/// before it stands after the paragraph's text. The alignment stays absolute,
/// as in Haiku (left is left). In a line with right-to-left runs the caret
/// before a character stands at its leading edge (the right one right to left);
/// where two directions meet, at the edge of the character in the paragraph's
/// direction (the "strong" caret), and after the line's text at its end in that
/// direction. caret_left() and caret_right() move over the grapheme left or
/// right on the screen, offset_at() hits the nearer edge of a grapheme, and
/// selection_rects() gives a rectangle per piece of the range on the screen.
/// Lines without right-to-left runs behave as Haiku's.
class LIBNGUI_EXPORT TextLayout {
 public:
  /// A line: its offsets and vertical metrics (Haiku's STELine).
  struct Line {
    std::size_t start = 0;  ///< Offset of its first byte.
    /// Offset after it: after trailing white space and its line break.
    std::size_t end = 0;
    float top = 0;     ///< Its top (Haiku's origin).
    float ascent = 0;  ///< Above the baseline.
    /// Below the baseline, with the leading.
    float descent = 0;
    /// Width of its text without the line break (Haiku's LineWidth()).
    float width = 0;
  };

  /// An empty text, one empty plain line.
  TextLayout();
  /// \a text in one font role.
  /// \param system The text system that measures and shapes; used only
  /// during the call.
  /// \param text The text, UTF-8; the layout keeps a copy.
  /// \param role The font role of the whole text.
  /// \param options Width, wrapping, tabs, alignment and the like.
  TextLayout(const TextSystem& system, std::string_view text, FontRole role,
             TextLayoutOptions options = {});
  /// \a text in the fonts of \a runs (sorted by start; before the first, the
  /// plain font). A run that begins inside a code point begins at its start.
  /// \param system The text system that measures and shapes; used only
  /// during the call.
  /// \param text The text, UTF-8; the layout keeps a copy.
  /// \param runs The style runs, sorted by start.
  /// \param options Width, wrapping, tabs, alignment and the like.
  TextLayout(const TextSystem& system, std::string_view text,
             std::span<const TextStyleRun> runs,
             TextLayoutOptions options = {});

  /// The text laid out.
  /// \return The layout's copy of the text, UTF-8; valid as long as the
  /// layout.
  [[nodiscard]] std::string_view text() const;
  /// How it was laid out.
  /// \return The options it was made with.
  [[nodiscard]] const TextLayoutOptions& options() const;
  /// Aligns the lines in another width, without laying the text out again: for
  /// a text rectangle as wide as max_width(). Only for lines that do not wrap;
  /// otherwise a programming error: asserted, then ignored (ADR-138).
  /// \param width The width of the text rectangle, in pixels.
  void set_width(float width);

  /// The number of lines, at least one.
  /// \return The number of lines, at least 1.
  [[nodiscard]] std::int32_t count_lines() const;
  /// Line \a index (clamped).
  /// \param index The line, from 0; clamped to the lines there are.
  /// \return The line, valid as long as the layout.
  [[nodiscard]] const Line& line_at(std::int32_t index) const;
  /// The line of \a offset; an offset where a wrapped line ends belongs to the
  /// next one (Haiku's LineAt()).
  /// \param offset A byte offset into the text; clamped to the text's size.
  /// \return The line's index, from 0.
  [[nodiscard]] std::int32_t line_at_offset(std::size_t offset) const;
  /// The line at \a y (clamped).
  /// \param y A vertical position, relative to the text rectangle's top.
  /// \return The line's index, from 0; the first above it, the last below it.
  [[nodiscard]] std::int32_t line_at_y(float y) const;
  /// From the top of line \a index to the next.
  /// \param index The line, from 0; clamped to the lines there are.
  /// \return The height, in pixels; for the last line to the text's bottom.
  [[nodiscard]] float line_height(std::int32_t index) const;
  /// Where line \a index is drawn: top + ascent + 1, as Haiku's _DrawLine().
  /// \param index The line, from 0; clamped to the lines there are.
  /// \return The baseline's y, relative to the text rectangle's top.
  [[nodiscard]] float baseline(std::int32_t index) const;
  /// All lines, as Haiku's TextHeight().
  /// \return The height of all lines, rounded up to whole pixels.
  [[nodiscard]] float height() const;
  /// The widest line.
  /// \return The width of the widest line, in pixels.
  [[nodiscard]] float max_width() const;
  /// How far line \a index is moved right by the alignment.
  /// \param index The line, from 0; clamped to the lines there are.
  /// \return The offset, in pixels; 0 for left alignment.
  [[nodiscard]] float alignment_offset(std::int32_t index) const;

  /// The top of the caret at \a offset, rounded, and the line's height (Haiku's
  /// PointAt()).
  /// \param offset A byte offset into the text.
  /// \return The caret's top, relative to the text rectangle.
  [[nodiscard]] gfx::Point point_at(std::size_t offset) const;
  /// The height of the caret at \a offset: its line's (line_height()), that
  /// of an empty line at the end of the text or in an empty text.
  /// \param offset A byte offset into the text.
  /// \return The height, in logical pixels.
  [[nodiscard]] float caret_height(std::size_t offset) const;
  /// The caret offset nearest to \a point (Haiku's OffsetAt(): never after a
  /// line break, nor after the space where a line wraps).
  /// \param point A position relative to the text rectangle.
  /// \return The byte offset of the caret position.
  [[nodiscard]] std::size_t offset_at(gfx::Point point) const;
  /// The caret offset of \a line nearest to \a x.
  /// \param line The line, from 0.
  /// \param x A horizontal position, relative to the text rectangle.
  /// \return The byte offset of the caret position in \a line.
  [[nodiscard]] std::size_t offset_at(std::int32_t line, float x) const;

  /// The caret position right of \a offset on the screen: over the grapheme
  /// right of the caret. In a line with right-to-left runs this is not the next
  /// grapheme boundary in the text (next_boundary()), and at the start of a
  /// right-to-left first line it stays.
  /// \param offset The caret's byte offset.
  /// \return The byte offset of the caret position right of it; \a offset if
  /// it cannot move.
  [[nodiscard]] std::size_t caret_right(std::size_t offset) const;
  /// The caret position left of \a offset on the screen, the counterpart of
  /// caret_right(); for the previous grapheme in the text, previous_boundary().
  /// \param offset The caret's byte offset.
  /// \return The byte offset of the caret position left of it; \a offset if
  /// it cannot move.
  [[nodiscard]] std::size_t caret_left(std::size_t offset) const;
  /// The first boundary of \a kind after \a offset, or the end.
  /// \param offset The byte offset to start from.
  /// \param kind The kind of boundary (grapheme, word, line ...).
  /// \return The byte offset of the boundary; the text's size if there is
  /// none.
  [[nodiscard]] std::size_t next_boundary(std::size_t offset,
                                          TextBoundary kind) const;
  /// The last boundary of \a kind before \a offset, or 0.
  /// \param offset The byte offset to start from.
  /// \param kind The kind of boundary (grapheme, word, line ...).
  /// \return The byte offset of the boundary; 0 if there is none.
  [[nodiscard]] std::size_t previous_boundary(std::size_t offset,
                                              TextBoundary kind) const;
  /// Whether \a offset is a boundary of \a kind.
  /// \param offset A byte offset into the text.
  /// \param kind The kind of boundary (grapheme, word, line ...).
  /// \return true if there is a boundary of \a kind at \a offset, false
  /// otherwise.
  [[nodiscard]] bool is_boundary(std::size_t offset, TextBoundary kind) const;

  /// The parts of the lines between \a from and \a to, one rectangle per line
  /// (from its top to the next line's); in a line with right-to-left runs, one
  /// per piece of the range on the screen.
  /// \param from One end of the range, a byte offset.
  /// \param to The other end, a byte offset; the ends may come in any order.
  /// \return The rectangles, relative to the text rectangle; empty for an
  /// empty range.
  [[nodiscard]] std::vector<gfx::Rect> selection_rects(std::size_t from,
                                                       std::size_t to) const;
  /// Whether a line has right-to-left runs: then carets move, hit and select
  /// visually.
  /// \return true if any line has right-to-left runs, false otherwise.
  [[nodiscard]] bool has_right_to_left() const;

  /// Maps the color of a run as it is drawn, e.g. inverted.
  using ColorMap = gfx::Color (*)(const gfx::Color& color);

  /// Draws lines \a first_line to \a last_line (-1: the last) with the text
  /// rectangle at \a origin, the runs without a color in \a color; \a map, if
  /// given, changes each color.
  /// \param canvas The canvas to draw on.
  /// \param origin The text rectangle's top left corner, in the canvas's
  /// coordinates.
  /// \param color The color of the runs without one of their own.
  /// \param first_line The first line to draw, from 0.
  /// \param last_line The last line to draw; -1 (or past the end) for the
  /// last.
  /// \param map Changes each color before it is drawn; nullptr for none.
  void draw(gfx::Canvas& canvas, gfx::Point origin, const gfx::Color& color,
            std::int32_t first_line = 0, std::int32_t last_line = -1,
            ColorMap map = nullptr) const;

 private:
  // A piece of a line drawn as one glyph run: no tab, one run.
  struct Segment {
    float x = 0;
    ShapedText shaped;
    std::optional<gfx::Color> color;
  };

  // A grapheme cluster of a line with right-to-left runs, where it is on
  // the screen.
  struct Cluster {
    std::size_t start = 0;
    std::size_t end = 0;
    float left = 0;
    float right = 0;
    bool right_to_left = false;
  };

  struct LineData {
    Line line;
    // x of each offset from start to end
    std::vector<float> carets;
    std::vector<Segment> segments;
    // left to right; only in lines with right-to-left
    // runs, the others are left to right
    std::vector<Cluster> clusters;
    // its paragraph's direction
    bool right_to_left = false;
  };

  // The paragraph (UAX #9) of the lines being laid out: from its start to
  // the separator after it; once a line needs them, its order, whether it is
  // one left-to-right run and its direction.
  struct Paragraph {
    std::size_t start{};
    std::size_t end{};
    std::unique_ptr<ParagraphOrder> order;
    std::optional<bool> left_to_right;
    std::optional<TextDirection> direction;
  };

  // Where measure() puts what it finds: the carets from offset from, the
  // glyph runs, and the clusters of a line with right-to-left runs (each
  // nullptr if not wanted).
  struct MeasureOutput {
    std::size_t from;
    std::vector<float>* carets;
    std::vector<Segment>* segments;
    std::vector<Cluster>* clusters;
  };

  void layout(const TextSystem& system);
  void apply_line_breaks();
  std::size_t find_line_break(const TextSystem& system, std::size_t from,
                              float* line_ascent, float* line_descent) const;
  std::size_t break_inside_word(const TextSystem& system,
                                std::size_t from_offset, float max_width,
                                float* line_ascent, float* line_descent,
                                float* width) const;
  float measure(const TextSystem& system, std::size_t from, std::size_t to,
                float x, std::vector<float>* carets,
                std::vector<Segment>* segments, LineData* visual = nullptr,
                Paragraph* paragraph = nullptr) const;
  void order_runs(const TextSystem& system, Paragraph* paragraph,
                  std::size_t from, std::size_t text_end,
                  std::vector<DirectionRun>* runs) const;
  [[nodiscard]] static LineData* visual_line(
      Paragraph* paragraph, const std::vector<DirectionRun>& runs,
      LineData* visual);
  [[nodiscard]] float measure_run(const TextSystem& system,
                                  const DirectionRun& run, float position,
                                  const MeasureOutput& output) const;
  [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> pieces_of(
      const DirectionRun& run) const;
  [[nodiscard]] float measure_tab(std::size_t i, bool right_to_left,
                                  float position,
                                  const MeasureOutput& output) const;
  [[nodiscard]] float measure_text(const TextSystem& system,
                                   const DirectionRun& run, std::size_t i,
                                   std::size_t j, float position,
                                   const MeasureOutput& output) const;
  [[nodiscard]] float measure_up_to(const TextSystem& system, std::size_t from,
                                    std::size_t to, float x,
                                    float max_width) const;
  [[nodiscard]] std::size_t separator_at(std::size_t offset) const;
  [[nodiscard]] std::size_t separator_before(std::size_t offset) const;
  [[nodiscard]] std::size_t paragraph_end(std::size_t from) const;
  [[nodiscard]] std::size_t text_end(std::size_t from, std::size_t to) const;
  float measure_hidden(const TextSystem& system, std::size_t from,
                       std::size_t to, float x, std::vector<float>* carets,
                       std::vector<Segment>* segments) const;
  [[nodiscard]] bool is_char(std::size_t offset, char c) const;
  static void place_carets(const LineData& data, std::size_t from,
                           std::size_t to, std::vector<float>* carets);
  [[nodiscard]] static std::size_t cluster_right_of(const LineData& data,
                                                    float x);
  [[nodiscard]] static std::size_t cluster_left_of(const LineData& data,
                                                   float x);
  [[nodiscard]] std::size_t edge_offset(std::int32_t line_num,
                                        std::size_t index,
                                        bool right_edge) const;
  [[nodiscard]] std::size_t on_boundary(std::size_t offset) const;
  [[nodiscard]] std::size_t cluster_offset_at(std::int32_t line_num,
                                              float x) const;
  void metrics(const TextSystem& system, std::size_t from, std::size_t to,
               float* ascent, float* descent) const;
  [[nodiscard]] const TextStyleRun& run_at(std::size_t offset) const;
  [[nodiscard]] std::size_t run_end(std::size_t offset) const;
  [[nodiscard]] std::size_t content_end(const Line& line) const;
  [[nodiscard]] float x(std::int32_t line, std::size_t offset) const;
  [[nodiscard]] bool is_on_empty_last_line(std::size_t offset) const;

  std::string text_;
  std::vector<TextStyleRun> runs_;
  TextLayoutOptions options_;
  std::vector<TextBoundaryFlags> boundaries_;
  std::vector<LineData> lines_;
  float bottom_ = 0;
  float null_style_height_ = 0;
};

}  // namespace ngui::text
