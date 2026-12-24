/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/lint.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "LintTest";

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A label of 7 pixels per byte (FixedTextSystem) that cuts what does not
// fit.
std::unique_ptr<widgets::Label> label(gfx::Rect frame, std::string_view name,
                                      std::string_view text) {
  auto label = std::make_unique<widgets::Label>(frame, name, text);
  label->set_truncation(text::TruncationMode::end);
  return label;
}

// A window with one fault of each kind, one excluded and one hidden.
class BrokenWindow : public Window {
 public:
  BrokenWindow() : Window({0, 0, 300, 200}, "Broken", WindowLook::titled) {
    // Tab goes to "lower" first, though "upper" reads first
    add_child(std::make_unique<widgets::Button>(gfx::Rect{10, 120, 90, 145},
                                                "lower", "Lower", nullptr));
    add_child(std::make_unique<widgets::Button>(gfx::Rect{10, 10, 90, 35},
                                                "upper", "Upper", nullptr));
    // "left" and "right" overlap; "right" is made first, so it usually
    // lies at the lower address, but "left" is the earlier child
    auto right = std::make_unique<View>(gfx::Rect{150, 10, 200, 40}, "right",
                                        follow_left_top, ViewFlag::will_draw);
    add_child(std::make_unique<View>(gfx::Rect{100, 10, 160, 40}, "left",
                                     follow_left_top, ViewFlag::will_draw));
    add_child(std::move(right));
    // "Truncated text" is 98 pixels in 50
    add_child(label({100, 50, 150, 70}, "cut", "Truncated text"));
    // beyond the window's right edge
    add_child(std::make_unique<View>(gfx::Rect{280, 80, 320, 100}, "beyond",
                                     follow_left_top, ViewFlag::will_draw));
    // smaller than its minimum
    auto small = std::make_unique<View>(gfx::Rect{100, 150, 120, 160}, "small",
                                        follow_left_top, ViewFlag::will_draw);
    small->set_explicit_min_size({40, 20});
    add_child(std::move(small));
    // overlaps "left", but is excluded; another overlaps it, but hidden
    add_child(std::make_unique<View>(gfx::Rect{110, 20, 130, 30}, "ignored",
                                     follow_left_top, ViewFlag::will_draw));
    auto hidden = std::make_unique<View>(gfx::Rect{100, 10, 200, 40}, "hidden",
                                         follow_left_top, ViewFlag::will_draw);
    hidden->hide();
    add_child(std::move(hidden));
  }
};

// A window without faults: a box with a button and a label that fits.
class CleanWindow : public Window {
 public:
  CleanWindow() : Window({0, 0, 200, 100}, "Clean", WindowLook::titled) {
    auto box =
        std::make_unique<widgets::GroupBox>(gfx::Rect{10, 10, 190, 90}, "box");
    box->add_child(std::make_unique<widgets::Button>(gfx::Rect{10, 10, 90, 35},
                                                     "ok", "OK", nullptr));
    // "Save" is 28 pixels; pseudo-localized it does not fit
    box->add_child(label({10, 45, 50, 65}, "label", LIBNGUI_TRANSLATE("Save")));
    add_child(std::move(box));
  }
};

template <typename Window>
Messenger open() {
  auto window = std::make_unique<Window>();
  window->show();
  return *Looper::run(std::move(window));
}

std::vector<std::string> findings(const LintReport& report, LintCheck check) {
  std::vector<std::string> paths;
  for (const LintFinding& finding : report.findings) {
    if (finding.check == check) {
      paths.push_back(finding.path);
    }
  }
  return paths;
}

