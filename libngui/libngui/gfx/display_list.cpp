/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/display_list.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <functional>
#include <optional>
#include <unordered_set>
#include <utility>

#include <libngui/gfx/image_registry.hpp>

namespace ngui::gfx {

static_assert(
    std::endian::native == std::endian::little,
    "the binary form of a DisplayList is the little-endian memory layout");

namespace {

// "NGDL" in the first four bytes.
constexpr std::uint32_t magic = 0x4c44474e;
constexpr std::size_t header_size = 48;

template <typename T>
T read_value(const std::byte* data) {
  T value;
  std::memcpy(&value, data, sizeof(T));
  return value;
}

template <typename T>
void append(std::vector<std::byte>& out, const T& value) {
  const std::span<const std::byte> bytes = std::as_bytes(std::span(&value, 1));
  out.insert(out.end(), bytes.begin(), bytes.end());
}

void append_bytes(std::vector<std::byte>& out,
                  std::span<const std::byte> bytes) {
  out.insert(out.end(), bytes.begin(), bytes.end());
}

// The array that follows the record of an operation whose header is at
// \a header.
template <typename T, typename Record>
const T* trailing(const std::byte* header) {
  constexpr std::size_t offset = op_header_size + sizeof(Record);
  return reinterpret_cast<const T*>(header + offset);
}

std::unexpected<Error> invalid_list(const char* what) {
  return failure(ErrorCode::bad_data, what);
}

bool all_zero(std::span<const std::byte> bytes) {
  return std::ranges::all_of(bytes,
                             [](std::byte b) { return b == std::byte{0}; });
}

bool is_finite(float value) { return std::isfinite(value); }

bool is_finite(const RRect& rrect) {
  return rrect.rect.is_finite() && is_finite(rrect.radii.tl) &&
         is_finite(rrect.radii.tr) && is_finite(rrect.radii.br) &&
         is_finite(rrect.radii.bl);
}

bool is_valid(const PaintRecord& record) {
  if (record.cap > 2 || record.join > 2 || record.antialias > 1 ||
      record.has_gradient > 1) {
    return false;
  }
  if (record.has_gradient == 0) {
    // Canonical: no gradient means all zero.
    if (!all_zero(std::as_bytes(std::span(&record.gradient, 1)))) {
      return false;
    }
  } else {
    if (record.gradient.count < 2 || record.gradient.count > 4) {
      return false;
    }
    const auto unused =
        std::span(record.gradient.stops).subspan(record.gradient.count);
    if (!all_zero(std::as_bytes(unused))) {
      return false;
    }
  }
  return record.to_paint().is_valid();
}

template <typename T>
std::vector<T> read_array(std::span<const std::byte> payload,
                          std::size_t offset, std::size_t count) {
  std::vector<T> items(count);
  if (count > 0) {
    std::memcpy(items.data(), payload.data() + offset, count * sizeof(T));
  }
  return items;
}

bool same_spans(std::span<const IntRect> a, std::span<const IntRect> b) {
  return std::ranges::equal(a, b, [](const IntRect& p, const IntRect& q) {
    return p.x0 == q.x0 && p.x1 == q.x1;
  });
}

// The canonical banded form a Region keeps (region_support.cpp), checked in
// one pass: non-empty rectangles, sorted bands that do not overlap, no two
// rectangles of a band touching, and no two touching bands with the same
// rectangles.
bool is_canonical_clip(std::span<const IntRect> rects) {
  std::size_t band_start = 0;
  std::size_t previous_start = 0;
  std::size_t previous_end = 0;
  for (std::size_t i = 0; i <= rects.size(); i++) {
    const bool end_of_band =
        i == rects.size() || rects[i].y0 != rects[band_start].y0;
    if (i < rects.size()) {
      if (rects[i].is_empty()) {
        return false;
      }
      if (!end_of_band && i > band_start &&
          (rects[i].y1 != rects[i - 1].y1 || rects[i].x0 <= rects[i - 1].x1)) {
        return false;
      }
    }
    if (!end_of_band || i == 0) {
      continue;
    }

    // The band [band_start, i) is complete.
    const std::span<const IntRect> band =
        rects.subspan(band_start, i - band_start);
    if (previous_end > previous_start) {
      const std::span<const IntRect> previous =
          rects.subspan(previous_start, previous_end - previous_start);
      if (band.front().y0 < previous.front().y1) {
        return false;
      }
      if (band.front().y0 == previous.front().y1 &&
          same_spans(band, previous)) {
        return false;
      }
    }
    previous_start = band_start;
    previous_end = i;
    band_start = i;
  }
  return true;
}

// Checks the payload of a known opcode; unknown opcodes are kept as they
// are (specification 11.2).
bool is_valid_payload(OpCode code, std::span<const std::byte> payload,
                      std::uint32_t child_count,
                      std::vector<std::uint32_t>& child_order,
                      std::unordered_set<std::uint32_t>& seen_children) {
  switch (code) {
    case OpCode::fill_rect:
    case OpCode::fill_ellipse:
    case OpCode::stroke_rect: {
      if (payload.size() != sizeof(RectRecord)) {
        return false;
      }
      const auto record = read_value<RectRecord>(payload.data());
      return record.rect.is_finite() && is_valid(record.paint);
    }
    case OpCode::fill_rrect:
    case OpCode::stroke_rrect: {
      if (payload.size() != sizeof(RRectRecord)) {
        return false;
      }
      const auto record = read_value<RRectRecord>(payload.data());
      return is_finite(record.rrect) && is_valid(record.paint);
    }
    case OpCode::fill_ring: {
      if (payload.size() != sizeof(RingRecord)) {
        return false;
      }
      const auto record = read_value<RingRecord>(payload.data());
      return is_finite(record.outer) && is_finite(record.inner) &&
             is_valid(record.paint);
    }
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_polyline: {
      if (payload.size() < sizeof(PointsRecord)) {
        return false;
      }
      const auto record = read_value<PointsRecord>(payload.data());
      const bool polygon = code == OpCode::fill_convex_polygon;
      if (record.count < (polygon ? 3u : 2u) ||
          record.closed > (polygon ? 0u : 1u) ||
          payload.size() !=
              sizeof(PointsRecord) + std::uint64_t(record.count) * 8 ||
          !is_valid(record.paint)) {
        return false;
      }
      const auto points =
          read_array<Point>(payload, sizeof(PointsRecord), record.count);
      return std::ranges::all_of(points,
                                 [](const Point& p) { return p.is_finite(); });
    }
    case OpCode::fill_path:
    case OpCode::stroke_path: {
      if (payload.size() < sizeof(PathRecord)) {
        return false;
      }
      const auto record = read_value<PathRecord>(payload.data());
      const std::uint64_t verb_bytes =
          (std::uint64_t(record.verb_count) + 3) & ~3ull;
      if (record.verb_count == 0 || record.reserved[0] != 0 ||
          record.reserved[1] != 0 || record.reserved[2] != 0 ||
          record.fill_rule > (code == OpCode::fill_path ? 1u : 0u) ||
          payload.size() != sizeof(PathRecord) + verb_bytes +
                                std::uint64_t(record.point_count) * 8 ||
          !is_valid(record.paint)) {
        return false;
      }
      const auto bytes = payload.subspan(sizeof(PathRecord), verb_bytes);
      std::vector<PathVerb> verbs(record.verb_count);
      for (std::size_t i = 0; i < verbs.size(); i++) {
        verbs[i] = static_cast<PathVerb>(bytes[i]);
      }
      const auto points = read_array<Point>(
          payload, sizeof(PathRecord) + static_cast<std::size_t>(verb_bytes),
          record.point_count);
      return Path::is_valid_sequence(verbs, record.point_count) &&
             all_zero(bytes.subspan(record.verb_count)) &&
             std::ranges::all_of(points,
                                 [](const Point& p) { return p.is_finite(); });
    }
    case OpCode::stroke_arc: {
      if (payload.size() != sizeof(ArcRecord)) {
        return false;
      }
      const auto record = read_value<ArcRecord>(payload.data());
      return record.oval.is_finite() && is_finite(record.start_deg) &&
             is_finite(record.sweep_deg) && is_valid(record.paint);
    }
    case OpCode::draw_lines: {
      if (payload.size() < sizeof(LinesRecord)) {
        return false;
      }
      const auto record = read_value<LinesRecord>(payload.data());
      if (!is_finite(record.width) || record.width < 0 || record.cap > 2 ||
          record.reserved[0] != 0 || record.reserved[1] != 0 ||
          record.reserved[2] != 0 || record.count == 0 ||
          payload.size() != sizeof(LinesRecord) +
                                std::uint64_t(record.count) * sizeof(Line)) {
        return false;
      }
      const auto lines =
          read_array<Line>(payload, sizeof(LinesRecord), record.count);
      return std::ranges::all_of(lines, [](const Line& line) {
        return line.p0.is_finite() && line.p1.is_finite() &&
               line.color.is_valid();
      });
    }
    case OpCode::draw_image: {
      if (payload.size() != sizeof(ImageRecord)) {
        return false;
      }
      const auto record = read_value<ImageRecord>(payload.data());
      return record.image != 0 && record.alpha >= 0 && record.alpha <= 1 &&
             record.src.is_finite() && record.dst.is_finite();
    }
    case OpCode::draw_glyph_run: {
      if (payload.size() < sizeof(GlyphRunRecord)) {
        return false;
      }
      const auto record = read_value<GlyphRunRecord>(payload.data());
      const std::uint64_t glyphs = record.glyph_count;
      const std::uint64_t text_padded =
          (std::uint64_t(record.text_bytes) + 3) & ~3ull;
      const std::uint64_t expected =
          sizeof(GlyphRunRecord) + glyphs * 4 + glyphs * 8 +
          std::uint64_t(record.cluster_count) * 4 + text_padded;
      if (payload.size() != expected || !is_finite(record.size_px) ||
          record.size_px <= 0 || !record.origin.is_finite() ||
          !record.color.is_valid() || glyphs == 0 ||
          (record.cluster_count != 0 && record.cluster_count != glyphs) ||
          (record.cluster_count != 0 && record.text_bytes == 0)) {
        return false;
      }
      const std::size_t positions_at = sizeof(GlyphRunRecord) + glyphs * 4;
      const std::size_t clusters_at = positions_at + glyphs * 8;
      const std::size_t text_at =
          clusters_at + std::size_t(record.cluster_count) * 4;
      const auto positions = read_array<Point>(payload, positions_at, glyphs);
      const auto clusters =
          read_array<std::uint32_t>(payload, clusters_at, record.cluster_count);
      const bool ascending = std::ranges::is_sorted(clusters);
      const bool descending =
          std::ranges::is_sorted(clusters, std::greater<>());
      return std::ranges::all_of(
                 positions, [](const Point& p) { return p.is_finite(); }) &&
             (ascending || descending) &&
             std::ranges::all_of(
                 clusters,
                 [&](std::uint32_t c) { return c < record.text_bytes; }) &&
             all_zero(payload.subspan(text_at + record.text_bytes));
    }
    case OpCode::draw_list: {
      if (payload.size() != sizeof(ListRecord)) {
        return false;
      }
      const auto record = read_value<ListRecord>(payload.data());
      if (record.child >= child_count || !record.offset.is_finite()) {
        return false;
      }
      if (seen_children.insert(record.child).second) {
        child_order.push_back(record.child);
      }
      return true;
    }
  }
  return payload.size() % 4 == 0;
}

// What drawing the valid operation \a op walks through besides its record:
// the points, path verbs, lines, glyphs and text bytes it carries. At least
// 1, the operation itself.
std::uint64_t drawn_items(const Op& op) {
  std::uint64_t items = 0;
  switch (op.code()) {
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_polyline:
      items = op.as<PointsRecord>().count;
      break;
    case OpCode::fill_path:
    case OpCode::stroke_path:
      items = std::uint64_t(op.as<PathRecord>().verb_count) +
              op.as<PathRecord>().point_count;
      break;
    case OpCode::draw_lines:
      items = op.as<LinesRecord>().count;
      break;
    case OpCode::draw_glyph_run:
      items = std::uint64_t(op.as<GlyphRunRecord>().glyph_count) +
              op.as<GlyphRunRecord>().text_bytes;
      break;
    default:
      break;
  }
  return std::max<std::uint64_t>(items, 1);
}

}  // namespace

// #pragma mark - Op

Op::Op(const std::byte* header) : header_(header) {}

OpCode Op::code() const {
  return static_cast<OpCode>(read_value<std::uint16_t>(header_));
}

std::uint16_t Op::flags() const {
  return read_value<std::uint16_t>(header_ + 2);
}

QuarterTurn Op::turn() const { return static_cast<QuarterTurn>(flags() & 3u); }

float Op::false_bold_width() const {
  return static_cast<float>(flags() >> 2) / 16.0f;
}

std::uint32_t Op::clip_index() const {
  return read_value<std::uint32_t>(header_ + 8);
}

std::span<const std::byte> Op::payload() const {
  return {header_ + op_header_size, read_value<std::uint32_t>(header_ + 4)};
}

std::span<const Point> Op::points() const {
  return {trailing<Point, PointsRecord>(header_), as<PointsRecord>().count};
}

std::span<const PathVerb> Op::path_verbs() const {
  return {trailing<PathVerb, PathRecord>(header_), as<PathRecord>().verb_count};
}

std::span<const Point> Op::path_points() const {
  const PathRecord& record = as<PathRecord>();
  const std::size_t verb_bytes =
      (std::size_t(record.verb_count) + 3) & ~std::size_t(3);
  const auto* points = reinterpret_cast<const Point*>(
      reinterpret_cast<const std::byte*>(
          trailing<PathVerb, PathRecord>(header_)) +
      verb_bytes);
  return {points, record.point_count};
}

Path Op::to_path() const {
  Path path;
  path.set_fill_rule(static_cast<FillRule>(as<PathRecord>().fill_rule));
  const std::span<const Point> points = path_points();
  std::size_t next = 0;
  for (const PathVerb verb : path_verbs()) {
    switch (verb) {
      case PathVerb::move:
        path.move_to(points[next++]);
        break;
      case PathVerb::line:
        path.line_to(points[next++]);
        break;
      case PathVerb::cubic:
        path.cubic_to(points[next], points[next + 1], points[next + 2]);
        next += 3;
        break;
      case PathVerb::close:
        path.close();
        break;
    }
  }
  return path;
}

std::span<const Line> Op::lines() const {
  return {trailing<Line, LinesRecord>(header_), as<LinesRecord>().count};
}

std::span<const std::uint32_t> Op::glyphs() const {
  return {trailing<std::uint32_t, GlyphRunRecord>(header_),
          as<GlyphRunRecord>().glyph_count};
}

std::span<const Point> Op::positions() const {
  const std::span<const std::uint32_t> ids = glyphs();
  const auto* first = reinterpret_cast<const Point*>(ids.data() + ids.size());
  return {first, ids.size()};
}

std::span<const std::uint32_t> Op::clusters() const {
  const std::span<const Point> origins = positions();
  const auto* first =
      reinterpret_cast<const std::uint32_t*>(origins.data() + origins.size());
  return {first, as<GlyphRunRecord>().cluster_count};
}

std::u8string_view Op::text() const {
  const std::span<const std::uint32_t> starts = clusters();
  const auto* first =
      reinterpret_cast<const char8_t*>(starts.data() + starts.size());
  return {first, as<GlyphRunRecord>().text_bytes};
}

// #pragma mark - DisplayList::Iterator

DisplayList::Iterator::Iterator(const std::byte* position)
    : position_(position) {}

Op DisplayList::Iterator::operator*() const { return Op(position_); }

DisplayList::Iterator& DisplayList::Iterator::operator++() {
  position_ += op_header_size + read_value<std::uint32_t>(position_ + 4);
  return *this;
}

DisplayList::Iterator DisplayList::Iterator::operator++(int) {
  Iterator previous = *this;
  ++*this;
  return previous;
}

// #pragma mark - DisplayList

DisplayList::~DisplayList() {
  for (ImageHandle image : retained_images_) {
    ImageRegistry::get_default().release(image);
  }
}

void DisplayList::retain_images() {
  // Only the images the registry knows: a deserialized list may name
  // handles of another process, which this process may hand out later for
  // other images.
  for (ImageHandle image : images_) {
    if (ImageRegistry::get_default().retain(image)) {
      retained_images_.push_back(image);
    }
  }
}

Rect DisplayList::bounds() const { return bounds_; }

std::uint32_t DisplayList::op_count() const { return op_count_; }

DisplayList::OpRange DisplayList::ops() const {
  if (ops_.empty()) {
    return {};
  }
  return {Iterator(ops_.data()), Iterator(ops_.data() + ops_.size())};
}

std::uint32_t DisplayList::clip_count() const {
  return static_cast<std::uint32_t>(clip_starts_.size() - 1);
}

std::span<const IntRect> DisplayList::clip(std::uint32_t index) const {
  if (index >= clip_count()) {
    return {};
  }
  return std::span(clip_rects_)
      .subspan(clip_starts_[index],
               clip_starts_[index + 1] - clip_starts_[index]);
}

std::span<const RRect> DisplayList::clip_shapes(std::uint32_t index) const {
  if (index >= clip_count()) {
    return {};
  }
  return std::span(clip_shapes_)
      .subspan(clip_shape_starts_[index],
               clip_shape_starts_[index + 1] - clip_shape_starts_[index]);
}

std::span<const ImageHandle> DisplayList::images() const { return images_; }

std::span<const FontId> DisplayList::fonts() const { return fonts_; }

std::span<const DisplayListRef> DisplayList::children() const {
  return children_;
}

std::vector<std::byte> DisplayList::serialize() const {
  std::vector<std::byte> out;
  append(out, magic);
  append(out, version);
  append(out, std::uint16_t{0});
  append(out, bounds_);
  append(out, op_count_);
  append(out, static_cast<std::uint32_t>(ops_.size()));
  append(out, clip_count());
  append(out, static_cast<std::uint32_t>(images_.size()));
  append(out, static_cast<std::uint32_t>(fonts_.size()));
  append(out, static_cast<std::uint32_t>(children_.size()));

  for (std::uint32_t i = 0; i < clip_count(); i++) {
    const std::span<const IntRect> rects = clip(i);
    append(out, static_cast<std::uint32_t>(rects.size()));
    append_bytes(out, std::as_bytes(rects));
    const std::span<const RRect> shapes = clip_shapes(i);
    append(out, static_cast<std::uint32_t>(shapes.size()));
    append_bytes(out, std::as_bytes(shapes));
  }
  append_bytes(out, ops_);
  append_bytes(out, std::as_bytes(std::span(images_)));
  append_bytes(out, std::as_bytes(std::span(fonts_)));
  for (const DisplayListRef& child : children_) {
    const std::vector<std::byte> bytes = child->serialize();
    append(out, static_cast<std::uint32_t>(bytes.size()));
    append_bytes(out, bytes);
  }
  return out;
}

std::expected<DisplayListRef, Error> DisplayList::deserialize(
    std::span<const std::byte> data) {
  std::uint64_t drawn_ops = 0;
  return deserialize_nested(data, 0, drawn_ops);
}

std::expected<DisplayListRef, Error> DisplayList::deserialize_nested(
    std::span<const std::byte> data, int depth, std::uint64_t& drawn_ops) {
  if (depth > max_depth) {
    return invalid_list("display lists nested too deeply");
  }
  if (data.size() < header_size) {
    return invalid_list("display list shorter than its header");
  }

  const std::byte* header = data.data();
  if (read_value<std::uint32_t>(header) != magic) {
    return invalid_list("not a display list");
  }
  if (read_value<std::uint16_t>(header + 4) != version) {
    return invalid_list("unsupported display list version");
  }
  if (read_value<std::uint16_t>(header + 6) != 0) {
    return invalid_list("reserved header field not zero");
  }

  std::shared_ptr<DisplayList> list(new DisplayList());
  list->bounds_ = read_value<Rect>(header + 8);
  list->op_count_ = read_value<std::uint32_t>(header + 24);
  const std::uint32_t op_bytes = read_value<std::uint32_t>(header + 28);
  const std::uint32_t clip_count = read_value<std::uint32_t>(header + 32);
  const std::uint32_t image_count = read_value<std::uint32_t>(header + 36);
  const std::uint32_t font_count = read_value<std::uint32_t>(header + 40);
  const std::uint32_t child_count = read_value<std::uint32_t>(header + 44);
  if (!list->bounds_.is_finite()) {
    return invalid_list("display list bounds not finite");
  }

  std::span<const std::byte> rest = data.subspan(header_size);
  const auto take =
      [&rest](std::uint64_t size) -> std::optional<std::span<const std::byte>> {
    if (size > rest.size()) {
      return std::nullopt;
    }
    const std::span<const std::byte> part =
        rest.first(static_cast<std::size_t>(size));
    rest = rest.subspan(static_cast<std::size_t>(size));
    return part;
  };

  // Clip table: every clip must be a canonical region, its rounded
  // rectangles normalized and finite.
  list->clip_starts_.push_back(0);
  list->clip_shape_starts_.push_back(0);
  for (std::uint32_t i = 0; i < clip_count; i++) {
    const auto count_bytes = take(4);
    if (!count_bytes) {
      return invalid_list("clip table truncated");
    }
    const std::uint32_t count = read_value<std::uint32_t>(count_bytes->data());
    const auto rect_bytes = take(std::uint64_t(count) * sizeof(IntRect));
    if (!rect_bytes) {
      return invalid_list("clip table truncated");
    }

    std::vector<IntRect> rects(count);
    if (count > 0) {
      std::memcpy(rects.data(), rect_bytes->data(), rect_bytes->size());
    }
    if (!is_canonical_clip(rects)) {
      return invalid_list("clip region not in canonical form");
    }

    list->clip_rects_.insert(list->clip_rects_.end(), rects.begin(),
                             rects.end());
    list->clip_starts_.push_back(
        static_cast<std::uint32_t>(list->clip_rects_.size()));

    const auto shape_count_bytes = take(4);
    if (!shape_count_bytes) {
      return invalid_list("clip table truncated");
    }
    const std::uint32_t shape_count =
        read_value<std::uint32_t>(shape_count_bytes->data());
    const auto shape_bytes = take(std::uint64_t(shape_count) * sizeof(RRect));
    if (!shape_bytes) {
      return invalid_list("clip table truncated");
    }
    std::vector<RRect> shapes(shape_count);
    if (shape_count > 0) {
      std::memcpy(shapes.data(), shape_bytes->data(), shape_bytes->size());
    }
    for (const RRect& shape : shapes) {
      if (!shape.rect.is_finite() || shape.rect.is_empty() ||
          !(shape == shape.normalized())) {
        return invalid_list("clip shape not finite and normalized");
      }
    }
    list->clip_shapes_.insert(list->clip_shapes_.end(), shapes.begin(),
                              shapes.end());
    list->clip_shape_starts_.push_back(
        static_cast<std::uint32_t>(list->clip_shapes_.size()));
  }

  // Operations.
  const auto ops = take(op_bytes);
  if (!ops) {
    return invalid_list("operation stream truncated");
  }
  // With memcpy, which implicitly creates the records Op::as() reads.
  list->ops_.resize(ops->size());
  if (!ops->empty()) {
    std::memcpy(list->ops_.data(), ops->data(), ops->size());
  }

  // What drawing the list walks through (#max_drawn_op_count): each
  // operation with its items, and the parts of its clip beyond the first.
  std::uint64_t drawn_units = 0;
  std::vector<ImageHandle> used_images;
  std::unordered_set<ImageHandle> seen_images;
  std::vector<FontId> used_fonts;
  std::unordered_set<FontId> seen_fonts;
  std::vector<std::uint32_t> child_order;
  std::unordered_set<std::uint32_t> seen_children;
  std::vector<std::uint32_t> drawn_children;
  std::uint32_t count = 0;
  for (std::size_t at = 0; at < list->ops_.size(); count++) {
    if (list->ops_.size() - at < op_header_size) {
      return invalid_list("operation header truncated");
    }
    const std::byte* op_header = list->ops_.data() + at;
    const std::uint32_t size = read_value<std::uint32_t>(op_header + 4);
    if (size % 4 != 0 || size > list->ops_.size() - at - op_header_size) {
      return invalid_list("operation size invalid");
    }
    const std::uint32_t clip = read_value<std::uint32_t>(op_header + 8);
    if (clip >= clip_count) {
      return invalid_list("clip index out of range");
    }

    const Op op(op_header);
    if (!is_valid_payload(op.code(), op.payload(), child_count, child_order,
                          seen_children)) {
      return invalid_list("operation payload invalid");
    }
    if (op.code() == OpCode::draw_image) {
      const ImageHandle image = op.as<ImageRecord>().image;
      if (seen_images.insert(image).second) {
        used_images.push_back(image);
      }
    } else if (op.code() == OpCode::draw_glyph_run) {
      const FontId font = op.as<GlyphRunRecord>().font;
      if (seen_fonts.insert(font).second) {
        used_fonts.push_back(font);
      }
    } else if (op.code() == OpCode::draw_list) {
      drawn_children.push_back(op.as<ListRecord>().child);
    }
    const std::uint64_t clip_parts =
        std::uint64_t(list->clip_starts_[clip + 1]) - list->clip_starts_[clip] +
        list->clip_shape_starts_[clip + 1] - list->clip_shape_starts_[clip];
    drawn_units += drawn_items(op) + std::max<std::uint64_t>(clip_parts, 1) - 1;
    if (drawn_units > max_drawn_op_count) {
      return invalid_list("display list draws too many operations");
    }
    at += op_header_size + size;
  }
  if (count != list->op_count_) {
    return invalid_list("operation count does not match");
  }

  // Resources: exactly the ones the operations use, in order of first use.
  const auto read_handles = [&](std::uint32_t n,
                                std::vector<std::uint32_t>& out) {
    const auto bytes = take(std::uint64_t(n) * 4);
    if (!bytes) {
      return false;
    }
    out.resize(n);
    if (n > 0) {
      std::memcpy(out.data(), bytes->data(), bytes->size());
    }
    return true;
  };
  if (!read_handles(image_count, list->images_) ||
      list->images_ != used_images) {
    return invalid_list("image list does not match the operations");
  }
  if (!read_handles(font_count, list->fonts_) || list->fonts_ != used_fonts) {
    return invalid_list("font list does not match the operations");
  }

  // Every child is used, in order: the first uses are 0, 1, 2 ... Checked
  // without allocating anything by child_count, which comes from the input
  // (found by the fuzz target DisplayList: a count near 2^32 asked for
  // 16 GB).
  if (child_order.size() != child_count) {
    return invalid_list("child lists not used in order");
  }
  for (std::uint32_t i = 0; i < child_count; i++) {
    if (child_order[i] != i) {
      return invalid_list("child lists not used in order");
    }
  }
  std::vector<std::uint64_t> child_drawn_ops;
  for (std::uint32_t i = 0; i < child_count; i++) {
    const auto size_bytes = take(4);
    if (!size_bytes) {
      return invalid_list("child list truncated");
    }
    const auto child_bytes =
        take(read_value<std::uint32_t>(size_bytes->data()));
    if (!child_bytes) {
      return invalid_list("child list truncated");
    }
    std::uint64_t child_ops = 0;
    auto child = deserialize_nested(*child_bytes, depth + 1, child_ops);
    if (!child) {
      return std::unexpected(std::move(child.error()));
    }
    list->children_.push_back(std::move(*child));
    child_drawn_ops.push_back(child_ops);
  }

  // A child counts each time it is drawn (a list drawing its child twice,
  // nested 64 times, would be 2^64). Each term is at most
  // max_drawn_op_count, so the sum cannot overflow.
  for (const std::uint32_t child : drawn_children) {
    drawn_units += child_drawn_ops[child];
    if (drawn_units > max_drawn_op_count) {
      return invalid_list("display list draws too many operations");
    }
  }
  drawn_ops = drawn_units;

  if (!rest.empty()) {
    return invalid_list("trailing bytes after the display list");
  }
  list->retain_images();
  return DisplayListRef(std::move(list));
}

}  // namespace ngui::gfx
