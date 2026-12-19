/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Layout lint: finds layout mistakes in a window.

#include <libngui/application.hpp>
#include <libngui/export_testkit.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ngui::test {

/// What the layout lint checks (specification 20.6).
enum class LintCheck : std::uint8_t {
  overlap,        ///< Two visible siblings overlap.
  truncated,      ///< A view cut a text to fit (the text system's report).
  below_minimum,  ///< A view is smaller than its minimum size.
  outside,        ///< A view reaches beyond its parent or the window.
  focus_order,    ///< Tab goes against the reading order.
  /// A control has no name for assistive technology (its label is empty and
  /// View::set_accessible_name() not set).
  unnamed
};

/// How bad a finding is.
enum class LintSeverity : std::uint8_t {
  warning,  ///< Worth a look (the focus order).
  error     ///< A broken layout.
};

/// A finding of the layout lint.
struct LIBNGUI_TESTKIT_EXPORT LintFinding {
  LintCheck check = LintCheck::overlap;         ///< What failed.
  LintSeverity severity = LintSeverity::error;  ///< How bad.
  std::string configuration;  ///< The matrix configuration, or empty.
  std::string window;         ///< The window's title.
  /// The view, as names from the window's top views down ("box/ok").
  std::string path;
  std::string message;  ///< What is wrong, in words.
};

/// What the lint leaves out.
struct LintOptions {
  /// Views by name or path: they and their children are not checked.
  std::vector<std::string> exclude;
  /// Whether to warn about the focus order.
  bool focus_order = true;
  /// Whether to warn about controls without a name for assistive technology.
  bool accessible_names = true;
};

/// The findings of a lint run.
struct LIBNGUI_TESTKIT_EXPORT LintReport {
  std::vector<LintFinding> findings;  ///< All of them, in order.

  /// Whether a finding is an error.
  /// \return true if at least one finding has LintSeverity::error; false for
  /// none or only warnings.
  [[nodiscard]] bool has_errors() const;
  /// How many findings of \a severity.
  /// \param severity The severity to count.
  /// \return The number of findings of \a severity; 0 for none.
  [[nodiscard]] std::size_t count(LintSeverity severity) const;
  /// One line per finding, for test output.
  /// \return One line per finding, "severity: [configuration] window: path
  /// (check): message", each ending in a newline; empty without findings.
  [[nodiscard]] std::string text() const;
};

/// A configuration of the lint's matrix (specification 20.6).
struct LIBNGUI_TESTKIT_EXPORT LintConfiguration {
  std::string name;  ///< Names the findings, e.g. "2x".
  float scale = 1;   ///< The virtual screen's scale.
  /// Texts through Catalog::pseudo(): a third longer (the application's texts
  /// must use LIBNGUI_TRANSLATE).
  bool pseudo_localized = false;
  /// A text system to use, e.g. a larger font
  /// (FontTextSystem::create_bundled(18)); nullptr for the default.
  const text::TextSystem* text = nullptr;
  std::string look;  ///< A look by id; empty for the current.
};

/// Checks the views of \a window (specification 20.6): visible siblings that
/// overlap, texts cut to fit, views smaller than their minimum size, views
/// beyond their parent or the window, and (warnings) navigable views whose
/// focus order goes against the reading order (left to right, top to bottom)
/// and controls without a name for assistive technology (buttons, check boxes,
/// sliders, text fields, menu fields, lists). Runs on the window's thread;
/// hidden views are left out. The truncation check draws each view anew; a view
/// that cuts a text is not reported below its minimum as well (the same cause).
/// \param window The window to check, of a test::Driver on the headless
/// platform.
/// \param options Views to leave out and which warnings to give.
/// \return The findings, in order; empty if there are none or \a window has no
/// headless platform window.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT LintReport
lint(const WindowRef& window, const LintOptions& options = {});

/// The layout snapshot of \a window (specification 20.5): a line per view,
/// indented by depth, with its class, name, frame in its parent and whether it
/// is hidden. Stable across compilers.
/// \param window The window to describe, of a test::Driver on the headless
/// platform.
/// \return The snapshot text, one line per view; empty if \a window has no
/// headless platform window.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT std::string layout_text(
    const WindowRef& window);

/// The default matrix: scales 1, 1.5 and 2, and pseudo-localized at 1. A larger
/// font needs a text system of the application's, given as a configuration's
/// text.
/// \return The four configurations "1x", "1.5x", "2x" and "pseudo"
/// (pseudo-localized at scale 1), all with the default text system and the
/// current look.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT std::vector<LintConfiguration>
default_lint_matrix();

/// Lints an application in each configuration: \a make_application makes a new
/// one (on the headless platform at the configuration's scale), \a open_windows
/// opens its windows through the driver; then every window that is no popup is
/// linted. Restores the default text system, look and catalog afterwards.
/// \param configurations The configurations to lint in, e.g.
/// default_lint_matrix(); each names its findings.
/// \param make_application Called once per configuration; returns a new
/// application, never nullptr, which the lint then puts on a headless platform.
/// \param open_windows Called once per configuration with the driver of the new
/// application, to open the windows to lint.
/// \param options Views to leave out and which warnings to give, for every
/// window.
/// \return The findings of all configurations and windows, each with its
/// configuration's name.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT LintReport lint_matrix(
    std::span<const LintConfiguration> configurations,
    const std::function<std::unique_ptr<Application>()>& make_application,
    const std::function<void(Driver&)>& open_windows,
    const LintOptions& options = {});

}  // namespace ngui::test
