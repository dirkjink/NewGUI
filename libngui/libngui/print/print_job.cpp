/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <algorithm>
#include <cstdint>
#include <expected>
#include <functional>
#include <initializer_list>
#include <libngui/print/print_job.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <atomic>
#include <cmath>
#include <mutex>
#include <utility>

#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <libngui/print/private/print_panels.hpp>

namespace ngui::print {

namespace {

std::atomic<PrintService*>& default_service() {
  static std::atomic<PrintService*> value = nullptr;
  return value;
}

// Millimeters in points.
constexpr float millimeters(float millimeters) {
  return millimeters * 72 / 25.4F;
}

}  // namespace

Paper Paper::a4() {
  return {.name = "A4", .size = {millimeters(210), millimeters(297)}};
}

Paper Paper::a5() {
  return {.name = "A5", .size = {millimeters(148), millimeters(210)}};
}

Paper Paper::letter() { return {.name = "Letter", .size = {612, 792}}; }

Paper Paper::legal() { return {.name = "Legal", .size = {612, 1008}}; }

std::vector<Paper> Paper::standard() { return {a4(), a5(), letter(), legal()}; }

std::int32_t PrintService::resolution(std::string_view /* printer*/) const {
  return 300;
}

PrintService* PrintService::get_default() { return default_service().load(); }

void PrintService::set_default(PrintService* service) {
  default_service().store(service);
}

struct PrintJob::Data {
  std::string name;
  // the settings, shared with the panels, which change them on
  // their threads
  std::shared_ptr<std::mutex> lock = std::make_shared<std::mutex>();
  std::shared_ptr<PrintSettings> settings = std::make_shared<PrintSettings>();
  std::vector<PrintPage> pages;
  bool begun = false;
  bool page_open = false;

