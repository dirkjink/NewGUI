// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/print/skia_print_service.hpp>

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/pdf_document.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/print/private/system_printers.hpp>
#include <libngui/private/foundation/utf8_path.hpp>
#include <libngui/text/text_system.hpp>

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkRect.h"
#include "include/core/SkSurface.h"
#include <include/core/SkAlphaType.h>
#include <include/core/SkColorType.h>
#include <include/core/SkRefCnt.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui::print {

namespace {

// The printers of the platform's print system.
std::vector<PrinterInfo> system_printers(const SkiaPrintOptions& options) {
  if (!options.system_printers) {
    return {};
  }
#if LIBNGUI_IS(OS_WINDOWS)
  return details::gdi_printers();
#else
  return details::cups_printers(options.cups_library);
#endif
}

bool valid_page(const PrintPage& page) {
  return std::isfinite(page.size.w) && std::isfinite(page.size.h) &&
         page.size.w > 0 && page.size.h > 0 &&
         page.size.w <= gfx::pdf_max_page_size &&
         page.size.h <= gfx::pdf_max_page_size;
}

// Draws \a pages into \a document, each on a page of its own.
std::expected<void, Error> draw_pages(gfx::PdfDocument& document,
                                      std::span<const PrintPage> pages) {
  for (const PrintPage& page : pages) {
    if (auto begun = document.begin_page(page.size); !begun.has_value()) {
      return begun;
    }
    for (const PrintPage::Placement& placement : page.placements) {
      if (placement.list == nullptr) {
        continue;
      }
      auto drawn = document.draw(*placement.list, placement.area, placement.at,
                                 placement.points_per_pixel);
      if (!drawn.has_value()) {
        return drawn;
      }
    }
  }
  return {};
}

// Writes \a bytes to \a path; whether all of them were written.
bool write_file(const std::filesystem::path& path, std::string_view bytes) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  file.close();
  return !file.fail();
}

// Writes \a bytes to the file \a path; whether it succeeded. They go to a new
// file beside it, which then takes its place, so that a write that fails (a
// full disk) leaves the earlier file as it was. A link stays one, and the file
// keeps its permissions. What cannot be replaced is written directly: a pipe or
// device, or a file in a directory that takes no new one.
bool replace_file(const std::filesystem::path& path, std::string_view bytes) {
  std::error_code error;
  const std::filesystem::file_status before =
      std::filesystem::status(path, error);
  const bool exists = std::filesystem::exists(before);
  if (exists && !std::filesystem::is_regular_file(before)) {
    return write_file(path, bytes);
  }
  std::filesystem::path target = path;
  if (exists) {
    target = std::filesystem::canonical(path, error);
    if (error) {
      return write_file(path, bytes);
    }
  }

  // a name no file has
  const auto numbered = [&target](int number) {
    std::filesystem::path name = target;
    name += ".part" + std::to_string(number);
    return name;
  };
  int number = 0;
  while (std::filesystem::exists(
      std::filesystem::symlink_status(numbered(number), error))) {
    number++;
  }
  const std::filesystem::path partial = numbered(number);
  if (!std::ofstream(partial, std::ios::binary)) {
    return write_file(target, bytes);
  }

  bool replaced = write_file(partial, bytes);
  if (replaced && exists) {
    std::filesystem::permissions(partial, before.permissions(), error);
  }
  if (replaced) {
    std::filesystem::rename(partial, target, error);
    replaced = !error;
  }
  if (!replaced) {
    std::filesystem::remove(partial, error);
  }
  return replaced;
}

}  // namespace

struct SkiaPrintService::Data {
  const text::TextSystem* text{};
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
      (void)backend.add_font(font.id, font.data, font.face_index);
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
  printers.push_back({.name = std::string(pdf_file_printer),
                      .description = "PDF file",
                      .is_default = !has_default,
                      .writes_file = true});
  return printers;
}

