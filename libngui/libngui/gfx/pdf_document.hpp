/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief PdfDocument: DisplayLists drawn as the pages of a PDF document;
/// PdfExportBackend.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <ostream>
#include <set>
#include <string>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export_skia.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/export_backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>

namespace ngui::text {
class TextSystem;
}  // namespace ngui::text

namespace ngui::gfx {

class SkiaBackend;

/// Points (1/72 inch) per logical pixel at 96 logical pixels per inch, as in
/// CSS: a window of 800 logical pixels is 600 points (21.2 cm) wide.
inline constexpr float pdf_points_per_pixel = 0.75F;

/// The largest side of a page in points, 200 inches (5.08 m): what PDF viewers
/// take without a user unit.
inline constexpr float pdf_max_page_size = 14400;

/// What a PDF document says about itself, and how fine it is drawn.
struct PdfOptions {
  std::string title{};     ///< The document's title; empty for none.
  std::string author{};    ///< Its author; empty for none.
  std::string subject{};   ///< Its subject; empty for none.
  std::string keywords{};  ///< Its keywords; empty for none.
  /// The program that made it.
  std::string creator = "NewGUI";
  /// Dots per inch: the grid the edges of rule A1 are rounded to, and what Skia
  /// rasters at where it cannot write vectors; Skia also rounds page sizes to
  /// whole dots. 576 is 8 dots per point and 6 per logical pixel at 96 per
  /// inch: sizes in whole points stay exact, and edges on whole pixels stay
  /// there when the page is shown at 96 dpi. Not positive: 576.
  float resolution = 576;
};

/// A PDF document made with Skia (specification 19.4): DisplayLists drawn on
/// pages of any size, written to a stream when it is closed. Part of ngui_skia,
/// like the backend whose images and fonts it uses.
///
/// Pages are measured in points (1/72 inch), origin top left; lists are placed
/// on them in logical pixels, pdf_points_per_pixel points each unless said
/// otherwise. Everything is drawn as vectors: the axis-parallel rectangles of
/// rule A1 with their edges on a grid of PdfOptions::resolution, everything
/// else as it is; glyph runs become text in the embedded fonts of the backend
/// (add_font()), images of ImageRegistry::get_default() are embedded without
/// loss. The SVG rules E1 to E3 do not apply: how text and clips look in the
/// file is Skia's business.
///
/// Not thread-safe; the backend must not render elsewhere meanwhile.
class LIBNGUI_SKIA_EXPORT PdfDocument {
 public:
  /// A document without pages that \a backend draws and that is written to \a
  /// out; both must outlive it.
  PdfDocument(SkiaBackend& backend, std::ostream& out,
              const PdfOptions& options = {});
  /// close()s it if that has not happened.
  ~PdfDocument();
  PdfDocument(const PdfDocument&) = delete;
  PdfDocument& operator=(const PdfDocument&) = delete;
  PdfDocument(PdfDocument&&) = delete;
  PdfDocument& operator=(PdfDocument&&) = delete;

  /// Starts a page of \a size points, ending the open one. invalid_argument for
  /// a size that is not positive or larger than pdf_max_page_size, or for a
  /// closed document.
  std::expected<void, Error> begin_page(Size size);
  /// Draws \a area of \a list (logical pixels, cut to it) on the open page with
  /// its top left corner at \a at (points), \a points_per_pixel points per
  /// logical pixel; nothing behind it. invalid_argument without an open page,
  /// for an empty or not finite area, a position that is not finite or a factor
  /// that is not positive or, times the resolution in dots per point, not
  /// finite.
  std::expected<void, Error> draw(
      const DisplayList& list, const Rect& area, Point at,
      float points_per_pixel = pdf_points_per_pixel);
  /// Ends the open page; nothing without one.
  std::expected<void, Error> end_page();
  /// Ends the open page and writes the document to the stream; a document
  /// without pages has one empty page of 1 × 1 point, as PDF has no empty
  /// documents. io_error if the stream fails; a second close() does nothing.
  std::expected<void, Error> close();

  /// The pages begun so far.
  [[nodiscard]] int page_count() const;

 private:
  struct Data;

  std::unique_ptr<Data> data_;
};

/// The ExportBackend of PDF documents (specification 19.4): a list as a
/// document of one page, its bounds times pdf_points_per_pixel times
/// ExportOptions::scale points large. ExportOptions::text and
/// ExportOptions::embed_images do not apply: glyph runs are always text in
/// embedded fonts, images always embedded. Draws with a SkiaBackend of its own;
/// it needs no window.
class LIBNGUI_SKIA_EXPORT PdfExportBackend final : public ExportBackend {
 public:
  /// Fonts from \a text (TextSystem::get_default() if nullptr), added before
  /// each export; \a options for the documents.
  explicit PdfExportBackend(const text::TextSystem* text = nullptr,
                            PdfOptions options = {});
  ~PdfExportBackend() override;
  PdfExportBackend(const PdfExportBackend&) = delete;
  PdfExportBackend& operator=(const PdfExportBackend&) = delete;
  PdfExportBackend(PdfExportBackend&&) = delete;
  PdfExportBackend& operator=(PdfExportBackend&&) = delete;

  /// What the Skia backend draws: the core profile, paths and concave polygons.
  [[nodiscard]] extension::Caps capabilities() const override;
  /// Writes \a list, cut to \a bounds, as a PDF page. invalid_argument for
  /// empty or not finite bounds, a scale that is not positive or a page larger
  /// than pdf_max_page_size, io_error if \a out fails.
  std::expected<void, Error> write(const DisplayList& list, const Rect& bounds,
                                   std::ostream& out,
                                   const ExportOptions& options) override;

 private:
  const text::TextSystem* text_;
  PdfOptions options_;
  std::unique_ptr<SkiaBackend> backend_;
  std::set<FontId> fonts_;
};

/// \a list as a PDF document of one page over \a bounds, through
/// PdfExportBackend with \a text (TextSystem::get_default() if nullptr).
LIBNGUI_SKIA_EXPORT
std::expected<std::vector<std::byte>, Error> export_pdf(
    const DisplayList& list, const Rect& bounds,
    const ExportOptions& options = {}, const text::TextSystem* text = nullptr,
    const PdfOptions& pdf = {});

}  // namespace ngui::gfx
