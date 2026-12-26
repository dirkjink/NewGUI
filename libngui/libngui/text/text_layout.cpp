// SPDX-FileCopyrightText: 2001-2020 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Hiroshi Lockheimer
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Stefano Ceccherini <stefano.ceccherini@gmail.com>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Oliver Tappe <zooey@hirschkaefer.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
//
// SPDX-License-Identifier: MIT

// The line breaking, positions and hit testing of Haiku's BTextView
// (src/kits/interface/TextView.cpp, commit b1d497bb69:
// _RecalculateLineBreaks(), _FindLineBreak(), PointAt(), OffsetAt(),
// LineWidth(), TextHeight(), _ActualTabWidth()), as a layout of its own.
// NewGUI:
// - Line break opportunities, graphemes and words come from
//   TextSystem::boundaries() instead of CanEndLine() and the character
//   classes; a line also ends at any mandatory break, and a word broken
//   between graphemes does not run past one.
// - Widths are carets of the shaped pieces of a line (TextSystem::
//   caret_positions()), tab stops count from the line's start.
// - Text ending with a line break has an empty last line of its own
//   (Haiku: _IsOnEmptyLastLine()).
// - The text width is a pixel count; Haiku compared with its width, one
//   less.
//
// Hiroshi Lockheimer: BTextView is based on his STEngine.

#include <libngui/text/text_layout.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace ngui::text {

TextLayout::TextLayout()
    : TextLayout(TextSystem::get_default(), {}, FontRole::plain) {}

TextLayout::TextLayout(const TextSystem& system, std::string_view text,
                       FontRole role, TextLayoutOptions options)
    : text_(text),
      runs_{TextStyleRun{.start = 0, .font = system.role_font(role)}},
      options_(std::move(options)) {
  layout(system);
}

TextLayout::TextLayout(const TextSystem& system, std::string_view text,
                       std::span<const TextStyleRun> runs,
                       TextLayoutOptions options)
    : text_(text),
      runs_(runs.begin(), runs.end()),
      options_(std::move(options)) {
  if (runs_.empty() || runs_.front().start != 0) {
    runs_.insert(
        runs_.begin(),
        TextStyleRun{.start = 0, .font = system.role_font(FontRole::plain)});
  }
  // NewGUI: a run that begins inside a code point begins at its start, so
  // that no character is split between runs (and their glyph runs)
  for (TextStyleRun& run : runs_) {
    while (run.start > 0 && run.start < text_.size() &&
           ngui::details::is_utf8_continuation(text_[run.start])) {
      run.start--;
    }
  }
  layout(system);
}

std::string_view TextLayout::text() const { return text_; }

const TextLayoutOptions& TextLayout::options() const { return options_; }

void TextLayout::set_width(float width) {
  assert(!options_.wrap && "TextLayout::set_width() of lines that wrap");
  if (options_.wrap) {
    return;
  }
  options_.width = width;
}

std::int32_t TextLayout::count_lines() const {
  return static_cast<std::int32_t>(lines_.size());
}

const TextLayout::Line& TextLayout::line_at(std::int32_t index) const {
  index = std::clamp(index, 0, count_lines() - 1);
  return lines_[static_cast<std::size_t>(index)].line;
}

std::int32_t TextLayout::line_at_offset(std::size_t offset) const {
  offset = std::min(offset, text_.size());
  const auto found = std::ranges::upper_bound(
      lines_, offset, {}, [](const LineData& data) { return data.line.start; });
  return std::max(0, static_cast<std::int32_t>(found - lines_.begin()) - 1);
}

std::int32_t TextLayout::line_at_y(float y) const {
  const auto found = std::ranges::upper_bound(
      lines_, y, {}, [](const LineData& data) { return data.line.top; });
  return std::clamp(static_cast<std::int32_t>(found - lines_.begin()) - 1, 0,
                    count_lines() - 1);
}

float TextLayout::line_height(std::int32_t index) const {
  index = std::clamp(index, 0, count_lines() - 1);
  const float next = index + 1 < count_lines()
                         ? lines_[static_cast<std::size_t>(index) + 1].line.top
                         : bottom_;
  return next - lines_[static_cast<std::size_t>(index)].line.top;
}

float TextLayout::baseline(std::int32_t index) const {
  const Line& line = line_at(index);
  return line.top + line.ascent + 1;
}

float TextLayout::height() const { return std::ceil(bottom_); }

float TextLayout::max_width() const {
  float width = 0;
  for (const LineData& data : lines_) {
    width = std::max(width, data.line.width);
  }
  return width;
}

float TextLayout::alignment_offset(std::int32_t index) const {
  if (options_.alignment != layout::HorizontalAlignment::right &&
      options_.alignment != layout::HorizontalAlignment::center) {
    return 0;
  }

  // Haiku: fTextRect.Width() + 1 - LineWidth(), the pixel width here
  float alignment_offset = options_.width - line_at(index).width;
  if (options_.alignment == layout::HorizontalAlignment::center) {
    alignment_offset = std::round(alignment_offset / 2);
  }
  return alignment_offset;
}

gfx::Point TextLayout::point_at(std::size_t offset) const {
  // pin offset at reasonable values
  offset = std::min(offset, text_.size());

  const std::int32_t line_num = line_at_offset(offset);
  const bool on_empty_last_line = is_on_empty_last_line(offset);

  gfx::Point result{0, line_at(line_num).top};
  if (!text_.empty() && !on_empty_last_line) {
    result.x = x(line_num, offset);
  }

  result.x += alignment_offset(line_num);

  // to the nearest whole pixel
  result.x = std::round(result.x);
  result.y = std::round(result.y);
  return result;
}

