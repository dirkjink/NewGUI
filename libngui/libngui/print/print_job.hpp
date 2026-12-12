/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/messenger.hpp>
#include <libngui/support_defs.hpp>

namespace ngui {
class BView;
class BWindow;
}  // namespace ngui

namespace ngui::print {

/*! A paper size, in points (1/72 inch), standing upright. */
struct NGUI_EXPORT Paper {
  std::string name; /*!< Its name, such as "A4". */
  gfx::Size size;   /*!< Width and height in points, portrait. */

  bool operator==(const Paper& other) const = default;
  /*!< Same name and size. */

  static Paper a4();                    /*!< 210 × 297 mm. */
  static Paper a5();                    /*!< 148 × 210 mm. */
  static Paper letter();                /*!< US Letter, 8.5 × 11 inches. */
  static Paper legal();                 /*!< US Legal, 8.5 × 14 inches. */
  static std::vector<Paper> standard(); /*!< The four above, A4 first. */
};

/*! How a page lies on the paper. */
enum class PrintOrientation : std::uint8_t {
  portrait, /*!< Upright: the paper's width across. */
  landscape /*!< On its side: the paper's height across. */
};

/*! The margins of a page in points: what the printable rectangle leaves
    free of the paper. */
struct PrintMargins {
  float left = 36;   /*!< Half an inch. */
  float top = 36;    /*!< Half an inch. */
  float right = 36;  /*!< Half an inch. */
  float bottom = 36; /*!< Half an inch. */
};

/*! The settings of a print job (Haiku keeps them in a Message). */
struct PrintSettings {
  std::string printer{};     /*!< The printer by name; empty for the print
                                  service's default one. */
  Paper paper = Paper::a4(); /*!< The paper. */
  PrintOrientation orientation = PrintOrientation::portrait;
  /*!< How the pages lie on it. */
  PrintMargins margins{}; /*!< Free around the printable rectangle. */
  float scale = 100;
  /*!< Percent of the natural size: at 100, a logical
       pixel is 0.75 points (96 per inch), as on a screen
       of 96 dpi. */
  std::int32_t copies = 1; /*!< Copies of the document, at least 1. */
  std::int32_t first_page = 1;
  /*!< The first page to print, from 1 (first_page()). */
  std::int32_t last_page = 0x7fffffff;
  /*!< The last page to print (last_page()); the largest
       int32 for all. */
  std::string file{};
  /*!< For a printer that writes files (the PDF
       printer): the file. On Windows a GDI printer
       writes its job into it instead of printing
       (DOCINFO's lpszOutput), which lets one that
       writes files, such as "Microsoft Print to
       PDF", print without asking; leave it empty
       for a paper printer (the print panel does). */
};

/*! A printer a print service offers. */
struct PrinterInfo {
  std::string name;          /*!< What PrintSettings::printer says. */
  std::string description{}; /*!< What a user reads; may be empty. */
  bool is_default = false;   /*!< The service's default printer. */
  bool writes_file = false;
  /*!< Writes to PrintSettings::file instead of paper. */
};

/*! A page of a print job: DisplayLists placed on paper of a size in points
    (origin top left), as PdfDocument::draw() takes them. */
struct NGUI_EXPORT PrintPage {
  /*! A part of a list on the page. */
  struct Placement {
    gfx::DisplayListRef list; /*!< What is drawn. */
    gfx::Rect area;           /*!< The part of it, in its logical pixels. */
    gfx::Point at;            /*!< Where its top left corner goes, in points. */
    float points_per_pixel = 0.75f; /*!< Its scale. */
  };

  gfx::Size size;                    /*!< The paper as it lies, in points. */
  std::vector<Placement> placements; /*!< In drawing order. */
};

/*! A print system: the printers of the platform and the way pages get to
    them. The core of NewGUI has none; ngui_skia brings SkiaPrintService,
    which writes PDF files and prints through CUPS or Windows' GDI. A
    program installs one with set_default(); PrintJob uses that one.
*/
class NGUI_EXPORT PrintService {
 public:
  virtual ~PrintService() = default;

  virtual std::vector<PrinterInfo> printers() const = 0;
  /*!< The printers there are now. */
  virtual std::expected<void, Error> print(std::string_view job_name,
                                           std::span<const PrintPage> pages,
                                           const PrintSettings& settings) = 0;
  /*!< Prints \a pages on the printer of \a settings (its
       default printer if empty), \a settings.copies times.
       not_found for an unknown printer, not_supported where
       it cannot print, io_error if the printer or file
       fails. */
  virtual std::int32_t resolution(std::string_view printer) const;
  /*!< Dots per inch of \a printer, for
       PrintJob::GetResolution(); 300 by default. */

