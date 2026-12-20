/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief DisplayList: the recorded drawing operations of a view, and their
/// binary form.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ngui::gfx::details {
class DisplayListBuilder;
}  // namespace ngui::gfx::details

namespace ngui::gfx {

class DisplayList;

/// A shared, immutable DisplayList (specification 11.1).
using DisplayListRef = std::shared_ptr<const DisplayList>;

/// The operations of the core profile (specification 11.2) and of the extended
/// profile (specification 16). The values are part of the binary format and
/// never change.
enum class OpCode : std::uint16_t {
  fill_rect = 1,            ///< RectRecord
  fill_rrect = 2,           ///< RRectRecord
  fill_ring = 3,            ///< RingRecord
  fill_ellipse = 4,         ///< RectRecord
  fill_convex_polygon = 5,  ///< PointsRecord, then the points
  stroke_rect = 6,          ///< RectRecord
  stroke_rrect = 7,         ///< RRectRecord
  stroke_polyline = 8,      ///< PointsRecord, then the points
  stroke_arc = 9,           ///< ArcRecord
  draw_lines = 10,          ///< LinesRecord, then the lines
  draw_image = 11,          ///< ImageRecord
  /// GlyphRunRecord, then glyphs, positions, clusters, text; the flags
  /// (extended profile): its QuarterTurn in bits 0 and 1, its false bold width
  /// in 1/16 pixels in bits 2 to 15
  draw_glyph_run = 12,
  draw_list = 13,  ///< ListRecord
  fill_path = 14,  ///< PathRecord, then the verbs and points (extended profile)
  stroke_path =
      15  ///< PathRecord, then the verbs and points (extended profile)
};

/// How far a glyph run is turned clockwise around its origin, in the flags of
/// draw_glyph_run (extended profile, specification 16: the labels of side
/// tabs). The values are part of the binary format.
enum class QuarterTurn : std::uint8_t {
  none = 0,             ///< Upright.
  clockwise = 1,        ///< 90 degrees: read from top to bottom.
  half = 2,             ///< 180 degrees: upside down.
  counterclockwise = 3  ///< 270 degrees: read from bottom to top.
};

// The records are the payloads of the operations, exactly as stored and
// serialized: only 4-byte fields and groups of four bytes, so there is no
// padding, no record needs an alignment above 4 and the layout is the same
// with every compiler (the sizes, the alignment and that they can be copied
// byte by byte are checked below the classes).

/// A LinearGradient as stored in a DisplayList.
struct GradientRecord {
  Point p0;  ///< LinearGradient::p0.
  Point p1;  ///< LinearGradient::p1.
  std::array<GradientStop, LinearGradient::max_stops>
      stops;            ///< LinearGradient::stops; unused ones zero.
  std::uint32_t count;  ///< LinearGradient::count.
};

/// A Paint as stored in a DisplayList; Paint itself has no fixed layout
/// (std::optional).
struct LIBNGUI_EXPORT PaintRecord {
  Color color;                ///< Paint::color.
  float stroke_width;         ///< Paint::stroke_width.
  Paint::Cap cap;             ///< Paint::cap.
  Paint::Join join;           ///< Paint::join.
  std::uint8_t antialias;     ///< Paint::antialias, 0 or 1.
  std::uint8_t has_gradient;  ///< Paint::gradient is set, 0 or 1.
  GradientRecord gradient;    ///< Paint::gradient; all zero if not set.