float TextLayout::caret_height(std::size_t offset) const {
  offset = std::min(offset, text_.size());
  if (text_.empty() || is_on_empty_last_line(offset)) {
    // the height of an empty line (Haiku's _NullStyleHeight())
    return null_style_height_;
  }
  return line_height(line_at_offset(offset));
}

std::size_t TextLayout::offset_at(gfx::Point point) const {
  const std::size_t text_length = text_.size();

  // should we even bother?
  if (point.y >= height()) {
    return text_length;
  }
  if (point.y < 0) {
    return 0;
  }

  return offset_at(line_at_y(point.y), point.x);
}

std::size_t TextLayout::offset_at(std::int32_t line_num, float x) const {
  line_num = std::clamp(line_num, 0, count_lines() - 1);
  const Line& line = line_at(line_num);
  const LineData& data = lines_[static_cast<std::size_t>(line_num)];
  const std::vector<float>& carets = data.carets;

  // convert to text rect coordinates
  x -= alignment_offset(line_num);
  x = std::max(x, 0.0F);

  std::size_t offset = line.start;
  const std::size_t limit = line.end;
  if (!data.clusters.empty()) {
    // NewGUI: right-to-left runs; the edge of the grapheme hit that is
    // nearer, beyond the line the edge of its outer grapheme
    offset = cluster_offset_at(line_num, x);
  }
  float location = 0;
  while (offset < limit && data.clusters.empty()) {
    const std::size_t next_initial =
        std::min(next_boundary(offset, TextBoundary::grapheme), limit);
    const float width =
        carets[next_initial - line.start] - carets[offset - line.start];
    if (location + width > x) {
      if (std::fabs(location + width - x) < std::fabs(location - x)) {
        offset = next_initial;
      }
      break;
    }

    location += width;
    offset = next_initial;
  }

  if (offset == line.end && offset > line.start) {
    // special case: newlines aren't visible
    // return the offset of the character preceding the newline
    // (NewGUI: of any paragraph separator that ends the line, CR LF as
    // one: not between CR and LF, nor the next line's start)
    if (const std::size_t visible_end = content_end(line);
        visible_end < offset) {
      return visible_end;
    }

    // special case: return the offset preceding any spaces that
    // aren't at the end of the buffer
    if (offset != text_.size() && is_char(offset - 1, ' ')) {
      return offset - 1;
    }
  }

  return offset;
}

// offset_at() in line \a line_num with right-to-left runs, at \a x in text
// rect coordinates: the nearer edge of the grapheme hit.
std::size_t TextLayout::cluster_offset_at(std::int32_t line_num,
                                          float x) const {
  const LineData& data = lines_[static_cast<std::size_t>(line_num)];
  std::size_t hit = 0;
  bool right_edge = false;
  if (x >= data.clusters.back().right) {
    hit = data.clusters.size() - 1;
    right_edge = true;
  } else if (x >= data.clusters.front().left) {
    for (std::size_t i = 0; i < data.clusters.size(); i++) {
      if (x >= data.clusters[i].left && x < data.clusters[i].right) {
        hit = i;
        break;
      }
    }
    // the right half: its right edge
    right_edge = x >= (data.clusters[hit].left + data.clusters[hit].right) / 2;
  }
  return on_boundary(edge_offset(line_num, hit, right_edge));
}

std::size_t TextLayout::caret_right(std::size_t offset) const {
  offset = std::min(offset, text_.size());
  const std::int32_t line_num = line_at_offset(offset);
  const LineData& data = lines_[static_cast<std::size_t>(line_num)];
  if (data.clusters.empty() || is_on_empty_last_line(offset)) {
    return next_boundary(offset, TextBoundary::grapheme);
  }

  // NewGUI: visually, over the grapheme right of the caret
  if (const std::size_t next = cluster_right_of(data, x(line_num, offset));
      next < data.clusters.size()) {
    return on_boundary(edge_offset(line_num, next, true));
  }
  // at the line's right end: on to the next line left to right, back to
  // the previous one right to left
  // (at the text's start: there, the line's start is its right end)
  if (data.right_to_left) {
    return data.line.start > 0
               ? previous_boundary(data.line.start, TextBoundary::grapheme)
               : data.line.start;
  }
  return next_boundary(content_end(data.line), TextBoundary::grapheme);
}

std::size_t TextLayout::caret_left(std::size_t offset) const {
  offset = std::min(offset, text_.size());
  const std::int32_t line_num = line_at_offset(offset);
  const LineData& data = lines_[static_cast<std::size_t>(line_num)];
  if (data.clusters.empty() || is_on_empty_last_line(offset)) {
    return previous_boundary(offset, TextBoundary::grapheme);
  }

  // NewGUI: visually, over the grapheme left of the caret
  if (const std::size_t previous = cluster_left_of(data, x(line_num, offset));
      previous < data.clusters.size()) {
    return on_boundary(edge_offset(line_num, previous, false));
  }
  // at the line's left end
  if (data.right_to_left) {
    return next_boundary(content_end(data.line), TextBoundary::grapheme);
  }
  return data.line.start > 0
             ? previous_boundary(data.line.start, TextBoundary::grapheme)
             : data.line.start;
}

// \a offset, or the grapheme boundary before it if it is inside a grapheme:
// in malformed UTF-8 the bidirectional algorithm may begin a run at a stray
// continuation byte, which the boundaries count to the character before.
std::size_t TextLayout::on_boundary(std::size_t offset) const {
  if (offset == 0 || offset >= text_.size() ||
      is_boundary(offset, TextBoundary::grapheme)) {
    return offset;
  }
  return previous_boundary(offset, TextBoundary::grapheme);
}

namespace {

// How close two edges must be to be the same.
constexpr float slack = 0.01F;

}  // namespace

