/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The Blend2D backend (specification 14), operation by operation as in
// 14.1; the rules A1 to A3 as in the Skia backend, so that axis-parallel
// primitives are pixel for pixel the same (conformance level C1×).

#include <libngui/gfx/blend2d_backend.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>

#include <blend2d.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ngui::gfx {

namespace {

class Blend2DSurface : public extension::Surface {
 public:
  Blend2DSurface(BLImage image, float scale);

  [[nodiscard]] Size device_size() const override;
  [[nodiscard]] float scale() const override;
  [[nodiscard]] extension::SurfaceKind kind() const override;
  [[nodiscard]] std::optional<extension::CpuPixels> pixels() const override;

  BLImage image;
  float surface_scale;
};

Blend2DSurface::Blend2DSurface(BLImage image, float scale)
    : image(std::move(image)), surface_scale(scale) {}

Size Blend2DSurface::device_size() const {
  return {static_cast<float>(image.width()),
          static_cast<float>(image.height())};
}

float Blend2DSurface::scale() const { return surface_scale; }

extension::SurfaceKind Blend2DSurface::kind() const {
  return extension::SurfaceKind::cpu_raster;
}

std::optional<extension::CpuPixels> Blend2DSurface::pixels() const {
  BLImageData data{};
  if (image.getData(&data) != BL_SUCCESS || data.stride <= 0) {
    return std::nullopt;
  }
  // PRGB32 is a 32-bit 0xAARRGGBB: B, G, R, A in memory on little-endian
  // machines, which are the ones the toolkit runs on.
  const auto stride = static_cast<std::size_t>(data.stride);
  return extension::CpuPixels{
      .width = data.size.w,
      .height = data.size.h,
      .stride = stride,
      .format = extension::PixelFormat::bgra8_premul,
      .bytes = {static_cast<const std::byte*>(data.pixelData),
                stride * static_cast<std::size_t>(data.size.h)}};
}

BLImage make_image(Size device) {
  const int width = static_cast<int>(std::lround(device.w));
  const int height = static_cast<int>(std::lround(device.h));
  BLImage image;
  if (width <= 0 || height <= 0 ||
      image.create(width, height, BL_FORMAT_PRGB32) != BL_SUCCESS) {
    return {};
  }
  return image;
}

std::uint32_t to_channel(float value) {
  return static_cast<std::uint32_t>(
      std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

BLRgba32 to_rgba32(const Color& color) {
  return {to_channel(color.r), to_channel(color.g), to_channel(color.b),
          to_channel(color.a)};
}

// Where the logical coordinates of a list end up, as in the Skia backend:
// shifted by the offsets of render() and of enclosing DrawLists, then
// scaled (specification 4.2).
struct Transform {
  Point offset;
  float scale;

  [[nodiscard]] float device(float logical, float shift) const;
  [[nodiscard]] BLBoxI device_box(const Rect& rect) const;
  [[nodiscard]] BLPoint device_point(Point point) const;
};

// A device coordinate as an int, as in the Skia backend: lists may hold any
// finite number; clamped to 2^29, NaN 0.
int device_int(float device) {
  constexpr auto limit = static_cast<float>(1 << 29);
  if (std::isnan(device)) {
    return 0;
  }
  return static_cast<int>(std::clamp(device, -limit, limit));
}

// The device pixels within \a bounds whose centers lie in \a shape, a
// rounded rectangle of a clip (Canvas::clip_rrect()), as boxes of rows with
// the same span: Blend2D clips to rectangles only, so the corners are cut in
// steps of a pixel. The shape is stored as recorded and may reach far out;
// only the rows of \a bounds are visited.
std::vector<BLBoxI> shape_rows(const RRect& shape, const Transform& transform,
                               const BLBoxI& bounds) {
  const float s = transform.scale;
  const Rect r{(shape.rect.x0 + transform.offset.x) * s,
               (shape.rect.y0 + transform.offset.y) * s,
               (shape.rect.x1 + transform.offset.x) * s,
               (shape.rect.y1 + transform.offset.y) * s};
  const Radii radii{.tl = shape.radii.tl * s,
                    .tr = shape.radii.tr * s,
                    .br = shape.radii.br * s,
                    .bl = shape.radii.bl * s};
  // how far a corner of \a radius reaches in at the height \a from_edge
  // from its edge
  const auto inset = [](float radius, float from_edge) {
    if (radius <= 0 || from_edge >= radius) {
      return 0.0F;
    }
    const float dy = radius - from_edge;
    return radius - std::sqrt(std::max(0.0F, (radius * radius) - (dy * dy)));
  };
  std::vector<BLBoxI> rows;
  const int top = std::max(device_int(std::floor(r.y0)), bounds.y0);
  const int bottom = std::min(device_int(std::ceil(r.y1)), bounds.y1);
  for (int y = top; y < bottom; y++) {
    const float center = static_cast<float>(y) + 0.5F;
    if (center < r.y0 || center >= r.y1) {
      continue;
    }
    const float from_top = center - r.y0;
    const float from_bottom = r.y1 - center;
    const float left = r.x0 + std::max(inset(radii.tl, from_top),
                                       inset(radii.bl, from_bottom));
    const float right = r.x1 - std::max(inset(radii.tr, from_top),
                                        inset(radii.br, from_bottom));
    const int x0 = std::max(device_int(std::ceil(left - 0.5F)), bounds.x0);
    const int x1 = std::min(device_int(std::ceil(right - 0.5F)), bounds.x1);
    if (x1 <= x0) {
      continue;
    }
    if (!rows.empty() && rows.back().x0 == x0 && rows.back().x1 == x1 &&
        rows.back().y1 == y) {
      rows.back().y1 = y + 1;
    } else {
      rows.emplace_back(x0, y, x1, y + 1);
    }
  }
  return rows;
}

// The box around all of \a boxes; empty for none.
BLBoxI bounding(const std::vector<BLBoxI>& boxes) {
  if (boxes.empty()) {
    return {0, 0, 0, 0};
  }
  BLBoxI result = boxes.front();
  for (const BLBoxI& box : boxes) {
    result.x0 = std::min(result.x0, box.x0);
    result.y0 = std::min(result.y0, box.y0);
    result.x1 = std::max(result.x1, box.x1);
    result.y1 = std::max(result.y1, box.y1);
  }
  return result;
}

// The parts of \a boxes inside \a rows.
std::vector<BLBoxI> intersected(const std::vector<BLBoxI>& boxes,
                                const std::vector<BLBoxI>& rows) {
  std::vector<BLBoxI> result;
  for (const BLBoxI& box : boxes) {
    for (const BLBoxI& row : rows) {
      const BLBoxI cut(std::max(box.x0, row.x0), std::max(box.y0, row.y0),
                       std::min(box.x1, row.x1), std::min(box.y1, row.y1));
      if (cut.x1 > cut.x0 && cut.y1 > cut.y0) {
        result.push_back(cut);
      }
    }
  }
  return result;
}

// Rule A1: an edge rounded to whole device pixels after scaling.
float Transform::device(float logical, float shift) const {
  return std::floor(((logical + shift) * scale) + 0.5F);
}

BLBoxI Transform::device_box(const Rect& rect) const {
  return {device_int(device(rect.x0, offset.x)),
          device_int(device(rect.y0, offset.y)),
          device_int(device(rect.x1, offset.x)),
          device_int(device(rect.y1, offset.y))};
}

BLPoint Transform::device_point(Point point) const {
  return {static_cast<double>((point.x + offset.x) * scale),
          static_cast<double>((point.y + offset.y) * scale)};
}

// A linear gradient from the recorded one, with points mapped by \a map.
// Blend2D interpolates premultiplied; specification 8 wants the colors
// interpolated as they are, so a stretch between stops of different
// opacity is cut into 16 steps, interpolated here.
template <typename Map>
BLGradient make_gradient(const PaintRecord& paint, Map map) {
  const GradientRecord& record = paint.gradient;
  const BLPoint p0 = map(record.p0);
  const BLPoint p1 = map(record.p1);
  BLGradient gradient(BLLinearGradientValues(p0.x, p0.y, p1.x, p1.y));
  const std::span<const GradientStop> stops =
      std::span(record.stops).first(std::min<std::size_t>(record.count, 4));
  for (std::size_t i = 0; i < stops.size(); i++) {
    const GradientStop& stop = stops[i];
    if (i > 0) {
      const GradientStop& previous = stops[i - 1];
      if (previous.color.a != stop.color.a && stop.offset > previous.offset) {
        constexpr int steps = 16;
        for (int step = 1; step < steps; step++) {
          const float t = static_cast<float>(step) / steps;
          const auto mix = [t](float a, float b) { return a + ((b - a) * t); };
          const Color color{mix(previous.color.r, stop.color.r),
                            mix(previous.color.g, stop.color.g),
                            mix(previous.color.b, stop.color.b),
                            mix(previous.color.a, stop.color.a)};
          (void)gradient.addStop(mix(previous.offset, stop.offset),
                                 to_rgba32(color));
        }
      }
    }
    (void)gradient.addStop(stop.offset, to_rgba32(stop.color));
  }
  return gradient;
}

BLStrokeCap to_cap(Paint::Cap cap) {
  switch (cap) {
    case Paint::Cap::round:
      return BL_STROKE_CAP_ROUND;
    case Paint::Cap::square:
      return BL_STROKE_CAP_SQUARE;
    case Paint::Cap::butt:
      break;
  }
  return BL_STROKE_CAP_BUTT;
}

BLStrokeJoin to_join(Paint::Join join) {
  switch (join) {
    case Paint::Join::round:
      return BL_STROKE_JOIN_ROUND;
    case Paint::Join::bevel:
      return BL_STROKE_JOIN_BEVEL;
    case Paint::Join::miter:
      break;
  }
  // Skia's miter join: a bevel beyond the miter limit
  return BL_STROKE_JOIN_MITER_BEVEL;
}

// The contour of a rounded rectangle with quarter ellipses of radius ×
// radius at its corners (6.1), clockwise from the top left.
void add_rrect(BLPath& path, const RRect& rrect) {
  const RRect shape = rrect.normalized();
  const Rect& r = shape.rect;
  const Radii& radii = shape.radii;
  constexpr double quarter = std::numbers::pi / 2;
  const auto corner = [&](double cx, double cy, double radius, double start) {
    if (radius <= 0) {
      (void)path.lineTo(cx, cy);
      return;
    }
    (void)path.arcTo(cx, cy, radius, radius, start, quarter);
  };
  (void)path.moveTo(r.x0 + radii.tl, r.y0);
  (void)path.lineTo(r.x1 - radii.tr, r.y0);
  corner(r.x1 - radii.tr, r.y0 + radii.tr, radii.tr, -quarter);
  (void)path.lineTo(r.x1, r.y1 - radii.br);
  corner(r.x1 - radii.br, r.y1 - radii.br, radii.br, 0);
  (void)path.lineTo(r.x0 + radii.bl, r.y1);
  corner(r.x0 + radii.bl, r.y1 - radii.bl, radii.bl, quarter);
  (void)path.lineTo(r.x0, r.y0 + radii.tl);
  corner(r.x0 + radii.tl, r.y0 + radii.tl, radii.tl, 2 * quarter);
  (void)path.close();
}

// \a pixels (RGBA, not premultiplied) into \a data (PRGB32: B, G, R, A in
// memory), premultiplied as Skia does it: (c * a + 127) / 255.
void premultiply_pixels(const extension::PixelData& pixels,
                        const BLImageData& data) {
  // The image was made with the size of the pixels, so its stride is
  // positive and its rows hold them.
  const auto stride = static_cast<std::size_t>(data.stride);
  const std::span<std::uint8_t> image(
      static_cast<std::uint8_t*>(data.pixelData),
      stride * static_cast<std::size_t>(pixels.height));
  const std::size_t row_bytes = static_cast<std::size_t>(pixels.width) * 4;
  for (std::size_t y = 0; std::cmp_less(y, pixels.height); y++) {
    const std::span<const std::uint8_t> from =
        pixels.bytes.subspan(y * pixels.stride, row_bytes);
    const std::span<std::uint8_t> to = image.subspan(y * stride, row_bytes);
    for (std::size_t x = 0; x < row_bytes; x += 4) {
      const std::uint32_t alpha = from[x + 3];
      const auto premultiply = [alpha](std::uint32_t value) {
        return static_cast<std::uint8_t>((value * alpha + 127) / 255);
      };
      to[x] = premultiply(from[x + 2]);
      to[x + 1] = premultiply(from[x + 1]);
      to[x + 2] = premultiply(from[x]);
      to[x + 3] = static_cast<std::uint8_t>(alpha);
    }
  }
}

// The path of a fill_path or stroke_path operation.
BLPath path_of(const Op& op) {
  const std::span<const Point> points = op.path_points();
  BLPath path;
  std::size_t next = 0;
  for (const PathVerb verb : op.path_verbs()) {
    switch (verb) {
      case PathVerb::move:
        (void)path.moveTo(points[next].x, points[next].y);
        next++;
        break;
      case PathVerb::line:
        (void)path.lineTo(points[next].x, points[next].y);
        next++;
        break;
      case PathVerb::cubic:
        (void)path.cubicTo(points[next].x, points[next].y, points[next + 1].x,
                           points[next + 1].y, points[next + 2].x,
                           points[next + 2].y);
        next += 3;
        break;
      case PathVerb::close:
        (void)path.close();
        break;
    }
  }
  return path;
}

// The device rectangles of clip \a clip of \a list within \a outer.
std::vector<BLBoxI> clip_boxes(const DisplayList& list, std::uint32_t clip,
                               const Transform& transform,
                               const std::vector<BLBoxI>& outer) {
  std::vector<BLBoxI> own;
  for (const IntRect& rect : list.clip(clip)) {
    const BLBoxI box = transform.device_box(rect.to_rect());
    if (box.x1 > box.x0 && box.y1 > box.y0) {
      own.push_back(box);
    }
  }
  std::vector<BLBoxI> boxes = intersected(own, outer);
  for (const RRect& shape : list.clip_shapes(clip)) {
    if (boxes.empty()) {
      break;
    }
    boxes = intersected(boxes, shape_rows(shape, transform, bounding(boxes)));
  }
  return boxes;
}

}  // namespace

struct Blend2DBackend::Data {
  struct Font {
    std::vector<std::byte> bytes;
    BLFontData data;
    BLFontFace face;
  };

  std::mutex image_lock;
  std::unordered_map<ImageHandle, BLImage> images;
  ImageHandle last_image = 0;

  std::mutex font_lock;
  std::unordered_map<FontId, std::shared_ptr<Font>> fonts;

  Blend2DSurface* frame = nullptr;
  // the device pixels the frame may change: the surface, or the
  // rectangle around the damage
  BLBoxI frame_box = BLBoxI(0, 0, 0, 0);
  BLContext context;
  Blend2DBackend* owner = nullptr;

  void render_list(const DisplayList& list, const Transform& transform,
                   int depth, const std::vector<BLBoxI>& outer);
  void draw(const Op& op, const Transform& transform);
  void fill_rrect(const Op& op, const Transform& transform);
  void draw_points(const Op& op, const Transform& transform);
  void draw_path(const Op& op, const Transform& transform);
  void stroke_rect(const Op& op, const Transform& transform);
  void stroke_rrect(const Op& op, const Transform& transform);
  void draw_lines(const Op& op, const Transform& transform);
  void draw_image(const Op& op, const Transform& transform);
  void draw_glyph_run(const Op& op, const Transform& transform);
  void fill_device(const BLBoxI& box, const PaintRecord& paint,
                   const Transform& transform);
  void under(const Transform& transform);
  void set_fill(const PaintRecord& paint);
  void set_stroke(const PaintRecord& paint);
  BLImage image_of(ImageHandle image);
  std::shared_ptr<Font> font_of(FontId font);
};

// The clip region of each operation, as rectangles in device pixels within
// \a outer (those of the enclosing lists, or the frame's), one pass per
// rectangle (14.2). A nested list is drawn once, within the rectangles of
// its draw_list: drawn once per rectangle, lists each clipped to two
// rectangles and nested 64 deep would take 2^64 passes.
void Blend2DBackend::Data::render_list(const DisplayList& list,
                                       const Transform& transform, int depth,
                                       const std::vector<BLBoxI>& outer) {
  std::uint32_t clip = UINT32_MAX;
  std::vector<BLBoxI> boxes;
  for (const Op& op : list.ops()) {
    if (op.clip_index() != clip) {
      clip = op.clip_index();
      boxes = clip_boxes(list, clip, transform, outer);
    }
    if (op.code() == OpCode::draw_list) {
      const auto& record = op.as<ListRecord>();
      // No list from the Canvas or from deserialize() nests deeper than
      // DisplayList::max_depth; the check keeps the recursion within it
      // whatever the list.
      if (depth < DisplayList::max_depth && !boxes.empty()) {
        const Transform child = {.offset = transform.offset + record.offset,
                                 .scale = transform.scale};
        render_list(*list.children()[record.child], child, depth + 1, boxes);
      }
      continue;
    }
    for (const BLBoxI& box : boxes) {
      (void)context.save();
      (void)context.resetTransform();
      (void)context.clipToRect(
          BLRectI(box.x0, box.y0, box.x1 - box.x0, box.y1 - box.y0));
      draw(op, transform);
      (void)context.restore();
    }
  }
}

// Device pixels: the transform of the list, for operations under rule A2.
void Blend2DBackend::Data::under(const Transform& transform) {
  (void)context.resetTransform();
  (void)context.scale(transform.scale);
  (void)context.translate(transform.offset.x, transform.offset.y);
}

void Blend2DBackend::Data::set_fill(const PaintRecord& paint) {
  if (paint.has_gradient != 0) {
    // in user space, mapped by the context's transform
    (void)context.setFillStyle(make_gradient(
        paint, [](Point point) { return BLPoint(point.x, point.y); }));
  } else {
    (void)context.setFillStyle(to_rgba32(paint.color));
  }
}

void Blend2DBackend::Data::set_stroke(const PaintRecord& paint) {
  if (paint.has_gradient != 0) {
    (void)context.setStrokeStyle(make_gradient(
        paint, [](Point point) { return BLPoint(point.x, point.y); }));
  } else {
    (void)context.setStrokeStyle(to_rgba32(paint.color));
  }
  (void)context.setStrokeWidth(paint.stroke_width);
  (void)context.setStrokeCaps(to_cap(static_cast<Paint::Cap>(paint.cap)));
  (void)context.setStrokeJoin(to_join(static_cast<Paint::Join>(paint.join)));
  (void)context.setStrokeMiterLimit(4);
}

// Rule A1: a rectangle in whole device pixels, which Blend2D covers fully.
void Blend2DBackend::Data::fill_device(const BLBoxI& box,
                                       const PaintRecord& paint,
                                       const Transform& transform) {
  if (box.x1 <= box.x0 || box.y1 <= box.y0) {
    return;
  }
  (void)context.resetTransform();
  if (paint.has_gradient != 0) {
    (void)context.setFillStyle(make_gradient(
        paint, [&](Point point) { return transform.device_point(point); }));
  } else {
    (void)context.setFillStyle(to_rgba32(paint.color));
  }
  (void)context.fillBox(box);
}

void Blend2DBackend::Data::draw(const Op& op, const Transform& transform) {
  switch (op.code()) {
    case OpCode::fill_rect: {
      const auto& record = op.as<RectRecord>();
      fill_device(transform.device_box(record.rect), record.paint, transform);
      return;
    }
    case OpCode::fill_rrect:
      fill_rrect(op, transform);
      return;
    case OpCode::fill_ring: {
      const auto& record = op.as<RingRecord>();
      under(transform);
      set_fill(record.paint);
      BLPath path;
      add_rrect(path, record.outer);
      add_rrect(path, record.inner);
      (void)context.setFillRule(BL_FILL_RULE_EVEN_ODD);
      (void)context.fillPath(path);
      return;
    }
    case OpCode::fill_ellipse: {
      const auto& record = op.as<RectRecord>();
      const Rect& r = record.rect;
      under(transform);
      set_fill(record.paint);
      (void)context.fillEllipse((static_cast<double>(r.x0) + r.x1) / 2,
                                (static_cast<double>(r.y0) + r.y1) / 2,
                                (static_cast<double>(r.x1) - r.x0) / 2,
                                (static_cast<double>(r.y1) - r.y0) / 2);
      return;
    }
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_polyline:
      draw_points(op, transform);
      return;
    case OpCode::fill_path:
    case OpCode::stroke_path:
      draw_path(op, transform);
      return;
    case OpCode::stroke_rect:
      stroke_rect(op, transform);
      return;
    case OpCode::stroke_rrect:
      stroke_rrect(op, transform);
      return;
    case OpCode::stroke_arc: {
      // 0° at 3 o'clock, clockwise with y down: Blend2D's convention
      // in radians.
      const auto& record = op.as<ArcRecord>();
      const Rect& oval = record.oval;
      constexpr double radians = std::numbers::pi / 180;
      under(transform);
      set_stroke(record.paint);
      (void)context.strokeArc((static_cast<double>(oval.x0) + oval.x1) / 2,
                              (static_cast<double>(oval.y0) + oval.y1) / 2,
                              (static_cast<double>(oval.x1) - oval.x0) / 2,
                              (static_cast<double>(oval.y1) - oval.y0) / 2,
                              record.start_deg * radians,
                              record.sweep_deg * radians);
      return;
    }
    case OpCode::draw_lines:
      draw_lines(op, transform);
      return;
    case OpCode::draw_image:
      draw_image(op, transform);
      return;
    case OpCode::draw_glyph_run:
      draw_glyph_run(op, transform);
      return;
    // draw_list is drawn by render_list(), once within all its clip's
    // rectangles; unknown opcodes are skipped (specification 12)
    case OpCode::draw_list:
    default:
      return;
  }
}

// fill_rrect: whole device pixels without radii (rule A1), else a path.
void Blend2DBackend::Data::fill_rrect(const Op& op,
                                      const Transform& transform) {
  const auto& record = op.as<RRectRecord>();
  const Radii& radii = record.rrect.radii;
  if (radii.tl <= 0 && radii.tr <= 0 && radii.br <= 0 && radii.bl <= 0) {
    fill_device(transform.device_box(record.rrect.rect), record.paint,
                transform);
    return;
  }
  under(transform);
  set_fill(record.paint);
  BLPath path;
  add_rrect(path, record.rrect);
  (void)context.fillPath(path);
}

// fill_convex_polygon and stroke_polyline.
void Blend2DBackend::Data::draw_points(const Op& op,
                                       const Transform& transform) {
  const auto& record = op.as<PointsRecord>();
  std::vector<BLPoint> points;
  for (const Point& point : op.points()) {
    points.emplace_back(point.x, point.y);
  }
  under(transform);
  if (op.code() == OpCode::fill_convex_polygon) {
    set_fill(record.paint);
    (void)context.fillPolygon(points.data(), points.size());
  } else {
    set_stroke(record.paint);
    if (record.closed != 0) {
      (void)context.strokePolygon(points.data(), points.size());
    } else {
      (void)context.strokePolyline(points.data(), points.size());
    }
  }
}

// fill_path and stroke_path.
void Blend2DBackend::Data::draw_path(const Op& op, const Transform& transform) {
  const auto& record = op.as<PathRecord>();
  const BLPath path = path_of(op);
  under(transform);
  if (op.code() == OpCode::fill_path) {
    set_fill(record.paint);
    (void)context.setFillRule(record.fill_rule == 1 ? BL_FILL_RULE_EVEN_ODD
                                                    : BL_FILL_RULE_NON_ZERO);
    (void)context.fillPath(path);
  } else {
    set_stroke(record.paint);
    (void)context.strokePath(path);
  }
}

// stroke_rect: the frame inside the rectangle.
void Blend2DBackend::Data::stroke_rect(const Op& op,
                                       const Transform& transform) {
  // Rule A1: the frame inside the rectangle (6.1) as four device
  // rectangles, as in the Skia backend.
  const auto& record = op.as<RectRecord>();
  const BLBoxI outer = transform.device_box(record.rect);
  const int width = device_int(
      std::floor((record.paint.stroke_width * transform.scale) + 0.5F));
  if (width <= 0) {
    return;
  }
  if (2 * width >= outer.x1 - outer.x0 || 2 * width >= outer.y1 - outer.y0) {
    fill_device(outer, record.paint, transform);
    return;
  }
  fill_device({outer.x0, outer.y0, outer.x1, outer.y0 + width}, record.paint,
              transform);
  fill_device({outer.x0, outer.y1 - width, outer.x1, outer.y1}, record.paint,
              transform);
  fill_device({outer.x0, outer.y0 + width, outer.x0 + width, outer.y1 - width},
              record.paint, transform);
  fill_device({outer.x1 - width, outer.y0 + width, outer.x1, outer.y1 - width},
              record.paint, transform);
}

// stroke_rrect: the rounded frame inside the rectangle.
void Blend2DBackend::Data::stroke_rrect(const Op& op,
                                        const Transform& transform) {
  // inside: inset by half the width, then stroked centered (14.1)
  const auto& record = op.as<RRectRecord>();
  const float half = record.paint.stroke_width / 2;
  const Radii& radii = record.rrect.radii;
  const RRect inset = {.rect = record.rrect.rect.inset_by_copy(half, half),
                       .radii = {.tl = std::max(0.0F, radii.tl - half),
                                 .tr = std::max(0.0F, radii.tr - half),
                                 .br = std::max(0.0F, radii.br - half),
                                 .bl = std::max(0.0F, radii.bl - half)}};
  if (inset.rect.is_empty() || record.paint.stroke_width <= 0) {
    return;
  }
  under(transform);
  set_stroke(record.paint);
  BLPath path;
  add_rrect(path, inset);
  (void)context.strokePath(path);
}

// draw_lines: each line as device rectangles or a stroke.
void Blend2DBackend::Data::draw_lines(const Op& op,
                                      const Transform& transform) {
  const auto& record = op.as<LinesRecord>();
  const auto cap = static_cast<Paint::Cap>(record.cap);
  const float half = record.width / 2;
  for (const Line& line : op.lines()) {
    PaintRecord paint = PaintRecord::from({.color = line.color});
    const bool horizontal = line.p0.y == line.p1.y;
    const bool vertical = line.p0.x == line.p1.x;
    if ((horizontal || vertical) && cap != Paint::Cap::round) {
      // Rule A3, as in the Skia backend.
      const float extend = cap == Paint::Cap::square ? half : 0;
      const float x_min = std::min(line.p0.x, line.p1.x);
      const float x_max = std::max(line.p0.x, line.p1.x);
      const float y_min = std::min(line.p0.y, line.p1.y);
      const float y_max = std::max(line.p0.y, line.p1.y);
      const Rect rect =
          horizontal && !(vertical && cap == Paint::Cap::butt)
              ? Rect{x_min - extend, y_min - half, x_max + extend, y_max + half}
              : Rect{x_min - half, y_min - extend, x_max + half,
                     y_max + extend};
      fill_device(transform.device_box(rect), paint, transform);
      continue;
    }
    under(transform);
    paint.stroke_width = record.width;
    paint.cap = record.cap;
    set_stroke(paint);
    (void)context.strokeLine(line.p0.x, line.p0.y, line.p1.x, line.p1.y);
  }
}

// draw_image: the source rectangle of the image into the destination.
void Blend2DBackend::Data::draw_image(const Op& op,
                                      const Transform& transform) {
  const auto& record = op.as<ImageRecord>();
  const std::optional<ImageHandle> resource =
      ImageRegistry::get_default().backend_image(record.image, *owner);
  if (!resource.has_value()) {
    return;
  }
  const BLImage image = image_of(*resource);
  if (image.empty()) {
    return;
  }
  // nearest at 1:1, otherwise linear (6.1), judged in device pixels
  const bool one_to_one =
      record.src.width() == record.dst.width() * transform.scale &&
      record.src.height() == record.dst.height() * transform.scale;
  under(transform);
  (void)context.setPatternQuality(one_to_one ? BL_PATTERN_QUALITY_NEAREST
                                             : BL_PATTERN_QUALITY_BILINEAR);
  (void)context.setGlobalAlpha(record.alpha);
  const BLRectI area(static_cast<int>(std::lround(record.src.x0)),
                     static_cast<int>(std::lround(record.src.y0)),
                     static_cast<int>(std::lround(record.src.width())),
                     static_cast<int>(std::lround(record.src.height())));
  (void)context.blitImage(BLRect(record.dst.x0, record.dst.y0,
                                 record.dst.width(), record.dst.height()),
                          image, area);
}

// draw_glyph_run: the glyphs filled, and widened for false bold.
void Blend2DBackend::Data::draw_glyph_run(const Op& op,
                                          const Transform& transform) {
  const auto& record = op.as<GlyphRunRecord>();
  const std::shared_ptr<Font> font = font_of(record.font);
  if (!font) {
    return;
  }
  BLFont sized;
  if (sized.createFromFace(font->face, record.size_px) != BL_SUCCESS) {
    return;
  }
  const std::span<const std::uint32_t> glyphs = op.glyphs();
  const std::span<const Point> positions = op.positions();
  std::vector<BLPoint> placements;
  for (const Point& position : positions) {
    placements.emplace_back(position.x, position.y);
  }
  BLGlyphRun run{};
  run.setGlyphData(glyphs.data());
  run.setPlacementData(placements.data());
  run.size = glyphs.size();
  run.placementType = BL_GLYPH_PLACEMENT_TYPE_USER_UNITS;
  under(transform);
  // turned clockwise around its origin (extended profile); the next
  // operation sets its transform anew
  if (op.turn() != QuarterTurn::none) {
    (void)context.rotate(static_cast<double>(op.turn()) * std::numbers::pi / 2,
                         BLPoint(record.origin.x, record.origin.y));
  }
  (void)context.setFillStyle(to_rgba32(record.color));
  (void)context.fillGlyphRun(BLPoint(record.origin.x, record.origin.y), sized,
                             run);
  // false bold (extended profile): the outline widened on each
  // side, as Haiku's contour of twice the width
  if (const float bold = op.false_bold_width(); bold > 0) {
    (void)context.setStrokeStyle(to_rgba32(record.color));
    (void)context.setStrokeWidth(2.0 * bold);
    // as Skia's miter joins: beveled beyond the miter limit
    (void)context.setStrokeJoin(BL_STROKE_JOIN_MITER_BEVEL);
    (void)context.setStrokeMiterLimit(4.0);
    (void)context.strokeGlyphRun(BLPoint(record.origin.x, record.origin.y),
                                 sized, run);
  }
}

BLImage Blend2DBackend::Data::image_of(ImageHandle image) {
  const std::scoped_lock lock(image_lock);
  const auto found = images.find(image);
  return found != images.end() ? found->second : BLImage();
}

std::shared_ptr<Blend2DBackend::Data::Font> Blend2DBackend::Data::font_of(
    FontId font) {
  const std::scoped_lock lock(font_lock);
  const auto found = fonts.find(font);
  return found != fonts.end() ? found->second : nullptr;
}

Blend2DBackend::Blend2DBackend() : data_(std::make_unique<Data>()) {
  data_->owner = this;
}

Blend2DBackend::~Blend2DBackend() {
  if (data_->context.isValid()) {
    (void)data_->context.end();
  }
  ImageRegistry::get_default().detach_backend(*this);
}

std::expected<void, Error> Blend2DBackend::add_to_registry(
    BackendRegistry& registry, int priority) {
  return registry.add("blend2d", priority,
                      [] { return std::make_unique<Blend2DBackend>(); });
}

std::expected<void, Error> Blend2DBackend::add_font(
    FontId font, std::span<const std::byte> font_file,
    std::uint32_t face_index) {
  {
    const std::scoped_lock lock(data_->font_lock);
    if (data_->fonts.contains(font)) {
      return failure(ErrorCode::already_exists, "the font has a face");
    }
  }
  auto made = std::make_shared<Data::Font>();
  made->bytes.assign(font_file.begin(), font_file.end());
  if (made->data.createFromData(made->bytes.data(), made->bytes.size()) !=
          BL_SUCCESS ||
      made->face.createFromData(made->data, face_index) != BL_SUCCESS) {
    return failure(ErrorCode::bad_data, "Blend2D cannot read the font");
  }
  const std::scoped_lock lock(data_->font_lock);
  // another thread may have added it meanwhile: that one stays
  if (!data_->fonts.emplace(font, std::move(made)).second) {
    return failure(ErrorCode::already_exists, "the font has a face");
  }
  return {};
}

void Blend2DBackend::remove_fonts() {
  const std::scoped_lock lock(data_->font_lock);
  data_->fonts.clear();
}

std::expected<std::vector<std::byte>, Error> Blend2DBackend::encode_png(
    const extension::PixelData& pixels) {
  if (!pixels.is_valid()) {
    return failure(ErrorCode::invalid_argument, "no pixels");
  }
  // Blend2D has no unpremultiplied 32-bit format: premultiplied first,
  // which the codec undoes; translucent pixels may change by rounding
  BLImage image;
  if (image.create(pixels.width, pixels.height, BL_FORMAT_PRGB32) !=
      BL_SUCCESS) {
    return failure(ErrorCode::out_of_memory, "Blend2D cannot make the image");
  }
  BLImageData data{};
  if (image.makeMutable(&data) != BL_SUCCESS) {
    return failure(ErrorCode::out_of_memory, "Blend2D cannot write the image");
  }
  premultiply_pixels(pixels, data);
  BLImageCodec codec;
  BLArray<uint8_t> encoded;
  if (codec.findByName("PNG") != BL_SUCCESS ||
      image.writeToData(encoded, codec) != BL_SUCCESS) {
    return failure(ErrorCode::io_error, "Blend2D cannot encode the PNG");
  }
  const std::span<const std::byte> bytes =
      std::as_bytes(std::span(encoded.data(), encoded.size()));
  return std::vector<std::byte>(bytes.begin(), bytes.end());
}

extension::Caps Blend2DBackend::capabilities() const {
  // fill_path and stroke_path (extended profile) are drawn natively.
  return extension::Caps{.bezier_paths = true, .concave_polygons = true};
}

ImageHandle Blend2DBackend::create_image(const extension::PixelData& pixels) {
  if (!pixels.is_valid()) {
    return 0;
  }
  BLImage image;
  BLImageData data{};
  if (image.create(pixels.width, pixels.height, BL_FORMAT_PRGB32) !=
          BL_SUCCESS ||
      image.makeMutable(&data) != BL_SUCCESS) {
    return 0;
  }
  premultiply_pixels(pixels, data);
  const std::scoped_lock lock(data_->image_lock);
  const ImageHandle handle = ++data_->last_image;
  data_->images.emplace(handle, std::move(image));
  return handle;
}

void Blend2DBackend::release_image(ImageHandle image) {
  const std::scoped_lock lock(data_->image_lock);
  data_->images.erase(image);
}

extension::SurfaceRef Blend2DBackend::create_window_surface(
    const extension::NativeWindow& window, extension::SurfaceKind kind) {
  if (kind != extension::SurfaceKind::cpu_raster) {
    return nullptr;
  }
  return create_offscreen_surface({std::round(window.size.w * window.scale),
                                   std::round(window.size.h * window.scale)},
                                  window.scale);
}

extension::SurfaceRef Blend2DBackend::create_offscreen_surface(Size device,
                                                               float scale) {
  if (!device.is_finite() || !(scale > 0) || !std::isfinite(scale)) {
    return nullptr;
  }
  BLImage image = make_image(device);
  if (image.empty()) {
    return nullptr;
  }
  return std::make_shared<Blend2DSurface>(std::move(image), scale);
}

void Blend2DBackend::resize_surface(extension::Surface& surface, Size device,
                                    float scale) {
  auto* blend2d = dynamic_cast<Blend2DSurface*>(&surface);
  if (blend2d == nullptr || !device.is_finite() || !(scale > 0) ||
      !std::isfinite(scale)) {
    return;
  }
  BLImage image = make_image(device);
  if (image.empty()) {
    return;
  }
  if (data_->frame == blend2d) {
    (void)data_->context.end();
    data_->frame = nullptr;
  }
  blend2d->image = std::move(image);
  blend2d->surface_scale = scale;
}

void Blend2DBackend::begin_frame(extension::Surface& surface,
                                 const Color& clear) {
  if (data_->context.isValid()) {
    (void)data_->context.end();
  }
  data_->frame = dynamic_cast<Blend2DSurface*>(&surface);
  if (data_->frame == nullptr) {
    return;
  }
  // synchronous rendering, the default: the frame is done when
  // end_frame() returns
  if (data_->context.begin(data_->frame->image) != BL_SUCCESS) {
    data_->frame = nullptr;
    return;
  }
  data_->frame_box =
      BLBoxI(0, 0, data_->frame->image.width(), data_->frame->image.height());
  (void)data_->context.setCompOp(BL_COMP_OP_SRC_COPY);
  (void)data_->context.fillAll(to_rgba32(clear));
  (void)data_->context.setCompOp(BL_COMP_OP_SRC_OVER);
}

void Blend2DBackend::begin_partial_frame(extension::Surface& surface,
                                         const Color& clear,
                                         std::span<const Rect> damage) {
  if (damage.empty() || !std::ranges::all_of(damage, [](const Rect& rect) {
        return rect.is_finite();
      })) {
    begin_frame(surface, clear);
    return;
  }
  if (data_->context.isValid()) {
    (void)data_->context.end();
  }
  data_->frame = dynamic_cast<Blend2DSurface*>(&surface);
  if (data_->frame == nullptr) {
    return;
  }
  if (data_->context.begin(data_->frame->image) != BL_SUCCESS) {
    data_->frame = nullptr;
    return;
  }
  // the rectangle around the damage in device pixels, rounded outwards,
  // within the surface: the clip until end_frame() (each operation's clip
  // is saved and restored over it)
  const float scale = data_->frame->surface_scale;
  const Size device = data_->frame->device_size();
  float x0 = device.w;
  float y0 = device.h;
  float x1 = 0;
  float y1 = 0;
  for (const Rect& rect : damage) {
    x0 = std::min(x0, std::floor(rect.x0 * scale));
    y0 = std::min(y0, std::floor(rect.y0 * scale));
    x1 = std::max(x1, std::ceil(rect.x1 * scale));
    y1 = std::max(y1, std::ceil(rect.y1 * scale));
  }
  x0 = std::clamp(x0, 0.0F, device.w);
  y0 = std::clamp(y0, 0.0F, device.h);
  x1 = std::clamp(x1, x0, device.w);
  y1 = std::clamp(y1, y0, device.h);
  (void)data_->context.clipToRect(
      BLRectI(static_cast<int>(x0), static_cast<int>(y0),
              static_cast<int>(x1 - x0), static_cast<int>(y1 - y0)));
  data_->frame_box = BLBoxI(static_cast<int>(x0), static_cast<int>(y0),
                            static_cast<int>(x1), static_cast<int>(y1));
  (void)data_->context.setCompOp(BL_COMP_OP_SRC_COPY);
  (void)data_->context.fillAll(to_rgba32(clear));
  (void)data_->context.setCompOp(BL_COMP_OP_SRC_OVER);
}

void Blend2DBackend::render(const DisplayList& list, Point offset) {
  if (data_->frame == nullptr || !offset.is_finite()) {
    return;
  }
  data_->render_list(list,
                     {.offset = offset, .scale = data_->frame->surface_scale},
                     0, {data_->frame_box});
}

void Blend2DBackend::end_frame(extension::Surface& surface) {
  if (data_->frame != &surface) {
    return;
  }
  (void)data_->context.end();
  data_->frame = nullptr;
}

}  // namespace ngui::gfx
