/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief PrintJob and PrintService: pages for a printer, with the paper and
/// settings they are printed with.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/messenger.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ngui {
class View;
class Window;
}  // namespace ngui

namespace ngui::print {

/// A paper size, in points (1/72 inch), standing upright.
struct LIBNGUI_EXPORT Paper {
  std::string name;  ///< Its name, such as "A4".
  gfx::Size size;    ///< Width and height in points, portrait.

  /// Same name and size.
  /// \param other The paper to compare with.
  /// \return Whether name and size are equal.
  bool operator==(const Paper& other) const = default;

  /// 210 × 297 mm.
  /// \return The paper "A4", in points.
  [[nodiscard]] static Paper a4();
  /// 148 × 210 mm.
  /// \return The paper "A5", in points.
  [[nodiscard]] static Paper a5();
  /// US Letter, 8.5 × 11 inches.
  /// \return The paper "Letter", in points.
  [[nodiscard]] static Paper letter();
  /// US Legal, 8.5 × 14 inches.
  /// \return The paper "Legal", in points.
  [[nodiscard]] static Paper legal();
  /// The four above, A4 first.
  /// \return A4, A5, Letter and Legal.
  [[nodiscard]] static std::vector<Paper> standard();
};

/// How a page lies on the paper.
enum class PrintOrientation : std::uint8_t {
  portrait,  ///< Upright: the paper's width across.
  landscape  ///< On its side: the paper's height across.
};

/// The margins of a page in points: what the printable rectangle leaves free of
/// the paper.
struct PrintMargins {
  float left = 36;    ///< Half an inch.
  float top = 36;     ///< Half an inch.
  float right = 36;   ///< Half an inch.
  float bottom = 36;  ///< Half an inch.
};

/// The settings of a print job (Haiku keeps them in a Message).
struct PrintSettings {
  /// The printer by name; empty for the print service's default one.
  std::string printer{};
  Paper paper = Paper::a4();  ///< The paper.
  /// How the pages lie on it.
  PrintOrientation orientation = PrintOrientation::portrait;
  PrintMargins margins{};  ///< Free around the printable rectangle.
  /// Percent of the natural size: at 100, a logical pixel is 0.75 points (96
  /// per inch), as on a screen of 96 dpi.
  float scale = 100;
  /// Copies of the document, 1 to 9999; a number outside is brought into this
  /// range (PrintJob::set_settings(), the print panel, the system's printers).
  std::int32_t copies = 1;
  /// The first page to print, from 1 (first_page()).
  std::int32_t first_page = 1;
  /// last_page for all pages: the largest int32.
  // (max)(): <windows.h> defines a macro of this name (ADR-129)
  static constexpr std::int32_t all_pages =
      (std::numeric_limits<std::int32_t>::max)();

  /// The last page to print (last_page()); #all_pages for all.
  std::int32_t last_page = all_pages;
  /// For a printer that writes files (the PDF printer): the file. On Windows a
  /// GDI printer writes its job into it instead of printing (DOCINFO's
  /// lpszOutput), which lets one that writes files, such as "Microsoft Print to
  /// PDF", print without asking; leave it empty for a paper printer (the print
  /// panel does).
  std::string file{};
};

/// A printer a print service offers.
struct PrinterInfo {
  std::string name;           ///< What PrintSettings::printer says.
  std::string description{};  ///< What a user reads; may be empty.
  bool is_default = false;    ///< The service's default printer.
  /// Writes to PrintSettings::file instead of paper.
  bool writes_file = false;
};

/// A page of a print job: DisplayLists placed on paper of a size in points
/// (origin top left), as PdfDocument::draw() takes them.
struct LIBNGUI_EXPORT PrintPage {
  /// A part of a list on the page.
  struct Placement {
    gfx::DisplayListRef list;  ///< What is drawn.
    gfx::Rect area;            ///< The part of it, in its logical pixels.
    gfx::Point at;             ///< Where its top left corner goes, in points.
    float points_per_pixel = 0.75F;  ///< Its scale.
  };