  /// The record of \a paint.
  /// \param paint The paint to store.
  /// \return The record, with unused gradient stops zero and an absent gradient
  /// all zero.
  [[nodiscard]] static PaintRecord from(const Paint& paint);
  /// The Paint this record stands for.
  /// \return The paint, with a gradient only if #has_gradient is set.
  [[nodiscard]] Paint to_paint() const;
};

/// Payload of fill_rect, fill_ellipse and stroke_rect.
struct RectRecord {
  Rect rect;          ///< The rectangle (for fill_ellipse: its bounds).
  PaintRecord paint;  ///< How to fill or stroke.
};

/// Payload of fill_rrect and stroke_rrect.
struct RRectRecord {
  RRect rrect;        ///< The rounded rectangle, as recorded.
  PaintRecord paint;  ///< How to fill or stroke.
};

/// Payload of fill_ring.
struct RingRecord {
  RRect outer;        ///< Outer edge.
  RRect inner;        ///< Inner edge, inside #outer.
  PaintRecord paint;  ///< How to fill.
};

/// Payload of fill_convex_polygon and stroke_polyline; the points follow.
struct PointsRecord {
  PaintRecord paint;     ///< How to fill or stroke.
  std::uint32_t count;   ///< Number of points that follow.
  std::uint32_t closed;  ///< stroke_polyline: 1 if closed; 0 otherwise.
};

/// Payload of fill_path and stroke_path: then follow `verb_count` PathVerb
/// bytes, padded with zeros to a multiple of 4, and `point_count` points.
struct PathRecord {
  PaintRecord paint;          ///< How to fill or stroke.
  std::uint32_t verb_count;   ///< Number of verbs, at least 1.
  std::uint32_t point_count;  ///< Number of points the verbs need.
  /// fill_path: how the path is filled; stroke_path: FillRule::non_zero.
  FillRule fill_rule;
  std::array<std::uint8_t, 3> reserved;  ///< Zero.
};

/// Payload of stroke_arc.
struct ArcRecord {
  Rect oval;          ///< Bounds of the ellipse.
  float start_deg;    ///< Start angle, 0° at 3 o'clock, clockwise.
  float sweep_deg;    ///< Sweep angle, clockwise if positive.
  PaintRecord paint;  ///< How to stroke.
};

/// Payload of draw_lines; the lines follow.
struct LinesRecord {
  float width;                           ///< Line width.
  Paint::Cap cap;                        ///< The cap of all lines.
  std::array<std::uint8_t, 3> reserved;  ///< Zero.
  std::uint32_t count;                   ///< Number of lines that follow.
};

/// Payload of draw_image.
struct ImageRecord {
  ImageHandle image;  ///< The image; listed in DisplayList::images().
  float alpha;        ///< Multiplied into the image, `[0, 1]`.
  Rect src;           ///< Part of the image, in image pixels.
  Rect dst;           ///< Where to draw it.
};

/// Payload of draw_glyph_run; then follow `glyph_count` glyph indices,
/// `glyph_count` positions, `cluster_count` cluster offsets and `text_bytes`
/// bytes of UTF-8 text, padded with zeros to a multiple of 4.
struct GlyphRunRecord {
  FontId font;                  ///< GlyphRun::font; listed in fonts().
  float size_px;                ///< GlyphRun::size_px.
  Point origin;                 ///< Where the run starts.
  Color color;                  ///< Solid color (text has no gradient).
  std::uint32_t glyph_count;    ///< Number of glyphs and positions.
  std::uint32_t cluster_count;  ///< 0 or #glyph_count.
  std::uint32_t text_bytes;     ///< Length of the text.
};

/// Payload of draw_list.
struct ListRecord {
  std::uint32_t child;  ///< Index into DisplayList::children().
  Point offset;         ///< Where the child list is placed.
};

/// One operation of a DisplayList, as the iterator of DisplayList::ops() yields
/// it. The accessors for a record or its trailing arrays may only be used for
/// the opcodes they belong to, and nothing checks it: for another opcode an
/// accessor reads the payload as the wrong record, and the trailing arrays take
/// their length from it, beyond the operation and, for the last one, beyond the
/// list (undefined behavior). An opcode the list does not know, which
/// DisplayList::deserialize() keeps, has no record accessor at all. Whoever
/// walks a list reads code() before any accessor.
///
/// An Op is a view: it owns nothing and points into the list it comes from. The
/// Op and everything its accessors return, a record, a span or the text, are
/// valid while that list lives, whether the accessor says so or not; hold a
/// DisplayListRef for as long as they are used. Nothing else ends them, because
/// a list never changes (\ref ownership).
class LIBNGUI_EXPORT Op {
 public:
  /// The opcode; may be one this version does not know.
  /// \return The opcode, possibly a value outside OpCode's enumerators.
  [[nodiscard]] OpCode code() const;
  /// The flags of the operation, kept as recorded. What their bits mean
  /// belongs to the opcode and stands there: OpCode::draw_glyph_run is the
  /// only opcode of this version that has any, read by turn() and
  /// false_bold_width(); for every other opcode it knows they are 0.
  /// \return The flags as recorded.
  [[nodiscard]] std::uint16_t flags() const;
  /// draw_glyph_run: how far it is turned around its origin.
  /// \return The turn, from bits 0 and 1 of flags().
  [[nodiscard]] QuarterTurn turn() const;
  /// draw_glyph_run: how far its glyphs are thickened on each side, in pixels
  /// (0 for none).
  /// \return The width added on each side, in pixels, from bits 2 to 15 of
  /// flags() in 1/16 pixels; 0 for none.
  [[nodiscard]] float false_bold_width() const;
  /// Index of the clip region, see DisplayList::clip().
  /// \return The index into the clip table, less than
  /// DisplayList::clip_count().
  [[nodiscard]] std::uint32_t clip_index() const;
  /// The payload: the record and what follows it.
  /// \return The payload's bytes, valid while the list lives.
  [[nodiscard]] std::span<const std::byte> payload() const;

