/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A print service that keeps what it is given.
class RecordingService : public print::PrintService {
 public:
  [[nodiscard]] std::vector<print::PrinterInfo> printers() const override {
    return {{.name = "Office",
             .description = "Office printer",
             .is_default = true,
             .writes_file = false},
            {.name = "Lab",
             .description = "",
             .is_default = false,
             .writes_file = false},
            {.name = "PDF",
             .description = "PDF file",
             .is_default = false,
             .writes_file = true}};
  }

  std::expected<void, Error> print(
      std::string_view job_name, std::span<const print::PrintPage> pages,
      const print::PrintSettings& settings) override {
    if (settings.printer == "Lab") {
      return failure(ErrorCode::io_error, "the lab printer is jammed");
    }
    name = std::string(job_name);
    printed.assign(pages.begin(), pages.end());
    last_settings = settings;
    return {};
  }

  [[nodiscard]] std::int32_t resolution(
      std::string_view printer) const override {
    return printer == "Lab" ? 600 : 1200;
  }

  std::string name;
  std::vector<print::PrintPage> printed;
  print::PrintSettings last_settings;
};

// Installs \a service as the default one while it lives.
class ScopedService {
 public:
  explicit ScopedService(print::PrintService* service) {
    print::PrintService::set_default(service);
  }

  ~ScopedService() { print::PrintService::set_default(nullptr); }
  ScopedService(const ScopedService&) = delete;
  ScopedService& operator=(const ScopedService&) = delete;
  ScopedService(ScopedService&&) = delete;
  ScopedService& operator=(ScopedService&&) = delete;
};

gfx::DisplayListRef make_square() {
  gfx::Canvas canvas({0, 0, 100, 50});
  canvas.fill_rect({0, 0, 100, 50}, {.color = {1, 0, 0, 1}});
  return canvas.finish();
}

TEST(PrintJobTest, AJobHandsItsPagesToTheService) {
  // What is tested: A job "Report" on US Letter with margins of half an
  // inch: a list of 100 × 50 drawn at (10, 20) of the printable rectangle,
  // a page spooled, one spooled without drawing, a third drawn at 200 %
  // in landscape after set_settings(); copies 0 and a scale of 0 in the
  // settings; the resolution of the default printer.
  // Success criteria: The service gets "Report" with three pages: 612 ×
  // 792 points with the list at (46, 56), 0.75 points per pixel; an empty
  // one of the same size; 792 × 612 with the list at 1.5 points per pixel.
  // The paper and printable rectangles follow the orientation, copies
  // become 1, a scale of 0 becomes 100; the resolution is the service's;
  // the job cannot continue after commit_job().
  // Why it matters: Programs print by placing views on pages in points
  // (Haiku's BPrintJob); the pages must reach the printer as placed.
  //
  // Given
  RecordingService service;
  const ScopedService installed(&service);
  print::PrintJob job("Report");
  print::PrintSettings settings;
  settings.paper = print::Paper::letter();
  settings.copies = 0;
  settings.scale = 0;
  job.set_settings(settings);
  const gfx::DisplayListRef square = make_square();

  // When
  ASSERT_TRUE(job.begin_job().has_value());
  const bool begun = job.can_continue();
  const gfx::Rect paper = job.paper_rect();
  const gfx::Rect printable = job.printable_rect();
  ASSERT_TRUE(job.draw_list(square, {0, 0, 100, 50}, {10, 20}).has_value());
  job.spool_page();
  job.spool_page();
  settings.orientation = print::PrintOrientation::landscape;
  settings.scale = 200;
  job.set_settings(settings);
  const gfx::Rect landscape = job.paper_rect();
  ASSERT_TRUE(job.draw_list(square, {0, 0, 100, 50}, {0, 0}).has_value());
  const std::int32_t spooled = job.spooled_pages();
  std::int32_t dpi = 0;
  dpi = job.resolution().x_dpi;
  const auto committed = job.commit_job();

  // Then
  ASSERT_TRUE(committed.has_value()) << committed.error().message;
  EXPECT_TRUE(begun);
  EXPECT_FALSE(job.can_continue());
  EXPECT_EQ(paper, (gfx::Rect{0, 0, 612, 792}));
  EXPECT_EQ(printable, (gfx::Rect{36, 36, 576, 756}));
  EXPECT_EQ(landscape, (gfx::Rect{0, 0, 792, 612}));
  EXPECT_EQ(spooled, 3);
  EXPECT_EQ(dpi, 1200);
  EXPECT_EQ(service.name, "Report");
  EXPECT_EQ(service.last_settings.copies, 1);
  ASSERT_EQ(service.printed.size(), 3U);
  const print::PrintPage& first = service.printed[0];
  EXPECT_EQ(first.size, (gfx::Size{612, 792}));
  ASSERT_EQ(first.placements.size(), 1U);
  EXPECT_EQ(first.placements[0].list, square);
  EXPECT_EQ(first.placements[0].area, (gfx::Rect{0, 0, 100, 50}));
  EXPECT_EQ(first.placements[0].at, (gfx::Point{46, 56}));
  EXPECT_FLOAT_EQ(first.placements[0].points_per_pixel, 0.75F);
  EXPECT_EQ(service.printed[1].size, (gfx::Size{612, 792}));
  EXPECT_TRUE(service.printed[1].placements.empty());
  const print::PrintPage& third = service.printed[2];
  EXPECT_EQ(third.size, (gfx::Size{792, 612}));
  ASSERT_EQ(third.placements.size(), 1U);
  EXPECT_EQ(third.placements[0].at, (gfx::Point{36, 36}));
  EXPECT_FLOAT_EQ(third.placements[0].points_per_pixel, 1.5F);
}

// A view that notes is_printing() whenever it draws, into \a log ("P" or
// "S" and its name).
class PrintSpy : public View {
 public:
  PrintSpy(gfx::Rect frame, std::string_view name,
           std::shared_ptr<std::vector<std::string>> log)
      : View(frame, name, follow_left_top, ViewFlag::will_draw),
        log_(std::move(log)) {}

