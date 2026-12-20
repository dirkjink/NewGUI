/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The windows of print::PrintJob::config_page() and config_job(): each edits a
// copy of the job's settings and reports them once, when it closes.

#include <libngui/print/print_job.hpp>
#include <libngui/window.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ngui::print::details {

/// What a print panel reports: the new settings, or none if it was canceled or
/// closed. Runs on the panel's thread.
using PrintPanelDone =
    std::function<void(std::optional<print::PrintSettings> settings)>;

/// The page setup panel "Page setup": paper ("paper"), orientation ("portrait",
/// "landscape") and scale in percent ("scale"); "ok" and "cancel".
[[nodiscard]] std::unique_ptr<Window> make_page_setup_panel(
    const print::PrintSettings& settings, PrintPanelDone done);

/// The print panel "Print": the printer ("printer", from \a printers), the file
/// for a printer that writes files ("file"), copies ("copies"), all pages
/// ("all") or a range ("range", "from", "to"); "print" and "cancel".
[[nodiscard]] std::unique_ptr<Window> make_print_panel(
    const print::PrintSettings& settings,
    std::vector<print::PrinterInfo> printers, PrintPanelDone done);

}  // namespace ngui::print::details