  /// The record at the start of the payload.
  /// \tparam Record The record type of the opcode, e.g. RectRecord for
  /// fill_rect.
  /// \return The record, valid while the list lives.
  template <typename Record>
  [[nodiscard]] const Record& as() const;

  /// fill_convex_polygon, stroke_polyline: the points.
  /// \return The points that follow the PointsRecord, PointsRecord::count of
  /// them.
  [[nodiscard]] std::span<const Point> points() const;
  /// fill_path, stroke_path: the verbs.
  /// \return The verbs that follow the PathRecord, PathRecord::verb_count of
  /// them.
  [[nodiscard]] std::span<const PathVerb> path_verbs() const;
  /// fill_path, stroke_path: the points.
  /// \return The points that follow the verbs, PathRecord::point_count of them.
  [[nodiscard]] std::span<const Point> path_points() const;
  /// fill_path, stroke_path: the path, with its fill rule.
  /// \return A new Path made of path_verbs() and path_points(), with the
  /// record's fill rule.
  [[nodiscard]] Path to_path() const;
  /// draw_lines: the lines.
  /// \return The lines that follow the LinesRecord, LinesRecord::count of them.
  [[nodiscard]] std::span<const Line> lines() const;
  /// draw_glyph_run: the glyph indices.
  /// \return The glyph indices in the font, GlyphRunRecord::glyph_count of
  /// them.
  [[nodiscard]] std::span<const std::uint32_t> glyphs() const;
  /// draw_glyph_run: the glyph positions.
  /// \return A position per glyph, GlyphRunRecord::glyph_count of them.
  [[nodiscard]] std::span<const Point> positions() const;
  /// draw_glyph_run: the cluster offsets, may be empty.
  /// \return A byte offset into text() per glyph; empty if none were recorded.
  [[nodiscard]] std::span<const std::uint32_t> clusters() const;
  /// draw_glyph_run: the source text, may be empty.
  /// \return The UTF-8 text the glyphs were shaped from, valid while the list
  /// lives; empty if none was recorded.
  [[nodiscard]] std::string_view text() const;

 private:
  friend class DisplayList;

  explicit Op(const std::byte* header);