  void draw(look::DrawContext& /*context*/) override {
    const std::scoped_lock lock(log_lock);
    log_->push_back((is_printing() ? "P" : "S") + std::string(name()));
  }

  static std::mutex log_lock;

 private:
  std::shared_ptr<std::vector<std::string>> log_;
};

std::mutex PrintSpy::log_lock;

// A window of 120 × 80 with a view, on the pixel backend.
Messenger open_window() {
  auto window = std::make_unique<Window>(gfx::Rect{50, 50, 170, 130}, "Print",
                                         WindowLook::titled);
  (void)window->use_backend(std::make_unique<PixelBackend>());
  window->add_child(std::make_unique<View>(gfx::Rect{10, 20, 60, 50}, "inner",
                                           follow_left_top,
                                           ViewFlag::will_draw));
  window->show();
  return *Looper::run(std::move(window));
}

TEST(PrintJobTest, SettingsAreKeptAsTheGettersReadThem) {
  // What is tested: set_settings() with the first page 0, the last page -5,
  // the margins -3, NaN, infinity and 10; then settings() and the getters.
  // Success criteria: settings() has the first page 1 and the last page 1,
  // as first_page() and last_page() give them, and the margins 0, 0, 0 and
  // 10.
  // Why it matters: set_settings() corrected copies and scale but left the
  // pages to the getters and the margins to anyone, so settings() and the
  // getters disagreed (API consistency analysis 2026-12-16T15-02-14, finding
  // 43).
  //
  // Given
  print::PrintJob job("pages");
  print::PrintSettings settings;
  settings.first_page = 0;
  settings.last_page = -5;
  settings.margins = {.left = -3,
                      .top = std::numeric_limits<float>::quiet_NaN(),
                      .right = std::numeric_limits<float>::infinity(),
                      .bottom = 10};

  // When
  job.set_settings(settings);
  const print::PrintSettings stored = job.settings();

  // Then
  EXPECT_EQ(stored.first_page, 1);
  EXPECT_EQ(stored.last_page, 1);
  EXPECT_EQ(job.first_page(), 1);
  EXPECT_EQ(job.last_page(), 1);
  EXPECT_EQ(stored.margins.left, 0);
  EXPECT_EQ(stored.margins.top, 0);
  EXPECT_EQ(stored.margins.right, 0);
  EXPECT_EQ(stored.margins.bottom, 10);
}

TEST(PrintJobTest, CopiesStayWithinWhatAPrinterTakes) {
  // What is tested: set_settings() with 1,000,000 copies, with the largest
  // int32, with -5 and with 9999, each read back with settings(); then a
  // page committed with 1,000,000 copies set.
  // Success criteria: 1,000,000 and the largest int32 become 9999, -5
  // becomes 1 and 9999 stays; the service gets the job with 9999 copies.
  // Why it matters: The number comes from a text field or from a program's
  // own arithmetic. A slip of a few digits would be a job that prints for
  // days, and CUPS refuses a job beyond its limit (MaxCopies, 9999 by
  // default) without saying which setting was wrong.
  //
  // Given
  RecordingService service;
  const ScopedService installed(&service);
  print::PrintJob job("Many");
  const auto stored_copies = [&job](std::int32_t copies) {
    print::PrintSettings settings;
    settings.copies = copies;
    job.set_settings(settings);
    return job.settings().copies;
  };

  // When
  const std::int32_t million = stored_copies(1'000'000);
  const std::int32_t largest =
      stored_copies(std::numeric_limits<std::int32_t>::max());
  const std::int32_t negative = stored_copies(-5);
  const std::int32_t most = stored_copies(9999);
  (void)stored_copies(1'000'000);
  ASSERT_TRUE(job.begin_job().has_value());
  ASSERT_TRUE(
      job.draw_list(make_square(), {0, 0, 100, 50}, {0, 0}).has_value());
  const auto committed = job.commit_job();

  // Then
  EXPECT_EQ(million, 9999);
  EXPECT_EQ(largest, 9999);
  EXPECT_EQ(negative, 1);
  EXPECT_EQ(most, 9999);
  ASSERT_TRUE(committed.has_value()) << committed.error().message;
  EXPECT_EQ(service.last_settings.copies, 9999);
}

TEST(PrintJobTest, AViewKnowsThatItIsPrinted) {
  // What is tested: draw_view() of a view with a child, both noting
  // is_printing() when they draw; is_printing() asked before and after; the
  // window is left to draw again afterwards.
  // Success criteria: Both draw for the job with is_printing() true; it is
  // false before and after; afterwards both draw again for the screen with
  // it false.
  // Why it matters: Haiku's views leave out what belongs on screen only
  // (focus marks, carets) when View::is_printing() says they are printed.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-print-test");
  Driver driver(app);
  const auto log = std::make_shared<std::vector<std::string>>();
  auto made = std::make_unique<Window>(gfx::Rect{50, 50, 170, 130}, "Spy",
                                       WindowLook::titled);
  (void)made->use_backend(std::make_unique<PixelBackend>());
  View* outer = made->add_child(
      std::make_unique<PrintSpy>(gfx::Rect{10, 10, 90, 60}, "outer", log));
  outer->add_child(
      std::make_unique<PrintSpy>(gfx::Rect{5, 5, 25, 25}, "inner", log));
  made->show();
  const Messenger window = *Looper::run(std::move(made));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  RecordingService service;
  const ScopedService installed(&service);
  print::PrintJob job("Spy");

  // When
  ASSERT_TRUE(job.begin_job().has_value());
  bool before = true;
  bool after = true;
  std::vector<std::string> printed;
  (void)driver.window("Spy").find("outer").run([&](View& view) {
    before = view.is_printing();
    {
      const std::scoped_lock lock(PrintSpy::log_lock);
      log->clear();
    }
    (void)job.draw_view(&view, view.bounds(), {0, 0});
    {
      const std::scoped_lock lock(PrintSpy::log_lock);
      printed = *log;
      log->clear();
    }
    after = view.is_printing();
  });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::vector<std::string> redrawn;
  {
    const std::scoped_lock lock(PrintSpy::log_lock);
    redrawn = *log;
  }
  (void)job.commit_job();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_FALSE(before);
  EXPECT_FALSE(after);
  EXPECT_EQ(printed, (std::vector<std::string>{"Pouter", "Pinner"}));
  EXPECT_EQ(redrawn, (std::vector<std::string>{"Souter", "Sinner"}));
}

