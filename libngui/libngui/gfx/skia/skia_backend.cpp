/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/skia_backend.hpp>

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

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkData.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkImage.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRect.h"
#include "include/core/SkRegion.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/core/SkTextBlob.h"
#include "include/core/SkTypeface.h"
#include "include/effects/SkGradient.h"
#include "include/encode/SkPngEncoder.h"
#include "include/ports/SkFontMgr_empty.h"
#include <include/core/SkAlphaType.h>
#include <include/core/SkClipOp.h>
#include <include/core/SkColorType.h>
#include <include/core/SkPathTypes.h>
#include <include/core/SkRefCnt.h>
#include <include/core/SkTypes.h>
#include <include/gpu/ganesh/GrTypes.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>
#if defined(SK_GL)
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/gl/GrGLAssembleInterface.h"
#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLDirectContext.h"
#include "include/gpu/ganesh/gl/GrGLInterface.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"
#endif

namespace ngui::gfx {

namespace {

// A raster surface, or with a context a GPU surface over the default
// framebuffer of an OpenGL context (phase G).
class SkiaSurface : public extension::Surface {
 public:
  SkiaSurface(sk_sp<SkSurface> surface, float scale);
  ~SkiaSurface() override;
  SkiaSurface(const SkiaSurface&) = delete;
  SkiaSurface& operator=(const SkiaSurface&) = delete;
  SkiaSurface(SkiaSurface&&) = delete;
  SkiaSurface& operator=(SkiaSurface&&) = delete;

  [[nodiscard]] Size device_size() const override;
  [[nodiscard]] float scale() const override;
  [[nodiscard]] extension::SurfaceKind kind() const override;
  [[nodiscard]] std::optional<extension::CpuPixels> pixels() const override;
  // A GPU surface's pixels are read back.

  // where a frame draws: the surface, or for a GPU surface that
  // blends in linear light the target it is copied from
  SkCanvas* canvas() const;