TEST(LintTest, TheLintFindsBrokenLayouts) {
  // What is tested: The lint of a window with two overlapping views, a
  // label that cuts its text, a view beyond the window, a view smaller
  // than its minimum, buttons whose focus order goes against the reading
  // order, an excluded view and a hidden one that overlap others.
  // Success criteria: One finding each: "left" overlaps (an error),
  // "cut" cuts "Truncated text" (an error, from the text system's
  // report), "beyond" reaches out (an error), "small" is below its
  // minimum (an error), "upper" comes after "lower" in Tab order (a
  // warning). The excluded and the hidden views add nothing. The report
  // text names the window, path and check. The overlap is reported at the
  // earlier child on every platform, whatever the heap order.
  // Why it matters: Layout faults show in tests before users see them
  // (specification 20.6).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-lint-test");
  Driver driver(app);
  const Messenger window = open<BrokenWindow>();
  LintOptions options;
  options.exclude = {"ignored"};

  // When
  const LintReport report = lint(driver.window("Broken"), options);
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(findings(report, LintCheck::overlap),
            (std::vector<std::string>{"left"}))
      << report.text();
  EXPECT_EQ(findings(report, LintCheck::truncated),
            (std::vector<std::string>{"cut"}));
  EXPECT_EQ(findings(report, LintCheck::outside),
            (std::vector<std::string>{"beyond"}));
  EXPECT_EQ(findings(report, LintCheck::below_minimum),
            (std::vector<std::string>{"small"}));
  EXPECT_EQ(findings(report, LintCheck::focus_order),
            (std::vector<std::string>{"upper"}));
  EXPECT_EQ(report.count(LintSeverity::error), 4U);
  EXPECT_EQ(report.count(LintSeverity::warning), 1U);
  EXPECT_TRUE(report.has_errors());
  EXPECT_NE(
      report.text().find("Broken: cut (truncated): it cuts \"Truncated text\""),
      std::string::npos)
      << report.text();
}