// A view that ends when it draws for a print job: it removes itself from
// its parent and is destroyed.
class EndsWhenPrinted : public View {
 public:
  EndsWhenPrinted(std::string_view name, bool* ended)
      : View(gfx::Rect{10, 10, 60, 40}, name, follow_left_top,
             ViewFlag::will_draw),
        ended_(ended) {}

  ~EndsWhenPrinted() override { *ended_ = true; }
  EndsWhenPrinted(const EndsWhenPrinted&) = delete;
  EndsWhenPrinted& operator=(const EndsWhenPrinted&) = delete;
  EndsWhenPrinted(EndsWhenPrinted&&) = delete;
  EndsWhenPrinted& operator=(EndsWhenPrinted&&) = delete;

  void draw(look::DrawContext& /*context*/) override {
    if (is_printing() && parent() != nullptr) {
      // destroys this view: no member is used afterwards
      (void)remove_self();
    }
  }

 private:
  bool* ended_;
};

TEST(PrintJobTest, AViewMayEndItselfWhileItIsPrinted) {
  // What is tested: A window that does not run, after its first frame, with
  // two views that remove and destroy themselves when they draw for a print
  // job: draw_view() of the first while the window's updates are disabled,
  // so that the job itself draws it, and of the second with updates
  // enabled, so that the frame before the recording draws it.
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells). Both views are destroyed and the window has no child left; the
  // first call places what the view drew until it ended, the second
  // returns invalid_argument; is_printing() is over afterwards, the window
  // draws its next frame, and the job has its one page.
  // Why it matters: is_printing() lets a view act on being printed, and
  // draw() may end its view. After the recording the job invalidated the
  // subtree for the screen again through the pointer it was given, the
  // root of a subtree that was destroyed (a heap use after free).
  //
  // Given
  RecordingService service;
  const ScopedService installed(&service);
  Window window({50, 50, 170, 130}, "Print", WindowLook::titled);
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  bool first_ended = false;
  bool second_ended = false;
  View* first = window.add_child(
      std::make_unique<EndsWhenPrinted>("first", &first_ended));
  View* second = window.add_child(
      std::make_unique<EndsWhenPrinted>("second", &second_ended));
  window.update_if_needed();
  print::PrintJob job("Ends");
  ASSERT_TRUE(job.begin_job().has_value());

  // When
  window.disable_updates();
  const auto by_the_job = job.draw_view(first, {0, 0, 50, 30}, {0, 0});
  window.enable_updates();
  const auto by_the_frame = job.draw_view(second, {0, 0, 50, 30}, {0, 0});
  window.update_if_needed();
  const bool drawn = !window.needs_update();
  const auto committed = job.commit_job();

  // Then
  EXPECT_TRUE(first_ended);
  EXPECT_TRUE(second_ended);
  EXPECT_TRUE(by_the_job.has_value());
  ASSERT_FALSE(by_the_frame.has_value());
  EXPECT_EQ(by_the_frame.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(window.count_children(), 0);
  EXPECT_TRUE(drawn);
  EXPECT_TRUE(committed.has_value());
  ASSERT_EQ(service.printed.size(), 1U);
  EXPECT_EQ(service.printed[0].placements.size(), 1U);
}

TEST(PrintJobTest, ListsDrawnFromSeveralThreadsAllReachThePage) {
  // What is tested: Four threads that each place the same list 5000 times
  // on the open page of one job with draw_list(), at the same time; then
  // the job is committed.
  // Success criteria: No call is refused, and the service gets one page
  // with all 20 000 placements.
  // Why it matters: draw_list() is documented "from any thread", which
  // includes two threads at once on the same job (the documentation's page
  // "Threads"). Only the settings were behind a lock: the calls chose the
  // page and appended to its placements unguarded, a data race on the
  // vector that loses placements or corrupts the heap.
  //
  // Given
  constexpr int thread_count = 4;
  constexpr int per_thread = 5000;
  RecordingService service;
  const ScopedService installed(&service);
  print::PrintJob job("Parallel");
  ASSERT_TRUE(job.begin_job().has_value());
  const gfx::DisplayListRef square = make_square();
  std::atomic<bool> go = false;
  std::atomic<int> refused = 0;

  // When
  std::vector<std::thread> threads;
  threads.reserve(thread_count);
  for (int i = 0; i < thread_count; i++) {
    threads.emplace_back([&job, &square, &go, &refused] {
      while (!go.load()) {
        std::this_thread::yield();
      }
      for (int placed = 0; placed < per_thread; placed++) {
        if (!job.draw_list(square, {0, 0, 100, 50}, {0, 0}).has_value()) {
          refused++;
        }
      }
    });
  }
  go.store(true);
  for (std::thread& thread : threads) {
    thread.join();
  }
  const auto committed = job.commit_job();

  // Then
  EXPECT_EQ(refused.load(), 0);
  EXPECT_TRUE(committed.has_value());
  ASSERT_EQ(service.printed.size(), 1U);
  EXPECT_EQ(service.printed[0].placements.size(),
            static_cast<std::size_t>(thread_count) * per_thread);
}