  sk_sp<SkSurface> surface;
  float surface_scale;
  // Blending::linear: kSRGBA_8888 in linear sRGB (specification
  // 24.1); for a GPU surface in target
  bool linear = false;
#if defined(SK_GL)
  sk_sp<GrDirectContext> context;
  sk_sp<SkSurface> target;
#endif
  mutable std::vector<std::byte> readback;
};

SkiaSurface::SkiaSurface(sk_sp<SkSurface> surface, float scale)
    : surface(std::move(surface)), surface_scale(scale) {}

SkiaSurface::~SkiaSurface() {
  // the surface before its context, which frees the GPU objects (the
  // OpenGL context is current, as when it was made)
  surface.reset();
#if defined(SK_GL)
  context.reset();
#endif
}

Size SkiaSurface::device_size() const {
  if (surface == nullptr) {
    return {0, 0};
  }
  return {static_cast<float>(surface->width()),
          static_cast<float>(surface->height())};
}

float SkiaSurface::scale() const { return surface_scale; }

SkCanvas* SkiaSurface::canvas() const {
#if defined(SK_GL)
  if (target != nullptr) {
    return target->getCanvas();
  }
#endif
  return surface->getCanvas();
}

extension::SurfaceKind SkiaSurface::kind() const {
#if defined(SK_GL)
  if (context != nullptr) {
    return extension::SurfaceKind::gpu;
  }
#endif
  return extension::SurfaceKind::cpu_raster;
}

std::optional<extension::CpuPixels> SkiaSurface::pixels() const {
#if defined(SK_GL)
  if (context != nullptr) {
    if (surface == nullptr) {
      return std::nullopt;
    }
    // read back from the GPU, top row first
    const SkImageInfo info =
        SkImageInfo::MakeN32Premul(surface->width(), surface->height());
    readback.resize(info.computeMinByteSize());
    if (!surface->readPixels(info, readback.data(), info.minRowBytes(), 0, 0)) {
      return std::nullopt;
    }
    return extension::CpuPixels{
        .width = info.width(),
        .height = info.height(),
        .stride = info.minRowBytes(),
        .format = info.colorType() == kBGRA_8888_SkColorType
                      ? extension::PixelFormat::bgra8_premul
                      : extension::PixelFormat::rgba8_premul,
        .bytes = readback};
  }
#endif
  if (surface == nullptr) {
    return std::nullopt;
  }
  if (linear) {
    // to the CPU presenter's format: premultiplied in the sRGB-encoded
    // values, where the surface premultiplies in linear light
    const SkImageInfo info = SkImageInfo::MakeN32Premul(
        surface->width(), surface->height(), SkColorSpace::MakeSRGB());
    readback.resize(info.computeMinByteSize());
    if (!surface->readPixels(info, readback.data(), info.minRowBytes(), 0, 0)) {
      return std::nullopt;
    }
    return extension::CpuPixels{
        .width = info.width(),
        .height = info.height(),
        .stride = info.minRowBytes(),
        .format = info.colorType() == kBGRA_8888_SkColorType
                      ? extension::PixelFormat::bgra8_premul
                      : extension::PixelFormat::rgba8_premul,
        .bytes = readback};
  }
  SkPixmap pixmap;
  if (!surface->peekPixels(&pixmap)) {
    return std::nullopt;
  }
  const extension::PixelFormat format =
      pixmap.colorType() == kBGRA_8888_SkColorType
          ? extension::PixelFormat::bgra8_premul
          : extension::PixelFormat::rgba8_premul;
  return extension::CpuPixels{
      .width = pixmap.width(),
      .height = pixmap.height(),
      .stride = pixmap.rowBytes(),
      .format = format,
      .bytes = {static_cast<const std::byte*>(pixmap.addr()),
                pixmap.computeByteSize()}};
}

// The pixels of a surface that blends in linear light (specification
// 24.1): sRGB-encoded bytes that Skia decodes for blending and encodes
// again, in linear sRGB, so colors given in sRGB keep their values.
SkImageInfo linear_info(int width, int height) {
  return SkImageInfo::Make(width, height, kSRGBA_8888_SkColorType,
                           kPremul_SkAlphaType, SkColorSpace::MakeSRGBLinear());
}

sk_sp<SkSurface> make_raster(Size device, bool linear) {
  const int width = static_cast<int>(std::lround(device.w));
  const int height = static_cast<int>(std::lround(device.h));
  if (width <= 0 || height <= 0) {
    return nullptr;
  }
  if (linear) {
    return SkSurfaces::Raster(linear_info(width, height));
  }
  // No color space: blending in the encoded space (specification 4.3).
  return SkSurfaces::Raster(SkImageInfo::MakeN32Premul(width, height));
}

#if defined(SK_GL)
// The default framebuffer of the current OpenGL context as a surface of
// \a device pixels: RGBA8 with an 8-bit stencil, its origin at the bottom.
// In sRGB when it shows a target that blends in linear light, so that
// Skia encodes the target's pixels for it.
sk_sp<SkSurface> wrap_framebuffer(GrDirectContext* context, Size device,
                                  bool linear) {
  const int width = static_cast<int>(std::lround(device.w));
  const int height = static_cast<int>(std::lround(device.h));
  if (width <= 0 || height <= 0) {
    return nullptr;
  }
  constexpr GrGLenum rgba8 = 0x8058;  // GL_RGBA8
  const GrGLFramebufferInfo framebuffer{.fFBOID = 0, .fFormat = rgba8};
  const GrBackendRenderTarget target =
      GrBackendRenderTargets::MakeGL(width, height, 0, 8, framebuffer);
  const SkSurfaceProps properties;
  // no color space: blending in the encoded space (specification 4.3)
  return SkSurfaces::WrapBackendRenderTarget(
      context, target, kBottomLeft_GrSurfaceOrigin, kRGBA_8888_SkColorType,
      linear ? SkColorSpace::MakeSRGB() : nullptr, &properties);
}

// Fits the GPU surface \a surface to \a device pixels and the way of
// blending: the framebuffer wrapped anew, a linear target beside it.
void fit_gpu_surface(SkiaSurface& surface, Size device, bool linear) {
  surface.surface.reset();
  surface.target.reset();
  surface.surface = wrap_framebuffer(surface.context.get(), device, linear);
  surface.linear = linear;
  if (linear && surface.surface != nullptr) {
    surface.target = SkSurfaces::RenderTarget(
        surface.context.get(), skgpu::Budgeted::kYes,
        linear_info(surface.surface->width(), surface.surface->height()));
    // without a linear target on this GPU, encoded
    if (surface.target == nullptr) {
      surface.surface = wrap_framebuffer(surface.context.get(), device, false);
      surface.linear = false;
    }
  }
}
#endif

SkColor4f to_sk_color(const Color& color) {
  return {color.r, color.g, color.b, color.a};
}

// Butt for any other value, as a record read from bytes may hold one.
SkPaint::Cap to_sk_cap(Paint::Cap cap) {
  switch (cap) {
    case Paint::Cap::round:
      return SkPaint::kRound_Cap;
    case Paint::Cap::square:
      return SkPaint::kSquare_Cap;
    case Paint::Cap::butt:
      break;
  }
  return SkPaint::kButt_Cap;
}

// Miter for any other value, as a record read from bytes may hold one.
SkPaint::Join to_sk_join(Paint::Join join) {
  switch (join) {
    case Paint::Join::round:
      return SkPaint::kRound_Join;
    case Paint::Join::bevel:
      return SkPaint::kBevel_Join;
    case Paint::Join::miter:
      break;
  }
  return SkPaint::kMiter_Join;
}

// Where the logical coordinates of a list end up: shifted by the offset of
// render() and of enclosing DrawLists, then scaled (specification 4.2).
struct Transform {
  Point offset;
  float scale;
  bool vector = false;
  // device units mapped by the canvas matrix (PDF)

