/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/svg/lunasvg_renderer.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/svg/media_queries.hpp>
#include <libngui/svg/private/icon_gamma.hpp>

#include <lunasvg.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::svg {

namespace {

// How render() places an icon in a bitmap: scaled evenly to fit, centered.
struct Fit {
  float scale;
  float x;
  float y;
};

Fit fit_into(float icon_width, float icon_height, int width, int height) {
  const float scale = std::min(static_cast<float>(width) / icon_width,
                               static_cast<float>(height) / icon_height);
  return {.scale = scale,
          .x = (static_cast<float>(width) - icon_width * scale) / 2,
          .y = (static_cast<float>(height) - icon_height * scale) / 2};
}

// The <svg> elements an icon may have, the outer one and nested ones.
// lunasvg finds the viewport of a nested <svg> without a view box from its
// width and height, and each asks for the viewport around it anew: twice
// per level, 2^n times for n nested ones. 30 of them in 4 KB took two
// minutes (found by the fuzz target SvgCursor); 8 cost 256 at most.
constexpr int max_svg_elements = 8;

// How far the width and height of a hot spot circle's box may differ,
// relative to the larger: float rounding of a stroked outline, never a cut.
constexpr float square_tolerance = 1e-3F;

// Whether \a text has more than max_svg_elements start tags of <svg> as
// lunasvg reads them: the name right after the '<', ended by a character
// that cannot continue it. Occurrences in comments or ignored elements
// count as well.
bool has_too_many_svg_elements(std::string_view text) {
  const auto continues_name = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == ':' || c == '-' ||
           c == '.';
  };
  int count = 0;
  for (std::size_t at = text.find("<svg"); at != std::string_view::npos;
       at = text.find("<svg", at + 4)) {
    const std::size_t after = at + 4;
    if (after < text.size() && continues_name(text[after])) {
      continue;
    }
    if (++count > max_svg_elements) {
      return true;
    }
  }
  return false;
}

// \a icon read by lunasvg, with a finite, positive size; bad_data otherwise.
std::expected<std::unique_ptr<lunasvg::Document>, Error> load(
    std::span<const std::byte> icon) {
  if (icon.empty()) {
    return failure(ErrorCode::bad_data, "no SVG");
  }
  if (has_too_many_svg_elements(std::string_view(
          ngui::details::byte_pointer<char>(icon.data()), icon.size()))) {
    return failure(ErrorCode::bad_data, "the SVG has too many <svg> elements");
  }
  std::unique_ptr<lunasvg::Document> document = lunasvg::Document::loadFromData(
      ngui::details::byte_pointer<char>(icon.data()), icon.size());
  if (document == nullptr) {
    return failure(ErrorCode::bad_data, "not an SVG lunasvg can read");
  }
  const float width = document->width();
  const float height = document->height();
  if (!(width > 0) || !(height > 0) || !std::isfinite(width) ||
      !std::isfinite(height)) {
    return failure(ErrorCode::bad_data, "the SVG has no size");
  }
  return document;
}