TEST(PrintJobTest, DrawViewPrintsWhatTheViewShows) {
  // What is tested: draw_view() of a view of 50 × 30 in a window, a part
  // of 40 × 20 of it, on the window's thread; the placement rendered by
  // the pixel backend against the view's snapshot of the same part.
  // Success criteria: One page with the part placed at the printable
  // rectangle's corner; its list covers the part and renders to the
  // snapshot, pixel for pixel.
  // Why it matters: What a program prints of a view is what the view shows
  // on screen (specification 19).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-print-test");
  Driver driver(app);
  const Messenger window = open_window();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  RecordingService service;
  const ScopedService installed(&service);
  print::PrintJob job("View");
  PixelBackend pixels;

  // When
  ASSERT_TRUE(job.begin_job().has_value());
  std::expected<void, Error> drawn = failure(ErrorCode::not_found);
  std::expected<gfx::Bitmap, Error> shot = failure(ErrorCode::not_found);
  (void)driver.window("Print").find("inner").run([&](View& view) {
    drawn = job.draw_view(&view, {5, 5, 45, 25}, {0, 0});
    ngui::SnapshotOptions part;
    part.area = gfx::Rect{5, 5, 45, 25};
    part.scale = 1;
    shot = view.snapshot(part);
  });
  const auto committed = job.commit_job();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(drawn.has_value()) << drawn.error().message;
  ASSERT_TRUE(committed.has_value());
  ASSERT_TRUE(shot.has_value());
  ASSERT_EQ(service.printed.size(), 1U);
  ASSERT_EQ(service.printed[0].placements.size(), 1U);
  const print::PrintPage::Placement& placement =
      service.printed[0].placements[0];
  EXPECT_EQ(placement.area, (gfx::Rect{5, 5, 45, 25}));
  EXPECT_EQ(placement.at, (gfx::Point{36, 36}));
  EXPECT_EQ(placement.list->bounds(), placement.area);
  const auto printed = render_to_image(pixels, *placement.list);
  ASSERT_TRUE(printed.has_value());
  EXPECT_TRUE(
      compare_images(Image::from_bitmap(*shot), *printed, Tolerance::exact())
          .passed);
}

TEST(PrintJobTest, ItSaysWhatIsWrong) {
  // What is tested: A job without a print service; with one: a printer it
  // does not have, drawing before begin_job(), a view without a window, an
  // empty area, committing without pages, a canceled job, a printer that
  // fails; the default papers.
  // Success criteria: Without a service begin_job() is not_supported; the
  // unknown printer not_found; drawing before the job, without a window or
  // an area, and committing without pages or after cancel_job()
  // invalid_argument; the service's io_error comes back from commit_job().
  // A4 is 595.3 × 841.9 points and the first of the standard papers.
  // Why it matters: A program must learn why nothing was printed instead
  // of waiting for paper.
  //
  // Given
  print::PrintJob job("Errors");
  const gfx::DisplayListRef square = make_square();
  View loose({0, 0, 10, 10}, "loose", follow_left_top, ViewFlag::will_draw);

  // When / Then
  const auto without_service = job.begin_job();
  ASSERT_FALSE(without_service.has_value());
  EXPECT_EQ(without_service.error().code, ErrorCode::not_supported);

  RecordingService service;
  const ScopedService installed(&service);
  print::PrintSettings settings;
  settings.printer = "Basement";
  job.set_settings(settings);
  const auto unknown = job.begin_job();
  ASSERT_FALSE(unknown.has_value());
  EXPECT_EQ(unknown.error().code, ErrorCode::not_found);

  settings.printer = "Lab";
  job.set_settings(settings);
  const auto early = job.draw_list(square, {0, 0, 100, 50}, {0, 0});
  ASSERT_FALSE(early.has_value());
  EXPECT_EQ(early.error().code, ErrorCode::invalid_argument);
  ASSERT_TRUE(job.begin_job().has_value());
  const auto no_window = job.draw_view(&loose, {0, 0, 10, 10}, {0, 0});
  const auto no_area = job.draw_list(square, {0, 0, 0, 50}, {0, 0});
  const auto no_pages = job.commit_job();
  for (const auto* wrong : {&early, &no_window, &no_area, &no_pages}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::invalid_argument);
  }

  ASSERT_TRUE(job.begin_job().has_value());
  ASSERT_TRUE(job.draw_list(square, {0, 0, 100, 50}, {0, 0}).has_value());
  job.cancel_job();
  EXPECT_FALSE(job.can_continue());
  const auto canceled = job.commit_job();
  ASSERT_FALSE(canceled.has_value());
  EXPECT_EQ(canceled.error().code, ErrorCode::invalid_argument);

  ASSERT_TRUE(job.begin_job().has_value());
  ASSERT_TRUE(job.draw_list(square, {0, 0, 100, 50}, {0, 0}).has_value());
  const auto jammed = job.commit_job();
  ASSERT_FALSE(jammed.has_value());
  EXPECT_EQ(jammed.error().code, ErrorCode::io_error);

  const print::Paper a4 = print::Paper::a4();
  EXPECT_NEAR(a4.size.w, 595.28F, 0.01F);
  EXPECT_NEAR(a4.size.h, 841.89F, 0.01F);
  EXPECT_EQ(print::Paper::standard().front(), a4);
  EXPECT_EQ(job.first_page(), 1);
  EXPECT_GE(job.last_page(), job.first_page());
}

// The marked item of the menu field \a field marked anew at \a index, and
// invoked as a click on it would.
void choose(const ViewRef& field, std::int32_t index) {
  (void)field.run([index](View& view) {
    widgets::MenuItem* item =
        dynamic_cast<widgets::MenuField&>(view).menu()->item_at(index);
    item->set_marked(true);
    (void)item->invoke();
  });
}

void set_text(const ViewRef& control, const char* text) {
  (void)control.run([text](View& view) {
    dynamic_cast<widgets::TextField&>(view).set_text(text);
  });
}

