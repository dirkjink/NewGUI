// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The layout lint and the layout snapshot of specification 20.5 and 20.6,
// on the window's thread (run_on_looper()).

#include <libngui/test/lint.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/application.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <functional>
#include <memory>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

#if !LIBNGUI_IS(STDLIB_MSVC)
#  include <cxxabi.h>
#endif

namespace ngui::test {

namespace {

using namespace std::chrono_literals;

// How far a view may reach out or be too small before it counts.
constexpr float slack = 0.5F;

// The class of \a view without namespaces, the same with every compiler.
std::string class_name(const View& view) {
  std::string name = typeid(view).name();
#if !LIBNGUI_IS(STDLIB_MSVC)
  int status = 0;
  char* demangled =
      abi::__cxa_demangle(name.c_str(), nullptr, nullptr, &status);
  if (status == 0 && demangled != nullptr) {
    name = demangled;
  }
  // __cxa_demangle() returns memory of malloc()
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
  std::free(demangled);
#endif
  for (const std::string_view prefix : {"class ", "struct "}) {
    if (name.starts_with(prefix)) {
      name.erase(0, prefix.size());
    }
  }
  if (const std::size_t colons = name.rfind("::");
      colons != std::string::npos) {
    name.erase(0, colons + 2);
  }
  return name;
}

std::string number(float value) {
  return std::format("{:g}", static_cast<double>(value));
}

std::string rect_text(const gfx::Rect& rect) {
  return "(" + number(rect.x0) + ", " + number(rect.y0) + ", " +
         number(rect.x1) + ", " + number(rect.y1) + ")";
}

// A view the lint looks at.
struct Entry {
  View* view;
  std::int64_t token;  // the view's, which no other view gets
  std::string path;
  gfx::Rect in_window;
};

bool excluded(const View& view, const std::string& path,
              const LintOptions& options) {
  return std::ranges::any_of(options.exclude, [&](const std::string& excluded) {
    return excluded == view.name() || excluded == path;
  });
}

// The visible views below \\a view (or the window's top views), depth first.
void collect(View* view, const std::string& path, const LintOptions& options,
             std::vector<Entry>* entries) {
  if (view->is_hidden() || excluded(*view, path, options)) {
    return;
  }
  entries->push_back({.view = view,
                      .token = ngui::details::handler_token(*view),
                      .path = path,
                      .in_window = view->convert_to_window(view->bounds())});
  for (std::int32_t i = 0; i < view->count_children(); i++) {
    View* child = view->child_at(i);
    collect(child, path + "/" + child->name(), options, entries);
  }
}

bool overlap(const gfx::Rect& a, const gfx::Rect& b) {
  return std::min(a.x1, b.x1) - std::max(a.x0, b.x0) > slack &&
         std::min(a.y1, b.y1) - std::max(a.y0, b.y0) > slack;
}

// Whether \\a after reads after \\a before: on the same row (they share
// most of their height) to its right, or below it.
bool reads_after(const gfx::Rect& before, const gfx::Rect& after) {
  const float shared =
      std::min(before.y1, after.y1) - std::max(before.y0, after.y0);
  const float lower = std::min(before.height(), after.height());
  if (shared > lower / 2) {
    return after.x0 >= before.x0 - slack;
  }
  return after.y0 >= before.y0 - slack;
}

// Whether a view of \a info must have a name: one a user works with
// (an editable text, a control, a list).
bool needs_name(const accessibility::AccessibleInfo& info) {
  switch (info.role) {
    case accessibility::AccessibleRole::button:
    case accessibility::AccessibleRole::check_box:
    case accessibility::AccessibleRole::toggle_switch:
    case accessibility::AccessibleRole::radio_button:
    case accessibility::AccessibleRole::slider:
    case accessibility::AccessibleRole::text_input:
    case accessibility::AccessibleRole::password_input:
    case accessibility::AccessibleRole::combo_box:
    case accessibility::AccessibleRole::list:
    case accessibility::AccessibleRole::tree:
    case accessibility::AccessibleRole::table:
    case accessibility::AccessibleRole::tree_table:
      return true;
    case accessibility::AccessibleRole::multiline_text_input:
      return !info.states.has(accessibility::AccessibleState::read_only);
    default:
      return false;
  }
}

// Adds the tokens of \a view and of the views below it to \a tokens.
void add_tokens(const View& view, std::set<std::int64_t>& tokens) {
  tokens.insert(ngui::details::handler_token(view));
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    add_tokens(*view.child_at(i), tokens);
  }
}

// The lint of one window: its title, the views it looks at and the findings
// so far.
struct WindowLint {
  std::string title;
  std::vector<Entry> entries;
  std::vector<LintFinding> findings;