// \a text without the white space around it.
std::string_view trim_spaces(std::string_view text) {
  const auto is_space = [](char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
  };
  while (!text.empty() && is_space(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && is_space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

// The sign at \a at in \a text, which it skips: -1 for '-', else 1.
int read_sign(std::string_view text, std::size_t& at) {
  if (at < text.size() && (text[at] == '-' || text[at] == '+')) {
    return text[at++] == '-' ? -1 : 1;
  }
  return 1;
}

// The digits at \a at in \a text with at most one decimal point, which it
// skips; std::nullopt without a digit.
std::optional<double> read_digits(std::string_view text, std::size_t& at) {
  double value = 0;
  double fraction = 1;
  bool point = false;
  bool digits = false;
  for (; at < text.size(); at++) {
    const char c = text[at];
    if (c == '.' && !point) {
      point = true;
    } else if (c >= '0' && c <= '9') {
      digits = true;
      if (point) {
        fraction /= 10;
        value += (c - '0') * fraction;
      } else {
        value = value * 10 + (c - '0');
      }
    } else {
      break;
    }
  }
  if (!digits) {
    return std::nullopt;
  }
  return value;
}

// The exponent with its sign at \a at in \a text, behind the 'e', which it
// skips; std::nullopt without a digit.
std::optional<int> read_exponent(std::string_view text, std::size_t& at) {
  const int exponent_sign = read_sign(text, at);
  int exponent = 0;
  bool exponent_digits = false;
  for (; at < text.size() && text[at] >= '0' && text[at] <= '9'; at++) {
    exponent_digits = true;
    exponent = std::min((exponent * 10) + (text[at] - '0'), 1000);
  }
  if (!exponent_digits) {
    return std::nullopt;
  }
  return exponent_sign * exponent;
}

// An SVG coordinate in user units: a number ("2", "-1.5", ".5", "3e1"),
// alone or in px, with white space around it; nothing (the attribute's
// absence) is 0. std::nullopt for anything else, such as other units or
// percentages.
// Workaround (libc++ before LLVM 20, Xcode's): parsed by hand; it has no
// from_chars() for floats, and strtof() would follow the locale.
std::optional<float> user_units(std::string_view text) {
  text = trim_spaces(text);
  if (text.empty()) {
    return 0.0F;
  }
  if (text.ends_with("px")) {
    text.remove_suffix(2);
  }

  std::size_t at = 0;
  const double sign = read_sign(text, at);
  const std::optional<double> digits = read_digits(text, at);
  if (!digits) {
    return std::nullopt;
  }
  double value = *digits;
  if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
    at++;
    const std::optional<int> exponent = read_exponent(text, at);
    if (!exponent) {
      return std::nullopt;
    }
    value *= std::pow(10.0, *exponent);
  }
  if (at != text.size()) {
    return std::nullopt;
  }
  const double result = sign * value;
  if (!std::isfinite(result) || std::fabs(result) > 1e30) {
    return std::nullopt;
  }
  return static_cast<float>(result);
}

// Whether the bounding box of \a document, placed by \a fit, stays near
// enough to the bitmap.
bool stays_near(const lunasvg::Document& document, const Fit& fit) {
  const auto [scale, x, y] = fit;
  // Nothing may reach far out of the bitmap: plutovg's rasterizer (from
  // FreeType) computes with long, which has 32 bits on Windows, and hung
  // on a line to x 23 333 330 there (found by the fuzz target VectorIcon).
  // Its bounding box includes strokes and transforms, but not the content
  // of clip paths and masks; the overlay port vcpkg-ports/plutovg clamps what
  // plutovg rasterizes to 2^20 pixels for those.
  const lunasvg::Box box = document.boundingBox();
  if (box.w >= 0 && box.h >= 0) {
    constexpr float limit = 65536;
    const float left = (box.x * scale) + x;
    const float top = (box.y * scale) + y;
    const float right = ((box.x + box.w) * scale) + x;
    const float bottom = ((box.y + box.h) * scale) + y;
    for (const float edge : {left, top, right, bottom}) {
      if (!(std::fabs(edge) <= limit)) {
        return false;
      }
    }
  }
  return true;
}

// Copies the premultiplied \a canvas into \a result, out of linear light.
void copy_from_linear(const lunasvg::Bitmap& canvas, gfx::Bitmap& result,
                      int width, int height) {
  // lunasvg's ARGB32 lies in memory as B, G, R, A like B_RGBA32, but
  // premultiplied; B_RGBA32 is not. Out of linear light as Haiku's
  // apply_gamma_inv(), on the colors that are not premultiplied.
  const details::IconGamma& gamma = details::IconGamma::haiku();
  const std::span<std::uint8_t> bits = result.bits();
  const auto stride = static_cast<std::size_t>(canvas.stride());
  const auto bytes_per_row = static_cast<std::size_t>(result.bytes_per_row());
  const std::span<const std::uint8_t> source(
      canvas.data(), stride * static_cast<std::size_t>(height));
  const std::size_t row_bytes = static_cast<std::size_t>(width) * 4;
  for (std::size_t row = 0; std::cmp_less(row, height); row++) {
    const std::span<const std::uint8_t> from =
        source.subspan(row * stride, row_bytes);
    const std::span<std::uint8_t> to =
        bits.subspan(row * bytes_per_row, row_bytes);
    for (std::size_t pixel = 0; pixel < row_bytes; pixel += 4) {
      const std::uint32_t alpha = from[pixel + 3];
      for (std::size_t component = pixel; component < pixel + 3; component++) {
        const std::uint32_t value =
            alpha == 0 ? 0
                       : std::min<std::uint32_t>(
                             255, (from[component] * 255U + alpha / 2) / alpha);
        to[component] = gamma.inv.at(value);
      }
      to[pixel + 3] = static_cast<std::uint8_t>(alpha);
    }
  }
}

}  // namespace

std::expected<void, Error> LunaSvgRenderer::render(
    std::span<const std::byte> icon, gfx::Bitmap& result) const {
  if (!result.is_valid() || result.color_space() != gfx::ColorSpace::rgba32) {
    return failure(ErrorCode::invalid_argument,
                   "the bitmap is not a valid RGBA32 one");
  }

  if (icon.empty()) {
    return failure(ErrorCode::bad_data, "no SVG");
  }
  // Blended in linear light as Haiku's IconRenderer: the colors into it
  // before drawing, the pixels back after.
  const std::string linear = details::linearize_colors(std::string_view(
      ngui::details::byte_pointer<char>(icon.data()), icon.size()));
  const std::string_view text = linear;
  if (has_too_many_svg_elements(text)) {
    return failure(ErrorCode::bad_data, "the SVG has too many <svg> elements");
  }
  std::unique_ptr<lunasvg::Document> document =
      lunasvg::Document::loadFromData(text.data(), text.size());
  if (document == nullptr) {
    return failure(ErrorCode::bad_data, "not an SVG lunasvg can read");
  }
  const float icon_width = document->width();
  const float icon_height = document->height();
  if (!(icon_width > 0) || !(icon_height > 0) || !std::isfinite(icon_width) ||
      !std::isfinite(icon_height)) {
    return failure(ErrorCode::bad_data, "the SVG has no size");
  }

  // Fitted evenly, centered (Haiku's icons are square and fill the bitmap);
  // the pixel counts, as bounds().width() can lose a pixel away from 0, 0.
  const int width = result.pixel_width();
  const int height = result.pixel_height();
  const auto [scale, x, y] = fit_into(icon_width, icon_height, width, height);

  // The level of detail of Haiku's icons: media queries on the width drawn,
  // which lunasvg does not evaluate, resolved before it reads the icon anew.
  if (text.find("@media") != std::string_view::npos) {
    const std::string resolved =
        resolve_media_queries(text, icon_width * scale);
    document =
        lunasvg::Document::loadFromData(resolved.data(), resolved.size());
    if (document == nullptr) {
      return failure(ErrorCode::bad_data, "not an SVG lunasvg can read");
    }
    if (document->width() != icon_width || document->height() != icon_height) {
      return failure(ErrorCode::bad_data,
                     "the SVG's size depends on its media queries");
    }
  }
  if (!stays_near(*document, {.scale = scale, .x = x, .y = y})) {
    return failure(ErrorCode::bad_data, "the SVG reaches too far out");
  }
  lunasvg::Bitmap canvas(width, height);
  if (canvas.isNull()) {
    return failure(ErrorCode::out_of_memory, "no canvas");
  }
  canvas.clear(0x00000000);
  document->render(canvas, lunasvg::Matrix(scale, 0, 0, scale, x, y));

  copy_from_linear(canvas, result, width, height);
  return {};
}

std::expected<gfx::Size, Error> LunaSvgRenderer::intrinsic_size(
    std::span<const std::byte> icon) const {
  const auto document = load(icon);
  if (!document.has_value()) {
    return std::unexpected(document.error());
  }
  return gfx::Size{(*document)->width(), (*document)->height()};
}

std::expected<std::optional<gfx::Point>, Error> LunaSvgRenderer::circle_center(
    std::span<const std::byte> icon, std::string_view id,
    gfx::Size size) const {
  // the size of a bitmap render() could draw into: whole pixels as int
  if (!(size.w >= 1) || !(size.h >= 1) || !(size.w < 2147483648.0F) ||
      !(size.h < 2147483648.0F)) {
    return failure(ErrorCode::invalid_argument, "no bitmap has this size");
  }
  const auto document = load(icon);
  if (!document.has_value()) {
    return std::unexpected(document.error());
  }
  const lunasvg::Element element = (*document)->getElementById(std::string(id));
  if (element.isNull()) {
    return std::optional<gfx::Point>();
  }
  // The center in the document's pixels, through the circle's transforms
  // and the view box.
  float document_x = 0;
  float document_y = 0;
  const lunasvg::Box own_box = element.getBoundingBox();
  if (own_box.w > 0 || own_box.h > 0) {
    // A circle with a radius: the center of the box lunasvg draws, in any
    // unit lunasvg knows. A circle's box is square, also with a stroke; a
    // clip or a mask of its own cuts it, and its center would move.
    if (std::abs(own_box.w - own_box.h) >
        square_tolerance * std::max(own_box.w, own_box.h)) {
      return failure(ErrorCode::bad_data,
                     "the circle is clipped or is no circle");
    }
    const lunasvg::Box box = element.getGlobalBoundingBox();
    document_x = box.x + (box.w / 2);
    document_y = box.y + (box.h / 2);
  } else {
    // A circle of radius 0 has no box (lunasvg gives 0, 0), so its center
    // comes from the attributes as written, in user units.
    const std::optional<float> cx = user_units(element.getAttribute("cx"));
    const std::optional<float> cy = user_units(element.getAttribute("cy"));
    if (!cx.has_value() || !cy.has_value()) {
      return failure(ErrorCode::bad_data,
                     "the circle's center is no number in user units");
    }
    const lunasvg::Matrix matrix = element.getGlobalMatrix();
    document_x = (matrix.a * *cx) + (matrix.c * *cy) + matrix.e;
    document_y = (matrix.b * *cx) + (matrix.d * *cy) + matrix.f;
  }
  // Placed as render() places the document.
  const auto [scale, x, y] =
      fit_into((*document)->width(), (*document)->height(),
               static_cast<int>(size.w), static_cast<int>(size.h));
  const gfx::Point center{(document_x * scale) + x, (document_y * scale) + y};
  if (!std::isfinite(center.x) || !std::isfinite(center.y)) {
    return failure(ErrorCode::bad_data, "the circle's center is not finite");
  }
  return std::optional<gfx::Point>(center);
}

}  // namespace ngui::svg
