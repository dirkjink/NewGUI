/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/print/private/system_printers.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/library_symbols.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <dlfcn.h>

namespace ngui::print {

namespace {

// cups.h, ABI of libcups 2
// NOLINTBEGIN(readability-identifier-naming): the names of cups.h
struct cups_option_t {
  char* name;
  char* value;
};

struct cups_dest_t {
  char* name;
  char* instance;
  int is_default;
  int num_options;
  cups_option_t* options;
};
// NOLINTEND(readability-identifier-naming)

struct http_t;
constexpr int http_status_continue = 100;   // HTTP_STATUS_CONTINUE
constexpr int ipp_status_ok_last = 0x00ff;  // the successful IPP statuses

// The functions of CUPS, from the library it was loaded from.
struct Cups {
  void* library = nullptr;
  int (*get_dests)(cups_dest_t**) = nullptr;
  cups_dest_t* (*get_named_dest)(http_t*, const char*, const char*) = nullptr;
  void (*free_dests)(int, cups_dest_t*) = nullptr;
  const char* (*get_option)(const char*, int, cups_option_t*) = nullptr;
  int (*add_option)(const char*, const char*, int, cups_option_t**) = nullptr;
  void (*free_options)(int, cups_option_t*) = nullptr;
  int (*create_job)(http_t*, const char*, const char*, int,
                    cups_option_t*) = nullptr;
  int (*start_document)(http_t*, const char*, int, const char*, const char*,
                        int) = nullptr;
  int (*write_request_data)(http_t*, const char*, std::size_t) = nullptr;
  int (*finish_document)(http_t*, const char*) = nullptr;
  int (*cancel_job)(const char*, int) = nullptr;
  const char* (*last_error_string)() = nullptr;

  // Loads \a path and the functions; false if it or one is missing.
  bool load(const std::string& path) {
    library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
      return false;
    }
    ngui::details::SymbolBinder bind(library);
    bind(get_dests, "cupsGetDests");
    bind(get_named_dest, "cupsGetNamedDest");
    bind(free_dests, "cupsFreeDests");
    bind(get_option, "cupsGetOption");
    bind(add_option, "cupsAddOption");
    bind(free_options, "cupsFreeOptions");
    bind(create_job, "cupsCreateJob");
    bind(start_document, "cupsStartDocument");
    bind(write_request_data, "cupsWriteRequestData");
    bind(finish_document, "cupsFinishDocument");
    bind(cancel_job, "cupsCancelJob");
    bind(last_error_string, "cupsLastErrorString");
    return bind.complete();
  }
};

// CUPS loaded from \a library (the system's if empty), or nullptr; each
// library is loaded once and stays.
const Cups* load_cups(const std::string& library) {
#if LIBNGUI_IS(OS_MACOS)
  const std::string path = library.empty() ? "libcups.2.dylib" : library;
#else
  const std::string path = library.empty() ? "libcups.so.2" : library;
#endif
  static std::mutex lock;
  static std::map<std::string, std::unique_ptr<Cups>> loaded;
  const std::scoped_lock guard(lock);
  auto found = loaded.find(path);
  if (found == loaded.end()) {
    auto cups = std::make_unique<Cups>();
    if (!cups->load(path)) {
      cups.reset();
    }
    found = loaded.emplace(path, std::move(cups)).first;
  }
  return found->second.get();
}

std::string last_error(const Cups& cups) {
  const char* message = cups.last_error_string();
  return std::string("CUPS: ") +
         (message != nullptr ? message : "unknown error");
}

// The destinations cupsGetDests() lists, freed with cupsFreeDests().
class Dests {
 public:
  explicit Dests(const Cups& cups)
      : cups_(cups), count_(cups.get_dests(&dests_)) {}
  ~Dests() {
    if (dests_ != nullptr) {
      cups_.free_dests(count_, dests_);
    }
  }
  Dests(const Dests&) = delete;
  Dests& operator=(const Dests&) = delete;
  Dests(Dests&&) = delete;
  Dests& operator=(Dests&&) = delete;

  [[nodiscard]] std::span<const cups_dest_t> list() const {
    return dests_ != nullptr && count_ > 0
               ? std::span(dests_, static_cast<std::size_t>(count_))
               : std::span<const cups_dest_t>();
  }