  // Adds a finding at the view of \a path.
  void add(LintCheck check, LintSeverity severity, const std::string& path,
           std::string message) {
    findings.push_back({.check = check,
                        .severity = severity,
                        .configuration = {},
                        .window = title,
                        .path = path,
                        .message = std::move(message)});
  }

  // Drops the entries whose views are not in \a window any more.
  void forget_views_that_left(const Window& window) {
    std::set<std::int64_t> there;
    for (std::int32_t i = 0; i < window.count_children(); i++) {
      add_tokens(*window.child_at(i), there);
    }
    std::erase_if(entries, [&there](const Entry& entry) {
      return !there.contains(entry.token);
    });
  }

  // The path of \a view, or null when the lint does not look at it.
  [[nodiscard]] const std::string* path_of(const View* view) const {
    for (const Entry& entry : entries) {
      if (entry.view == view) {
        return &entry.path;
      }
    }
    return nullptr;
  }
};

// Reports the texts the views cut to fit and returns the views that cut
// one.
std::set<const View*> check_truncated(const Window& window, WindowLint& lint) {
  // texts cut to fit first: such a view is also below its minimum, for
  // the same reason, which is not reported twice
  std::set<const View*> truncated;
  // texts cut to fit: each view drawn anew, its children's lists kept,
  // so that a report belongs to the view that drew
  const gfx::extension::Caps caps;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::current(),
                                    .text = text::TextSystem::get_default(),
                                    .scale = 1};
  // A draw() may take out and destroy views (ADR-150), the drawn one too:
  // each one's turn comes by its token, and those that left are forgotten.
  std::vector<std::int64_t> tokens;
  tokens.reserve(lint.entries.size());
  for (const Entry& each : lint.entries) {
    tokens.push_back(each.token);
  }
  for (const std::int64_t token : tokens) {
    const auto found = std::ranges::find(lint.entries, token, &Entry::token);
    if (found == lint.entries.end()) {
      continue;
    }
    const Entry& entry = *found;
    std::set<std::string> cut;
    text::TextSystem::set_truncation_observer(
        [&](std::string_view text, std::string_view shown) {
          truncated.insert(entry.view);
          if (cut.insert(std::string(text)).second) {
            lint.add(LintCheck::truncated, LintSeverity::error, entry.path,
                     "it cuts \"" + std::string(text) + "\" to \"" +
                         std::string(shown) + "\"");
          }
        });
    entry.view->invalidate();
    (void)entry.view->record_tree(environment);
    text::TextSystem::set_truncation_observer(nullptr);
    lint.forget_views_that_left(window);
  }
  std::erase_if(truncated, [&lint](const View* view) {
    return lint.path_of(view) == nullptr;
  });
  // the window's next frame records them in its own environment again
  for (const Entry& entry : lint.entries) {
    entry.view->invalidate();
  }
  return truncated;
}

// The children of \a parent in child order, or the window's top views when
// it is null.
std::vector<View*> children_of(Window& window, View* parent) {
  std::vector<View*> list;
  if (parent == nullptr) {
    for (std::int32_t i = 0; i < window.count_children(); i++) {
      list.push_back(window.child_at(i));
    }
  } else {
    for (std::int32_t i = 0; i < parent->count_children(); i++) {
      list.push_back(parent->child_at(i));
    }
  }
  return list;
}

// Reports the visible siblings after the view of \a entry that overlap it.
void check_overlap(Window& window, WindowLint& lint, const Entry& entry,
                   const gfx::Rect& frame) {
  View* view = entry.view;
  // overlapping visible siblings, each pair once: reported at the
  // earlier child, compared with the later ones (in child order, not
  // by address, so that the report is the same on every platform)
  bool later = false;
  for (const View* sibling : children_of(window, view->parent())) {
    if (!later) {
      later = sibling == view;
      continue;
    }
    const std::string* sibling_path = lint.path_of(sibling);
    if (sibling_path != nullptr && overlap(frame, sibling->frame())) {
      lint.add(LintCheck::overlap, LintSeverity::error, entry.path,
               "it overlaps " + *sibling_path);
    }
  }
}

