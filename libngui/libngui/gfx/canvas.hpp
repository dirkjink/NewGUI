// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Canvas: records the drawing of one view into a DisplayList.

#include <libngui/export.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/rrect.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace ngui::gfx::details {
class DisplayListBuilder;
}  // namespace ngui::gfx::details

namespace ngui::gfx {

class ImageRegistry;

/// Records the drawing of one View into a DisplayList (specification 6). The
/// Canvas replaces the drawing calls of Haiku's BView: it has no drawing state
/// besides translation, clip and text turn, every operation gets its Paint.
///
/// - **State:** save() and restore() keep translation, clip and text turn
///   on a stack; translate() moves all following coordinates (no scaling or
///   rotation in the core profile). set_text_turn() turns the text drawn
///   after it by quarter turns (extended profile, specification 16).
/// - **Clip:** a Region in whole pixels, initially the rounded bounds.
///   clip_rect() intersects, clip_out_rect() subtracts; the rectangle is
///   translated first and then rounded with `floor(v + 0.5)`
///   (specification 7). While the clip is empty, drawing operations are
///   dropped.
/// - **Invalid input** (NaN or infinity, negative widths, invalid paints,
///   too few points for a polygon, an image handle 0 …) drops the
///   operation, deterministically on every backend (specification 6.2); in
///   debug builds with a diagnostic (set_diagnostic_handler()). Empty input (an
///   empty rectangle, an empty Path, no lines) has no effect and is dropped as
///   well, without counting as invalid (specification 4.1). After finish(),
///   every call does nothing and counts nothing.
/// - **Recording:** coordinates are stored translated, gradients included;
///   rounded rectangles are stored normalized (RRect::normalized()), so that
///   every backend draws the same radii.
///
/// Not thread-safe: a Canvas belongs to the thread that records, normally the
/// looper of its window.
class LIBNGUI_EXPORT Canvas {
 public:
  /// A Canvas for a View with the given bounds; bounds that are not finite give
  /// an empty Canvas.
  /// \param bounds The view's bounds, in its coordinates; also the initial
  /// clip, rounded to whole pixels.
  explicit Canvas(const Rect& bounds);
  ~Canvas();

  /// Not copyable.
  Canvas(const Canvas&) = delete;
  /// Not copyable.
  Canvas& operator=(const Canvas&) = delete;
  Canvas(Canvas&&) = delete;
  Canvas& operator=(Canvas&&) = delete;

  /// Pushes translation, clip and text turn.
  void save();
  /// Pops translation, clip and text turn; without a matching save() a
  /// programming error (an assertion in debug builds, ignored otherwise).
  void restore();
  /// Moves all following coordinates by `(dx, dy)`.
  /// \param dx Horizontal offset, in logical pixels; adds to earlier
  /// translations. A result that is not finite drops the call.
  /// \param dy Vertical offset, in logical pixels.
  void translate(float dx, float dy);

  /// Turns the glyph runs drawn after it by \a turn clockwise around \a pivot
  /// (instead of an earlier turn; QuarterTurn::none for none), as Haiku's
  /// SetTransform() turned the labels of side tabs. Other operations and the
  /// clip are not turned.
  /// \param turn The clockwise turn; QuarterTurn::none turns nothing.
  /// \param pivot The point turned around, in the current (translated)
  /// coordinates.
  void set_text_turn(QuarterTurn turn, Point pivot);

  /// `clip := clip ∩ round(rect)`.
  /// \param rect The rectangle to intersect with, in the current coordinates.
  void clip_rect(const Rect& rect);
  /// `clip := clip \ round(rect)`.
  /// \param rect The rectangle to subtract, in the current coordinates.
  void clip_out_rect(const Rect& rect);
  /// `clip := clip ∩ rrect`: the region is cut to the
  /// rectangle's rounded bounds, and drawing besides to
  /// the rounded rectangle, anti-aliased where the backend
  /// can (specification 7.1).
  /// \param rrect The rounded rectangle to clip to, in the current
  /// coordinates.
  void clip_rrect(const RRect& rrect);

  /// Fills \a rect (rule A1).
  /// \param rect The rectangle, in the current coordinates.
  /// \param paint Color or gradient; an invalid paint drops the operation.
  void fill_rect(const Rect& rect, const Paint& paint);
  /// Fills the rounded rectangle.
  /// \param rrect The rounded rectangle, in the current coordinates.
  /// \param paint Color or gradient; an invalid paint drops the operation.
  void fill_rrect(const RRect& rrect, const Paint& paint);
  /// Fills between \a outer and \a inner, which must lie inside \a outer.
  /// \param outer The outer edge of the ring, in the current coordinates.
  /// \param inner The inner edge (the hole), in the current coordinates.
  /// \param paint Color or gradient; an invalid paint drops the operation.
  void fill_ring(const RRect& outer, const RRect& inner, const Paint& paint);
  /// Fills the ellipse inscribed in \a rect.
  /// \param rect The ellipse's bounding box, in the current coordinates.
  /// \param paint Color or gradient; an invalid paint drops the operation.
  void fill_ellipse(const Rect& rect, const Paint& paint);
  /// Fills a convex polygon of at least 3 points; debug builds warn about a
  /// non-convex one.
  /// \param points The corners in order, in the current coordinates; fewer
  /// than 3 drop the operation.
  /// \param paint Color or gradient; an invalid paint drops the operation.
  void fill_convex_polygon(std::span<const Point> points, const Paint& paint);

  /// Extended profile (Caps::bezier_paths, Caps::concave_polygons): fills
  /// \a path by its fill rule, every contour closed. A backend without them
  /// fills Path::flatten(). Dropped if empty or not finite.
  /// \param path The path, in the current coordinates.
  /// \param paint Color or gradient; an invalid paint drops the operation.
  void fill_path(const Path& path, const Paint& paint);