TEST(PrintJobTest, ThePageSetupPanelSetsPaperOrientationAndScale) {
  // What is tested: config_page() of a job on A4 upright at 100 %: the panel
  // "Page setup" shown, US Letter chosen, "Landscape" clicked, 150 typed
  // as the scale, OK clicked; then the panel again, set to A5 and
  // canceled; then again and closed.
  // Success criteria: config_page() returns at once with the panel's
  // messenger; the panel shows the paper, both orientations and the
  // scale. After OK the job's settings are Letter, landscape, 150 % and
  // the callback gets true; after Cancel and after closing it they stay,
  // the callback gets false, and the panel is gone.
  // Why it matters: Haiku's programs let the user choose the paper before
  // printing (config_page()); the choice must reach the job, a canceled
  // one must not.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-page-setup-test");
  Driver driver(app);
  print::PrintJob job("Setup");
  std::atomic<int> accepted = 0;
  std::atomic<int> declined = 0;
  const auto count = [&](bool ok) { (ok ? accepted : declined)++; };

  // When
  const auto shown = job.config_page(count);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef panel = driver.window("Page setup");
  const bool complete =
      panel.find("paper").exists() && panel.find("portrait").exists() &&
      panel.find("landscape").exists() && panel.find("scale").exists();
  const std::optional<std::int32_t> portrait = panel.find("portrait").value();
  choose(panel.find("paper"), 2);
  ASSERT_TRUE(driver.click(panel.find("landscape")).has_value());
  set_text(panel.find("scale"), "150");
  ASSERT_TRUE(driver.click(panel.find("ok")).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const print::PrintSettings after_ok = job.settings();
  const int accepted_after_ok = accepted;

  (void)job.config_page(count);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  panel = driver.window("Page setup");
  choose(panel.find("paper"), 1);
  ASSERT_TRUE(driver.click(panel.find("cancel")).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const print::Paper after_cancel = job.settings().paper;

  const auto closing = job.config_page(count);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(closing.has_value());
  (void)closing->send_message(msg_quit_requested);
  ASSERT_TRUE(closing->wait_for_looper_quit(5s).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool gone = !driver.window("Page setup").is_valid();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(shown.has_value()) << shown.error().message;
  EXPECT_TRUE(complete);
  EXPECT_EQ(portrait, widgets::control_on);
  EXPECT_EQ(after_ok.paper, print::Paper::letter());
  EXPECT_EQ(after_ok.orientation, print::PrintOrientation::landscape);
  EXPECT_FLOAT_EQ(after_ok.scale, 150);
  EXPECT_EQ(accepted_after_ok, 1);
  EXPECT_EQ(after_cancel, print::Paper::letter());
  EXPECT_EQ(accepted, 1);
  EXPECT_EQ(declined, 2);
  EXPECT_TRUE(gone);
}

TEST(PrintJobTest, ThePrintPanelSetsPrinterFileCopiesAndPages) {
  // What is tested: config_job() with a print service of three printers
  // (Office the default, Lab, a PDF printer that writes files): the panel
  // "Print" shown; the PDF printer chosen, a file and 3 copies typed,
  // "Pages" clicked with 2 to 4, Print clicked. config_job() without a
  // print service.
  // Success criteria: The panel starts on Office with the file field
  // disabled and all pages (from and to disabled); choosing the PDF
  // printer enables the file, "Pages" the range. After Print the job's
  // settings are the PDF printer, the file, 3 copies, pages 2 to 4, and
  // the callback gets true. Without a service config_job() is
  // not_supported.
  // Why it matters: The print panel is where a user picks the printer and
  // what to print (Haiku's ConfigJob()); the program prints what it
  // reports.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-print-panel-test");
  Driver driver(app);
  print::PrintJob job("Panel");
  const auto without_service = job.config_job();
  RecordingService service;
  const ScopedService installed(&service);
  std::atomic<int> accepted = 0;

  // When
  const auto shown = job.config_job([&](bool ok) { accepted += ok ? 1 : 0; });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef panel = driver.window("Print");
  std::string first_printer;
  (void)panel.find("printer").run([&](View& view) {
    if (const widgets::MenuItem* marked =
            dynamic_cast<widgets::MenuField&>(view).menu()->find_marked()) {
      first_printer = marked->label();
    }
  });
  const bool file_at_first = panel.find("file").is_enabled();
  const bool range_at_first =
      panel.find("from").is_enabled() || panel.find("to").is_enabled();
  choose(panel.find("printer"), 2);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool file_for_pdf = panel.find("file").is_enabled();
  set_text(panel.find("file"), "/tmp/out.pdf");
  set_text(panel.find("copies"), "3");
  ASSERT_TRUE(driver.click(panel.find("range")).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool range_enabled =
      panel.find("from").is_enabled() && panel.find("to").is_enabled();
  set_text(panel.find("from"), "2");
  set_text(panel.find("to"), "4");
  ASSERT_TRUE(driver.click(panel.find("print")).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const print::PrintSettings settings = job.settings();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_FALSE(without_service.has_value());
  EXPECT_EQ(without_service.error().code, ErrorCode::not_supported);
  ASSERT_TRUE(shown.has_value()) << shown.error().message;
  EXPECT_EQ(first_printer, "Office");
  EXPECT_FALSE(file_at_first);
  EXPECT_FALSE(range_at_first);
  EXPECT_TRUE(file_for_pdf);
  EXPECT_TRUE(range_enabled);
  EXPECT_EQ(settings.printer, "PDF");
  EXPECT_EQ(settings.file, "/tmp/out.pdf");
  EXPECT_EQ(settings.copies, 3);
  EXPECT_EQ(settings.first_page, 2);
  EXPECT_EQ(settings.last_page, 4);
  EXPECT_EQ(job.first_page(), 2);
  EXPECT_EQ(job.last_page(), 4);
  EXPECT_EQ(accepted, 1);
}

TEST(PrintJobTest, APaperPrinterGetsNoFile) {
  // What is tested: config_job() with the three printers: the PDF printer
  // chosen and a file typed, then Office (a paper printer) chosen again,
  // Print clicked.
  // Success criteria: The job's settings are for Office and have no
  // file; the file field is disabled.
  // Why it matters: The file is only for a printer that writes one (the
  // field is disabled for the others). On Windows a file in the settings
  // of a paper printer becomes the output of its job: what the user typed
  // for the PDF printer would be overwritten with spool data, and nothing
  // printed.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-print-panel-test");
  Driver driver(app);
  RecordingService service;
  const ScopedService installed(&service);
  print::PrintJob job("Panel");
  std::atomic<int> accepted = 0;

  // When
  const auto shown = job.config_job([&](bool ok) { accepted += ok ? 1 : 0; });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef panel = driver.window("Print");
  choose(panel.find("printer"), 2);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  set_text(panel.find("file"), "/tmp/typed.pdf");
  choose(panel.find("printer"), 0);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool file_enabled = panel.find("file").is_enabled();
  ASSERT_TRUE(driver.click(panel.find("print")).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const print::PrintSettings settings = job.settings();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(shown.has_value()) << shown.error().message;
  EXPECT_FALSE(file_enabled);
  EXPECT_EQ(accepted, 1);
  EXPECT_EQ(settings.printer, "Office");
  EXPECT_EQ(settings.file, "");
}

// A print service with no printers and the base class's resolution.
class EmptyService : public print::PrintService {
 public:
  [[nodiscard]] std::vector<print::PrinterInfo> printers() const override {
    return {};
  }

  std::expected<void, Error> print(
      std::string_view /*job_name*/,
      std::span<const print::PrintPage> /*pages*/,
      const print::PrintSettings& /*settings*/) override {
    return {};
  }
};

TEST(PrintJobTest, TheResolutionIs300DpiUnlessTheServiceKnowsBetter) {
  // What is tested: resolution() without a print service, with a service
  // that does not override PrintService::resolution(), and with one that
  // does.
  // Success criteria: 300 × 300 without a service and with the base
  // class's resolution; the service's 1200 for its default printer.
  // Why it matters: Programs size their bitmaps for print by the
  // resolution (Haiku's BPrintJob::GetResolution()); every service must
  // answer, also one that has no idea of its printers' dots.
  //
  // Given
  const print::PrintJob job("Resolution");
  EmptyService empty;
  RecordingService recording;
  print::Resolution base{.x_dpi = 0, .y_dpi = 0};
  print::Resolution known{.x_dpi = 0, .y_dpi = 0};

  // When
  const print::Resolution without = job.resolution();
  {
    const ScopedService installed(&empty);
    base = job.resolution();
  }
  {
    const ScopedService installed(&recording);
    known = job.resolution();
  }

  // Then
  EXPECT_EQ(without, (print::Resolution{.x_dpi = 300, .y_dpi = 300}));
  EXPECT_EQ(base, (print::Resolution{.x_dpi = 300, .y_dpi = 300}));
  EXPECT_EQ(known, (print::Resolution{.x_dpi = 1200, .y_dpi = 1200}));
}

TEST(PrintJobTest, BadPlacementsAndLateServicesAreRefused) {
  // What is tested: draw_view() before begin_job() and with no view;
  // draw_view() of an empty part of a view in a window; draw_list() with
  // no list, a non-finite area, an area without height or width and a
  // non-finite place; spool_page() before begin_job(); a scale that is not a
  // number in set_settings(); two lists drawn, then commit_job() after the
  // service went away. Success criteria: Every call fails with invalid_argument
  // (the empty part with the window's own message), spool_page() before the job
  // adds no page, the scale becomes 100, and the commit without a service is
  // not_supported. The refused placements add no page; the two lists share
  // one.
  // Why it matters: A program learns why nothing was printed instead of
  // getting a blank or misplaced page.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-print-errors-test");
  Driver driver(app);
  const Messenger window = open_window();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  RecordingService service;
  print::PrintJob job("Errors");
  const gfx::DisplayListRef square = make_square();
  constexpr float nan = std::numeric_limits<float>::quiet_NaN();
  print::PrintSettings settings;
  settings.scale = nan;

  // When
  job.set_settings(settings);
  const float scale = job.settings().scale;
  job.spool_page();
  const std::int32_t spooled_early = job.spooled_pages();
  std::expected<void, Error> early = {};
  std::expected<void, Error> empty_part = {};
  std::expected<void, Error> no_view = {};
  std::expected<void, Error> no_place = {};
  std::expected<void, Error> nan_area = {};
  std::expected<void, Error> flat_area = {};
  std::expected<void, Error> narrow_area = {};
  std::expected<void, Error> no_list = {};
  std::expected<void, Error> late = {};
  std::int32_t spooled = -1;
  std::int32_t spooled_twice = -1;
  {
    const ScopedService installed(&service);
    (void)driver.window("Print").find("inner").run([&](View& view) {
      early = job.draw_view(&view, {0, 0, 10, 10}, {0, 0});
      EXPECT_TRUE(job.begin_job().has_value());
      empty_part = job.draw_view(&view, {0, 0, 0, 10}, {0, 0});
    });
    no_view = job.draw_view(nullptr, {0, 0, 10, 10}, {0, 0});
    no_place = job.draw_list(square, {0, 0, 100, 50}, {nan, 0});
    nan_area = job.draw_list(square, {nan, 0, 100, 50}, {0, 0});
    flat_area = job.draw_list(square, {0, 0, 100, 0}, {0, 0});
    narrow_area = job.draw_list(square, {0, 0, 0, 50}, {0, 0});
    no_list = job.draw_list(nullptr, {0, 0, 100, 50}, {0, 0});
    spooled = job.spooled_pages();
    ASSERT_TRUE(job.draw_list(square, {0, 0, 100, 50}, {0, 0}).has_value());
    ASSERT_TRUE(job.draw_list(square, {0, 0, 100, 50}, {10, 0}).has_value());
    spooled_twice = job.spooled_pages();
  }
  late = job.commit_job();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_FLOAT_EQ(scale, 100);
  EXPECT_EQ(spooled_early, 0);
  EXPECT_EQ(spooled, 0);
  EXPECT_EQ(spooled_twice, 1);
  for (const auto* wrong : {&early, &empty_part, &no_view, &no_place, &nan_area,
                            &flat_area, &narrow_area}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::invalid_argument);
  }
  EXPECT_EQ(empty_part.error().message, "an empty area");
  ASSERT_FALSE(late.has_value());
  EXPECT_EQ(late.error().code, ErrorCode::not_supported);
  EXPECT_TRUE(service.printed.empty());
}

// A window of 120 × 80 at (50, 50) that opens the page setup panel of
// \a job when it gets the message \a ask.
class AskingWindow : public Window {
 public:
  static constexpr std::uint32_t ask = 0x61736b21;  // 'ask!'

  explicit AskingWindow(print::PrintJob& job)
      : Window({50, 50, 170, 130}, "Asking", WindowLook::titled), job_(job) {}

  void message_received(Message* message) override {
    if (message->what == ask) {
      shown = job_.config_page();
      return;
    }
    Window::message_received(message);
  }

  std::expected<Messenger, Error> shown = failure(ErrorCode::not_found);

 private:
  print::PrintJob& job_;
};

TEST(PrintJobTest, APanelOpensOverTheWindowThatAsks) {
  // What is tested: config_page() called while a window of 120 × 80 at
  // (50, 50) handles a message, without a callback; the panel then sent a
  // message it does not know and canceled.
  // Success criteria: The panel is centered horizontally on the window and
  // a third of the free height below its top (Haiku's alerts' place); the
  // unknown message leaves it open; Cancel closes it and the settings stay.
  // Why it matters: A panel that opens away from the window that asked
  // for it is easily lost behind other windows.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-print-place-test");
  Driver driver(app);
  print::PrintJob job("Placed");
  const print::PrintSettings before = job.settings();
  auto made = std::make_unique<AskingWindow>(job);
  (void)made->use_backend(std::make_unique<PixelBackend>());
  AskingWindow* asking = made.get();
  made->show();
  const Messenger window = *Looper::run(std::move(made));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(window.send_message(AskingWindow::ask).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const gfx::Rect parent = driver.window("Asking").frame();
  const WindowRef panel = driver.window("Page setup");
  const gfx::Rect placed = panel.frame();
  const std::expected<Messenger, Error> shown = asking->shown;
  ASSERT_TRUE(shown.has_value()) << shown.error().message;
  ASSERT_TRUE(shown->send_message(0x7a7a7a7a).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool open_after_unknown = panel.is_valid();
  ASSERT_TRUE(driver.click(panel.find("cancel")).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(shown->wait_for_looper_quit(5s).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool closed = !panel.is_valid();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_FLOAT_EQ(
      placed.x0,
      std::floor(parent.x0 + ((parent.width() - placed.width()) / 2)));
  EXPECT_FLOAT_EQ(
      placed.y0,
      std::floor(parent.y0 + ((parent.height() - placed.height()) / 3)));
  EXPECT_TRUE(open_after_unknown);
  EXPECT_TRUE(closed);
  EXPECT_EQ(job.settings().paper, before.paper);
  EXPECT_EQ(job.settings().orientation, before.orientation);
  EXPECT_FLOAT_EQ(job.settings().scale, before.scale);
}

TEST(PrintJobTest, ThePageSetupPanelKeepsWhatItCannotRead) {
  // What is tested: config_page() of a job on a paper of its own, named
  // "Letter" but of 288 × 432 points, landscape, at 87.5 %: OK with the scale
  // " 62,5 "; then with "abc", "1.2.3", "", "0" and 10^40 as the scale;
  // then portrait with no paper marked; then opened at a scale of 4 × 10^9.
  // Success criteria: The panel lists the job's paper after the standard
  // ones (the standard Letter is another paper), marked, starts on landscape
  // and shows "87.500000"; OK keeps the paper and landscape and takes 62.5 (a
  // decimal comma, spaces around it). Scales that are no number, not positive
  // or beyond float leave 62.5; without a marked paper the paper stays,
  // portrait is taken. The large scale is shown with its decimals, as a float.
  // Why it matters: What a user types by mistake must not become a scale
  // of zero or garbage, and a paper the program chose must survive the
  // panel.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-page-setup-test");
  Driver driver(app);
  print::PrintJob job("Postcards");
  // named as a standard paper, but of another size
  const print::Paper postcard{.name = "Letter", .size = {288, 432}};
  print::PrintSettings settings;
  settings.paper = postcard;
  settings.orientation = print::PrintOrientation::landscape;
  settings.scale = 87.5F;
  job.set_settings(settings);
  // The panel with \a scale typed, OK clicked, optionally no paper marked.
  const auto accept = [&](const char* scale, bool unmark) {
    const auto shown = job.config_page();
    EXPECT_TRUE(driver.wait_for_idle().has_value());
    const WindowRef panel = driver.window("Page setup");
    set_text(panel.find("scale"), scale);
    if (unmark) {
      EXPECT_TRUE(driver.click(panel.find("portrait")).has_value());
      (void)panel.find("paper").run([](View& view) {
        widgets::Menu* menu = dynamic_cast<widgets::MenuField&>(view).menu();
        menu->item_at(menu->find_marked_index())->set_marked(false);
      });
    }
    EXPECT_TRUE(driver.click(panel.find("ok")).has_value());
    EXPECT_TRUE(shown.has_value() &&
                shown->wait_for_looper_quit(5s).has_value());
    EXPECT_TRUE(driver.wait_for_idle().has_value());
  };

  // When
  const auto first_shown = job.config_page();
  ASSERT_TRUE(first_shown.has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef first = driver.window("Page setup");
  std::int32_t papers = 0;
  std::int32_t marked = -1;
  (void)first.find("paper").run([&](View& view) {
    const widgets::Menu* menu = dynamic_cast<widgets::MenuField&>(view).menu();
    papers = menu->count_items();
    marked = menu->find_marked_index();
  });
  const std::optional<std::int32_t> landscape = first.find("landscape").value();
  const std::string shown_scale = first.find("scale").text();
  ASSERT_TRUE(driver.click(first.find("cancel")).has_value());
  ASSERT_TRUE(first_shown->wait_for_looper_quit(5s).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  accept(" 62,5 ", false);
  const print::PrintSettings after_ok = job.settings();
  std::vector<float> kept;
  const std::string overflowing = "1" + std::string(40, '0');
  for (const char* wrong : {"abc", "1.2.3", "", "0", overflowing.c_str()}) {
    accept(wrong, false);
    kept.push_back(job.settings().scale);
  }
  accept("50", true);
  const print::PrintSettings unmarked = job.settings();
  settings.scale = 4e9F;
  job.set_settings(settings);
  const auto large_shown = job.config_page();
  ASSERT_TRUE(large_shown.has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string large_scale =
      driver.window("Page setup").find("scale").text();
  ASSERT_TRUE(large_shown->send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(large_shown->wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(papers, 5);
  EXPECT_EQ(marked, 4);
  EXPECT_EQ(landscape, widgets::control_on);
  EXPECT_EQ(shown_scale, "87.500000");
  EXPECT_EQ(after_ok.paper, postcard);
  EXPECT_EQ(after_ok.orientation, print::PrintOrientation::landscape);
  EXPECT_FLOAT_EQ(after_ok.scale, 62.5F);
  EXPECT_EQ(kept, (std::vector<float>{62.5F, 62.5F, 62.5F, 62.5F, 62.5F}));
  EXPECT_EQ(unmarked.paper, postcard);
  EXPECT_EQ(unmarked.orientation, print::PrintOrientation::portrait);
  EXPECT_FLOAT_EQ(unmarked.scale, 50);
  EXPECT_EQ(large_scale, "4000000000.000000");
}

TEST(PrintJobTest, ThePrintPanelStartsFromTheJobsSettings) {
  // What is tested: config_job() of a job set to the printer Lab, 2
  // copies, pages 3 to 5: the panel's fields; then OK with copies "2x",
  // from "abc" and to "7"; then again, a range of 6 to 2. config_job()
  // with a service without printers, OK clicked.
  // Success criteria: The panel starts on Lab with the range chosen, from
  // 3 and to 5, the file disabled. Copies with letters become 1, an
  // unreadable start 1; pages 1 to 7 open as a range again; an end before
  // the start becomes the start. Without printers the job keeps its
  // printer and gets no file.
  // Why it matters: Reopening the panel must show what was chosen before,
  // and what a user types by mistake must still print something sensible.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-print-panel-test");
  Driver driver(app);
  RecordingService service;
  print::PrintJob job("Ranges");
  print::PrintSettings settings;
  settings.printer = "Lab";
  settings.copies = 2;
  settings.first_page = 3;
  settings.last_page = 5;
  job.set_settings(settings);

  // When
  std::string first_printer;
  bool range_on = false;
  bool range_again = false;
  std::string from;
  std::string to;
  bool file_enabled = true;
  print::PrintSettings typed;
  print::PrintSettings reversed;
  {
    const ScopedService installed(&service);
    const auto shown = job.config_job();
    ASSERT_TRUE(shown.has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    const WindowRef panel = driver.window("Print");
    (void)panel.find("printer").run([&](View& view) {
      if (const widgets::MenuItem* item =
              dynamic_cast<widgets::MenuField&>(view).menu()->find_marked()) {
        first_printer = item->label();
      }
    });
    range_on = panel.find("range").value() == widgets::control_on;
    from = panel.find("from").text();
    to = panel.find("to").text();
    file_enabled = panel.find("file").is_enabled();
    set_text(panel.find("copies"), "2x");
    set_text(panel.find("from"), "abc");
    set_text(panel.find("to"), "7");
    ASSERT_TRUE(driver.click(panel.find("print")).has_value());
    ASSERT_TRUE(shown->wait_for_looper_quit(5s).has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    typed = job.settings();

    const auto shown_again = job.config_job();
    ASSERT_TRUE(shown_again.has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    const WindowRef again = driver.window("Print");
    range_again = again.find("range").value() == widgets::control_on;
    ASSERT_TRUE(driver.click(again.find("range")).has_value());
    set_text(again.find("from"), "6");
    set_text(again.find("to"), "2");
    ASSERT_TRUE(driver.click(again.find("print")).has_value());
    ASSERT_TRUE(shown_again->wait_for_looper_quit(5s).has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    reversed = job.settings();
  }
  EmptyService empty;
  print::PrintSettings without_printers;
  {
    const ScopedService installed(&empty);
    const auto shown = job.config_job();
    ASSERT_TRUE(shown.has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    const WindowRef panel = driver.window("Print");
    ASSERT_TRUE(driver.click(panel.find("print")).has_value());
    ASSERT_TRUE(shown->wait_for_looper_quit(5s).has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    without_printers = job.settings();
  }
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(first_printer, "Lab");
  EXPECT_TRUE(range_on);
  EXPECT_EQ(from, "3");
  EXPECT_EQ(to, "5");
  EXPECT_FALSE(file_enabled);
  EXPECT_EQ(typed.printer, "Lab");
  EXPECT_EQ(typed.copies, 1);
  EXPECT_EQ(typed.first_page, 1);
  EXPECT_EQ(typed.last_page, 7);
  EXPECT_TRUE(range_again);
  EXPECT_EQ(reversed.first_page, 6);
  EXPECT_EQ(reversed.last_page, 6);
  EXPECT_EQ(without_printers.printer, "Lab");
  EXPECT_EQ(without_printers.file, "");
}

}  // namespace