 private:
  const Cups& cups_;
  cups_dest_t* dests_ = nullptr;
  int count_;
};

}  // namespace

std::vector<PrinterInfo> details::cups_printers(const std::string& library) {
  const Cups* cups = load_cups(library);
  if (cups == nullptr) {
    return {};
  }
  const Dests dests(*cups);
  std::vector<PrinterInfo> printers;
  for (const cups_dest_t& dest : dests.list()) {
    if (dest.name == nullptr) {
      continue;
    }
    // an instance is a set of options of a printer: "name/instance"
    std::string name = dest.name;
    if (dest.instance != nullptr) {
      name += std::string("/") + dest.instance;
    }
    const char* info =
        cups->get_option("printer-info", dest.num_options, dest.options);
    printers.push_back(
        {name, info != nullptr ? info : "", dest.is_default != 0, false});
  }
  return printers;
}

std::expected<void, Error> details::cups_print(const std::string& library,
                                               std::string_view printer,
                                               std::string_view title,
                                               std::span<const std::byte> pdf,
                                               std::int32_t copies) {
  const Cups* cups = load_cups(library);
  if (cups == nullptr) {
    return failure(ErrorCode::not_supported, "CUPS is not installed");
  }
  const std::string name(printer.substr(0, printer.find('/')));
  const std::string job_title(title);
  cups_option_t* options = nullptr;
  int option_count = 0;
  // the options the user saved for the printer or its instance (lpoptions),
  // as lp takes them
  const std::size_t slash = printer.find('/');
  const std::string instance(
      slash != std::string_view::npos ? printer.substr(slash + 1) : "");
  if (cups_dest_t* dest = cups->get_named_dest(
          nullptr, name.c_str(), instance.empty() ? nullptr : instance.c_str());
      dest != nullptr) {
    if (dest->num_options > 0) {
      for (const cups_option_t& option : std::span(
               dest->options, static_cast<std::size_t>(dest->num_options))) {
        option_count =
            cups->add_option(option.name, option.value, option_count, &options);
      }
    }
    cups->free_dests(1, dest);
  }
  // The job's copies, whatever the saved ones: at most what CUPS takes by
  // default; beyond its MaxCopies it refuses the job.
  option_count = cups->add_option(
      "copies", std::to_string(std::clamp(copies, 1, max_copies)).c_str(),
      option_count, &options);
  const int job = cups->create_job(nullptr, name.c_str(), job_title.c_str(),
                                   option_count, options);
  cups->free_options(option_count, options);
  if (job <= 0) {
    return failure(ErrorCode::io_error, last_error(*cups));
  }

  bool sent =
      cups->start_document(nullptr, name.c_str(), job, job_title.c_str(),
                           "application/pdf", 1) == http_status_continue;
  // in pieces, so that a large document does not need one large request
  constexpr std::size_t piece_size = std::size_t{64} * 1024;
  for (std::size_t at = 0; sent && at < pdf.size(); at += piece_size) {
    const std::span<const std::byte> piece =
        pdf.subspan(at, std::min(piece_size, pdf.size() - at));
    sent = cups->write_request_data(
               nullptr, ngui::details::byte_pointer<char>(piece.data()),
               piece.size()) == http_status_continue;
  }
  const int status = cups->finish_document(nullptr, name.c_str());
  if (!sent || status > ipp_status_ok_last) {
    const std::string error = last_error(*cups);
    (void)cups->cancel_job(name.c_str(), job);
    return failure(ErrorCode::io_error, error);
  }
  return {};
}

std::vector<PrinterInfo> details::gdi_printers() { return {}; }

std::expected<void, Error> details::gdi_print(
    std::string_view /* printer*/, std::string_view /* title*/,
    std::span<const PrintPage> /* pages*/, const PrintSettings& /* settings*/,
    const details::PageRasterizer& /* raster*/) {
  return failure(ErrorCode::not_supported, "GDI is Windows only");
}

std::int32_t details::gdi_resolution(std::string_view /* printer*/) {
  return 300;
}

}  // namespace ngui::print