  const std::byte* header_;
};

/// The recorded drawing of one View (specification 11): immutable, reference
/// counted (DisplayListRef) and self-contained. It is thread-safe
/// (\ref threads), because every member only reads a list that never changes:
/// a list recorded on one thread may be drawn, serialized or walked on others,
/// by several at once (the specification calls this thread-neutral).
/// Coordinates are absolute in the space of the list; translations were applied
/// when recording, and Save, Restore and Translate do not appear.
///
/// Every operation refers to a clip region of the clip table, a list of
/// canonical rectangles from Region. Images and fonts are referred to by handle
/// and listed in images() and fonts(); nested lists (draw_list) are held in
/// children().
///
/// Created by the Canvas (Canvas::finish()) or by deserialize(). The binary
/// form of serialize() is the memory layout, little endian and versioned
/// (specification 11.3); it is canonical, so `serialize(deserialize(data))`
/// gives `data` again.
///
/// Lifetime (\ref ownership): a list lives as long as a DisplayListRef to it.
/// What it hands out are views into it: the operations (Op, Iterator, OpRange)
/// and every span of its accessors and of those of Op are valid while the list
/// lives, whether the accessor says so or not, and nothing else ends them,
/// because a list never changes. So do not walk the operations of a reference
/// that is a temporary, as in `for (Op op : make_list()->ops())`: not every
/// compiler keeps the temporary for the loop.
class LIBNGUI_EXPORT DisplayList {
 public:
  /// A forward iterator over the operations: a position in a list, valid while
  /// the list lives, as is the Op it yields.
  class LIBNGUI_EXPORT Iterator {
   public:
    // NOLINTBEGIN(readability-identifier-naming): std::iterator_traits
    using iterator_category = std::forward_iterator_tag;  ///< Forward iterator.
    using value_type = Op;                                ///< Yields Op.
    using difference_type = std::ptrdiff_t;               ///< Distance type.
    // NOLINTEND(readability-identifier-naming)

    /// A position in no list. It is there because a forward iterator can be
    /// default-constructed (std::forward_iterator), not as a sentinel: it is
    /// equal to another one like it and to both ends of the operations of a
    /// list that has none, and to no position in a list that has operations,
    /// its end included. Compare with OpRange::end() to end a loop. It must
    /// not be dereferenced or incremented.
    Iterator() = default;
    /// The current operation.
    /// \return The operation at this position; not for the end.
    [[nodiscard]] Op operator*() const;
    /// Moves to the next operation.
    /// \return This iterator, at the next operation.
    Iterator& operator++();
    /// Moves to the next operation, returns the old position.
    /// \return A copy of the iterator before it moved.
    Iterator operator++(int);
    /// Same position.
    /// \param other The iterator to compare with.
    /// \return Whether both are at the same position.
    bool operator==(const Iterator& other) const = default;

   private:
    friend class DisplayList;

    explicit Iterator(const std::byte* position);

    const std::byte* position_ = nullptr;
  };

  /// The operations, for a range-based for loop: two positions in the list,
  /// valid while the list lives.
  struct OpRange {
    Iterator first;  ///< First operation.
    Iterator last;   ///< Behind the last operation.

    /// #first
    /// \return The first operation; equal to end() if there are none.
    [[nodiscard]] Iterator begin() const { return first; }
    /// #last
    /// \return The position behind the last operation.
    [[nodiscard]] Iterator end() const { return last; }
  };

  /// The current version of the binary format.
  static constexpr std::uint16_t version = 2;

  /// How deep lists nest at most: the levels of draw_list below a list, none
  /// for a list that draws no other list. No DisplayList nests deeper:
  /// Canvas::draw_list() drops a child that would exceed it, counted in
  /// Canvas::discarded_operations(), and deserialize() rejects such data. It is
  /// the one limit of whatever recurses per level, and keeps the stack of
  /// each of them bounded: among others the backends, serialize(),
  /// deserialize(), dump_text() and dump_json(), the exports and the
  /// destruction of nested lists.
  static constexpr int max_depth = 64;

  /// Operations deserialize() accepts in all, counted as drawing the list
  /// visits them: its own, and for each draw_list all those of the child again,
  /// as often as the child is drawn. A child list may be drawn more than once,
  /// so a small input of nested lists could otherwise make the backends visit
  /// 2^64 operations. An operation counts once more for every item it carries
  /// beyond the first (points, path verbs and points, lines, glyphs and text
  /// bytes) and for every rectangle or rounded rectangle of its clip beyond the
  /// first, as drawing and dumping walk through them too. The limit holds for
  /// data from outside only: the Canvas records what the program draws, however
  /// much that is, so a recorded list that draws more serializes to bytes
  /// deserialize() does not read back.
  static constexpr std::uint64_t max_drawn_op_count = 1U << 20;