// The index of the grapheme right of a caret at \a x: the first that
// begins there or later and is wider than nothing; the number of graphemes
// at the line's right end.
std::size_t TextLayout::cluster_right_of(const LineData& data, float x) {
  for (std::size_t i = 0; i < data.clusters.size(); i++) {
    if (data.clusters[i].left >= x - slack &&
        data.clusters[i].right > x + slack) {
      return i;
    }
  }
  return data.clusters.size();
}

// The index of the grapheme left of a caret at \a x; the number of
// graphemes at the line's left end.
std::size_t TextLayout::cluster_left_of(const LineData& data, float x) {
  for (std::size_t i = data.clusters.size(); i-- > 0;) {
    if (data.clusters[i].right <= x + slack &&
        data.clusters[i].left < x - slack) {
      return i;
    }
  }
  return data.clusters.size();
}

// The offset whose caret stands at the right or left edge of grapheme
// \a index of line \a line_num: the grapheme's own (the start of a
// left-to-right grapheme's left edge, the end of a right-to-left one's)
// or, where two directions meet, that of its neighbor across the edge.
std::size_t TextLayout::edge_offset(std::int32_t line_num, std::size_t index,
                                    bool right_edge) const {
  const LineData& data = lines_[static_cast<std::size_t>(line_num)];
  const Cluster& cluster = data.clusters[index];
  const float edge = right_edge ? cluster.right : cluster.left;
  const std::size_t own =
      right_edge != cluster.right_to_left ? cluster.end : cluster.start;
  if (std::fabs(x(line_num, own) - edge) < slack) {
    return own;
  }
  const std::size_t neighbor = right_edge ? index + 1 : index - 1;
  if (neighbor < data.clusters.size()) {
    const Cluster& other = data.clusters[neighbor];
    if (std::fabs((right_edge ? other.left : other.right) - edge) < slack) {
      const std::size_t offset =
          right_edge != other.right_to_left ? other.start : other.end;
      if (std::fabs(x(line_num, offset) - edge) < slack) {
        return offset;
      }
    }
  }
  // at the line's ends: its start or the end of its text
  for (const std::size_t offset : {data.line.start, content_end(data.line)}) {
    if (std::fabs(x(line_num, offset) - edge) < slack) {
      return offset;
    }
  }
  return own;
}

std::size_t TextLayout::next_boundary(std::size_t offset,
                                      TextBoundary kind) const {
  // clamped as in previous_boundary(), so SIZE_MAX does not wrap to the
  // start (API consistency analysis 2026-12-16T15-02-14, finding 66)
  offset = std::min(offset, text_.size());
  for (std::size_t i = offset + 1; i < boundaries_.size(); i++) {
    if (boundaries_[i].has(kind)) {
      return i;
    }
  }
  return text_.size();
}

std::size_t TextLayout::previous_boundary(std::size_t offset,
                                          TextBoundary kind) const {
  offset = std::min(offset, text_.size());
  for (std::size_t i = offset; i-- > 0;) {
    if (boundaries_[i].has(kind)) {
      return i;
    }
  }
  return 0;
}

bool TextLayout::is_boundary(std::size_t offset, TextBoundary kind) const {
  return offset < boundaries_.size() && boundaries_[offset].has(kind);
}

std::vector<gfx::Rect> TextLayout::selection_rects(std::size_t from,
                                                   std::size_t to) const {
  std::vector<gfx::Rect> rects;
  if (from > to) {
    std::swap(from, to);
  }
  from = std::min(from, text_.size());
  to = std::min(to, text_.size());
  if (from == to) {
    return rects;
  }

  for (std::int32_t i = line_at_offset(from); i < count_lines(); i++) {
    const Line& line = line_at(i);
    if (line.start >= to) {
      break;
    }
    const std::size_t start = std::max(from, line.start);
    const std::size_t end = std::min(to, content_end(line));
    const float align = alignment_offset(i);
    const float bottom = line.top + line_height(i);
    const LineData& data = lines_[static_cast<std::size_t>(i)];
    if (!data.clusters.empty()) {
      // NewGUI: the graphemes in the range, joined where they touch
      const std::size_t first = rects.size();
      for (const Cluster& cluster : data.clusters) {
        if (cluster.start < start || cluster.end > end) {
          continue;
        }
        const float x0 = cluster.left + align;
        const float x1 = cluster.right + align;
        if (rects.size() > first && std::fabs(rects.back().x1 - x0) < slack) {
          rects.back().x1 = x1;
        } else {
          rects.emplace_back(x0, line.top, x1, bottom);
        }
      }
      if (rects.size() == first) {
        const float caret = x(i, start) + align;
        rects.emplace_back(caret, line.top, caret, bottom);
      }
      continue;
    }
    const float x0 = x(i, start) + align;
    const float x1 = x(i, std::max(start, end)) + align;
    rects.emplace_back(x0, line.top, x1, bottom);
  }
  return rects;
}

bool TextLayout::has_right_to_left() const {
  return std::ranges::any_of(
      lines_, [](const LineData& data) { return !data.clusters.empty(); });
}

void TextLayout::draw(gfx::Canvas& canvas, gfx::Point origin,
                      const gfx::Color& color, std::int32_t first_line,
                      std::int32_t last_line, ColorMap map) const {
  if (last_line < 0 || last_line >= count_lines()) {
    last_line = count_lines() - 1;
  }

  for (std::int32_t i = std::max(first_line, 0); i <= last_line; i++) {
    const LineData& data = lines_[static_cast<std::size_t>(i)];
    const float x = origin.x + alignment_offset(i);
    const float y = origin.y + baseline(i);
    for (const Segment& segment : data.segments) {
      if (segment.shaped.glyphs.empty()) {
        continue;
      }
      const gfx::Color run_color = segment.color.value_or(color);
      segment.shaped.draw(
          canvas, {x + segment.x, y},
          gfx::Paint{.color = map != nullptr ? map(run_color) : run_color});
    }
  }
}