  // The current page, begun if none is open.
  PrintPage& current_page(gfx::Size size);
};

PrintPage& PrintJob::Data::current_page(gfx::Size size) {
  if (!page_open) {
    pages.push_back({size, {}});
    page_open = true;
  }
  return pages.back();
}

PrintJob::PrintJob(std::string name) : data_(std::make_unique<Data>()) {
  data_->name = std::move(name);
}

PrintJob::~PrintJob() = default;

namespace {

// \a settings as the getters read them: copies from 1, a positive scale,
// the pages from 1 and in order, margins not negative. NewGUI: every field,
// whoever sets them (API consistency finding 43).
PrintSettings normalized(PrintSettings settings) {
  settings.copies = std::max(settings.copies, 1);
  if (!std::isfinite(settings.scale) || settings.scale <= 0) {
    settings.scale = 100;
  }
  settings.first_page = std::max(settings.first_page, 1);
  settings.last_page = std::max(settings.last_page, settings.first_page);
  for (float* margin : {&settings.margins.left, &settings.margins.top,
                        &settings.margins.right, &settings.margins.bottom}) {
    if (!std::isfinite(*margin) || *margin < 0) {
      *margin = 0;
    }
  }
  return settings;
}

// What a panel does with its result: the job's settings and \a done.
details::PrintPanelDone apply(std::shared_ptr<std::mutex> lock,
                              std::shared_ptr<PrintSettings> settings,
                              std::function<void(bool accepted)> done) {
  return [lock = std::move(lock), settings = std::move(settings),
          done = std::move(done)](std::optional<PrintSettings> chosen) {
    if (chosen.has_value()) {
      const std::scoped_lock guard(*lock);
      *settings = normalized(std::move(*chosen));
    }
    if (done != nullptr) {
      done(chosen.has_value());
    }
  };
}

}  // namespace

// Shows \a panel in front of the window whose thread calls, if any.
std::expected<Messenger, Error> PrintJob::show_panel(
    std::unique_ptr<Window> panel) {
  panel->resize_to_preferred();
  if (const Window* parent = Window::dispatching_window()) {
    const gfx::Rect frame = parent->frame();
    const gfx::Rect own = panel->frame();
    panel->move_to(
        {std::floor(frame.x0 + ((frame.width() - own.width()) / 2)),
         std::floor(frame.y0 + ((frame.height() - own.height()) / 3))});
  }
  panel->show();
  return Looper::run(std::move(panel));
}

std::expected<Messenger, Error> PrintJob::config_page(
    std::function<void(bool accepted)> done) {
  return show_panel(details::make_page_setup_panel(
      settings(), apply(data_->lock, data_->settings, std::move(done))));
}

std::expected<Messenger, Error> PrintJob::config_job(
    std::function<void(bool accepted)> done) {
  PrintService* service = PrintService::get_default();
  if (service == nullptr) {
    return failure(ErrorCode::not_supported, "no print service is installed");
  }
  return show_panel(details::make_print_panel(
      settings(), service->printers(),
      apply(data_->lock, data_->settings, std::move(done))));
}

std::expected<void, Error> PrintJob::begin_job() {
  PrintService* service = PrintService::get_default();
  if (service == nullptr) {
    return failure(ErrorCode::not_supported, "no print service is installed");
  }
  const PrintSettings current = settings();
  if (!current.printer.empty()) {
    const std::vector<PrinterInfo> printers = service->printers();
    const bool known =
        std::ranges::any_of(printers, [&](const PrinterInfo& printer) {
          return printer.name == current.printer;
        });
    if (!known) {
      return failure(ErrorCode::not_found, "no printer " + current.printer);
    }
  }
  data_->pages.clear();
  data_->page_open = false;
  data_->begun = true;
  return {};
}

std::expected<void, Error> PrintJob::draw_view(View* view, gfx::Rect rect,
                                               gfx::Point where) {
  if (!data_->begun) {
    return failure(ErrorCode::invalid_argument, "the job is not begun");
  }
  if (view == nullptr) {
    return failure(ErrorCode::invalid_argument, "no view");
  }
  SnapshotOptions options;
  options.area = rect;
  options.scale = 1;
  if (view->window() == nullptr) {
    return failure(ErrorCode::invalid_argument, "the view has no window");
  }
  // drawn anew with View::is_printing() true
  auto recorded = view->window()->record_for_print(options, view);
  if (!recorded.has_value()) {
    return std::unexpected(recorded.error());
  }
  return draw_list(std::move(*recorded), rect, where);
}

std::expected<void, Error> PrintJob::draw_list(gfx::DisplayListRef list,
                                               gfx::Rect area,
                                               gfx::Point where) {
  if (!data_->begun) {
    return failure(ErrorCode::invalid_argument, "the job is not begun");
  }
  if (list == nullptr || !area.is_finite() || !(area.width() > 0) ||
      !(area.height() > 0)) {
    return failure(ErrorCode::invalid_argument, "nothing to draw");
  }
  if (!where.is_finite()) {
    return failure(ErrorCode::invalid_argument, "no place on the page");
  }
  const gfx::Rect paper = paper_rect();
  const gfx::Rect printable = printable_rect();
  PrintPage& page = data_->current_page({paper.width(), paper.height()});
  page.placements.push_back({std::move(list),
                             area,
                             {printable.x0 + where.x, printable.y0 + where.y},
                             0.75F * settings().scale / 100});
  return {};
}

void PrintJob::spool_page() {
  if (!data_->begun) {
    return;
  }
  // a page without drawing is a blank page
  if (!data_->page_open) {
    const gfx::Rect paper = paper_rect();
    (void)data_->current_page({paper.width(), paper.height()});
  }
  data_->page_open = false;
}

std::expected<void, Error> PrintJob::commit_job() {
  if (!data_->begun) {
    return failure(ErrorCode::invalid_argument, "the job is not begun");
  }
  data_->page_open = false;
  data_->begun = false;
  std::vector<PrintPage> pages = std::move(data_->pages);
  data_->pages.clear();
  if (pages.empty()) {
    return failure(ErrorCode::invalid_argument, "the job has no pages");
  }
  PrintService* service = PrintService::get_default();
  if (service == nullptr) {
    return failure(ErrorCode::not_supported, "no print service is installed");
  }
  return service->print(data_->name, pages, settings());
}

void PrintJob::cancel_job() {
  data_->pages.clear();
  data_->page_open = false;
  data_->begun = false;
}

bool PrintJob::can_continue() const { return data_->begun; }

PrintSettings PrintJob::settings() const {
  const std::scoped_lock guard(*data_->lock);
  return *data_->settings;
}

void PrintJob::set_settings(const PrintSettings& settings) {
  const std::scoped_lock guard(*data_->lock);
  *data_->settings = normalized(settings);
}

gfx::Rect PrintJob::paper_rect() const {
  const PrintSettings current = settings();
  const gfx::Size size = current.paper.size;
  if (current.orientation == PrintOrientation::landscape) {
    return {0, 0, size.h, size.w};
  }
  return {0, 0, size.w, size.h};
}

gfx::Rect PrintJob::printable_rect() const {
  const gfx::Rect paper = paper_rect();
  const PrintMargins margins = settings().margins;
  gfx::Rect printable{paper.x0 + margins.left, paper.y0 + margins.top,
                      paper.x1 - margins.right, paper.y1 - margins.bottom};
  printable.x1 = std::max(printable.x1, printable.x0);
  printable.y1 = std::max(printable.y1, printable.y0);
  return printable;
}

void PrintJob::get_resolution(std::int32_t* x_dpi, std::int32_t* y_dpi) const {
  const PrintService* service = PrintService::get_default();
  const std::int32_t dpi =
      service != nullptr ? service->resolution(settings().printer) : 300;
  if (x_dpi != nullptr) {
    *x_dpi = dpi;
  }
  if (y_dpi != nullptr) {
    *y_dpi = dpi;
  }
}

std::int32_t PrintJob::first_page() const { return settings().first_page; }

std::int32_t PrintJob::last_page() const { return settings().last_page; }

std::int32_t PrintJob::spooled_pages() const {
  return static_cast<std::int32_t>(data_->pages.size());
}

}  // namespace ngui::print
