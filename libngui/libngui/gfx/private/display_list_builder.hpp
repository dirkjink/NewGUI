// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/region.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace ngui::gfx::details {

/// Writes a DisplayList; used by the Canvas only. Takes coordinates that are
/// already translated and arguments the Canvas has already validated
/// (specification 6.2); it records them as they are.
class DisplayListBuilder {
 public:
  // \a images holds the images the list draws. The builder keeps it: a look
  // plugin records with its own copy of this code, whose
  // ImageRegistry::get_default() does not know the application's images.
  explicit DisplayListBuilder(
      const Rect& bounds, ImageRegistry& images = ImageRegistry::get_default());

  // Index of the clip, the region cut to the rounded
  // rectangles \a shapes as well; reuses the previous
  // index if both are the same (specification 11.2).
  std::uint32_t add_clip(const Region& clip,
                         std::span<const RRect> shapes = {});

  void fill_rect(std::uint32_t clip, const Rect& rect, const Paint& paint);
  void fill_rrect(std::uint32_t clip, const RRect& rrect, const Paint& paint);
  void fill_ring(std::uint32_t clip, const RRect& outer, const RRect& inner,
                 const Paint& paint);
  void fill_ellipse(std::uint32_t clip, const Rect& rect, const Paint& paint);
  void fill_convex_polygon(std::uint32_t clip, std::span<const Point> points,
                           const Paint& paint);
  void stroke_rect(std::uint32_t clip, const Rect& rect, const Paint& paint);
  void stroke_rrect(std::uint32_t clip, const RRect& rrect, const Paint& paint);
  // fill_path or stroke_path (\a code).
  void draw_path(OpCode code, std::uint32_t clip, const Path& path,
                 const Paint& paint);
  void stroke_polyline(std::uint32_t clip, std::span<const Point> points,
                       bool closed, const Paint& paint);
  void stroke_arc(std::uint32_t clip, const Rect& oval, float start_deg,
                  float sweep_deg, const Paint& paint);
  void draw_lines(std::uint32_t clip, std::span<const Line> lines, float width,
                  Paint::Cap cap);
  void draw_image(std::uint32_t clip, ImageHandle image, const Rect& src,
                  const Rect& dst, float alpha);
  // run.false_bold_width goes into the flags, rounded to
  // 1/16 pixels
  void draw_glyph_run(std::uint32_t clip, const GlyphRun& run, Point origin,
                      const Color& color, QuarterTurn turn = QuarterTurn::none);
  void draw_list(std::uint32_t clip, const DisplayListRef& child, Point offset);

  // Whether a list that draws \a child still nests at most
  // DisplayList::max_depth levels. The Canvas asks before draw_list(), which
  // records the child whatever the answer (the tests make lists that are too
  // deep with it).
  [[nodiscard]] static bool can_nest(const DisplayList& child);

  // The list; the builder is empty afterwards.
  DisplayListRef finish();

 private:
  template <typename Record>
  std::size_t begin_op(OpCode code, std::uint32_t clip, const Record& record,
                       std::size_t trailing_bytes, std::uint16_t flags = 0);
  void write(std::size_t offset, const void* data, std::size_t size);

  std::unique_ptr<DisplayList> list_;
  ImageRegistry* images_;
};

}  // namespace ngui::gfx::details