namespace {

// The boundaries of hidden text: a caret between the characters, a word
// the whole text.
std::vector<TextBoundaryFlags> hidden_boundaries(std::string_view text) {
  std::vector<TextBoundaryFlags> boundaries(text.size() + 1,
                                            TextBoundaryFlags());
  for (std::size_t i = 1; i < text.size(); i++) {
    if (!ngui::details::is_utf8_continuation(text[i])) {
      boundaries[i] = TextBoundary::grapheme;
    }
  }
  boundaries.front() = TextBoundary::grapheme | TextBoundary::word;
  boundaries.back() = TextBoundary::grapheme | TextBoundary::word;
  return boundaries;
}

// \a boundaries as the layout reads them: a set of flags for each byte
// offset of a text of \a size bytes and one after it. TextSystem::boundaries()
// promises that, but the text system may be the application's own, and the
// layout indexes the flags by offset: an answer of another length is cut or
// filled with offsets that are no boundary, and gets the grapheme and word
// boundary at both ends that every answer has.
void fit_boundaries(std::vector<TextBoundaryFlags>& boundaries,
                    std::size_t size) {
  if (boundaries.size() == size + 1) {
    return;
  }
  boundaries.resize(size + 1, TextBoundaryFlags());
  boundaries.front() |= TextBoundary::grapheme | TextBoundary::word;
  boundaries.back() |= TextBoundary::grapheme | TextBoundary::word;
}

}  // namespace

// The owner's say on where lines may break (options_.line_breaks) applied
// to the boundaries.
void TextLayout::apply_line_breaks() {
  for (std::size_t i = 1; i < text_.size(); i++) {
    TextBoundaryFlags& flags = boundaries_[i];
    if (!flags.has(TextBoundary::grapheme) ||
        flags.has(TextBoundary::mandatory_line)) {
      continue;
    }
    if (options_.line_breaks(i, flags.has(TextBoundary::line))) {
      flags = flags | TextBoundary::line;
    } else {
      flags = flags & ~TextBoundaryFlags(TextBoundary::line);
    }
  }
}

void TextLayout::layout(const TextSystem& system) {
  if (options_.hide_text) {
    // NewGUI: a caret between the characters, a word the whole text
    boundaries_ = hidden_boundaries(text_);
  } else {
    boundaries_ = system.boundaries(text_);
    fit_boundaries(boundaries_, text_.size());
    // the owner's say on where lines may break (Haiku's CanEndLine())
    if (options_.line_breaks) {
      apply_line_breaks();
    }
  }
  lines_.clear();

  const std::size_t text_length = text_.size();
  float top = 0;
  std::size_t from_offset = 0;
  Paragraph paragraph{.start = 0,
                      .end = 0,
                      .order = nullptr,
                      .left_to_right = std::nullopt,
                      .direction = std::nullopt};
  // one line at least, also for an empty text
  for (bool first = true; first || from_offset < text_length; first = false) {
    float ascent = 0.0F;
    float descent = 0.0F;
    std::size_t to_offset =
        find_line_break(system, from_offset, &ascent, &descent);

    // we want to advance at least by one character
    const std::size_t next_offset =
        next_boundary(from_offset, TextBoundary::grapheme);
    if (to_offset < next_offset && from_offset < text_length) {
      to_offset = next_offset;
    }

    // NewGUI: a paragraph begins after a line that ends with a paragraph
    // separator; it is found once for all of its lines
    if (from_offset == 0 || separator_before(from_offset) > 0) {
      paragraph = {.start = from_offset,
                   .end = paragraph_end(from_offset),
                   .order = nullptr,
                   .left_to_right = std::nullopt,
                   .direction = std::nullopt};
    }

    LineData data;
    data.line = {.start = from_offset,
                 .end = to_offset,
                 .top = top,
                 .ascent = ascent,
                 .descent = descent,
                 .width = 0};
    const std::size_t visible_end = content_end(data.line);
    data.carets.assign(to_offset - from_offset + 1, 0.0F);
    std::vector<float> carets;
    data.line.width = measure(system, from_offset, visible_end, 0, &carets,
                              &data.segments, &data, &paragraph);
    std::ranges::copy(carets, data.carets.begin());
    // after the content (its line break): where the caret after it is
    for (std::size_t i = visible_end - from_offset + 1; i < data.carets.size();
         i++) {
      data.carets[i] = carets.back();
    }
    lines_.push_back(std::move(data));

    top = std::ceil(top + ascent + descent) + 1;
    from_offset = to_offset;
  }

  if (is_on_empty_last_line(text_length)) {
    // NewGUI: the empty line after a final line break
    float ascent = 0.0F;
    float descent = 0.0F;
    metrics(system, text_length, text_length, &ascent, &descent);
    LineData data;
    data.line = {.start = text_length,
                 .end = text_length,
                 .top = top,
                 .ascent = ascent,
                 .descent = descent,
                 .width = 0};
    data.carets.assign(1, 0.0F);
    lines_.push_back(std::move(data));
    top = std::ceil(top + ascent + descent) + 1;
  }
  bottom_ = top;

  // Haiku's _NullStyleHeight(): the font at the end, without leading
  const FontHeight height = system.height(run_at(text_length).font);
  null_style_height_ = std::ceil(height.ascent + height.descent + 1);
}