std::expected<void, Error> SkiaPrintService::print(
    std::string_view job_name, std::span<const PrintPage> pages,
    const PrintSettings& settings) {
  if (pages.empty()) {
    return failure(ErrorCode::invalid_argument, "no pages");
  }
  if (!std::ranges::all_of(pages, valid_page)) {
    return failure(ErrorCode::invalid_argument,
                   "a page without a size PDF can hold");
  }
  const std::vector<PrinterInfo> known = printers();
  const auto printer =
      std::ranges::find_if(known, [&](const PrinterInfo& info) {
        return settings.printer.empty() ? info.is_default
                                        : info.name == settings.printer;
      });
  if (printer == known.end()) {
    return failure(ErrorCode::not_found, "no printer " + settings.printer);
  }
  if (printer->writes_file && settings.file.empty()) {
    return failure(ErrorCode::invalid_argument, "the PDF printer needs a file");
  }

  const std::scoped_lock lock(data_->lock);
  data_->add_fonts();

#if LIBNGUI_IS(OS_WINDOWS)
  if (!printer->writes_file) {
    // GDI: each page rastered by Skia
    const auto raster =
        [this](const PrintPage& page,
               float dpi) -> std::expected<details::RasterPage, Error> {
      const std::expected<gfx::Bitmap, Error> bitmap =
          render_page_locked(page, dpi);
      if (!bitmap.has_value()) {
        return std::unexpected(bitmap.error());
      }
      const auto width = static_cast<std::size_t>(bitmap->bounds().width());
      const auto height = static_cast<std::size_t>(bitmap->bounds().height());
      details::RasterPage pixels{static_cast<std::int32_t>(width),
                                 static_cast<std::int32_t>(height),
                                 std::vector<std::uint8_t>(width * height * 4)};
      const auto bytes_per_row =
          static_cast<std::size_t>(bitmap->bytes_per_row());
      for (std::size_t y = 0; y < height; y++) {
        std::copy_n(bitmap->bits().data() + y * bytes_per_row, width * 4,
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
  // The document goes to memory first, for the file too: a job that is
  // refused while its pages are drawn must leave the file as it was, and a
  // document that is given up still writes what it has (~PdfDocument()).
  std::ostringstream memory(std::ios::binary);
  {
    gfx::PdfDocument document(data_->backend, memory, pdf);
    if (auto drawn = draw_pages(document, pages); !drawn.has_value()) {
      return drawn;
    }
    if (auto closed = document.close(); !closed.has_value()) {
      return closed;
    }
  }
  const std::string bytes = std::move(memory).str();
#if !LIBNGUI_IS(OS_WINDOWS)
  if (!printer->writes_file) {
    return details::cups_print(data_->options.cups_library, printer->name,
                               job_name, std::as_bytes(std::span(bytes)),
                               settings.copies);
  }
#endif
  // UTF-8, not the narrow string MSVC takes in the system's code page
  const std::optional<std::filesystem::path> path =
      ngui::details::path_from_utf8(settings.file);
  if (!path.has_value() || !replace_file(*path, bytes)) {
    return failure(ErrorCode::io_error, "cannot write " + settings.file);
  }
  return {};
}

std::int32_t SkiaPrintService::resolution(std::string_view printer) const {
#if LIBNGUI_IS(OS_WINDOWS)
  if (printer != pdf_file_printer) {
    return details::gdi_resolution(printer);
  }
#else
  (void)printer;
#endif
  return static_cast<std::int32_t>(std::lround(
      data_->options.pdf.resolution > 0 ? data_->options.pdf.resolution : 576));
}

std::expected<gfx::Bitmap, Error> SkiaPrintService::render_page(
    const PrintPage& page, float dpi) {
  const std::scoped_lock lock(data_->lock);
  data_->add_fonts();
  return render_page_locked(page, dpi);
}

// render_page() under the lock.
std::expected<gfx::Bitmap, Error> SkiaPrintService::render_page_locked(
    const PrintPage& page, float dpi) {
  if (!valid_page(page) || !std::isfinite(dpi) || dpi <= 0) {
    return failure(ErrorCode::invalid_argument, "no page or resolution");
  }
  const float width = std::round(page.size.w / 72 * dpi);
  const float height = std::round(page.size.h / 72 * dpi);
  if (width < 1 || height < 1 || width > 16384 || height > 16384) {
    return failure(ErrorCode::out_of_range,
                   "the page is too large at this resolution");
  }
  gfx::Bitmap bitmap({0, 0, width, height}, gfx::ColorSpace::rgba32);
  if (auto made = bitmap.init_check(); !made.has_value()) {
    if (made.error().code == ErrorCode::out_of_memory) {
      return std::unexpected(made.error());
    }
    return failure(ErrorCode::out_of_range,
                   "the page is too large at this resolution");
  }
  // B, G, R, A in memory; opaque, so premultiplied or not is the same
  const SkImageInfo info =
      SkImageInfo::Make(static_cast<int>(width), static_cast<int>(height),
                        kBGRA_8888_SkColorType, kPremul_SkAlphaType);
  const sk_sp<SkSurface> surface =
      SkSurfaces::WrapPixels(info, bitmap.bits().data(),
                             static_cast<std::size_t>(bitmap.bytes_per_row()));
  if (surface == nullptr) {
    return failure(ErrorCode::out_of_memory, "no raster for the page");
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
        (placement.at.x / placement.points_per_pixel) - placement.area.x0,
        (placement.at.y / placement.points_per_pixel) - placement.area.y0};
    canvas->save();
    canvas->clipRect(
        SkRect::MakeXYWH(std::floor((placement.at.x * dots_per_point) + 0.5F),
                         std::floor((placement.at.y * dots_per_point) + 0.5F),
                         std::floor((placement.area.width() * scale) + 0.5F),
                         std::floor((placement.area.height() * scale) + 0.5F)),
        false);
    data_->backend.render_on_canvas(canvas, *placement.list, offset, scale,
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