  /// Gives back the image references the list holds.
  ~DisplayList();
  DisplayList(const DisplayList&) = delete;
  DisplayList& operator=(const DisplayList&) = delete;
  DisplayList(DisplayList&&) = delete;
  DisplayList& operator=(DisplayList&&) = delete;

  /// Bounds of the recording View.
  /// \return The bounds of the recording View, in the list's coordinates.
  [[nodiscard]] Rect bounds() const;
  /// Number of operations.
  /// \return The number of operations, its own only (not those of children()).
  [[nodiscard]] std::uint32_t op_count() const;
  /// The operations in recording order.
  /// \return The range of its operations; empty if there are none.
  [[nodiscard]] OpRange ops() const;

  /// Number of clip regions.
  /// \return The number of entries in the clip table.
  [[nodiscard]] std::uint32_t clip_count() const;
  /// The canonical rectangles of clip region \a index.
  /// \param index The clip region, e.g. Op::clip_index().
  /// \return The rectangles, valid while the list lives; empty if \a index is
  /// not less than clip_count().
  [[nodiscard]] std::span<const IntRect> clip(std::uint32_t index) const;
  /// The rounded rectangles clip region \a index is cut to as well
  /// (Canvas::clip_rrect()), normalized; empty for most.
  /// \param index The clip region, e.g. Op::clip_index().
  /// \return The rounded rectangles, valid while the list lives; empty if there
  /// are none or \a index is not less than clip_count().
  [[nodiscard]] std::span<const RRect> clip_shapes(std::uint32_t index) const;

  /// All images the operations use, in order of first use. The list holds a
  /// reference to each of them in ImageRegistry::get_default(), as far as it
  /// knows them.
  /// \return The handles, each once; empty if no operation draws an image.
  [[nodiscard]] std::span<const ImageHandle> images() const;
  /// All fonts the operations use, in order of first use.
  /// \return The font ids, each once; empty if no operation draws text.
  [[nodiscard]] std::span<const FontId> fonts() const;
  /// All nested lists, in order of first use.
  /// \return The nested lists, each once; empty if there is no draw_list.
  [[nodiscard]] std::span<const DisplayListRef> children() const;

  /// The binary form (specification 11.3).
  /// \return The canonical bytes, little endian, which deserialize() reads
  /// back.
  [[nodiscard]] std::vector<std::byte> serialize() const;
  /// Reads a binary form; the boundary for data from outside. It accepts the
  /// canonical form of a valid list and nothing else:
  /// - the structure adds up: magic, #version, lengths, counts and clip
  ///   indices, with no byte left over;
  /// - every clip is a canonical Region, its rounded rectangles finite and
  ///   normalized;
  /// - every operation of an opcode this version knows is one the Canvas could
  ///   have recorded: finite coordinates, valid paints and enumerators, array
  ///   lengths that match the payload, glyph clusters in order, reserved fields
  ///   0 and, for every opcode but draw_glyph_run, flags 0;
  /// - images, fonts and child lists are listed exactly as the operations use
  ///   them, in order of first use;
  /// - the lists nest at most #max_depth levels and draw at most
  ///   #max_drawn_op_count operations, counted with their items and clips as
  ///   there.
  ///
  /// An operation of an opcode this version does not know is kept as it is,
  /// with any flags and any payload whose size is a multiple of 4
  /// (specification 11.2). The Canvas records no such operation; serialize()
  /// writes it back unchanged, and whoever walks the list has to skip it
  /// (Op::code()).
  /// \param data The bytes of a binary form.
  /// \return The list, its own copy of the data; ErrorCode::bad_data if \a data
  /// is not valid as described.
  [[nodiscard]] static std::expected<DisplayListRef, Error> deserialize(
      std::span<const std::byte> data);

 private:
  friend class details::DisplayListBuilder;

  DisplayList() = default;

  [[nodiscard]] static std::expected<DisplayListRef, Error> deserialize_nested(
      std::span<const std::byte> data, int depth, std::uint64_t& drawn_ops);
  void retain_images();