std::size_t TextLayout::find_line_break(const TextSystem& system,
                                        std::size_t from_offset,
                                        float* line_ascent,
                                        float* line_descent) const {
  *line_ascent = 0.0;
  *line_descent = 0.0;

  const std::size_t limit = text_.size();

  // is from_offset at the end?
  if (from_offset >= limit) {
    // try to return valid height info anyway
    metrics(system, from_offset, from_offset, line_ascent, line_descent);
    return limit;
  }

  if (!options_.wrap || options_.width <= 0) {
    // Text wrapping is turned off.
    // Just find the next line break
    const std::size_t offset =
        next_boundary(from_offset, TextBoundary::mandatory_line);
    // NewGUI: without any paragraph separator, not only a line feed
    const std::size_t to_offset = text_end(from_offset, offset);

    metrics(system, from_offset, to_offset, line_ascent, line_descent);
    return offset;
  }

  // NewGUI: Haiku compared with its width of the text rectangle
  const float max_width = options_.width - 1;

  std::size_t offset = from_offset;
  bool done = false;
  float ascent = 0.0;
  float descent = 0.0;
  float str_width = 0.0;

  // wrap the text
  while (offset < limit && !done) {
    // find the next line break candidate; it comes after the trailing
    // whitespace, if any
    const std::size_t chunk_end = next_boundary(offset, TextBoundary::line);
    std::size_t width_end = chunk_end;
    if (is_boundary(chunk_end, TextBoundary::mandatory_line)) {
      // found a line break, we're done!
      done = true;
      // do not include the newline into width & height calculations
      // (NewGUI: nor any other paragraph separator)
      width_end = text_end(offset, chunk_end);
    }

    std::size_t before_whitespace = width_end;
    while (before_whitespace > offset &&
           (is_char(before_whitespace - 1, ' ') ||
            is_char(before_whitespace - 1, '\t'))) {
      before_whitespace--;
    }

    const float delta_width =
        measure_up_to(system, offset, width_end, str_width, max_width) -
        str_width;
    metrics(system, offset, width_end, &ascent, &descent);
    str_width += delta_width;

    if (str_width >= max_width) {
      // we've found where the line will wrap
      done = true;

      // we have included trailing whitespace in the width computation
      // above, but that is not being shown anyway, so we try again
      // without the trailing whitespace
      if (before_whitespace == chunk_end) {
        // there is no trailing whitespace, no point in trying
        break;
      }

      // reset string width to start of current run ...
      str_width -= delta_width;

      // ... and compute the resulting width (of visible characters)
      str_width = measure_up_to(system, offset, before_whitespace, str_width,
                                max_width);
      if (str_width >= max_width) {
        // width of visible characters exceeds line, we need to wrap
        // before the current "word"
        break;
      }
    }

    *line_ascent = std::max(ascent, *line_ascent);
    *line_descent = std::max(descent, *line_descent);

    offset = chunk_end;
  }

  if (offset == from_offset) {
    // there weren't any words that fit entirely in this line
    // force a break in the middle of a word
    offset = break_inside_word(system, from_offset, max_width, line_ascent,
                               line_descent, &str_width);
  }

  return std::min(offset, limit);
}

// find_line_break() where no word from \a from_offset fits entirely in the
// line: the break in the middle of a word, the line's ascent, descent and
// width.
std::size_t TextLayout::break_inside_word(const TextSystem& system,
                                          std::size_t from_offset,
                                          float max_width, float* line_ascent,
                                          float* line_descent,
                                          float* width) const {
  const std::size_t limit = text_.size();
  float ascent = 0.0;
  float descent = 0.0;

  *line_ascent = 0.0;
  *line_descent = 0.0;
  float str_width = 0.0;

  std::size_t offset = 0;
  std::size_t current = from_offset;
  for (offset = next_boundary(current, TextBoundary::grapheme); current < limit;
       current = offset,
      offset = next_boundary(offset, TextBoundary::grapheme)) {
    str_width = measure(system, current, offset, str_width, nullptr, nullptr);
    if (str_width >= max_width) {
      if (current == from_offset) {
        // NewGUI: not even the first grapheme fits. layout() puts it on
        // the line alone, so the line has the metrics of its fonts; left
        // at 0, such lines stood one pixel apart, their text drawn over
        // each other.
        metrics(system, current, offset, line_ascent, line_descent);
      }
      offset = current;
      break;
    }

    metrics(system, current, offset, &ascent, &descent);
    *line_ascent = std::max(ascent, *line_ascent);
    *line_descent = std::max(descent, *line_descent);

    // NewGUI: not past a line break
    if (is_boundary(offset, TextBoundary::mandatory_line)) {
      break;
    }
  }

  *width = str_width;
  return offset;
}

namespace {

// The length in bytes of the paragraph separator of UAX #9 (bidirectional
// class B: LF, CR, U+001C to U+001E, NEL and U+2029) at \a offset of the
// UTF-8 \a text; 0 if there is none.
std::size_t paragraph_separator_length(std::string_view text,
                                       std::size_t offset) {
  const auto byte = [&](std::size_t i) -> unsigned char {
    return i < text.size() ? static_cast<unsigned char>(text[i]) : 0;
  };
  const unsigned char lead = byte(offset);
  if (lead == '\n' || lead == '\r' || (lead >= 0x1c && lead <= 0x1e)) {
    return 1;
  }
  if (lead == 0xc2 && byte(offset + 1) == 0x85) {
    return 2;
  }
  if (lead == 0xe2 && byte(offset + 1) == 0x80 && byte(offset + 2) == 0xa9) {
    return 3;
  }
  return 0;
}

}  // namespace