  static PrintService* get_default();
  /*!< The service of the program; nullptr if none is
       installed. */
  static void set_default(PrintService* service);
  /*!< Installs \a service (nullptr: none); it must
       outlive its use. */
};

/*! A print job, as Haiku's BPrintJob: a program begins it, draws views
    page by page and commits it; the job then goes to the printer of its
    settings through PrintService::get_default().

    Coordinates on a page are points relative to printable_rect(), as in
    Haiku; a view's logical pixel is PrintSettings::scale percent of 0.75
    points (96 per inch at 100 %). Pages are kept as DisplayLists until
    commit_job(); printing them is the service's business.

    Differences to Haiku:
    - begin_job(), commit_job() and draw_view() return what went wrong instead
      of leaving it to can_continue().
    - The settings are a PrintSettings, not a Message.
    - first_page() and last_page() tell the program what to draw; the job
      does not drop pages outside them.
    - config_page() and config_job() are asynchronous, as Alert::go(): they
      show their panel and return at once; the result comes through a
      callback (Haiku blocked and returned a status).
    - PrinterType() is gone: printers print in color.
*/
class NGUI_EXPORT PrintJob {
 public:
  explicit PrintJob(std::string name);
  /*!< A job called \a name with the default settings:
       A4 upright, margins of half an inch, the default
       printer of the print service. */
  ~PrintJob();
  PrintJob(const PrintJob&) = delete;
  PrintJob& operator=(const PrintJob&) = delete;

  std::expected<Messenger, Error> config_page(
      std::function<void(bool accepted)> done = nullptr);
  /*!< Shows the page setup panel (paper, orientation,
       scale) in front of the window whose thread calls,
       and returns at once with the panel's messenger. OK
       makes its choices the job's settings, then \a done
       gets true; Cancel or closing it leaves them, \a done
       gets false. \a done runs on the panel's thread, the
       job must live until then. */
  std::expected<Messenger, Error> config_job(
      std::function<void(bool accepted)> done = nullptr);
  /*!< As config_page() with the print panel: the printers
       of the print service, the file for one that writes
       files, copies, all pages or a range. not_supported
       without a print service. */

  std::expected<void, Error> begin_job();
  /*!< Starts the job without pages. not_supported without
       a print service, not_found if it has no printer of
       the settings' name. */
  std::expected<void, Error> draw_view(BView* view, gfx::Rect rect,
                                       gfx::Point where);
  /*!< Draws \a rect of \a view (its coordinates) and its
       children on the current page, the top left corner
       at \a where (points from printable_rect()'s top left).
       On the view's window thread. invalid_argument without
       a begun job, a view in a window or a rectangle. */
  std::expected<void, Error> draw_list(gfx::DisplayListRef list, gfx::Rect area,
                                       gfx::Point where);
  /*!< As draw_view() for \a area of a DisplayList, from
       any thread. */
  void spool_page();
  /*!< Ends the current page; the next drawing starts a
       new one. */
  std::expected<void, Error> commit_job();
  /*!< Ends the current page and prints the job; it is
       over then. invalid_argument without a begun job or
       without pages, else what the service reports. */
  void cancel_job();
  /*!< Drops the job and its pages. */
  bool can_continue() const;
  /*!< Whether the job is begun and not canceled,
       committed or failed. */

  PrintSettings settings() const;
  /*!< The settings (a copy: a panel may change them on
       its thread). */
  void set_settings(const PrintSettings& settings);
  /*!< Replaces them; copies below 1 become 1, a scale
       that is not positive 100. */

  gfx::Rect paper_rect() const;
  /*!< The paper as it lies, in points: (0, 0) to its
       width and height, swapped in landscape. */
  gfx::Rect printable_rect() const;
  /*!< The paper inside the margins, in points. */
  void get_resolution(std::int32_t* x_dpi, std::int32_t* y_dpi) const;
  /*!< The printer's dots per inch. */
  std::int32_t first_page() const;
  /*!< The first page the user wants, from 1. */
  std::int32_t last_page() const;
  /*!< The last page the user wants. */
  std::int32_t spooled_pages() const;
  /*!< The pages so far, the current one included. */

 private:
  struct Data;

  static std::expected<Messenger, Error> show_panel(
      std::unique_ptr<BWindow> panel);

  std::unique_ptr<Data> data_;
};

}  // namespace ngui::print