  gfx::Size size;                     ///< The paper as it lies, in points.
  std::vector<Placement> placements;  ///< In drawing order.
};

/// A print system: the printers of the platform and the way pages get to them.
/// The core of NewGUI has none; ngui_skia brings SkiaPrintService, which writes
/// PDF files and prints through CUPS or Windows' GDI. A program installs one
/// with set_default(); PrintJob uses that one.
class LIBNGUI_EXPORT PrintService {
 public:
  PrintService() = default;
  virtual ~PrintService() = default;
  PrintService(const PrintService&) = delete;
  PrintService& operator=(const PrintService&) = delete;
  PrintService(PrintService&&) = delete;
  PrintService& operator=(PrintService&&) = delete;

  /// The printers there are now.
  /// \return The printers; empty if there are none.
  [[nodiscard]] virtual std::vector<PrinterInfo> printers() const = 0;
  /// Prints \a pages on the printer of \a settings (its default printer if
  /// empty), \a settings.copies times. not_found for an unknown printer,
  /// not_supported where it cannot print, io_error if the printer or file
  /// fails.
  /// \param job_name The job's name, as the printer's queue shows it.
  /// \param pages The pages, in order.
  /// \param settings The printer, paper, copies and file to print with.
  /// \return Nothing on success, or the error as above.
  [[nodiscard]] virtual std::expected<void, Error> print(
      std::string_view job_name, std::span<const PrintPage> pages,
      const PrintSettings& settings) = 0;
  /// Dots per inch of \a printer, for PrintJob::resolution(); 300 by
  /// default.
  /// \param printer The printer's name (PrinterInfo::name).
  /// \return The resolution, in dots per inch.
  [[nodiscard]] virtual std::int32_t resolution(std::string_view printer) const;

  /// The service of the program; nullptr if none is installed.
  /// \return The installed service, not owned by the caller; nullptr if none.
  [[nodiscard]] static PrintService* get_default();
  /// Installs \a service (nullptr: none); it must outlive its use.
  /// \param service The service, not owned; nullptr for none.
  static void set_default(PrintService* service);
};

/// A printer's dots per inch, as PrintJob::resolution() gives them.
struct Resolution {
  std::int32_t x_dpi;  ///< Horizontal dots per inch.
  std::int32_t y_dpi;  ///< Vertical dots per inch.

  /// Both equal.
  /// \param other The resolution to compare with.
  /// \return true if both are equal.
  constexpr bool operator==(const Resolution& other) const = default;
};

/// A print job, as Haiku's BPrintJob: a program begins it, draws views page by
/// page and commits it; the job then goes to the printer of its settings
/// through PrintService::get_default().
///
/// Coordinates on a page are points relative to printable_rect(), as in Haiku;
/// a view's logical pixel is PrintSettings::scale percent of 0.75 points (96
/// per inch at 100 %). Pages are kept as DisplayLists until commit_job();
/// printing them is the service's business.
///
/// Differences to Haiku:
/// - begin_job(), commit_job() and draw_view() return what went wrong instead
///   of leaving it to can_continue().
/// - The settings are a PrintSettings, not a Message.
/// - first_page() and last_page() tell the program what to draw; the job
///   does not drop pages outside them.
/// - config_page() and config_job() are asynchronous, as Alert::go(): they
///   show their panel and return at once; the result comes through a
///   callback (Haiku blocked and returned a status).
/// - PrinterType() is gone: printers print in color.
class LIBNGUI_EXPORT PrintJob {
 public:
  /// A job called \a name with the default settings: A4 upright, margins of
  /// half an inch, the default printer of the print service.
  /// \param name The job's name, passed to PrintService::print().
  explicit PrintJob(std::string name);
  ~PrintJob();
  PrintJob(const PrintJob&) = delete;
  PrintJob& operator=(const PrintJob&) = delete;
  PrintJob(PrintJob&&) = delete;
  PrintJob& operator=(PrintJob&&) = delete;

  /// Shows the page setup panel (paper, orientation, scale) in front of the
  /// window whose thread calls, and returns at once with the panel's messenger.
  /// OK makes its choices the job's settings, then \a done gets true; Cancel or
  /// closing it leaves them, \a done gets false. \a done runs on the panel's
  /// thread, the job must live until then.
  /// \param done Called with whether the user accepted; may be empty.
  /// \return The messenger of the panel's window, or the error of starting
  /// it.
  [[nodiscard]] std::expected<Messenger, Error> config_page(
      std::function<void(bool accepted)> done = nullptr);
  /// As config_page() with the print panel: the printers of the print service,
  /// the file for one that writes files, copies, all pages or a range.
  /// not_supported without a print service.
  /// \param done Called with whether the user accepted; may be empty.
  /// \return The messenger of the panel's window; ErrorCode::not_supported
  /// without a print service, or the error of starting it.
  [[nodiscard]] std::expected<Messenger, Error> config_job(
      std::function<void(bool accepted)> done = nullptr);