TEST(LintTest, ACleanWindowAndItsLayoutSnapshot) {
  // What is tested: The lint and the layout snapshot of a window with a
  // box, a button and a label that fits.
  // Success criteria: No findings; the layout text has the window and
  // each view with its class, name and frame, indented by depth, and
  // matches LintTest_Clean.none.layout.1x.txt.
  // Why it matters: A layout snapshot shows changes of the view tree in a
  // review (specification 20.5).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-lint-clean-test");
  Driver driver(app);
  const Messenger window = open<CleanWindow>();
  const WindowRef clean = driver.window("Clean");

  // When
  const LintReport report = lint(clean);
  const std::string layout = layout_text(clean);

  // Then
  LIBNGUI_EXPECT_LINT_CLEAN(report);
  EXPECT_TRUE(report.findings.empty()) << report.text();
  EXPECT_EQ(layout,
            "Window \"Clean\" (0, 0, 200, 100)\n"
            "  GroupBox \"box\" (10, 10, 190, 90)\n"
            "    Button \"ok\" (10, 10, 90, 35)\n"
            "    Label \"label\" (10, 45, 50, 65)\n");
  LIBNGUI_EXPECT_LAYOUT_SNAPSHOT(clean, "Clean");
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

TEST(LintTest, TheMatrixFindsWhatLongerTextsBreak) {
  // What is tested: lint_matrix() over the default matrix (1x, 1.5x, 2x,
  // pseudo-localized) for an application with the clean window, whose
  // label is narrower than the pseudo-localized "Save"; afterwards the
  // default text system and catalog.
  // Success criteria: Only the pseudo-localized configuration finds the
  // label cut, named "pseudo"; the scales find nothing. Text system and
  // catalog are back as before.
  // Why it matters: Translations are longer than English; the lint
  // shows where a layout will not hold them before translators do.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const std::vector<LintConfiguration> matrix = default_lint_matrix();
  const auto make_application = [] {
    return std::make_unique<Application>(
        "application/x-vnd.ngui-lint-matrix-test");
  };
  const auto open_windows = [](Driver&) { (void)open<CleanWindow>(); };

  // When
  const LintReport report = lint_matrix(matrix, make_application, open_windows);
  const text::TextSystem* after = &text::TextSystem::get_default();
  const bool catalog_back =
      locale::LocaleRoster::get_default().catalog() == nullptr;

  // Then
  ASSERT_EQ(report.findings.size(), 1U) << report.text();
  EXPECT_EQ(report.findings[0].check, LintCheck::truncated);
  EXPECT_EQ(report.findings[0].configuration, "pseudo");
  EXPECT_EQ(report.findings[0].path, "box/label");
  EXPECT_EQ(after, &text);
  EXPECT_TRUE(catalog_back);
  EXPECT_EQ(matrix.size(), 4U);
}

// A window whose faults are of the kinds the broken one lacks: a child
// beyond its parent, controls without a name, Tab going left on a row.
class UnnamedWindow : public Window {
 public:
  UnnamedWindow() : Window({0, 0, 300, 200}, "Unnamed", WindowLook::titled) {
    auto box =
        std::make_unique<widgets::GroupBox>(gfx::Rect{10, 10, 150, 60}, "box");
    // reaches beyond the box, not beyond the window
    box->add_child(std::make_unique<View>(gfx::Rect{120, 10, 160, 30}, "beyond",
                                          follow_left_top,
                                          ViewFlag::will_draw));
    // excluded by its path
    box->add_child(std::make_unique<View>(gfx::Rect{150, 30, 170, 40}, "out",
                                          follow_left_top,
                                          ViewFlag::will_draw));
    auto hidden = std::make_unique<View>(gfx::Rect{10, 30, 20, 40}, "hidden",
                                         follow_left_top, ViewFlag::will_draw);
    hidden->hide();
    box->add_child(std::move(hidden));
    add_child(std::move(box));
    // on one row, Tab comes to the right one first
    add_child(std::make_unique<widgets::Button>(gfx::Rect{100, 80, 190, 105},
                                                "right", "", nullptr));
    add_child(std::make_unique<widgets::Button>(gfx::Rect{10, 80, 90, 105},
                                                "left", "Left", nullptr));
    add_child(std::make_unique<widgets::TextView>(
        gfx::Rect{10, 120, 140, 190}, "notes", gfx::Rect{0, 0, 130, 70}));
    auto shown = std::make_unique<widgets::TextView>(
        gfx::Rect{150, 120, 290, 190}, "shown", gfx::Rect{0, 0, 140, 70});
    shown->make_editable(false);
    add_child(std::move(shown));
  }
};

TEST(LintTest, ParentsNamesAndRowsAreChecked) {
  // What is tested: The lint of a window with a child beyond its group
  // box, a child excluded by its path, a hidden child, a button without a
  // label that Tab reaches before the button left of it on the same row,
  // an editable text view and a read-only one, all without an accessible
  // name; the same without the focus order and the name checks; the
  // report's text; the lint and the layout text of no window.
  // Success criteria: "box/beyond" reaches beyond its parent (an error
  // naming "its parent"); "right" and "notes" are unnamed, the read-only
  // text view is not; "left" comes after "right" in Tab order. Without
  // those checks only the error is left. The text names the checks
  // "outside", "unnamed" and "focus order", and for an unnamed control
  // the function that names it, View::set_accessible_name(). The layout
  // text marks the hidden child. No window has no findings and no layout
  // text.
  // Why it matters: The lint finds controls that screen readers cannot
  // name and children that leave their parent, not only the window.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-lint-unnamed-test");
  Driver driver(app);
  const Messenger window = open<UnnamedWindow>();
  LintOptions options;
  options.exclude = {"box/out"};
  LintOptions quiet = options;
  quiet.focus_order = false;
  quiet.accessible_names = false;

  // When
  const LintReport report = lint(driver.window("Unnamed"), options);
  const LintReport quiet_report = lint(driver.window("Unnamed"), quiet);
  const std::string layout = layout_text(driver.window("Unnamed"));
  const LintReport nothing = lint(WindowRef());
  const std::string no_layout = layout_text(WindowRef());
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(findings(report, LintCheck::outside),
            (std::vector<std::string>{"box/beyond"}))
      << report.text();
  EXPECT_EQ(findings(report, LintCheck::unnamed),
            (std::vector<std::string>{"right", "notes"}));
  EXPECT_EQ(findings(report, LintCheck::focus_order),
            (std::vector<std::string>{"left"}));
  EXPECT_TRUE(findings(report, LintCheck::overlap).empty());
  EXPECT_EQ(quiet_report.findings.size(), 1U) << quiet_report.text();
  const std::string report_text = report.text();
  EXPECT_NE(report_text.find("(outside): its frame (120, 10, 160, 30) "
                             "reaches beyond its parent"),
            std::string::npos)
      << report_text;
  EXPECT_NE(report_text.find("warning: Unnamed: right (unnamed)"),
            std::string::npos);
  EXPECT_NE(report_text.find("(View::set_accessible_name())"),
            std::string::npos)
      << report_text;
  EXPECT_NE(report_text.find("(focus order)"), std::string::npos);
  EXPECT_NE(layout.find("\"hidden\" (10, 30, 20, 40) hidden\n"),
            std::string::npos)
      << layout;
  EXPECT_TRUE(nothing.findings.empty());
  EXPECT_TRUE(no_layout.empty());
}

// FixedTextSystem at 14 pixels per byte.
class WideTextSystem : public FixedTextSystem {
 public:
  [[nodiscard]] float string_width(std::string_view text,
                                   text::FontRole /*role*/) const override {
    return 14.0F * static_cast<float>(text.size());
  }

  [[nodiscard]] std::string truncate(std::string_view text, float width,
                                     text::TruncationMode /*mode*/,
                                     text::FontRole /*role*/) const override {
    const auto fits = static_cast<std::size_t>(std::max(width, 0.0F) / 14.0F);
    return std::string(text.substr(0, fits));
  }
};

TEST(LintTest, AMatrixMaySetTheTextSystemAndTheLook) {
  // What is tested: lint_matrix() over one configuration with its own text
  // system (twice as wide) and the look "flat", for the clean window;
  // afterwards the default text system and look; the report's text.
  // Success criteria: The wider text cuts the label; the finding is named
  // with the configuration in brackets in the text. Afterwards the text
  // system and the look are the ones before.
  // Why it matters: A matrix checks a layout with the fonts and looks of
  // the users, and leaves the test's own settings as they were.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  WideTextSystem wide;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const std::string look_before(
      look::LookRegistry::get_default().current()->info().id);
  const std::vector<LintConfiguration> matrix = {{.name = "wide flat",
                                                  .scale = 1,
                                                  .pseudo_localized = false,
                                                  .text = &wide,
                                                  .look = "flat"}};
  const auto make_application = [] {
    return std::make_unique<Application>(
        "application/x-vnd.ngui-lint-wide-test");
  };
  const auto open_windows = [](Driver&) { (void)open<CleanWindow>(); };

  // When
  const LintReport report = lint_matrix(matrix, make_application, open_windows);
  const text::TextSystem* after = &text::TextSystem::get_default();
  const std::string look_after(
      look::LookRegistry::get_default().current()->info().id);

  // Then
  ASSERT_FALSE(report.findings.empty());
  EXPECT_EQ(report.findings[0].configuration, "wide flat");
  EXPECT_NE(report.text().find("[wide flat] Clean: "), std::string::npos)
      << report.text();
  EXPECT_EQ(after, &text);
  EXPECT_EQ(look_after, look_before);
}