// Reports a view of \a entry that reaches beyond its parent or the window,
// is smaller than its minimum or overlaps a sibling.
void check_frame(Window& window, WindowLint& lint,
                 const std::set<const View*>& truncated, const Entry& entry,
                 const gfx::Rect& window_bounds) {
  View* view = entry.view;
  const gfx::Rect frame = view->frame();
  // beyond the parent or the window
  const gfx::Rect outer =
      view->parent() != nullptr ? view->parent()->bounds() : window_bounds;
  if (frame.x0 < outer.x0 - slack || frame.y0 < outer.y0 - slack ||
      frame.x1 > outer.x1 + slack || frame.y1 > outer.y1 + slack) {
    lint.add(LintCheck::outside, LintSeverity::error, entry.path,
             "its frame " + rect_text(frame) + " reaches beyond " +
                 (view->parent() != nullptr ? "its parent " : "the window ") +
                 rect_text(outer));
  }
  // smaller than its minimum
  const gfx::Size minimum = view->min_size();
  if (!truncated.contains(view) && (frame.width() + slack < minimum.w ||
                                    frame.height() + slack < minimum.h)) {
    lint.add(LintCheck::below_minimum, LintSeverity::error, entry.path,
             "it is " + number(frame.width()) + " x " + number(frame.height()) +
                 ", its minimum " + number(minimum.w) + " x " +
                 number(minimum.h));
  }
  check_overlap(window, lint, entry, frame);
}

// Reports the views that Tab reaches after one that reads after them.
void check_focus_order(WindowLint& lint) {
  const Entry* previous = nullptr;
  for (const Entry& entry : lint.entries) {
    if (!entry.view->flags().has(ViewFlag::navigable)) {
      continue;
    }
    if (previous != nullptr &&
        !reads_after(previous->in_window, entry.in_window)) {
      lint.add(
          LintCheck::focus_order, LintSeverity::warning, entry.path,
          "Tab comes here after " + previous->path + ", which reads after it");
    }
    previous = &entry;
  }
}

// Reports the controls that assistive technology cannot name.
void check_accessible_names(WindowLint& lint) {
  for (const Entry& entry : lint.entries) {
    accessibility::AccessibleInfo info;
    entry.view->get_accessible_info(&info);
    if (needs_name(info) && info.name.empty()) {
      lint.add(LintCheck::unnamed, LintSeverity::warning, entry.path,
               "a " +
                   std::string(accessibility::accessible_role_name(info.role)) +
                   " without a name for screen readers "
                   "(View::set_accessible_name())");
    }
  }
}

// The checks of one window, on its thread.
std::vector<LintFinding> lint_window(Window& window,
                                     const LintOptions& options) {
  window.update_if_needed();
  WindowLint lint{
      .title = std::string(window.title()), .entries = {}, .findings = {}};
  for (std::int32_t i = 0; i < window.count_children(); i++) {
    View* top = window.child_at(i);
    collect(top, top->name(), options, &lint.entries);
  }

  const std::set<const View*> truncated = check_truncated(window, lint);

  const gfx::Rect window_bounds = window.bounds();
  for (const Entry& entry : lint.entries) {
    check_frame(window, lint, truncated, entry, window_bounds);
  }

  // the focus order against the reading order
  if (options.focus_order) {
    check_focus_order(lint);
  }

  // controls that assistive technology cannot name
  if (options.accessible_names) {
    check_accessible_names(lint);
  }
  return std::move(lint.findings);
}

void layout_lines(const View& view, int depth, std::ostringstream& out) {
  out << std::string(static_cast<std::size_t>(depth) * 2, ' ')
      << class_name(view) << " \"" << view.name() << "\" "
      << rect_text(view.frame());
  if (view.is_hidden()) {
    out << " hidden";
  }
  out << "\n";
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    layout_lines(*view.child_at(i), depth + 1, out);
  }
}

const char* check_name(LintCheck check) {
  switch (check) {
    case LintCheck::overlap:
      return "overlap";
    case LintCheck::truncated:
      return "truncated";
    case LintCheck::below_minimum:
      return "below minimum";
    case LintCheck::outside:
      return "outside";
    case LintCheck::focus_order:
      return "focus order";
    case LintCheck::unnamed:
      return "unnamed";
  }
  return "";
}

}  // namespace