  /// Starts the job without pages. not_supported without a print service,
  /// not_found if it has no printer of the settings' name.
  /// \return Nothing on success, or the error as above.
  [[nodiscard]] std::expected<void, Error> begin_job();
  /// Draws \a rect of \a view (its coordinates) and its children on the current
  /// page, the top left corner at \a where (points from printable_rect()'s top
  /// left). On the window's thread (of the view's window). invalid_argument
  /// without a begun job, a view in a window or a rectangle.
  /// \param view The view to draw, not owned; must be in a window.
  /// \param rect The part of \a view to draw, in its coordinates.
  /// \param where Where the top left corner of \a rect goes, in points from
  /// printable_rect()'s top left.
  /// \return Nothing on success; ErrorCode::invalid_argument as above.
  [[nodiscard]] std::expected<void, Error> draw_view(View* view, gfx::Rect rect,
                                                     gfx::Point where);
  /// As draw_view() for \a area of a DisplayList, from any thread.
  /// \param list The list to draw, shared; the job keeps it until it is over.
  /// \param area The part of \a list to draw, in its logical pixels.
  /// \param where Where the top left corner of \a area goes, in points from
  /// printable_rect()'s top left.
  /// \return Nothing on success; ErrorCode::invalid_argument without a begun
  /// job, for a nullptr \a list, an empty or not finite \a area or a not
  /// finite \a where.
  [[nodiscard]] std::expected<void, Error> draw_list(gfx::DisplayListRef list,
                                                     gfx::Rect area,
                                                     gfx::Point where);
  /// Ends the current page; the next drawing starts a new one.
  void spool_page();
  /// Ends the current page and prints the job; it is over then.
  /// invalid_argument without a begun job or without pages, not_supported
  /// without a print service, else what the service reports.
  /// \return Nothing on success, or the error as above.
  [[nodiscard]] std::expected<void, Error> commit_job();
  /// Drops the job and its pages.
  void cancel_job();
  /// Whether the job is begun and not canceled, committed or failed.
  /// \return true between begin_job() and the end of the job, false
  /// otherwise.
  [[nodiscard]] bool can_continue() const;

  /// The settings (a copy: a panel may change them on its thread).
  /// \return A copy of the settings.
  [[nodiscard]] PrintSettings settings() const;
  /// Replaces them, normalized: copies below 1 become 1 and above 9999 become
  /// 9999, a scale that is not positive 100, a first page below 1 is 1, a last
  /// page before the first is the first, a negative or not finite margin 0.
  /// settings() gives them back so.
  /// \param settings The new settings.
  void set_settings(const PrintSettings& settings);

  /// The paper as it lies, in points: (0, 0) to its width and height, swapped
  /// in landscape.
  /// \return The paper's rectangle, in points.
  [[nodiscard]] gfx::Rect paper_rect() const;
  /// The paper inside the margins, in points.
  /// \return The printable rectangle, in points from the paper's top left;
  /// never of negative size.
  [[nodiscard]] gfx::Rect printable_rect() const;
  /// The printer's dots per inch (NewGUI: returned; Haiku's GetResolution()
  /// writes them into two out-parameters).
  /// \return The horizontal and vertical dots per inch; 300 each without a
  /// print service.
  [[nodiscard]] Resolution resolution() const;
  /// The first page the user wants, from 1.
  /// \return The first page, at least 1.
  [[nodiscard]] std::int32_t first_page() const;
  /// The last page the user wants.
  /// \return The last page, at least first_page(); the largest int32 for
  /// all.
  [[nodiscard]] std::int32_t last_page() const;
  /// The pages so far, the current one included.
  /// \return The number of pages.
  [[nodiscard]] std::int32_t spooled_pages() const;

 private:
  struct Data;

  [[nodiscard]] static std::expected<Messenger, Error> show_panel(
      std::unique_ptr<Window> panel);

  std::unique_ptr<Data> data_;
};

}  // namespace ngui::print