// A view that takes the view "next" out of its window and destroys it when it
// is first drawn after it was armed.
class RemovesWhenDrawn : public View {
 public:
  RemovesWhenDrawn()
      : View(gfx::Rect{0, 0, 20, 20}, "remover", follow_left_top,
             ViewFlag::will_draw) {}

  void draw(look::DrawContext& /*context*/) override {
    if (armed) {
      if (View* next = window()->find_view("next"); next != nullptr) {
        next->remove_self().reset();
      }
    }
  }

  bool armed = false;
};

TEST(LintTest, AViewMayGoWhileTheLintDraws) {
  // What is tested: The lint of a window whose first view destroys the second,
  // a label that cuts its text, in its draw(); a third label cuts its text.
  // Success criteria: The lint reports the third view only; the address
  // sanitizer sees no access to the destroyed one.
  // Why it matters: draw() may destroy views (ADR-150). The lint had collected
  // the views before it drew them, and went on with the destroyed one (defect
  // analysis 2026-12-23T20-33-14, finding 21).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-lint-removal-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{0, 0, 300, 200}, "Removal",
                                        WindowLook::titled);
  owned->add_child(std::make_unique<RemovesWhenDrawn>());
  owned->add_child(label({30, 0, 80, 20}, "next", "Truncated text"));
  owned->add_child(label({100, 0, 150, 20}, "last", "Truncated text"));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(driver.window("Removal")
                  .find("remover")
                  .run([](View& view) {
                    dynamic_cast<RemovesWhenDrawn&>(view).armed = true;
                  })
                  .has_value());

  // When
  const LintReport report = lint(driver.window("Removal"));
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(findings(report, LintCheck::truncated),
            (std::vector<std::string>{"last"}))
      << report.text();
}

}  // namespace