  Rect bounds_ = {0, 0, 0, 0};
  std::uint32_t op_count_ = 0;
  // The levels of draw_list below this list: 0 without a child, otherwise one
  // more than the deepest of children_.
  int depth_ = 0;
  std::vector<std::byte> ops_;
  std::vector<std::uint32_t> clip_starts_;
  std::vector<IntRect> clip_rects_;
  std::vector<std::uint32_t> clip_shape_starts_;
  std::vector<RRect> clip_shapes_;
  std::vector<ImageHandle> images_;
  std::vector<ImageHandle> retained_images_;
  std::vector<FontId> fonts_;
  std::vector<DisplayListRef> children_;
};

/// Size of the header in front of every payload in the operation stream:
/// opcode, flags, payload size, clip index (specification 11.2).
inline constexpr std::size_t op_header_size = 12;

namespace details {

// Whether a T can be read in place in the operation stream of a list, as
// Op::as() reads a record and Op::points(), Op::lines() ... read the arrays
// behind it. It is trivially copyable with a trivial copy constructor, hence
// an implicit-lifetime type: the bytes written with memcpy are an object of
// it (see Op::as()). And it needs no alignment above the 4 the stream gives.
template <typename T>
inline constexpr bool is_readable_in_place =
    std::is_trivially_copyable_v<T> &&
    std::is_trivially_copy_constructible_v<T> && alignof(T) <= 4;

}  // namespace details

template <typename Record>
const Record& Op::as() const {
  // Why there is a Record at this address: the bytes of the payload were
  // written with memcpy into the list's own buffer, by the builder when
  // recording and by deserialize() when reading, and that implicitly creates
  // the object there (C++20, P0593), the record being an implicit-lifetime
  // type.
  // Why it is aligned: the buffer is a std::vector's allocation, aligned for
  // every object that fits into it; each operation starts at a multiple of 4
  // in it, because the header has 12 bytes and every payload size is a
  // multiple of 4 (padded() in the builder, check_op_header() in
  // deserialize()); and no record needs more than 4.
  static_assert(details::is_readable_in_place<Record>);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return *reinterpret_cast<const Record*>(payload().data());
}

static_assert(sizeof(GradientRecord) == 100);
static_assert(sizeof(PaintRecord) == 124);
static_assert(sizeof(RectRecord) == 140);
static_assert(sizeof(RRectRecord) == 156);
static_assert(sizeof(RingRecord) == 188);
static_assert(sizeof(PointsRecord) == 132);
static_assert(sizeof(PathRecord) == 136);
static_assert(sizeof(ArcRecord) == 148);
static_assert(sizeof(LinesRecord) == 12);
static_assert(sizeof(ImageRecord) == 40);
static_assert(sizeof(GlyphRunRecord) == 44);
static_assert(sizeof(ListRecord) == 12);

// The records, also those no Op::as() of the library is instantiated for,
// and the elements of the arrays that follow them. A field wider than 4
// bytes, or a member with a constructor of its own, fails here.
static_assert(details::is_readable_in_place<GradientRecord>);
static_assert(details::is_readable_in_place<PaintRecord>);
static_assert(details::is_readable_in_place<RectRecord>);
static_assert(details::is_readable_in_place<RRectRecord>);
static_assert(details::is_readable_in_place<RingRecord>);
static_assert(details::is_readable_in_place<PointsRecord>);
static_assert(details::is_readable_in_place<PathRecord>);
static_assert(details::is_readable_in_place<ArcRecord>);
static_assert(details::is_readable_in_place<LinesRecord>);
static_assert(details::is_readable_in_place<ImageRecord>);
static_assert(details::is_readable_in_place<GlyphRunRecord>);
static_assert(details::is_readable_in_place<ListRecord>);
static_assert(details::is_readable_in_place<Point>);
static_assert(details::is_readable_in_place<Line>);
static_assert(details::is_readable_in_place<PathVerb>);
static_assert(details::is_readable_in_place<std::uint32_t>);

}  // namespace ngui::gfx
