/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/print/skia_print_service.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkRect.h"
#include "include/core/SkSurface.h"

#include <libngui/gfx/skia_backend.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/print/private/system_printers.hpp>
#include <libngui/private/utf8_path.hpp>

namespace ngui::print {

namespace {

// The printers of the platform's print system.
std::vector<PrinterInfo> system_printers(const SkiaPrintOptions& options) {
  if (!options.system_printers) {
    return {};
  }
#if defined(_WIN32)
  return details::gdi_printers();
#else
  return details::cups_printers(options.cups_library);
#endif
}

bool valid_page(const PrintPage& page) {
  return std::isfinite(page.size.w) && std::isfinite(page.size.h) &&
         page.size.w > 0 && page.size.h > 0 &&
         page.size.w <= gfx::kPdfMaxPageSize &&
         page.size.h <= gfx::kPdfMaxPageSize;
}

}  // namespace

struct SkiaPrintService::Data {
  const text::TextSystem* text;
  SkiaPrintOptions options;

  std::mutex lock;
  gfx::SkiaBackend backend;
  std::set<gfx::FontId> fonts;

  // The fonts the text system has loaded by now; under lock.
  void add_fonts();
};

void SkiaPrintService::Data::add_fonts() {
  const text::TextSystem& system =
      text != nullptr ? *text : text::TextSystem::get_default();
  for (const text::FontFile& font : system.fonts()) {
    if (fonts.insert(font.id).second) {
      (void)backend.AddFont(font.id, font.data, font.face_index);
    }
  }
}

SkiaPrintService::SkiaPrintService(const text::TextSystem* text,
                                   SkiaPrintOptions options)
    : data_(std::make_unique<Data>()) {
  data_->text = text;
  data_->options = std::move(options);
}

SkiaPrintService::~SkiaPrintService() = default;

std::vector<PrinterInfo> SkiaPrintService::printers() const {
  std::vector<PrinterInfo> printers = system_printers(data_->options);
  const bool has_default = std::ranges::any_of(
      printers, [](const PrinterInfo& printer) { return printer.is_default; });
  printers.push_back(
      {std::string(pdf_file_printer), "PDF file", !has_default, true});
  return printers;
}

std::expected<void, Error> SkiaPrintService::print(
    std::string_view job_name, std::span<const PrintPage> pages,
    const PrintSettings& settings) {
  if (pages.empty()) {
    return Failure(ErrorCode::InvalidArgument, "no pages");
  }
  if (!std::ranges::all_of(pages, valid_page)) {
    return Failure(ErrorCode::InvalidArgument,
                   "a page without a size PDF can hold");
  }
  const std::vector<PrinterInfo> known = printers();
  const auto printer =
      std::ranges::find_if(known, [&](const PrinterInfo& info) {
        return settings.printer.empty() ? info.is_default
                                        : info.name == settings.printer;
      });
  if (printer == known.end()) {
    return Failure(ErrorCode::NotFound, "no printer " + settings.printer);
  }
  if (printer->writes_file && settings.file.empty()) {
    return Failure(ErrorCode::InvalidArgument, "the PDF printer needs a file");
  }

  const std::scoped_lock lock(data_->lock);
  data_->add_fonts();

#if defined(_WIN32)
  if (!printer->writes_file) {
    // GDI: each page rastered by Skia
    const auto raster =
        [this](const PrintPage& page,
               float dpi) -> std::expected<details::RasterPage, Error> {
      const std::expected<BBitmap, Error> bitmap =
          render_page_locked(page, dpi);
      if (!bitmap.has_value()) {
        return std::unexpected(bitmap.error());
      }
      const auto width = static_cast<std::size_t>(bitmap->Bounds().Width());
      const auto height = static_cast<std::size_t>(bitmap->Bounds().Height());
      details::RasterPage pixels{static_cast<int32>(width),
                                 static_cast<int32>(height),
                                 std::vector<std::uint8_t>(width * height * 4)};
      const auto bytes_per_row =
          static_cast<std::size_t>(bitmap->BytesPerRow());
      for (std::size_t y = 0; y < height; y++) {
        std::copy_n(bitmap->Bits().data() + y * bytes_per_row, width * 4,
                    pixels.bgra.data() + y * width * 4);
      }
      return pixels;
    };
    return details::gdi_print(printer->name, job_name, pages, settings, raster);
  }
#endif

  gfx::PdfOptions pdf = data_->options.pdf;
  if (pdf.title.empty()) {
    pdf.title = std::string(job_name);
  }
  std::ostringstream memory(std::ios::binary);
  std::ofstream file;
  std::ostream* out = &memory;
  if (printer->writes_file) {
    // UTF-8, not the narrow string MSVC takes in the system's code page
    const std::optional<std::filesystem::path> path =
        detail::PathFromUtf8(settings.file);
    if (!path.has_value()) {
      return Failure(ErrorCode::IoError, "cannot write " + settings.file);
    }
    file.open(*path, std::ios::binary | std::ios::trunc);
    if (!file) {
      return Failure(ErrorCode::IoError, "cannot write " + settings.file);
    }
    out = &file;
  }
  {
    gfx::PdfDocument document(data_->backend, *out, pdf);
    for (const PrintPage& page : pages) {
      if (auto begun = document.BeginPage(page.size); !begun.has_value()) {
        return begun;
      }
      for (const PrintPage::Placement& placement : page.placements) {
        if (placement.list == nullptr) {
          continue;
        }
        auto drawn = document.Draw(*placement.list, placement.area,
                                   placement.at, placement.points_per_pixel);
        if (!drawn.has_value()) {
          return drawn;
        }
      }
    }
    if (auto closed = document.Close(); !closed.has_value()) {
      return closed;
    }
  }
  if (printer->writes_file) {
    return {};
  }
  const std::string bytes = std::move(memory).str();
  return details::cups_print(data_->options.cups_library, printer->name,
                             job_name, std::as_bytes(std::span(bytes)),
                             settings.copies);
}

int32 SkiaPrintService::resolution(std::string_view printer) const {
#if defined(_WIN32)
  if (printer != pdf_file_printer) {
    return details::gdi_resolution(printer);
  }
#else
  (void)printer;
#endif
  return static_cast<int32>(std::lround(
      data_->options.pdf.resolution > 0 ? data_->options.pdf.resolution : 576));
}

std::expected<BBitmap, Error> SkiaPrintService::render_page(
    const PrintPage& page, float dpi) {
  const std::scoped_lock lock(data_->lock);
  data_->add_fonts();
  return render_page_locked(page, dpi);
}

// render_page() under the lock.
std::expected<BBitmap, Error> SkiaPrintService::render_page_locked(
    const PrintPage& page, float dpi) {
  if (!valid_page(page) || !std::isfinite(dpi) || dpi <= 0) {
    return Failure(ErrorCode::InvalidArgument, "no page or resolution");
  }
  const float width = std::round(page.size.w / 72 * dpi);
  const float height = std::round(page.size.h / 72 * dpi);
  if (width < 1 || height < 1 || width > 16384 || height > 16384) {
    return Failure(ErrorCode::OutOfRange,
                   "the page is too large at this resolution");
  }
  BBitmap bitmap({0, 0, width, height}, BColorSpace::RGBA32);
  if (!bitmap.IsValid()) {
    return Failure(ErrorCode::OutOfRange,
                   "the page is too large at this resolution");
  }
  // B, G, R, A in memory; opaque, so premultiplied or not is the same
  const SkImageInfo info =
      SkImageInfo::Make(static_cast<int>(width), static_cast<int>(height),
                        kBGRA_8888_SkColorType, kPremul_SkAlphaType);
  const sk_sp<SkSurface> surface =
      SkSurfaces::WrapPixels(info, bitmap.Bits().data(),
                             static_cast<std::size_t>(bitmap.BytesPerRow()));
  if (surface == nullptr) {
    return Failure(ErrorCode::OutOfMemory, "no raster for the page");
  }
  SkCanvas* canvas = surface->getCanvas();
  canvas->clear(SK_ColorWHITE);
  const float dots_per_point = dpi / 72;
  for (const PrintPage::Placement& placement : page.placements) {
    if (placement.list == nullptr || !(placement.points_per_pixel > 0)) {
      continue;
    }
    // device = (at + (logical - area origin) * ppp) * dots per point
    const float scale = placement.points_per_pixel * dots_per_point;
    const gfx::Point offset{
        placement.at.x / placement.points_per_pixel - placement.area.x0,
        placement.at.y / placement.points_per_pixel - placement.area.y0};
    canvas->save();
    canvas->clipRect(
        SkRect::MakeXYWH(std::floor(placement.at.x * dots_per_point + 0.5f),
                         std::floor(placement.at.y * dots_per_point + 0.5f),
                         std::floor(placement.area.Width() * scale + 0.5f),
                         std::floor(placement.area.Height() * scale + 0.5f)),
        false);
    data_->backend._RenderOnCanvas(canvas, *placement.list, offset, scale,
                                   false);
    canvas->restore();
  }
  return bitmap;
}

bool SkiaPrintService::install(const text::TextSystem* text) {
  if (PrintService::get_default() != nullptr) {
    return false;
  }
  static SkiaPrintService service(text);
  PrintService::set_default(&service);
  return true;
}

}  // namespace ngui::print
