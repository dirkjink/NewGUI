/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/pdf_document.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/export_backend.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/text/text_system.hpp>

#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkDocument.h"
#include "include/core/SkRect.h"
#include "include/core/SkStream.h"
#include "include/core/SkString.h"
#include "include/docs/SkPDFDocument.h"
#include <include/core/SkRefCnt.h>

#include <cmath>
#include <cstddef>
#include <expected>
#include <ios>
#include <memory>
#include <ostream>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ngui::gfx {

namespace {

bool is_positive(float value) { return std::isfinite(value) && value > 0; }

}  // namespace

struct PdfDocument::Data {
  Data(SkiaBackend& drawing, std::ostream& target, const PdfOptions& options)
      : backend(&drawing),
        out(&target),
        resolution(is_positive(options.resolution) ? options.resolution : 576) {
    SkPDF::Metadata metadata;
    metadata.fTitle = SkString(options.title.c_str());
    metadata.fAuthor = SkString(options.author.c_str());
    metadata.fSubject = SkString(options.subject.c_str());
    metadata.fKeywords = SkString(options.keywords.c_str());
    metadata.fCreator = SkString(options.creator.c_str());
    metadata.fRasterDPI = resolution;
    // images deflated, without loss: a user interface's pictures
    // stay sharp, and Skia needs no JPEG library
    metadata.allowNoJpegs = true;
    document = SkPDF::MakeDocument(&stream, metadata);
  }

  SkiaBackend* backend;
  std::ostream* out;
  // Skia is built without RTTI, so its streams cannot be derived
  // from here: the document is written to memory, then to out.
  SkDynamicMemoryWStream stream;
  float resolution;
  sk_sp<SkDocument> document;
  SkCanvas* page = nullptr;
  int pages = 0;
  bool closed = false;
};

PdfDocument::PdfDocument(SkiaBackend& backend, std::ostream& out,
                         const PdfOptions& options)
    : data_(std::make_unique<Data>(backend, out, options)) {}

PdfDocument::~PdfDocument() { (void)close(); }

std::expected<void, Error> PdfDocument::begin_page(Size size) {
  if (data_->closed || data_->document == nullptr) {
    return failure(ErrorCode::invalid_argument, "the document is closed");
  }
  if (!is_positive(size.w) || !is_positive(size.h)) {
    return failure(ErrorCode::invalid_argument, "a page without a size");
  }
  if (size.w > pdf_max_page_size || size.h > pdf_max_page_size) {
    return failure(ErrorCode::invalid_argument,
                   "a page larger than PDF allows");
  }
  (void)end_page();
  data_->page = data_->document->beginPage(size.w, size.h);
  if (data_->page == nullptr) {
    return failure(ErrorCode::not_supported, "Skia cannot begin the page");
  }
  data_->pages++;
  return {};
}

std::expected<void, Error> PdfDocument::draw(const DisplayList& list,
                                             const Rect& area, Point at,
                                             float points_per_pixel) {
  if (data_->page == nullptr) {
    return failure(ErrorCode::invalid_argument, "no page begun");
  }
  if (!area.is_finite() || !(area.width() > 0) || !(area.height() > 0)) {
    return failure(ErrorCode::invalid_argument, "an empty area");
  }
  if (!at.is_finite() || !is_positive(points_per_pixel)) {
    return failure(ErrorCode::invalid_argument, "no place on the page");
  }

  // Device units of the resolution's grid: A1 edges are rounded to them,
  // the canvas maps them to points.
  const float dots_per_point = data_->resolution / 72;
  const float scale = points_per_pixel * dots_per_point;
  if (!std::isfinite(scale)) {
    return failure(ErrorCode::invalid_argument,
                   "a factor too large for the resolution");
  }
  SkCanvas* canvas = data_->page;
  canvas->save();
  canvas->translate(at.x, at.y);
  canvas->scale(1 / dots_per_point, 1 / dots_per_point);
  canvas->clipRect(SkRect::MakeWH(std::floor((area.width() * scale) + 0.5F),
                                  std::floor((area.height() * scale) + 0.5F)),
                   false);
  data_->backend->render_on_canvas(canvas, list, {-area.x0, -area.y0}, scale,
                                   true);
  canvas->restore();
  return {};
}

