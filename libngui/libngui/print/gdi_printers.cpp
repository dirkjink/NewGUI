/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/print/private/system_printers.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winspool.h>

namespace ngui::print {

namespace {

std::wstring to_wide(std::string_view text) {
  if (text.empty()) {
    return {};
  }
  const int length = MultiByteToWideChar(
      CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  (void)MultiByteToWideChar(CP_UTF8, 0, text.data(),
                            static_cast<int>(text.size()), wide.data(), length);
  return wide;
}

std::string to_utf8(const wchar_t* text) {
  if (text == nullptr || *text == L'\0') {
    return {};
  }
  const int length =
      WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
  std::string utf8(static_cast<std::size_t>(std::max(length - 1, 0)), '\0');
  (void)WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8.data(), length, nullptr,
                            nullptr);
  return utf8;
}

std::wstring default_printer_name() {
  DWORD size = 0;
  (void)GetDefaultPrinterW(nullptr, &size);
  if (size == 0) {
    return {};
  }
  std::wstring name(size, L'\0');
  if (!GetDefaultPrinterW(name.data(), &size)) {
    return {};
  }
  name.resize(size > 0 ? size - 1 : 0);
  return name;
}

// Closes a printer that OpenPrinterW() opened.
struct ClosePrinterHandle {
  void operator()(HANDLE printer) const { (void)ClosePrinter(printer); }
};
using PrinterHandle =
    std::unique_ptr<std::remove_pointer_t<HANDLE>, ClosePrinterHandle>;

// Deletes an information context that CreateICW() made.
struct DeleteInformationContext {
  void operator()(HDC dc) const { (void)DeleteDC(dc); }
};
using InformationContext =
    std::unique_ptr<std::remove_pointer_t<HDC>, DeleteInformationContext>;

// The settings of \a printer (its DEVMODE) with the paper and orientation
// of a page of \a page points and \a copies copies; empty if the driver
// gives none.
std::vector<std::byte> device_mode(const std::wstring& printer, gfx::Size page,
                                   std::int32_t copies) {
  HANDLE opened = nullptr;
  if (!OpenPrinterW(const_cast<wchar_t*>(printer.c_str()), &opened, nullptr)) {
    return {};
  }
  const PrinterHandle handle(opened);
  const LONG size = DocumentPropertiesW(nullptr, handle.get(),
                                        const_cast<wchar_t*>(printer.c_str()),
                                        nullptr, nullptr, 0);
  std::vector<std::byte> bytes(size > 0 ? static_cast<std::size_t>(size) : 0);
  // DocumentPropertiesW() fills a DEVMODEW into the byte buffer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  auto* mode = reinterpret_cast<DEVMODEW*>(bytes.data());
  if (bytes.empty() ||
      DocumentPropertiesW(nullptr, handle.get(),
                          const_cast<wchar_t*>(printer.c_str()), mode, nullptr,
                          DM_OUT_BUFFER) != IDOK) {
    return {};
  }
  // the paper upright in tenths of a millimeter, turned for a wide page
  const bool landscape = page.w > page.h;
  const float short_side = std::min(page.w, page.h);
  const float long_side = std::max(page.w, page.h);
  mode->dmFields |= DM_PAPERWIDTH | DM_PAPERLENGTH | DM_ORIENTATION | DM_COPIES;
  mode->dmPaperSize = 0;
  mode->dmPaperWidth = static_cast<short>(std::lround(short_side * 254 / 72));
  mode->dmPaperLength = static_cast<short>(std::lround(long_side * 254 / 72));
  mode->dmOrientation =
      static_cast<short>(landscape ? DMORIENT_LANDSCAPE : DMORIENT_PORTRAIT);
  mode->dmCopies =
      static_cast<short>(std::clamp(copies, 1, details::max_copies));
  (void)DocumentPropertiesW(nullptr, handle.get(),
                            const_cast<wchar_t*>(printer.c_str()), mode, mode,
                            DM_IN_BUFFER | DM_OUT_BUFFER);
  return bytes;
}

// Deletes a device context when it goes.
struct DeviceContext {
  HDC dc = nullptr;
  bool printing = false;

