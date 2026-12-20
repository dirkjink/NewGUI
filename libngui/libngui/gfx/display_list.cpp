/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/display_list.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rrect.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ngui::gfx {

static_assert(
    std::endian::native == std::endian::little,
    "the binary form of a DisplayList is the little-endian memory layout");

namespace {

// "NGDL" in the first four bytes.
constexpr std::uint32_t magic = 0x4c44474e;
constexpr std::size_t header_size = 48;

// The value at \a offset in \a data, which must hold it.
template <typename T>
T read_value(std::span<const std::byte> data, std::size_t offset = 0) {
  T value{};
  std::memcpy(&value, data.subspan(offset, sizeof(T)).data(), sizeof(T));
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

// The operation whose header is at \a header: the header and the payload.
std::span<const std::byte> op_span(const std::byte* header) {
  const std::span<const std::byte> fixed(header, op_header_size);
  return {header, op_header_size + read_value<std::uint32_t>(fixed, 4)};
}

// The array that follows the record of an operation whose header is at
// \a header, \a skip bytes further.
template <typename T, typename Record>
const T* trailing(const std::byte* header, std::size_t skip = 0) {
  const std::size_t offset = op_header_size + sizeof(Record) + skip;
  // Written with memcpy as the record, and aligned as it is (Op::as()): the
  // record's size is a multiple of 4, and so is every \a skip a caller gives.
  static_assert(details::is_readable_in_place<T> && sizeof(Record) % 4 == 0);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const T*>(op_span(header).subspan(offset).data());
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
  if (record.cap > static_cast<std::uint8_t>(Paint::Cap::square) ||
      record.join > static_cast<std::uint8_t>(Paint::Join::bevel) ||
      record.antialias > 1 || record.has_gradient > 1) {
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

// The canonical banded form a Region keeps (Region::Support), checked in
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

// Checks the payload of fill_convex_polygon or stroke_polyline.
bool is_valid_points_payload(OpCode code, std::span<const std::byte> payload) {
  if (payload.size() < sizeof(PointsRecord)) {
    return false;
  }
  const auto record = read_value<PointsRecord>(payload);
  const bool polygon = code == OpCode::fill_convex_polygon;
  if (record.count < (polygon ? 3U : 2U) ||
      record.closed > (polygon ? 0U : 1U) ||
      payload.size() !=
          sizeof(PointsRecord) + static_cast<std::uint64_t>(record.count) * 8 ||
      !is_valid(record.paint)) {
    return false;
  }
  const auto points =
      read_array<Point>(payload, sizeof(PointsRecord), record.count);
  return std::ranges::all_of(points,
                             [](const Point& p) { return p.is_finite(); });
}

// Checks the payload of fill_path or stroke_path.
bool is_valid_path_payload(OpCode code, std::span<const std::byte> payload) {
  if (payload.size() < sizeof(PathRecord)) {
    return false;
  }
  const auto record = read_value<PathRecord>(payload);
  const std::uint64_t verb_bytes =
      (static_cast<std::uint64_t>(record.verb_count) + 3) & ~3ULL;
  if (record.verb_count == 0 || record.reserved[0] != 0 ||
      record.reserved[1] != 0 || record.reserved[2] != 0 ||
      record.fill_rule > static_cast<std::uint8_t>(code == OpCode::fill_path
                                                       ? FillRule::even_odd
                                                       : FillRule::non_zero) ||
      payload.size() !=
          sizeof(PathRecord) + verb_bytes +
              static_cast<std::uint64_t>(record.point_count) * 8 ||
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

// Checks the payload of draw_lines.
bool is_valid_lines_payload(std::span<const std::byte> payload) {
  if (payload.size() < sizeof(LinesRecord)) {
    return false;
  }
  const auto record = read_value<LinesRecord>(payload);
  if (!is_finite(record.width) || record.width < 0 || record.cap > 2 ||
      record.reserved[0] != 0 || record.reserved[1] != 0 ||
      record.reserved[2] != 0 || record.count == 0 ||
      payload.size() !=
          sizeof(LinesRecord) +
              static_cast<std::uint64_t>(record.count) * sizeof(Line)) {
    return false;
  }
  const auto lines =
      read_array<Line>(payload, sizeof(LinesRecord), record.count);
  return std::ranges::all_of(lines, [](const Line& line) {
    return line.p0.is_finite() && line.p1.is_finite() && line.color.is_valid();
  });
}

// Checks the payload of draw_glyph_run.
bool is_valid_glyph_run_payload(std::span<const std::byte> payload) {
  if (payload.size() < sizeof(GlyphRunRecord)) {
    return false;
  }
  const auto record = read_value<GlyphRunRecord>(payload);
  const std::uint64_t glyphs = record.glyph_count;
  const std::uint64_t text_padded =
      (static_cast<std::uint64_t>(record.text_bytes) + 3) & ~3ULL;
  const std::uint64_t expected =
      sizeof(GlyphRunRecord) + (glyphs * 4) + (glyphs * 8) +
      (static_cast<std::uint64_t>(record.cluster_count) * 4) + text_padded;
  if (payload.size() != expected || !is_finite(record.size_px) ||
      record.size_px <= 0 || !record.origin.is_finite() ||
      !record.color.is_valid() || glyphs == 0 ||
      (record.cluster_count != 0 && record.cluster_count != glyphs) ||
      (record.cluster_count != 0 && record.text_bytes == 0)) {
    return false;
  }
  const std::size_t positions_at = sizeof(GlyphRunRecord) + (glyphs * 4);
  const std::size_t clusters_at = positions_at + (glyphs * 8);
  const std::size_t text_at =
      clusters_at + (static_cast<std::size_t>(record.cluster_count) * 4);
  const auto positions = read_array<Point>(payload, positions_at, glyphs);
  const auto clusters =
      read_array<std::uint32_t>(payload, clusters_at, record.cluster_count);
  const bool ascending = std::ranges::is_sorted(clusters);
  const bool descending = std::ranges::is_sorted(clusters, std::greater<>());
  return std::ranges::all_of(positions,
                             [](const Point& p) { return p.is_finite(); }) &&
         (ascending || descending) &&
         std::ranges::all_of(
             clusters,
             [&](std::uint32_t c) { return c < record.text_bytes; }) &&
         all_zero(payload.subspan(text_at + record.text_bytes));
}

// Checks the payload of draw_list and notes the first use of its child.
bool is_valid_list_payload(std::span<const std::byte> payload,
                           std::uint32_t child_count,
                           std::vector<std::uint32_t>& child_order,
                           std::unordered_set<std::uint32_t>& seen_children) {
  if (payload.size() != sizeof(ListRecord)) {
    return false;
  }
  const auto record = read_value<ListRecord>(payload);
  if (record.child >= child_count || !record.offset.is_finite()) {
    return false;
  }
  if (seen_children.insert(record.child).second) {
    child_order.push_back(record.child);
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
      const auto record = read_value<RectRecord>(payload);
      return record.rect.is_finite() && is_valid(record.paint);
    }
    case OpCode::fill_rrect:
    case OpCode::stroke_rrect: {
      if (payload.size() != sizeof(RRectRecord)) {
        return false;
      }
      const auto record = read_value<RRectRecord>(payload);
      return is_finite(record.rrect) && is_valid(record.paint);
    }
    case OpCode::fill_ring: {
      if (payload.size() != sizeof(RingRecord)) {
        return false;
      }
      const auto record = read_value<RingRecord>(payload);
      return is_finite(record.outer) && is_finite(record.inner) &&
             is_valid(record.paint);
    }
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_polyline:
      return is_valid_points_payload(code, payload);
    case OpCode::fill_path:
    case OpCode::stroke_path:
      return is_valid_path_payload(code, payload);
    case OpCode::stroke_arc: {
      if (payload.size() != sizeof(ArcRecord)) {
        return false;
      }
      const auto record = read_value<ArcRecord>(payload);
      return record.oval.is_finite() && is_finite(record.start_deg) &&
             is_finite(record.sweep_deg) && is_valid(record.paint);
    }
    case OpCode::draw_lines:
      return is_valid_lines_payload(payload);
    case OpCode::draw_image: {
      if (payload.size() != sizeof(ImageRecord)) {
        return false;
      }
      const auto record = read_value<ImageRecord>(payload);
      return record.image != 0 && record.alpha >= 0 && record.alpha <= 1 &&
             record.src.is_finite() && record.dst.is_finite();
    }
    case OpCode::draw_glyph_run:
      return is_valid_glyph_run_payload(payload);
    case OpCode::draw_list:
      return is_valid_list_payload(payload, child_count, child_order,
                                   seen_children);
  }
  return payload.size() % 4 == 0;
}

// Whether the flags of an operation \a code are reserved, that is 0
// (specification 11.2): of every opcode this version knows but
// draw_glyph_run, which keeps its turn and its false bold width there. An
// unknown opcode keeps whatever flags it has, as it keeps its payload.
bool has_reserved_flags(OpCode code) {
  switch (code) {
    case OpCode::fill_rect:
    case OpCode::fill_rrect:
    case OpCode::fill_ring:
    case OpCode::fill_ellipse:
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_rect:
    case OpCode::stroke_rrect:
    case OpCode::stroke_polyline:
    case OpCode::stroke_arc:
    case OpCode::draw_lines:
    case OpCode::draw_image:
    case OpCode::draw_list:
    case OpCode::fill_path:
    case OpCode::stroke_path:
      return true;
    case OpCode::draw_glyph_run:
      return false;
  }
  return false;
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
      items = static_cast<std::uint64_t>(op.as<PathRecord>().verb_count) +
              op.as<PathRecord>().point_count;
      break;
    case OpCode::draw_lines:
      items = op.as<LinesRecord>().count;
      break;
    case OpCode::draw_glyph_run:
      items = static_cast<std::uint64_t>(op.as<GlyphRunRecord>().glyph_count) +
              op.as<GlyphRunRecord>().text_bytes;
      break;
    default:
      break;
  }
  return std::max<std::uint64_t>(items, 1);
}

// The part of the input deserialize_nested() has not read yet, taken from
// the front piece by piece.
class ByteReader {
 public:
  explicit ByteReader(std::span<const std::byte> rest) : rest_(rest) {}

  // The next \a size bytes, or nothing if fewer are left.
  std::optional<std::span<const std::byte>> take(std::uint64_t size) {
    if (size > rest_.size()) {
      return std::nullopt;
    }
    const std::span<const std::byte> part =
        rest_.first(static_cast<std::size_t>(size));
    rest_ = rest_.subspan(static_cast<std::size_t>(size));
    return part;
  }

  // Whether all bytes have been taken.
  [[nodiscard]] bool empty() const { return rest_.empty(); }

 private:
  std::span<const std::byte> rest_;
};

// Checks the depth and the fixed fields of the header at the start of
// \a data.
std::expected<void, Error> check_header(std::span<const std::byte> data,
                                        int depth) {
  if (depth > DisplayList::max_depth) {
    return invalid_list("display lists nested too deeply");
  }
  if (data.size() < header_size) {
    return invalid_list("display list shorter than its header");
  }

  const std::span<const std::byte> header = data.first(header_size);
  if (read_value<std::uint32_t>(header) != magic) {
    return invalid_list("not a display list");
  }
  if (read_value<std::uint16_t>(header, 4) != DisplayList::version) {
    return invalid_list("unsupported display list version");
  }
  if (read_value<std::uint16_t>(header, 6) != 0) {
    return invalid_list("reserved header field not zero");
  }
  return {};
}

// The clip table of the list being read.
struct ClipTable {
  std::vector<std::uint32_t>* starts;
  std::vector<IntRect>* rects;
  std::vector<std::uint32_t>* shape_starts;
  std::vector<RRect>* shapes;
};

// Reads the rectangles of one clip, which must be a canonical region, into
// \a table.
std::expected<void, Error> read_clip_rects(ByteReader& reader,
                                           ClipTable& table) {
  const auto count_bytes = reader.take(4);
  if (!count_bytes) {
    return invalid_list("clip table truncated");
  }
  const auto count = read_value<std::uint32_t>(*count_bytes);
  const auto rect_bytes =
      reader.take(static_cast<std::uint64_t>(count) * sizeof(IntRect));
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

  table.rects->insert(table.rects->end(), rects.begin(), rects.end());
  table.starts->push_back(static_cast<std::uint32_t>(table.rects->size()));
  return {};
}

// Reads the rounded rectangles of one clip, which must be finite and
// normalized, into \a table.
std::expected<void, Error> read_clip_shapes(ByteReader& reader,
                                            ClipTable& table) {
  const auto shape_count_bytes = reader.take(4);
  if (!shape_count_bytes) {
    return invalid_list("clip table truncated");
  }
  const auto shape_count = read_value<std::uint32_t>(*shape_count_bytes);
  const auto shape_bytes =
      reader.take(static_cast<std::uint64_t>(shape_count) * sizeof(RRect));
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
  table.shapes->insert(table.shapes->end(), shapes.begin(), shapes.end());
  table.shape_starts->push_back(
      static_cast<std::uint32_t>(table.shapes->size()));
  return {};
}

// Reads \a clip_count clips into \a table.
std::expected<void, Error> read_clip_table(ByteReader& reader,
                                           std::uint32_t clip_count,
                                           ClipTable table) {
  table.starts->push_back(0);
  table.shape_starts->push_back(0);
  for (std::uint32_t i = 0; i < clip_count; i++) {
    if (auto rects = read_clip_rects(reader, table); !rects) {
      return std::unexpected(std::move(rects.error()));
    }
    if (auto shapes = read_clip_shapes(reader, table); !shapes) {
      return std::unexpected(std::move(shapes.error()));
    }
  }
  return {};
}

// What the operations of the list being read use and draw.
struct OpUse {
  // What drawing the list walks through (#max_drawn_op_count): each
  // operation with its items, and the parts of its clip beyond the first.
  std::uint64_t drawn_units = 0;
  std::vector<ImageHandle> images;
  std::unordered_set<ImageHandle> seen_images;
  std::vector<FontId> fonts;
  std::unordered_set<FontId> seen_fonts;
  std::vector<std::uint32_t> child_order;
  std::unordered_set<std::uint32_t> seen_children;
  std::vector<std::uint32_t> drawn_children;
};

// Notes the image, font or child list the valid operation \a op uses.
void note_resource(const Op& op, OpUse& use) {
  if (op.code() == OpCode::draw_image) {
    const ImageHandle image = op.as<ImageRecord>().image;
    if (use.seen_images.insert(image).second) {
      use.images.push_back(image);
    }
  } else if (op.code() == OpCode::draw_glyph_run) {
    const FontId font = op.as<GlyphRunRecord>().font;
    if (use.seen_fonts.insert(font).second) {
      use.fonts.push_back(font);
    }
  } else if (op.code() == OpCode::draw_list) {
    use.drawn_children.push_back(op.as<ListRecord>().child);
  }
}

// The child lists and clips the operations of the list being read refer to.
struct OpLimits {
  std::uint32_t child_count;
  std::span<const std::uint32_t> clip_starts;
  std::span<const std::uint32_t> clip_shape_starts;
};

// Checks the header of the operation at \a at in the stream \a ops: complete,
// its payload within the stream, its clip index below \a clip_count (the
// flags depend on the opcode: check_op()). The size of its payload.
std::expected<std::uint32_t, Error> check_op_header(
    std::span<const std::byte> ops, std::size_t at, std::uint32_t clip_count) {
  if (ops.size() - at < op_header_size) {
    return invalid_list("operation header truncated");
  }
  const std::span<const std::byte> op_header = ops.subspan(at, op_header_size);
  const auto size = read_value<std::uint32_t>(op_header, 4);
  if (size % 4 != 0 || size > ops.size() - at - op_header_size) {
    return invalid_list("operation size invalid");
  }
  const auto clip = read_value<std::uint32_t>(op_header, 8);
  if (clip >= clip_count) {
    return invalid_list("clip index out of range");
  }
  return size;
}

// Checks the flags and the payload of \a op, whose header is valid, notes
// what it uses in \a use and adds what drawing it walks through.
std::expected<void, Error> check_op(const Op& op, const OpLimits& limits,
                                    OpUse& use) {
  if (has_reserved_flags(op.code()) && op.flags() != 0) {
    return invalid_list("reserved operation flags not zero");
  }
  if (!is_valid_payload(op.code(), op.payload(), limits.child_count,
                        use.child_order, use.seen_children)) {
    return invalid_list("operation payload invalid");
  }
  note_resource(op, use);
  const std::uint32_t clip = op.clip_index();
  const std::uint64_t clip_parts =
      static_cast<std::uint64_t>(limits.clip_starts[clip + 1]) -
      limits.clip_starts[clip] + limits.clip_shape_starts[clip + 1] -
      limits.clip_shape_starts[clip];
  use.drawn_units +=
      drawn_items(op) + std::max<std::uint64_t>(clip_parts, 1) - 1;
  if (use.drawn_units > DisplayList::max_drawn_op_count) {
    return invalid_list("display list draws too many operations");
  }
  return {};
}

// Reads \a n handles into \a out; false if the input is too short.
bool read_handles(ByteReader& reader, std::uint32_t n,
                  std::vector<std::uint32_t>& out) {
  const auto bytes = reader.take(static_cast<std::uint64_t>(n) * 4);
  if (!bytes) {
    return false;
  }
  out.resize(n);
  if (n > 0) {
    std::memcpy(out.data(), bytes->data(), bytes->size());
  }
  return true;
}

// Whether the first uses of the child lists, \a child_order, are 0, 1, 2 ...
// up to \a child_count.
bool children_in_order(std::span<const std::uint32_t> child_order,
                       std::uint32_t child_count) {
  if (child_order.size() != child_count) {
    return false;
  }
  for (std::uint32_t i = 0; i < child_count; i++) {
    if (child_order[i] != i) {
      return false;
    }
  }
  return true;
}

// Adds to \a drawn_units what each child list takes each time it is drawn;
// false as soon as the sum exceeds max_drawn_op_count.
bool add_child_draws(std::uint64_t& drawn_units,
                     std::span<const std::uint32_t> drawn_children,
                     std::span<const std::uint64_t> child_drawn_ops) {
  for (const std::uint32_t child : drawn_children) {
    drawn_units += child_drawn_ops[child];
    if (drawn_units > DisplayList::max_drawn_op_count) {
      return false;
    }
  }
  return true;
}

}  // namespace

Op::Op(const std::byte* header) : header_(header) {}

OpCode Op::code() const {
  return static_cast<OpCode>(read_value<std::uint16_t>(op_span(header_)));
}

std::uint16_t Op::flags() const {
  return read_value<std::uint16_t>(op_span(header_), 2);
}

QuarterTurn Op::turn() const { return static_cast<QuarterTurn>(flags() & 3U); }

float Op::false_bold_width() const {
  return static_cast<float>(flags() >> 2) / 16.0F;
}

std::uint32_t Op::clip_index() const {
  return read_value<std::uint32_t>(op_span(header_), 8);
}

std::span<const std::byte> Op::payload() const {
  return op_span(header_).subspan(op_header_size);
}

std::span<const Point> Op::points() const {
  return {trailing<Point, PointsRecord>(header_), as<PointsRecord>().count};
}

std::span<const PathVerb> Op::path_verbs() const {
  return {trailing<PathVerb, PathRecord>(header_), as<PathRecord>().verb_count};
}

std::span<const Point> Op::path_points() const {
  const auto& record = as<PathRecord>();
  const std::size_t verb_bytes =
      (static_cast<std::size_t>(record.verb_count) + 3) &
      ~static_cast<std::size_t>(3);
  // The points follow the verbs, written with memcpy as the record (as()).
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto* points = reinterpret_cast<const Point*>(
      trailing<std::byte, PathRecord>(header_, verb_bytes));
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
  // The positions follow the glyphs, written with memcpy as the record.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto* first = reinterpret_cast<const Point*>(ids.data() + ids.size());
  return {first, ids.size()};
}

std::span<const std::uint32_t> Op::clusters() const {
  const std::span<const Point> origins = positions();
  const auto* first =
      // The clusters follow the positions, written with memcpy as the record.
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
      reinterpret_cast<const std::uint32_t*>(origins.data() + origins.size());
  return {first, as<GlyphRunRecord>().cluster_count};
}

std::string_view Op::text() const {
  const std::span<const std::uint32_t> starts = clusters();
  const auto* first =
      // The text follows the clusters, written with memcpy as the record.
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
      reinterpret_cast<const char*>(starts.data() + starts.size());
  return {first, as<GlyphRunRecord>().text_bytes};
}

DisplayList::Iterator::Iterator(const std::byte* position)
    : position_(position) {}

Op DisplayList::Iterator::operator*() const { return Op(position_); }

DisplayList::Iterator& DisplayList::Iterator::operator++() {
  position_ = std::to_address(op_span(position_).end());
  return *this;
}

DisplayList::Iterator DisplayList::Iterator::operator++(int) {
  Iterator previous = *this;
  ++*this;
  return previous;
}

DisplayList::~DisplayList() {
  for (const ImageHandle image : retained_images_) {
    (void)ImageRegistry::get_default().release(image);
  }
}

void DisplayList::retain_images() {
  // Only the images the registry knows: a deserialized list may name
  // handles of another process, which this process may hand out later for
  // other images.
  for (const ImageHandle image : images_) {
    if (ImageRegistry::get_default().retain(image).has_value()) {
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
  return {.first = Iterator(ops_.data()),
          .last = Iterator(std::to_address(ops_.end()))};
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
  if (auto checked = check_header(data, depth); !checked) {
    return std::unexpected(std::move(checked.error()));
  }

  const std::span<const std::byte> header = data.first(header_size);
  std::shared_ptr<DisplayList> list(new DisplayList());
  list->bounds_ = read_value<Rect>(header, 8);
  list->op_count_ = read_value<std::uint32_t>(header, 24);
  const auto op_bytes = read_value<std::uint32_t>(header, 28);
  const auto clip_count = read_value<std::uint32_t>(header, 32);
  const auto image_count = read_value<std::uint32_t>(header, 36);
  const auto font_count = read_value<std::uint32_t>(header, 40);
  const auto child_count = read_value<std::uint32_t>(header, 44);
  if (!list->bounds_.is_finite()) {
    return invalid_list("display list bounds not finite");
  }

  ByteReader reader(data.subspan(header_size));

  // Clip table: every clip must be a canonical region, its rounded
  // rectangles normalized and finite.
  if (auto clips = read_clip_table(reader, clip_count,
                                   {.starts = &list->clip_starts_,
                                    .rects = &list->clip_rects_,
                                    .shape_starts = &list->clip_shape_starts_,
                                    .shapes = &list->clip_shapes_});
      !clips) {
    return std::unexpected(std::move(clips.error()));
  }

  // Operations.
  const auto ops = reader.take(op_bytes);
  if (!ops) {
    return invalid_list("operation stream truncated");
  }
  // With memcpy, which implicitly creates the records Op::as() reads.
  list->ops_.resize(ops->size());
  if (!ops->empty()) {
    std::memcpy(list->ops_.data(), ops->data(), ops->size());
  }

  OpUse use;
  const OpLimits limits = {.child_count = child_count,
                           .clip_starts = list->clip_starts_,
                           .clip_shape_starts = list->clip_shape_starts_};
  std::uint32_t count = 0;
  for (std::size_t at = 0; at < list->ops_.size(); count++) {
    const auto size = check_op_header(list->ops_, at, clip_count);
    if (!size) {
      return std::unexpected(size.error());
    }
    const Op op(std::span(list->ops_).subspan(at).data());
    if (auto checked = check_op(op, limits, use); !checked) {
      return std::unexpected(std::move(checked.error()));
    }
    at += op_header_size + *size;
  }
  if (count != list->op_count_) {
    return invalid_list("operation count does not match");
  }

  // Resources: exactly the ones the operations use, in order of first use.
  if (!read_handles(reader, image_count, list->images_) ||
      list->images_ != use.images) {
    return invalid_list("image list does not match the operations");
  }
  if (!read_handles(reader, font_count, list->fonts_) ||
      list->fonts_ != use.fonts) {
    return invalid_list("font list does not match the operations");
  }

  // Every child is used, in order: the first uses are 0, 1, 2 ... Checked
  // without allocating anything by child_count, which comes from the input
  // (found by the fuzz target DisplayList: a count near 2^32 asked for
  // 16 GB).
  if (!children_in_order(use.child_order, child_count)) {
    return invalid_list("child lists not used in order");
  }
  std::vector<std::uint64_t> child_drawn_ops;
  for (std::uint32_t i = 0; i < child_count; i++) {
    const auto size_bytes = reader.take(4);
    if (!size_bytes) {
      return invalid_list("child list truncated");
    }
    const auto child_bytes =
        reader.take(read_value<std::uint32_t>(*size_bytes));
    if (!child_bytes) {
      return invalid_list("child list truncated");
    }
    std::uint64_t child_ops = 0;
    auto child = deserialize_nested(*child_bytes, depth + 1, child_ops);
    if (!child) {
      return std::unexpected(std::move(child.error()));
    }
    list->depth_ = std::max(list->depth_, (*child)->depth_ + 1);
    list->children_.push_back(std::move(*child));
    child_drawn_ops.push_back(child_ops);
  }

  // A child counts each time it is drawn (a list drawing its child twice,
  // nested 64 times, would be 2^64). Each term is at most
  // max_drawn_op_count, so the sum cannot overflow.
  std::uint64_t drawn_units = use.drawn_units;
  if (!add_child_draws(drawn_units, use.drawn_children, child_drawn_ops)) {
    return invalid_list("display list draws too many operations");
  }
  drawn_ops = drawn_units;

  if (!reader.empty()) {
    return invalid_list("trailing bytes after the display list");
  }
  list->retain_images();
  return DisplayListRef(std::move(list));
}

}  // namespace ngui::gfx