// NewGUI: the length of the paragraph separator at \a offset (CR LF as
// one) after which a line must end; 0 if there is none. Only there a
// paragraph ends: UAX #14 breaks no line after U+001C to U+001E, and in
// the middle of a line they do not cut it.
std::size_t TextLayout::separator_at(std::size_t offset) const {
  std::size_t length = paragraph_separator_length(text_, offset);
  if (length == 1 && text_[offset] == '\r' && offset + 1 < text_.size() &&
      text_[offset + 1] == '\n') {
    length = 2;
  }
  return length > 0 &&
                 is_boundary(offset + length, TextBoundary::mandatory_line)
             ? length
             : 0;
}

// NewGUI: the length of such a separator that ends at \a offset; 0 if
// there is none. The longest first: CR LF, not its LF alone.
std::size_t TextLayout::separator_before(std::size_t offset) const {
  for (std::size_t length = std::min<std::size_t>(offset, 3); length > 0;
       length--) {
    if (separator_at(offset - length) == length) {
      return length;
    }
  }
  return 0;
}

// NewGUI: the end of the paragraph that begins at \a from: the start of
// the next such separator, or the text's end.
std::size_t TextLayout::paragraph_end(std::size_t from) const {
  for (std::size_t offset = from; offset < text_.size(); offset++) {
    if (separator_at(offset) > 0) {
      return offset;
    }
  }
  return text_.size();
}

// NewGUI: \a to without the paragraph separator that ends there, but not
// before \a from.
std::size_t TextLayout::text_end(std::size_t from, std::size_t to) const {
  return to - std::min(separator_before(to), to - from);
}

// NewGUI: measure() of \a from to \a to, but no further than it takes to
// reach \a max_width: in pieces from \a from, each twice as long as the
// last and ending on a grapheme boundary, until one reaches it. A word
// without a break opportunity, many lines wide, is so not measured whole
// for each line it is broken into (finding 6 of the defect analysis of
// 2026-12-06).
float TextLayout::measure_up_to(const TextSystem& system, std::size_t from,
                                std::size_t to, float x,
                                float max_width) const {
  static constexpr std::size_t first_piece = 64;
  for (std::size_t length = first_piece; length < to - from; length *= 2) {
    const std::size_t end = on_boundary(from + length);
    if (end <= from) {
      continue;
    }
    const float width = measure(system, from, end, x, nullptr, nullptr);
    if (width >= max_width) {
      return width;
    }
  }
  return measure(system, from, to, x, nullptr, nullptr);
}

float TextLayout::measure(const TextSystem& system, std::size_t from,
                          std::size_t to, float x, std::vector<float>* carets,
                          std::vector<Segment>* segments, LineData* visual,
                          Paragraph* paragraph) const {
  if (options_.hide_text) {
    return measure_hidden(system, from, to, x, carets, segments);
  }
  if (carets != nullptr) {
    carets->assign(to - from + 1, x);
  }

  // A line that is drawn goes in the visual order of its runs (UAX #9,
  // in its paragraph: up to the paragraph separators around it, not only
  // line feeds); widths do not depend on the order. Separators are not
  // measured: their carets are the one after the paragraph's text.
  std::vector<DirectionRun> runs{
      {.start = from, .end = to, .direction = TextDirection::left_to_right}};
  std::size_t text_end = to;
  if (segments != nullptr && paragraph != nullptr && to > from) {
    text_end = std::clamp(paragraph->end, from, to);
    runs.front().end = text_end;
    order_runs(system, paragraph, from, text_end, &runs);
    visual = visual_line(paragraph, runs, visual);
  } else {
    visual = nullptr;
  }
  // the clusters of a line with right-to-left runs, where they are
  std::vector<Cluster>* clusters =
      visual != nullptr ? &visual->clusters : nullptr;

  const MeasureOutput output{.from = from,
                             .carets = carets,
                             .segments = segments,
                             .clusters = clusters};
  float position = x;
  for (const DirectionRun& run : runs) {
    position = measure_run(system, run, position, output);
  }

  if (carets != nullptr) {
    for (std::size_t i = text_end; i <= to; i++) {
      (*carets)[i - from] = position;
    }
  }
  if (clusters != nullptr) {
    std::ranges::stable_sort(*clusters, {}, &Cluster::left);
    // without a cluster (runs that cover no text) the carets stay as they are
    if (carets != nullptr && !clusters->empty()) {
      place_carets(*visual, from, to, carets);
    }
  }
  if (carets != nullptr) {
    for (std::size_t i = text_end + 1; i <= to; i++) {
      (*carets)[i - from] = (*carets)[text_end - from];
    }
  }
  return position;
}

// measure() of a line from \a from to \a text_end in \a paragraph: its
// \a runs in visual order, if the paragraph is not one left-to-right run.
void TextLayout::order_runs(const TextSystem& system, Paragraph* paragraph,
                            std::size_t from, std::size_t text_end,
                            std::vector<DirectionRun>* runs) const {
  const std::string_view text = std::string_view(text_).substr(
      paragraph->start, paragraph->end - paragraph->start);
  if (!paragraph->left_to_right.has_value()) {
    // NewGUI: a paragraph that is one left-to-right run as a whole
    // has only level 0, and so has each of its lines (UAX #9, L1):
    // asked once, not for each line over all of the paragraph
    // (finding 23 of the defect analysis of 2026-12-06)
    paragraph->order = system.order_paragraph(text);
    const std::vector<DirectionRun> whole =
        paragraph->order != nullptr ? paragraph->order->line(0, text.size())
                                    : std::vector<DirectionRun>();
    paragraph->left_to_right =
        paragraph->order == nullptr ||
        (whole.size() == 1 && whole.front().start == 0 &&
         whole.front().end == text.size() &&
         whole.front().direction == TextDirection::left_to_right);
  }
  std::vector<DirectionRun> ordered;
  if (!*paragraph->left_to_right) {
    ordered = paragraph->order->line(from - paragraph->start,
                                     text_end - paragraph->start);
  }
  // NewGUI: runs that do not lie in the line (the text system may be the
  // application's own) are not used, and the line stays one left-to-right
  // run: the runs index the text.
  const std::size_t line_start = from - paragraph->start;
  const std::size_t line_end = text_end - paragraph->start;
  const bool in_line =
      std::ranges::all_of(ordered, [&](const DirectionRun& run) {
        return run.start >= line_start && run.start <= run.end &&
               run.end <= line_end;
      });
  if (!ordered.empty() && in_line) {
    for (DirectionRun& run : ordered) {
      run.start += paragraph->start;
      run.end += paragraph->start;
    }
    *runs = std::move(ordered);
  }
}