  ~DeviceContext() {
    if (printing) {
      (void)AbortDoc(dc);
    }
    if (dc != nullptr) {
      (void)DeleteDC(dc);
    }
  }
};

}  // namespace

std::vector<PrinterInfo> details::cups_printers(
    const std::string& /* library*/) {
  return {};
}

std::expected<void, Error> details::cups_print(
    const std::string& /* library*/, std::string_view /* printer*/,
    std::string_view /* title*/, std::span<const std::byte> /* pdf*/,
    std::int32_t /* copies*/) {
  return failure(ErrorCode::not_supported, "CUPS is not used on Windows");
}

std::vector<PrinterInfo> details::gdi_printers() {
  DWORD needed = 0;
  DWORD count = 0;
  constexpr DWORD flags = PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS;
  (void)EnumPrintersW(flags, nullptr, 4, nullptr, 0, &needed, &count);
  if (needed == 0) {
    return {};
  }
  std::vector<std::byte> buffer(needed);
  // EnumPrintersW() fills the byte buffer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  if (!EnumPrintersW(flags, nullptr, 4, reinterpret_cast<LPBYTE>(buffer.data()),
                     needed, &needed, &count)) {
    return {};
  }
  const std::wstring default_printer = default_printer_name();
  // EnumPrintersW() fills PRINTER_INFO_4W into the byte buffer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto* infos = reinterpret_cast<const PRINTER_INFO_4W*>(buffer.data());
  std::vector<PrinterInfo> printers;
  for (DWORD i = 0; i < count; i++) {
    if (infos[i].pPrinterName == nullptr) {
      continue;
    }
    printers.push_back({to_utf8(infos[i].pPrinterName),
                        {},
                        default_printer == infos[i].pPrinterName,
                        false});
  }
  return printers;
}

std::expected<void, Error> details::gdi_print(
    std::string_view printer, std::string_view title,
    std::span<const PrintPage> pages, const PrintSettings& settings,
    const details::PageRasterizer& raster) {
  const std::wstring name = to_wide(printer);
  const std::vector<std::byte> mode =
      device_mode(name, pages.front().size, settings.copies);
  DeviceContext context;
  context.dc = CreateDCW(
      nullptr, name.c_str(), nullptr,
      // the byte buffer holds the DEVMODEW of device_mode()
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
      mode.empty() ? nullptr : reinterpret_cast<const DEVMODEW*>(mode.data()));
  if (context.dc == nullptr) {
    return failure(ErrorCode::not_found,
                   "Windows has no printer " + std::string(printer));
  }

  const std::wstring document = to_wide(title);
  const std::wstring output = to_wide(settings.file);
  DOCINFOW info{};
  info.cbSize = sizeof(info);
  info.lpszDocName = document.c_str();
  info.lpszOutput = output.empty() ? nullptr : output.c_str();
  if (StartDocW(context.dc, &info) <= 0) {
    return failure(ErrorCode::io_error, "Windows cannot start the print job");
  }
  context.printing = true;

  // the printable area: device pixels from the paper's corner
  const int dpi_x = GetDeviceCaps(context.dc, LOGPIXELSX);
  const int dpi_y = GetDeviceCaps(context.dc, LOGPIXELSY);
  const int offset_x = GetDeviceCaps(context.dc, PHYSICALOFFSETX);
  const int offset_y = GetDeviceCaps(context.dc, PHYSICALOFFSETY);
  const float dpi = static_cast<float>(std::min(std::max(dpi_x, dpi_y), 300));
  for (const PrintPage& page : pages) {
    auto pixels = raster(page, dpi);
    if (!pixels.has_value()) {
      return std::unexpected(pixels.error());
    }
    if (StartPage(context.dc) <= 0) {
      return failure(ErrorCode::io_error, "Windows cannot start a page");
    }
    BITMAPINFO bitmap{};
    bitmap.bmiHeader.biSize = sizeof(bitmap.bmiHeader);
    bitmap.bmiHeader.biWidth = pixels->width;
    bitmap.bmiHeader.biHeight = -pixels->height;  // top down
    bitmap.bmiHeader.biPlanes = 1;
    bitmap.bmiHeader.biBitCount = 32;
    bitmap.bmiHeader.biCompression = BI_RGB;
    const int width = static_cast<int>(
        std::lround(page.size.w / 72 * static_cast<float>(dpi_x)));
    const int height = static_cast<int>(
        std::lround(page.size.h / 72 * static_cast<float>(dpi_y)));
    const int drawn = StretchDIBits(
        context.dc, -offset_x, -offset_y, width, height, 0, 0, pixels->width,
        pixels->height, pixels->bgra.data(), &bitmap, DIB_RGB_COLORS, SRCCOPY);
    if (drawn == 0 || drawn == static_cast<int>(GDI_ERROR) ||
        EndPage(context.dc) <= 0) {
      return failure(ErrorCode::io_error, "Windows cannot print a page");
    }
  }
  if (EndDoc(context.dc) <= 0) {
    return failure(ErrorCode::io_error, "Windows cannot finish the print job");
  }
  context.printing = false;
  return {};
}

std::int32_t details::gdi_resolution(std::string_view printer) {
  const std::wstring name = to_wide(
      printer.empty() ? to_utf8(default_printer_name().c_str()) : printer);
  const InformationContext dc(
      CreateICW(nullptr, name.c_str(), nullptr, nullptr));
  if (dc == nullptr) {
    return 300;
  }
  const int dpi = GetDeviceCaps(dc.get(), LOGPIXELSX);
  return dpi > 0 ? dpi : 300;
}

}  // namespace ngui::print