bool LintReport::has_errors() const { return count(LintSeverity::error) > 0; }

std::size_t LintReport::count(LintSeverity severity) const {
  return static_cast<std::size_t>(
      std::ranges::count(findings, severity, &LintFinding::severity));
}

std::string LintReport::text() const {
  std::ostringstream out;
  for (const LintFinding& finding : findings) {
    out << (finding.severity == LintSeverity::error ? "error" : "warning")
        << ": ";
    if (!finding.configuration.empty()) {
      out << "[" << finding.configuration << "] ";
    }
    out << finding.window << ": " << finding.path << " ("
        << check_name(finding.check) << "): " << finding.message << "\n";
  }
  return out.str();
}

LintReport lint(const WindowRef& window, const LintOptions& options) {
  LintReport report;
  const platform::HeadlessWindow* platform_window = window.platform_window();
  if (platform_window == nullptr) {
    return report;
  }
  (void)ngui::details::run_on_looper(
      platform_window->target(),
      [&](Looper& looper) {
        if (auto* target = dynamic_cast<Window*>(&looper)) {
          report.findings = lint_window(*target, options);
        }
      },
      30s);
  return report;
}

std::string layout_text(const WindowRef& window) {
  std::ostringstream out;
  const platform::HeadlessWindow* platform_window = window.platform_window();
  if (platform_window == nullptr) {
    return {};
  }
  (void)ngui::details::run_on_looper(
      platform_window->target(),
      [&](Looper& looper) {
        auto* target = dynamic_cast<Window*>(&looper);
        if (target == nullptr) {
          return;
        }
        target->update_if_needed();
        out << "Window \"" << target->title() << "\" "
            << rect_text(target->bounds()) << "\n";
        for (std::int32_t i = 0; i < target->count_children(); i++) {
          layout_lines(*target->child_at(i), 1, out);
        }
      },
      30s);
  return out.str();
}

std::vector<LintConfiguration> default_lint_matrix() {
  return {{.name = "1x",
           .scale = 1,
           .pseudo_localized = false,
           .text = nullptr,
           .look = {}},
          {.name = "1.5x",
           .scale = 1.5F,
           .pseudo_localized = false,
           .text = nullptr,
           .look = {}},
          {.name = "2x",
           .scale = 2,
           .pseudo_localized = false,
           .text = nullptr,
           .look = {}},
          {.name = "pseudo",
           .scale = 1,
           .pseudo_localized = true,
           .text = nullptr,
           .look = {}}};
}

LintReport lint_matrix(
    std::span<const LintConfiguration> configurations,
    const std::function<std::unique_ptr<Application>()>& make_application,
    const std::function<void(Driver&)>& open_windows,
    const LintOptions& options) {
  LintReport report;
  for (const LintConfiguration& configuration : configurations) {
    const text::TextSystem* text = &text::TextSystem::get_default();
    const std::shared_ptr<const locale::Catalog> catalog =
        locale::LocaleRoster::get_default().catalog();
    const std::string look(
        look::LookRegistry::get_default().current()->info().id);
    if (configuration.text != nullptr) {
      text::TextSystem::set_default(configuration.text);
    }
    if (configuration.pseudo_localized) {
      locale::LocaleRoster::get_default().set_catalog(
          locale::Catalog::pseudo());
    }
    if (!configuration.look.empty()) {
      (void)look::LookRegistry::get_default().set_current(configuration.look);
    }
    {
      std::unique_ptr<Application> app = make_application();
      platform::HeadlessPlatform::Options screen;
      screen.scale = configuration.scale;
      (void)app->use_platform(
          std::make_unique<platform::HeadlessPlatform>(screen));
      Driver driver(*app);
      open_windows(driver);
      (void)driver.wait_for_idle();
      for (const WindowRef& window : driver.windows()) {
        const platform::HeadlessWindow* platform_window =
            window.platform_window();
        if (platform_window == nullptr || platform_window->is_popup()) {
          continue;
        }
        for (LintFinding& finding : lint(window, options).findings) {
          finding.configuration = configuration.name;
          report.findings.push_back(std::move(finding));
        }
      }
    }
    (void)look::LookRegistry::get_default().set_current(look);
    locale::LocaleRoster::get_default().set_catalog(catalog);
    text::TextSystem::set_default(text);
  }
  return report;
}

}  // namespace ngui::test
