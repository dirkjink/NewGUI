/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/messenger.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/control.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/looper.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"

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
  job.get_resolution(&dpi, nullptr);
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

}  // namespace