  [[nodiscard]] SkMatrix matrix() const;
  [[nodiscard]] float device(float logical, float shift) const;
  [[nodiscard]] SkIRect device_rect(const Rect& rect) const;
};

SkMatrix Transform::matrix() const {
  return SkMatrix::Scale(scale, scale).preTranslate(offset.x, offset.y);
}

// Rule A1: an edge rounded to whole device pixels after scaling.
float Transform::device(float logical, float shift) const {
  return std::floor(((logical + shift) * scale) + 0.5F);
}

// A device coordinate as an int: lists may hold any finite number, Skia
// takes coordinates up to about 2^29. NaN, which std::clamp() passes on,
// becomes 0.
int device_int(float device) {
  constexpr auto limit = static_cast<float>(1 << 29);
  if (std::isnan(device)) {
    return 0;
  }
  return static_cast<int>(std::clamp(device, -limit, limit));
}

SkIRect Transform::device_rect(const Rect& rect) const {
  return SkIRect::MakeLTRB(device_int(device(rect.x0, offset.x)),
                           device_int(device(rect.y0, offset.y)),
                           device_int(device(rect.x1, offset.x)),
                           device_int(device(rect.y1, offset.y)));
}

// The SkPaint of a recorded paint; with a gradient, its shader maps the
// logical gradient points through \a shader_matrix (the transform when
// drawing in device space, none when drawing under the canvas matrix).
SkPaint to_sk_paint(const PaintRecord& record, const SkMatrix* shader_matrix) {
  SkPaint paint;
  paint.setColor4f(to_sk_color(record.color), nullptr);
  paint.setAntiAlias(record.antialias != 0);
  paint.setStrokeWidth(record.stroke_width);
  paint.setStrokeCap(to_sk_cap(static_cast<Paint::Cap>(record.cap)));
  paint.setStrokeJoin(to_sk_join(static_cast<Paint::Join>(record.join)));
  if (record.has_gradient != 0) {
    const GradientRecord& gradient = record.gradient;
    const std::uint32_t count = std::min<std::uint32_t>(gradient.count, 4);
    std::array<SkColor4f, 4> colors{};
    std::array<float, 4> positions{};
    const std::span<const GradientStop> stops =
        std::span(gradient.stops).first(count);
    std::ranges::transform(stops, colors.begin(), [](const GradientStop& stop) {
      return to_sk_color(stop.color);
    });
    std::ranges::transform(stops, positions.begin(), &GradientStop::offset);
    const std::array<SkPoint, 2> points = {
        {{.fX = gradient.p0.x, .fY = gradient.p0.y},
         {.fX = gradient.p1.x, .fY = gradient.p1.y}}};
    // Interpolation not premultiplied, in the encoded space
    // (specification 8).
    SkGradient::Interpolation interpolation;
    interpolation.fInPremul = SkGradient::Interpolation::InPremul::kNo;
    const SkGradient description(
        SkGradient::Colors({colors.data(), count}, {positions.data(), count},
                           SkTileMode::kClamp),
        interpolation);
    paint.setShader(
        SkShaders::LinearGradient(points.data(), description, shader_matrix));
  }
  return paint;
}

SkRect to_sk_rect(const Rect& rect) {
  return SkRect::MakeLTRB(rect.x0, rect.y0, rect.x1, rect.y1);
}

SkRRect to_sk_rrect(const RRect& rrect) {
  const std::array<SkVector, 4> radii = {
      {{.fX = rrect.radii.tl, .fY = rrect.radii.tl},
       {.fX = rrect.radii.tr, .fY = rrect.radii.tr},
       {.fX = rrect.radii.br, .fY = rrect.radii.br},
       {.fX = rrect.radii.bl, .fY = rrect.radii.bl}}};
  SkRRect result;
  result.setRectRadii(to_sk_rect(rrect.rect), radii.data());
  return result;
}

bool has_radii(const RRect& rrect) {
  return rrect.radii.tl > 0 || rrect.radii.tr > 0 || rrect.radii.br > 0 ||
         rrect.radii.bl > 0;
}

// Operations under rule A2 draw under the canvas matrix; A1 operations
// draw in device pixels with the identity matrix.
template <typename Draw>
void under_matrix(SkCanvas* canvas, const SkMatrix& matrix, const Draw& draw) {
  canvas->save();
  canvas->concat(matrix);
  draw();
  canvas->restore();
}

// The path of a fill_path or stroke_path operation.
SkPath path_of(const Op& op, SkPathFillType fill_type) {
  const std::span<const Point> points = op.path_points();
  SkPathBuilder builder(fill_type);
  std::size_t next = 0;
  for (const PathVerb verb : op.path_verbs()) {
    switch (verb) {
      case PathVerb::move:
        builder.moveTo(points[next].x, points[next].y);
        next++;
        break;
      case PathVerb::line:
        builder.lineTo(points[next].x, points[next].y);
        next++;
        break;
      case PathVerb::cubic:
        builder.cubicTo(points[next].x, points[next].y, points[next + 1].x,
                        points[next + 1].y, points[next + 2].x,
                        points[next + 2].y);
        next += 3;
        break;
      case PathVerb::close:
        builder.close();
        break;
    }
  }
  return builder.detach();
}

}  // namespace

struct SkiaBackend::Data {
  std::mutex image_lock;
  std::unordered_map<ImageHandle, sk_sp<SkImage>> images;
  ImageHandle last_image = 0;

  std::mutex font_lock;
  sk_sp<SkFontMgr> font_manager = SkFontMgr_New_Custom_Empty();
  std::unordered_map<FontId, sk_sp<SkTypeface>> fonts;

  SkiaSurface* frame = nullptr;
  // set_blending(): linear
  bool linear = false;

  void render_list(SkCanvas* canvas, const DisplayList& list,
                   const Transform& transform, int depth);
  void draw(SkCanvas* canvas, const DisplayList& list, const Op& op,
            const Transform& transform, int depth);
  static void fill_rrect(SkCanvas* canvas, const Op& op,
                         const Transform& transform, const SkMatrix& matrix);
  static void draw_points(SkCanvas* canvas, const Op& op,
                          const SkMatrix& matrix);
  static void draw_path(SkCanvas* canvas, const Op& op, const SkMatrix& matrix);
  static void stroke_rect(SkCanvas* canvas, const Op& op,
                          const Transform& transform, const SkMatrix& matrix);
  static void stroke_rrect(SkCanvas* canvas, const Op& op,
                           const SkMatrix& matrix);
  static void draw_lines(SkCanvas* canvas, const Op& op,
                         const Transform& transform, const SkMatrix& matrix);
  void draw_image(SkCanvas* canvas, const Op& op, const Transform& transform,
                  const SkMatrix& matrix);
  void draw_glyph_run(SkCanvas* canvas, const Op& op, const SkMatrix& matrix);
  void draw_child(SkCanvas* canvas, const DisplayList& list, const Op& op,
                  const Transform& transform, int depth);