std::expected<void, Error> PdfDocument::end_page() {
  if (data_->page == nullptr) {
    return {};
  }
  data_->document->endPage();
  data_->page = nullptr;
  return {};
}

std::expected<void, Error> PdfDocument::close() {
  if (data_->closed) {
    return {};
  }
  if (data_->document != nullptr && data_->pages == 0) {
    (void)begin_page({1, 1});
  }
  (void)end_page();
  data_->closed = true;
  if (data_->document != nullptr) {
    data_->document->close();
  }
  data_->document = nullptr;
  const sk_sp<SkData> bytes = data_->stream.detachAsData();
  // The stream is the caller's and may throw for a failure (exceptions());
  // that is close()'s io_error like any other, and the destructor, which
  // closes too, lets nothing out
  // (PdfDocumentTest.AStreamThatThrowsIsAnErrorOfClose). What a stream buffer
  // of the caller throws is not known: all of it.
  try {
    data_->out->write(static_cast<const char*>(bytes->data()),
                      static_cast<std::streamsize>(bytes->size()));
    data_->out->flush();
  } catch (...) {
    return failure(ErrorCode::io_error, "the PDF could not be written");
  }
  if (!*data_->out) {
    return failure(ErrorCode::io_error, "the PDF could not be written");
  }
  return {};
}

int PdfDocument::page_count() const { return data_->pages; }

PdfExportBackend::PdfExportBackend(const text::TextSystem* text,
                                   PdfOptions options)
    : text_(text),
      options_(std::move(options)),
      backend_(std::make_unique<SkiaBackend>()) {}

PdfExportBackend::~PdfExportBackend() = default;

extension::Caps PdfExportBackend::capabilities() const {
  extension::Caps caps;
  caps.bezier_paths = true;
  caps.concave_polygons = true;
  return caps;
}

std::expected<void, Error> PdfExportBackend::write(
    const DisplayList& list, const Rect& bounds, std::ostream& out,
    const ExportOptions& options) {
  if (!bounds.is_finite() || !(bounds.width() > 0) || !(bounds.height() > 0)) {
    return failure(ErrorCode::invalid_argument, "empty bounds");
  }
  if (!is_positive(options.scale)) {
    return failure(ErrorCode::invalid_argument, "a scale that is not positive");
  }
  const float points_per_pixel = pdf_points_per_pixel * options.scale;
  const Size page{bounds.width() * points_per_pixel,
                  bounds.height() * points_per_pixel};

  // the fonts the text system has loaded by now, fallbacks too
  const text::TextSystem& text =
      text_ != nullptr ? *text_ : text::TextSystem::get_default();
  for (const text::FontFile& font : text.fonts()) {
    if (fonts_.insert(font.id).second) {
      (void)backend_->add_font(font.id, font.data, font.face_index);
    }
  }

  // The document goes to memory first: one that is given up still writes
  // what it has (~PdfDocument()), and a refused export must leave \a out
  // as it was.
  std::ostringstream memory(std::ios::binary);
  {
    PdfDocument document(*backend_, memory, options_);
    if (auto begun = document.begin_page(page); !begun.has_value()) {
      return begun;
    }
    if (auto drawn = document.draw(list, bounds, {0, 0}, points_per_pixel);
        !drawn.has_value()) {
      return drawn;
    }
    if (auto closed = document.close(); !closed.has_value()) {
      return closed;
    }
  }
  const std::string bytes = std::move(memory).str();
  // The stream is the caller's and may throw for a failure (exceptions());
  // that is io_error like any other failure of it.
  try {
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.flush();
  } catch (...) {
    return failure(ErrorCode::io_error, "the PDF could not be written");
  }
  if (!out) {
    return failure(ErrorCode::io_error, "the PDF could not be written");
  }
  return {};
}

std::expected<std::vector<std::byte>, Error> export_pdf(
    const DisplayList& list, const Rect& bounds, const ExportOptions& options,
    const text::TextSystem* text, const PdfOptions& pdf) {
  PdfExportBackend backend(text, pdf);
  std::ostringstream out(std::ios::binary);
  if (auto exported = backend.write(list, bounds, out, options);
      !exported.has_value()) {
    return std::unexpected(exported.error());
  }
  const std::string bytes = std::move(out).str();
  const std::span<const std::byte> data = std::as_bytes(std::span(bytes));
  return std::vector<std::byte>(data.begin(), data.end());
}

}  // namespace ngui::gfx