// measure() of a line with \a runs in \a paragraph: \a visual in the
// paragraph's direction if a run is right to left or there are more;
// nullptr if not.
TextLayout::LineData* TextLayout::visual_line(
    Paragraph* paragraph, const std::vector<DirectionRun>& runs,
    LineData* visual) {
  if (visual != nullptr &&
      (runs.size() > 1 ||
       runs.front().direction == TextDirection::right_to_left)) {
    // NewGUI: once for all lines of the paragraph
    if (!paragraph->direction.has_value()) {
      paragraph->direction = paragraph->order->direction();
    }
    visual->right_to_left =
        *paragraph->direction == TextDirection::right_to_left;
    return visual;
  }
  return nullptr;
}

// measure() of \a run from \a position: the position after it.
float TextLayout::measure_run(const TextSystem& system, const DirectionRun& run,
                              float position,
                              const MeasureOutput& output) const {
  const bool right_to_left = run.direction == TextDirection::right_to_left;
  // Its pieces: a tab, a line break, or text without them in one
  // style run; a right-to-left run's last first.
  const std::vector<std::pair<std::size_t, std::size_t>> pieces =
      pieces_of(run);

  for (const auto& [i, j] : pieces) {
    if (text_[i] == '\t') {
      position = measure_tab(i, right_to_left, position, output);
      continue;
    }
    if (text_[i] == '\n') {
      if (output.carets != nullptr) {
        (*output.carets)[i - output.from] = position;
      }
      continue;
    }
    position = measure_text(system, run, i, j, position, output);
  }
  return position;
}

// The pieces of \a run that measure_run() measures one by one.
std::vector<std::pair<std::size_t, std::size_t>> TextLayout::pieces_of(
    const DirectionRun& run) const {
  std::vector<std::pair<std::size_t, std::size_t>> pieces;
  for (std::size_t i = run.start; i < run.end;) {
    if (text_[i] == '\t' || text_[i] == '\n') {
      pieces.emplace_back(i, i + 1);
      i++;
      continue;
    }
    const std::size_t piece_limit = std::min(run_end(i), run.end);
    std::size_t j = i;
    while (j < piece_limit && text_[j] != '\t' && text_[j] != '\n') {
      j++;
    }
    pieces.emplace_back(i, j);
    i = j;
  }
  if (run.direction == TextDirection::right_to_left) {
    std::ranges::reverse(pieces);
  }
  return pieces;
}

// measure_run() of the tab at \a i from \a position: the position after it.
float TextLayout::measure_tab(std::size_t i, bool right_to_left, float position,
                              const MeasureOutput& output) const {
  // Haiku's _ActualTabWidth(), from the line's start
  float tab_width = 0;
  if (options_.tab_width > 0) {
    tab_width = options_.tab_width - std::fmod(position, options_.tab_width);
    if (std::round(tab_width) == 0) {
      tab_width = options_.tab_width;
    }
  }
  if (output.carets != nullptr) {
    (*output.carets)[i - output.from] =
        right_to_left ? position + tab_width : position;
  }
  if (output.clusters != nullptr) {
    output.clusters->push_back({.start = i,
                                .end = i + 1,
                                .left = position,
                                .right = position + tab_width,
                                .right_to_left = right_to_left});
  }
  return position + tab_width;
}

// measure_run() of the text from \a i to \a j of \a run from \a position:
// the position after it.
float TextLayout::measure_text(const TextSystem& system,
                               const DirectionRun& run, std::size_t i,
                               std::size_t j, float position,
                               const MeasureOutput& output) const {
  const bool right_to_left = run.direction == TextDirection::right_to_left;
  const std::string_view piece = std::string_view(text_).substr(i, j - i);
  const TextStyleRun& style = run_at(i);
  // shaped once for the carets and the segment
  ShapedText shaped = system.shape_run(piece, style.font, run.direction);
  const std::vector<float> piece_carets =
      system.carets_of(piece, shaped, right_to_left, style.font);
  if (output.carets != nullptr) {
    for (std::size_t k = 0; k < piece.size(); k++) {
      (*output.carets)[i - output.from + k] = position + piece_carets[k];
    }
  }
  if (output.clusters != nullptr) {
    // its graphemes, from their leading to their trailing edge
    for (std::size_t k = i; k < j;) {
      const std::size_t next =
          std::min(next_boundary(k, TextBoundary::grapheme), j);
      const float leading = piece_carets[k - i];
      const float trailing = piece_carets[next - i];
      output.clusters->push_back(
          {.start = k,
           .end = next,
           .left = position + std::min(leading, trailing),
           .right = position + std::max(leading, trailing),
           .right_to_left = right_to_left});
      k = next;
    }
  }
  if (output.segments != nullptr) {
    output.segments->push_back(
        {.x = position, .shaped = std::move(shaped), .color = style.color});
  }
  // the run's width: the caret after it, or before it right to left
  return position +
         (right_to_left ? piece_carets.front() : piece_carets.back());
}