  // Rule A1: fills a rectangle in device pixels, without
  // antialiasing.
  static void fill_device(SkCanvas* canvas, const SkIRect& rect,
                          const SkPaint& paint);
  sk_sp<SkImage> image_of(ImageHandle image);
  sk_sp<SkTypeface> typeface_of(FontId font);
  SkiaBackend* owner = nullptr;
};

void SkiaBackend::Data::render_list(SkCanvas* canvas, const DisplayList& list,
                                    const Transform& transform, int depth) {
  const int list_level = canvas->getSaveCount();
  std::uint32_t clip = UINT32_MAX;
  for (const Op& op : list.ops()) {
    if (op.clip_index() != clip) {
      clip = op.clip_index();
      canvas->restoreToCount(list_level);
      canvas->save();
      // The clip of the list, in device pixels (specification 13.2);
      // intersected with the clips of enclosing lists by save().
      std::vector<SkIRect> rects;
      for (const IntRect& rect : list.clip(clip)) {
        rects.push_back(transform.device_rect(rect.to_rect()));
      }
      SkRegion region;
      region.setRects(rects.data(), static_cast<int>(rects.size()));
      if (transform.vector) {
        canvas->clipPath(region.getBoundaryPath(), false);
      } else {
        canvas->clipRegion(region);
      }
      // its rounded rectangles, anti-aliased (Canvas::clip_rrect())
      for (const RRect& shape : list.clip_shapes(clip)) {
        SkRRect device;
        if (to_sk_rrect(shape).transform(transform.matrix(), &device)) {
          canvas->clipRRect(device, SkClipOp::kIntersect, true);
        }
      }
    }
    draw(canvas, list, op, transform, depth);
  }
  canvas->restoreToCount(list_level);
}

void SkiaBackend::Data::fill_device(SkCanvas* canvas, const SkIRect& rect,
                                    const SkPaint& paint) {
  if (rect.isEmpty()) {
    return;
  }
  SkPaint device = paint;
  device.setAntiAlias(false);
  device.setStyle(SkPaint::kFill_Style);
  canvas->drawIRect(rect, device);
}

void SkiaBackend::Data::draw(SkCanvas* canvas, const DisplayList& list,
                             const Op& op, const Transform& transform,
                             int depth) {
  const SkMatrix matrix = transform.matrix();

  switch (op.code()) {
    case OpCode::fill_rect: {
      const auto& record = op.as<RectRecord>();
      fill_device(canvas, transform.device_rect(record.rect),
                  to_sk_paint(record.paint, &matrix));
      return;
    }
    case OpCode::fill_rrect:
      fill_rrect(canvas, op, transform, matrix);
      return;
    case OpCode::fill_ring: {
      const auto& record = op.as<RingRecord>();
      under_matrix(canvas, matrix, [&] {
        canvas->drawDRRect(to_sk_rrect(record.outer), to_sk_rrect(record.inner),
                           to_sk_paint(record.paint, nullptr));
      });
      return;
    }
    case OpCode::fill_ellipse: {
      const auto& record = op.as<RectRecord>();
      under_matrix(canvas, matrix, [&] {
        canvas->drawOval(to_sk_rect(record.rect),
                         to_sk_paint(record.paint, nullptr));
      });
      return;
    }
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_polyline:
      draw_points(canvas, op, matrix);
      return;
    case OpCode::fill_path:
    case OpCode::stroke_path:
      draw_path(canvas, op, matrix);
      return;
    case OpCode::stroke_rect:
      stroke_rect(canvas, op, transform, matrix);
      return;
    case OpCode::stroke_rrect:
      stroke_rrect(canvas, op, matrix);
      return;
    case OpCode::stroke_arc: {
      // Same angle convention as Skia: 0° at 3 o'clock, clockwise.
      const auto& record = op.as<ArcRecord>();
      SkPaint paint = to_sk_paint(record.paint, nullptr);
      paint.setStyle(SkPaint::kStroke_Style);
      under_matrix(canvas, matrix, [&] {
        canvas->drawArc(to_sk_rect(record.oval), record.start_deg,
                        record.sweep_deg, false, paint);
      });
      return;
    }
    case OpCode::draw_lines:
      draw_lines(canvas, op, transform, matrix);
      return;
    case OpCode::draw_image:
      draw_image(canvas, op, transform, matrix);
      return;
    case OpCode::draw_glyph_run:
      draw_glyph_run(canvas, op, matrix);
      return;
    case OpCode::draw_list:
      draw_child(canvas, list, op, transform, depth);
      return;
    default:
      // Unknown opcodes are skipped (specification 12).
      return;
  }
}

// fill_rrect: whole device pixels without radii (rule A1), else under the
// matrix.
void SkiaBackend::Data::fill_rrect(SkCanvas* canvas, const Op& op,
                                   const Transform& transform,
                                   const SkMatrix& matrix) {
  const auto& record = op.as<RRectRecord>();
  if (!has_radii(record.rrect)) {
    fill_device(canvas, transform.device_rect(record.rrect.rect),
                to_sk_paint(record.paint, &matrix));
    return;
  }
  under_matrix(canvas, matrix, [&] {
    canvas->drawRRect(to_sk_rrect(record.rrect),
                      to_sk_paint(record.paint, nullptr));
  });
}

// fill_convex_polygon and stroke_polyline.
void SkiaBackend::Data::draw_points(SkCanvas* canvas, const Op& op,
                                    const SkMatrix& matrix) {
  const auto& record = op.as<PointsRecord>();
  const std::span<const Point> points = op.points();
  SkPathBuilder builder;
  builder.moveTo(points[0].x, points[0].y);
  for (std::size_t i = 1; i < points.size(); i++) {
    builder.lineTo(points[i].x, points[i].y);
  }
  const bool fill = op.code() == OpCode::fill_convex_polygon;
  if (fill || record.closed != 0) {
    builder.close();
  }
  const SkPath path = builder.detach();
  SkPaint paint = to_sk_paint(record.paint, nullptr);
  paint.setStyle(fill ? SkPaint::kFill_Style : SkPaint::kStroke_Style);
  under_matrix(canvas, matrix, [&] { canvas->drawPath(path, paint); });
}

// fill_path and stroke_path.
void SkiaBackend::Data::draw_path(SkCanvas* canvas, const Op& op,
                                  const SkMatrix& matrix) {
  // Extended profile: Skia draws paths natively.
  const auto& record = op.as<PathRecord>();
  const bool fill = op.code() == OpCode::fill_path;
  const SkPath path =
      path_of(op, fill && record.fill_rule == 1 ? SkPathFillType::kEvenOdd
                                                : SkPathFillType::kWinding);
  SkPaint paint = to_sk_paint(record.paint, nullptr);
  paint.setStyle(fill ? SkPaint::kFill_Style : SkPaint::kStroke_Style);
  under_matrix(canvas, matrix, [&] { canvas->drawPath(path, paint); });
}

// stroke_rect: the frame inside the rectangle in device pixels.
void SkiaBackend::Data::stroke_rect(SkCanvas* canvas, const Op& op,
                                    const Transform& transform,
                                    const SkMatrix& matrix) {
  // Rule A1: the frame lies inside the rectangle (specification
  // 6.1), drawn as four device rectangles.
  const auto& record = op.as<RectRecord>();
  const SkIRect outer = transform.device_rect(record.rect);
  const int width = device_int(
      std::floor((record.paint.stroke_width * transform.scale) + 0.5F));
  if (width <= 0) {
    return;
  }
  const SkPaint paint = to_sk_paint(record.paint, &matrix);
  if (2 * width >= outer.width() || 2 * width >= outer.height()) {
    fill_device(canvas, outer, paint);
    return;
  }
  fill_device(canvas,
              {.fLeft = outer.fLeft,
               .fTop = outer.fTop,
               .fRight = outer.fRight,
               .fBottom = outer.fTop + width},
              paint);
  fill_device(canvas,
              {.fLeft = outer.fLeft,
               .fTop = outer.fBottom - width,
               .fRight = outer.fRight,
               .fBottom = outer.fBottom},
              paint);
  fill_device(canvas,
              {.fLeft = outer.fLeft,
               .fTop = outer.fTop + width,
               .fRight = outer.fLeft + width,
               .fBottom = outer.fBottom - width},
              paint);
  fill_device(canvas,
              {.fLeft = outer.fRight - width,
               .fTop = outer.fTop + width,
               .fRight = outer.fRight,
               .fBottom = outer.fBottom - width},
              paint);
}

// stroke_rrect: the rounded frame inside the rectangle.
void SkiaBackend::Data::stroke_rrect(SkCanvas* canvas, const Op& op,
                                     const SkMatrix& matrix) {
  // The frame lies inside: inset by half the width, then stroked
  // centered (specification 13.1).
  const auto& record = op.as<RRectRecord>();
  const float half = record.paint.stroke_width / 2;
  const RRect inset = {
      .rect = record.rrect.rect.inset_by_copy(half, half),
      .radii = {.tl = std::max(0.0F, record.rrect.radii.tl - half),
                .tr = std::max(0.0F, record.rrect.radii.tr - half),
                .br = std::max(0.0F, record.rrect.radii.br - half),
                .bl = std::max(0.0F, record.rrect.radii.bl - half)}};
  if (inset.rect.is_empty() || record.paint.stroke_width <= 0) {
    return;
  }
  SkPaint paint = to_sk_paint(record.paint, nullptr);
  paint.setStyle(SkPaint::kStroke_Style);
  under_matrix(canvas, matrix,
               [&] { canvas->drawRRect(to_sk_rrect(inset), paint); });
}

// draw_lines: each line as device rectangles or a stroke.
void SkiaBackend::Data::draw_lines(SkCanvas* canvas, const Op& op,
                                   const Transform& transform,
                                   const SkMatrix& matrix) {
  const auto& record = op.as<LinesRecord>();
  const auto cap = static_cast<Paint::Cap>(record.cap);
  const float half = record.width / 2;
  for (const Line& line : op.lines()) {
    SkPaint paint;
    paint.setColor4f(to_sk_color(line.color), nullptr);
    const bool horizontal = line.p0.y == line.p1.y;
    const bool vertical = line.p0.x == line.p1.x;
    if ((horizontal || vertical) && cap != Paint::Cap::round) {
      // Rule A3: the line widened by w/2 to both sides, the cap
      // extends square lines by w/2 along their length.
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
      fill_device(canvas, transform.device_rect(rect), paint);
      continue;
    }
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(record.width);
    paint.setStrokeCap(to_sk_cap(cap));
    under_matrix(canvas, matrix, [&] {
      canvas->drawLine(line.p0.x, line.p0.y, line.p1.x, line.p1.y, paint);
    });
  }
}

// draw_image: the source rectangle of the image into the destination.
void SkiaBackend::Data::draw_image(SkCanvas* canvas, const Op& op,
                                   const Transform& transform,
                                   const SkMatrix& matrix) {
  const auto& record = op.as<ImageRecord>();
  const std::optional<ImageHandle> resource =
      ImageRegistry::get_default().backend_image(record.image, *owner);
  if (!resource.has_value()) {
    return;
  }
  const sk_sp<SkImage> image = image_of(*resource);
  if (!image) {
    return;
  }
  // Nearest at 1:1, otherwise linear (specification 6.1), judged
  // in device pixels.
  const bool one_to_one =
      record.src.width() == record.dst.width() * transform.scale &&
      record.src.height() == record.dst.height() * transform.scale;
  const SkSamplingOptions sampling =
      one_to_one ? SkSamplingOptions(SkFilterMode::kNearest)
                 : SkSamplingOptions(SkFilterMode::kLinear);
  SkPaint paint;
  paint.setAlphaf(record.alpha);
  under_matrix(canvas, matrix, [&] {
    canvas->drawImageRect(image, to_sk_rect(record.src), to_sk_rect(record.dst),
                          sampling, &paint,
                          SkCanvas::kStrict_SrcRectConstraint);
  });
}

// draw_glyph_run: the glyphs as a text blob, widened for false bold.
void SkiaBackend::Data::draw_glyph_run(SkCanvas* canvas, const Op& op,
                                       const SkMatrix& matrix) {
  const auto& record = op.as<GlyphRunRecord>();
  const sk_sp<SkTypeface> typeface = typeface_of(record.font);
  if (!typeface) {
    return;
  }
  // Specification 13.4: subpixel positioning, grayscale
  // antialiasing, no hinting.
  SkFont font(typeface, record.size_px);
  font.setSubpixel(true);
  font.setEdging(SkFont::Edging::kAntiAlias);
  font.setHinting(SkFontHinting::kNone);
  const std::span<const std::uint32_t> glyphs = op.glyphs();
  const std::span<const Point> positions = op.positions();
  SkTextBlobBuilder builder;
  const SkTextBlobBuilder::RunBuffer& run =
      builder.allocRunPos(font, static_cast<int>(glyphs.size()));
  std::ranges::transform(
      glyphs, std::span(run.glyphs, glyphs.size()).begin(),
      [](std::uint32_t glyph) { return static_cast<SkGlyphID>(glyph); });
  std::ranges::transform(positions,
                         std::span(run.points(), positions.size()).begin(),
                         [](const Point& position) {
                           return SkPoint{.fX = position.x, .fY = position.y};
                         });
  const sk_sp<SkTextBlob> blob = builder.make();
  SkPaint paint;
  paint.setColor4f(to_sk_color(record.color), nullptr);
  paint.setAntiAlias(true);
  // false bold (extended profile): the outline widened on each
  // side, as Haiku's contour of twice the width
  if (const float bold = op.false_bold_width(); bold > 0) {
    paint.setStyle(SkPaint::kStrokeAndFill_Style);
    paint.setStrokeWidth(2 * bold);
  }
  // turned clockwise around its origin (extended profile)
  const auto degrees = static_cast<float>(op.turn()) * 90.0F;
  under_matrix(canvas, matrix, [&] {
    if (degrees != 0) {
      canvas->rotate(degrees, record.origin.x, record.origin.y);
    }
    canvas->drawTextBlob(blob, record.origin.x, record.origin.y, paint);
  });
}

// draw_list: the child list. No list from the Canvas or from deserialize()
// nests deeper than DisplayList::max_depth; the check keeps the recursion
// within it whatever the list.
void SkiaBackend::Data::draw_child(SkCanvas* canvas, const DisplayList& list,
                                   const Op& op, const Transform& transform,
                                   int depth) {
  const auto& record = op.as<ListRecord>();
  if (depth >= DisplayList::max_depth) {
    return;
  }
  Transform child = transform;
  child.offset = transform.offset + record.offset;
  render_list(canvas, *list.children()[record.child], child, depth + 1);
}

sk_sp<SkImage> SkiaBackend::Data::image_of(ImageHandle image) {
  const std::scoped_lock lock(image_lock);
  const auto found = images.find(image);
  return found != images.end() ? found->second : nullptr;
}

sk_sp<SkTypeface> SkiaBackend::Data::typeface_of(FontId font) {
  const std::scoped_lock lock(font_lock);
  const auto found = fonts.find(font);
  return found != fonts.end() ? found->second : nullptr;
}

SkiaBackend::SkiaBackend() : data_(std::make_unique<Data>()) {
  data_->owner = this;
}

SkiaBackend::~SkiaBackend() {
  ImageRegistry::get_default().detach_backend(*this);
}

std::expected<void, Error> SkiaBackend::add_to_registry(
    BackendRegistry& registry, int priority) {
  return registry.add("skia", priority,
                      [] { return std::make_unique<SkiaBackend>(); });
}

std::expected<void, Error> SkiaBackend::add_font(
    FontId font, std::span<const std::byte> font_file,
    std::uint32_t face_index) {
  if (face_index > 0xffff) {
    return failure(ErrorCode::invalid_argument, "no such face index");
  }
  const std::scoped_lock lock(data_->font_lock);
  if (data_->fonts.contains(font)) {
    return failure(ErrorCode::already_exists, "the font has a typeface");
  }
  const sk_sp<SkData> data =
      SkData::MakeWithCopy(font_file.data(), font_file.size());
  sk_sp<SkTypeface> typeface =
      data_->font_manager->makeFromData(data, static_cast<int>(face_index));
  if (!typeface) {
    return failure(ErrorCode::bad_data, "Skia cannot read the font");
  }
  data_->fonts.emplace(font, std::move(typeface));
  return {};
}

void SkiaBackend::remove_fonts() {
  const std::scoped_lock lock(data_->font_lock);
  data_->fonts.clear();
}

std::expected<std::vector<std::byte>, Error> SkiaBackend::encode_png(
    const extension::PixelData& pixels) {
  if (!pixels.is_valid()) {
    return failure(ErrorCode::invalid_argument, "no pixels");
  }
  const SkImageInfo info =
      SkImageInfo::Make(pixels.width, pixels.height, kRGBA_8888_SkColorType,
                        kUnpremul_SkAlphaType);
  const SkPixmap pixmap(info, pixels.bytes.data(), pixels.stride);
  SkDynamicMemoryWStream stream;
  if (!SkPngEncoder::Encode(&stream, pixmap, {})) {
    return failure(ErrorCode::io_error, "Skia cannot encode the PNG");
  }
  const sk_sp<SkData> data = stream.detachAsData();
  const std::span<const std::byte> bytes(
      static_cast<const std::byte*>(data->data()), data->size());
  return std::vector<std::byte>(bytes.begin(), bytes.end());
}

void SkiaBackend::set_blending(extension::Blending blending) {
  data_->linear = blending == extension::Blending::linear;
}

extension::Caps SkiaBackend::capabilities() const {
  // fill_path and stroke_path (extended profile) are drawn natively; with
  // OpenGL GPU surfaces (phase G).
#if defined(SK_GL)
  return extension::Caps{.gpu_surfaces = true,
                         .bezier_paths = true,
                         .concave_polygons = true,
                         .linear_blending = true};
#else
  return extension::Caps{
      .bezier_paths = true, .concave_polygons = true, .linear_blending = true};
#endif
}

ImageHandle SkiaBackend::create_image(const extension::PixelData& pixels) {
  if (!pixels.is_valid()) {
    return 0;
  }
  const SkImageInfo info =
      SkImageInfo::Make(pixels.width, pixels.height, kRGBA_8888_SkColorType,
                        kUnpremul_SkAlphaType);
  const SkPixmap pixmap(info, pixels.bytes.data(), pixels.stride);
  sk_sp<SkImage> image = SkImages::RasterFromPixmapCopy(pixmap);
  if (!image) {
    return 0;
  }
  const std::scoped_lock lock(data_->image_lock);
  const ImageHandle handle = ++data_->last_image;
  data_->images.emplace(handle, std::move(image));
  return handle;
}

void SkiaBackend::release_image(ImageHandle image) {
  const std::scoped_lock lock(data_->image_lock);
  data_->images.erase(image);
}

extension::SurfaceRef SkiaBackend::create_window_surface(
    const extension::NativeWindow& window, extension::SurfaceKind kind) {
  const Size device = {std::round(window.size.w * window.scale),
                       std::round(window.size.h * window.scale)};
#if defined(SK_GL)
  // A GPU surface over the default framebuffer of the window's OpenGL
  // context, current on this thread (phase G, 13.3).
  if (kind == extension::SurfaceKind::gpu) {
    if (window.gl_proc_address == nullptr || !device.is_finite() ||
        !(window.scale > 0) || !std::isfinite(window.scale)) {
      return nullptr;
    }
    extension::NativeWindow::GlProcAddress lookup = window.gl_proc_address;
    const sk_sp<const GrGLInterface> gl = GrGLMakeAssembledInterface(
        static_cast<void*>(&lookup),
        [](void* context, const char* name) -> GrGLFuncPtr {
          return (*static_cast<extension::NativeWindow::GlProcAddress*>(
              context))(name);
        });
    if (gl == nullptr) {
      return nullptr;
    }
    sk_sp<GrDirectContext> context = GrDirectContexts::MakeGL(gl);
    if (context == nullptr) {
      return nullptr;
    }
    auto made = std::make_shared<SkiaSurface>(nullptr, window.scale);
    made->context = std::move(context);
    fit_gpu_surface(*made, device, data_->linear);
    if (made->surface == nullptr) {
      return nullptr;
    }
    return made;
  }
#endif
  // A CPU surface of the window's size in device pixels; the CPU
  // presenter shows it (specification 12).
  if (kind != extension::SurfaceKind::cpu_raster) {
    return nullptr;
  }
  return create_offscreen_surface(device, window.scale);
}

extension::SurfaceRef SkiaBackend::create_offscreen_surface(Size device,
                                                            float scale) {
  if (!device.is_finite() || !(scale > 0) || !std::isfinite(scale)) {
    return nullptr;
  }
  sk_sp<SkSurface> surface = make_raster(device, data_->linear);
  if (!surface) {
    return nullptr;
  }
  auto made = std::make_shared<SkiaSurface>(std::move(surface), scale);
  made->linear = data_->linear;
  return made;
}

void SkiaBackend::resize_surface(extension::Surface& surface, Size device,
                                 float scale) {
  auto* skia = dynamic_cast<SkiaSurface*>(&surface);
  if (skia == nullptr || !device.is_finite() || !(scale > 0) ||
      !std::isfinite(scale)) {
    return;
  }
#if defined(SK_GL)
  if (skia->context != nullptr) {
    // the framebuffer has the window's new size already
    fit_gpu_surface(*skia, device, data_->linear);
    skia->surface_scale = scale;
    return;
  }
#endif
  sk_sp<SkSurface> raster = make_raster(device, data_->linear);
  if (!raster) {
    return;
  }
  skia->surface = std::move(raster);
  skia->linear = data_->linear;
  skia->surface_scale = scale;
}

SkCanvas* SkiaBackend::start_frame(extension::Surface& surface, bool* adapted) {
  *adapted = false;
  data_->frame = dynamic_cast<SkiaSurface*>(&surface);
  // a GPU surface whose framebuffer could not be wrapped anew has none
  if (data_->frame != nullptr && data_->frame->surface == nullptr) {
    data_->frame = nullptr;
  }
  if (data_->frame == nullptr) {
    return nullptr;
  }
  // a surface made for the other way of blending adapts (set_blending())
  SkiaSurface* frame = data_->frame;
  if (frame->linear != data_->linear) {
    *adapted = true;
    const Size device = frame->device_size();
#if defined(SK_GL)
    if (frame->context != nullptr) {
      fit_gpu_surface(*frame, device, data_->linear);
    } else
#endif
    {
      if (sk_sp<SkSurface> raster = make_raster(device, data_->linear)) {
        frame->surface = std::move(raster);
        frame->linear = data_->linear;
      }
    }
    if (frame->surface == nullptr) {
      data_->frame = nullptr;
      return nullptr;
    }
  }
  SkCanvas* canvas = frame->canvas();
  canvas->restoreToCount(1);
  canvas->resetMatrix();
  return canvas;
}

void SkiaBackend::begin_frame(extension::Surface& surface, const Color& clear) {
  bool adapted = false;
  if (SkCanvas* canvas = start_frame(surface, &adapted)) {
    canvas->clear(to_sk_color(clear));
  }
}

void SkiaBackend::begin_partial_frame(extension::Surface& surface,
                                      const Color& clear,
                                      std::span<const Rect> damage) {
  bool adapted = false;
  SkCanvas* canvas = start_frame(surface, &adapted);
  if (canvas == nullptr) {
    return;
  }
  // a surface made anew has no pixels to keep; a rectangle that is not
  // finite stands for all of it
  const bool finite = std::ranges::all_of(
      damage, [](const Rect& rect) { return rect.is_finite(); });
  if (!adapted && !damage.empty() && finite) {
    // the damage in device pixels, rounded outwards; the clip stays
    // until the next frame (restoreToCount(1) in start_frame())
    const float scale = data_->frame->surface_scale;
    // within the surface (and int32), whatever the caller passed
    const Size device = data_->frame->device_size();
    const auto pixel = [](float value, float limit) {
      return static_cast<int32_t>(std::clamp(value, 0.0F, limit));
    };
    std::vector<SkIRect> rects;
    for (const Rect& rect : damage) {
      rects.push_back(
          SkIRect::MakeLTRB(pixel(std::floor(rect.x0 * scale), device.w),
                            pixel(std::floor(rect.y0 * scale), device.h),
                            pixel(std::ceil(rect.x1 * scale), device.w),
                            pixel(std::ceil(rect.y1 * scale), device.h)));
    }
    SkRegion region;
    region.setRects(rects.data(), static_cast<int>(rects.size()));
    canvas->save();
    canvas->clipRegion(region);
  }
  canvas->clear(to_sk_color(clear));
}

void SkiaBackend::render(const DisplayList& list, Point offset) {
  if (data_->frame == nullptr || !offset.is_finite()) {
    return;
  }
  SkCanvas* canvas = data_->frame->canvas();
  data_->render_list(canvas, list,
                     {.offset = offset, .scale = data_->frame->surface_scale},
                     0);
}

void SkiaBackend::render_on_canvas(SkCanvas* canvas, const DisplayList& list,
                                   Point offset, float scale, bool vector) {
  data_->render_list(canvas, list,
                     {.offset = offset, .scale = scale, .vector = vector}, 0);
}

void SkiaBackend::end_frame(extension::Surface& surface) {
  if (data_->frame != &surface) {
    return;
  }
#if defined(SK_GL)
  // to the GPU; the platform swaps the buffers
  if (data_->frame->context != nullptr) {
    // a linear target into the framebuffer, which Skia encodes for it
    if (data_->frame->target != nullptr) {
      SkPaint copy;
      copy.setBlendMode(SkBlendMode::kSrc);
      data_->frame->surface->getCanvas()->drawImage(
          data_->frame->target->makeImageSnapshot(), 0, 0, SkSamplingOptions(),
          &copy);
    }
    data_->frame->context->flushAndSubmit(data_->frame->surface.get(),
                                          GrSyncCpu::kNo);
  }
#endif
  data_->frame = nullptr;
}

}  // namespace ngui::gfx