  /// Strokes inside \a rect, the outer edge flush with it.
  /// \param rect The rectangle, in the current coordinates.
  /// \param paint Color or gradient and stroke width.
  void stroke_rect(const Rect& rect, const Paint& paint);
  /// Strokes inside the rounded rectangle.
  /// \param rrect The rounded rectangle, in the current coordinates.
  /// \param paint Color or gradient and stroke width.
  void stroke_rrect(const RRect& rrect, const Paint& paint);
  /// Strokes at least 2 points, centered on the line.
  /// \param points The points in order, in the current coordinates.
  /// \param closed Whether the last point is joined back to the first.
  /// \param paint Color or gradient, stroke width, cap and join.
  void stroke_polyline(std::span<const Point> points, bool closed,
                       const Paint& paint);
  /// Extended profile (Caps::bezier_paths): strokes \a path, centered on its
  /// lines, with the paint's width, cap and join. A backend without it strokes
  /// Path::flatten().
  /// \param path The path, in the current coordinates.
  /// \param paint Color or gradient, stroke width, cap and join.
  void stroke_path(const Path& path, const Paint& paint);
  /// Strokes an arc of the ellipse inscribed in \a oval; degrees, 0° at 3
  /// o'clock, positive clockwise.
  /// \param oval The ellipse's bounding box, in the current coordinates.
  /// \param start_deg Where the arc starts, in degrees.
  /// \param sweep_deg How far the arc runs from \a start_deg, in degrees;
  /// negative runs counterclockwise.
  /// \param paint Color or gradient, stroke width and cap.
  void stroke_arc(const Rect& oval, float start_deg, float sweep_deg,
                  const Paint& paint);
  /// Independent lines, each with its color (rule A3).
  /// \param lines The lines, their points in the current coordinates; none
  /// draw nothing.
  /// \param width Stroke width of every line, in logical pixels; not negative.
  /// \param cap End cap of every line.
  void draw_lines(std::span<const Line> lines, float width, Paint::Cap cap);

  /// Draws the part \a src of \a image scaled to \a dst; \a alpha in `[0, 1]`.
  /// The canvas, and then its list, hold the image from this call on: its
  /// owner may release it right after drawing.
  /// \param image The registered image; 0 drops the operation.
  /// \param src The part of the image to draw, in image pixels. It may begin
  /// and end between pixels, which are sampled then; what of it lies outside
  /// the image is not drawn, and \a dst shrinks accordingly.
  /// \param dst Where to draw it, in the current coordinates.
  /// \param alpha Opacity, 0 transparent to 1 opaque; outside `[0, 1]` the
  /// operation is dropped.
  void draw_image(ImageHandle image, const Rect& src, const Rect& dst,
                  float alpha = 1.0F);
  /// Draws the shaped \a run at \a origin in the color of \a paint (a gradient
  /// is ignored); copies the spans.
  /// \param run The shaped glyphs; the Canvas copies them.
  /// \param origin The run's origin, in the current coordinates.
  /// \param paint Its color is used; a gradient is ignored.
  void draw_glyph_run(const GlyphRun& run, Point origin, const Paint& paint);
  /// Inserts \a child at \a offset under the current clip. Lists nest at most
  /// DisplayList::max_depth levels: a child that itself nests that deep is
  /// dropped as invalid input and counts in discarded_operations().
  /// \param child The list to insert; nullptr drops the operation, as does a
  /// child that nests DisplayList::max_depth levels already.
  /// \param offset Where the child's origin goes, in the current coordinates.
  void draw_list(const DisplayListRef& child, Point offset);

  /// The images draw_image() draws: the ImageRegistry::get_default() of the
  /// module that made the Canvas. A look asks it for the size of an icon and
  /// not ImageRegistry::get_default(), which in a look plugin is another
  /// registry (specification 18.6).
  /// \return The registry; it lives until the process ends.
  [[nodiscard]] const ImageRegistry& images() const;

  /// Whether draw_glyph_run() keeps the text and clusters of a run (default
  /// true; specification 10).
  /// \param record true to keep text and clusters, false to record only the
  /// glyphs.
  void set_record_glyph_text(bool record);

  /// The recorded list; closes open save() calls. The Canvas records nothing
  /// afterwards, and a second call returns nullptr.
  /// \return The recorded list; nullptr on a second call.
  [[nodiscard]] DisplayListRef finish();

  /// How many operations were dropped as invalid so far; operations on empty
  /// input, under an empty clip or after finish() do not count.
  /// \return The number of operations dropped as invalid.
  [[nodiscard]] std::uint32_t discarded_operations() const;

 private:
  struct LIBNGUI_EXPORT State {
    Point translation;
    Region clip;
    std::vector<RRect> clip_shapes;  // translated, normalized
    QuarterTurn text_turn;
    Point text_pivot;  // translated
  };

  bool accept(bool valid, const char* operation);
  [[nodiscard]] bool can_draw() const;
  std::uint32_t clip();
  [[nodiscard]] Point translated(Point point) const;
  [[nodiscard]] Rect translated(const Rect& rect) const;
  [[nodiscard]] RRect translated(const RRect& rrect) const;
  [[nodiscard]] Paint translated(const Paint& paint) const;

  Rect bounds_;
  ImageRegistry* images_;  // before builder_, which gets it
  std::unique_ptr<details::DisplayListBuilder> builder_;
  State state_;
  std::vector<State> stack_;
  std::vector<Point> scratch_points_;
  Path scratch_path_;
  std::vector<Line> scratch_lines_;
  std::uint32_t discarded_ = 0;
  bool record_glyph_text_ = true;
};

}  // namespace ngui::gfx