// NewGUI: measure() of hidden text (Haiku's password mode): each
// character a bullet in the font of its run, left to right; tabs and line
// breaks are characters too.
float TextLayout::measure_hidden(const TextSystem& system, std::size_t from,
                                 std::size_t to, float x,
                                 std::vector<float>* carets,
                                 std::vector<Segment>* segments) const {
  static constexpr std::string_view bullet = "\u2022";

  if (carets != nullptr) {
    carets->assign(to - from + 1, x);
  }
  float position = x;
  for (std::size_t i = from; i < to;) {
    const std::size_t j = std::min(run_end(i), to);
    // its characters as bullets, and the character of each byte
    std::string bullets;
    std::vector<std::size_t> character(j - i);
    for (std::size_t k = i; k < j; k++) {
      if (k == i || is_boundary(k, TextBoundary::grapheme)) {
        bullets += bullet;
      }
      character[k - i] = (bullets.size() / bullet.size()) - 1;
    }
    const TextStyleRun& style = run_at(i);
    ShapedText shaped =
        system.shape_run(bullets, style.font, TextDirection::left_to_right);
    const std::vector<float> bullet_carets =
        system.carets_of(bullets, shaped, false, style.font);
    if (carets != nullptr) {
      for (std::size_t k = i; k < j; k++) {
        (*carets)[k - from] =
            position + bullet_carets[character[k - i] * bullet.size()];
      }
    }
    if (segments != nullptr) {
      segments->push_back(
          {.x = position, .shaped = std::move(shaped), .color = style.color});
    }
    position += bullet_carets.back();
    i = j;
  }
  if (carets != nullptr) {
    (*carets)[to - from] = position;
  }
  return position;
}

// Whether the byte at \a offset is \a c; in hidden text no character is a
// tab, a space or a line break.
bool TextLayout::is_char(std::size_t offset, char c) const {
  return !options_.hide_text && text_[offset] == c;
}

// The carets between graphemes of a line with right-to-left runs, where two
// graphemes of different directions meet on two places: at the edge of the
// one in the paragraph's direction (the "strong" caret), else at the
// leading edge of the one after it. At the line's start and end a grapheme
// against the paragraph's direction puts the caret at the line's end in
// that direction (left to right the left end, then the right end): there
// the next character typed goes.
void TextLayout::place_carets(const LineData& data, std::size_t from,
                              std::size_t to, std::vector<float>* carets) {
  constexpr auto none = static_cast<std::size_t>(-1);
  std::vector<std::size_t> starting(to - from + 1, none);
  std::vector<std::size_t> ending(to - from + 1, none);
  for (std::size_t i = 0; i < data.clusters.size(); i++) {
    starting[data.clusters[i].start - from] = i;
    ending[data.clusters[i].end - from] = i;
  }
  const auto leading = [](const Cluster& cluster) {
    return cluster.right_to_left ? cluster.right : cluster.left;
  };
  const auto trailing = [](const Cluster& cluster) {
    return cluster.right_to_left ? cluster.left : cluster.right;
  };
  const float left = data.clusters.front().left;
  const float right = data.clusters.back().right;
  const bool rtl = data.right_to_left;
  for (std::size_t offset = from; offset <= to; offset++) {
    const std::size_t next = starting[offset - from];
    const std::size_t previous = ending[offset - from];
    // The order of the tests is the priority.
    // NOLINTNEXTLINE(bugprone-branch-clone)
    if (next != none && data.clusters[next].right_to_left == rtl) {
      (*carets)[offset - from] = leading(data.clusters[next]);
    } else if (previous != none &&
               data.clusters[previous].right_to_left == rtl) {
      (*carets)[offset - from] = trailing(data.clusters[previous]);
    } else if (next != none && previous != none) {
      (*carets)[offset - from] = leading(data.clusters[next]);
    } else if (next != none) {
      (*carets)[offset - from] = rtl ? right : left;
    } else if (previous != none) {
      (*carets)[offset - from] = rtl ? left : right;
    }
  }
}

void TextLayout::metrics(const TextSystem& system, std::size_t from,
                         std::size_t to, float* ascent, float* descent) const {
  // The highest ascent and descent of the fonts from \a from to \a to,
  // or of the font at \a from if they are equal.
  *ascent = 0;
  *descent = 0;
  std::size_t offset = from;
  // the font at from at least, also if from and to are equal
  for (bool first = true; first || offset < to; first = false) {
    const FontHeight height = system.height(run_at(offset).font);
    *ascent = std::max(*ascent, height.ascent);
    *descent = std::max(*descent, height.descent + height.leading);
    offset = run_end(offset);
  }
}

const TextStyleRun& TextLayout::run_at(std::size_t offset) const {
  // the first run begins at 0 (the constructors see to it)
  const TextStyleRun* found = &runs_.front();
  for (const TextStyleRun& run : runs_) {
    if (run.start > offset) {
      break;
    }
    found = &run;
  }
  return *found;
}

std::size_t TextLayout::run_end(std::size_t offset) const {
  for (const TextStyleRun& run : runs_) {
    if (run.start > offset) {
      return std::min(run.start, text_.size());
    }
  }
  return text_.size();
}

std::size_t TextLayout::content_end(const Line& line) const {
  // without the line break at its end (NewGUI: any paragraph separator
  // that ends the line, CR LF as one)
  return text_end(line.start, line.end);
}

float TextLayout::x(std::int32_t line_num, std::size_t offset) const {
  const LineData& data = lines_[static_cast<std::size_t>(line_num)];
  offset = std::clamp(offset, data.line.start, data.line.end);
  return data.carets[offset - data.line.start];
}

bool TextLayout::is_on_empty_last_line(std::size_t offset) const {
  return offset == text_.size() && offset > 0 &&
         is_boundary(offset, TextBoundary::mandatory_line);
}

}  // namespace ngui::text
