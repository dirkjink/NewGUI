/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/print/private/print_panels.hpp>

#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/print/print_job.hpp>
#include <libngui/print/private/system_printers.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui::print {

namespace {

constexpr std::uint32_t accept = 0x70724f4b;          // 'prOK'
constexpr std::uint32_t cancel_panel = 0x70724378;    // 'prCx'
constexpr std::uint32_t printer_chosen = 0x70725072;  // 'prPr'
constexpr std::uint32_t range_chosen = 0x70725267;    // 'prRg'

std::string_view trimmed(std::string_view text) {
  while (!text.empty() && text.front() == ' ') {
    text.remove_prefix(1);
  }
  while (!text.empty() && text.back() == ' ') {
    text.remove_suffix(1);
  }
  return text;
}

// \a text as a whole number; std::nullopt unless it is one.
std::optional<std::int32_t> integer(std::string_view text) {
  text = trimmed(text);
  std::int32_t value = 0;
  const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc() || end != text.data() + text.size()) {
    return std::nullopt;
  }
  return value;
}

// \a text as a decimal number ("150", "87.5", "87,5"); std::nullopt unless
// it is one.
// Workaround (libc++ before LLVM 20, Xcode's): parsed by hand; it has no
// from_chars() for floats, and strtof() would follow the locale.
std::optional<float> decimal(std::string_view text) {
  text = trimmed(text);
  float value = 0;
  float scale = 0;
  bool digits = false;
  for (const char c : text) {
    if (c >= '0' && c <= '9') {
      const auto digit = static_cast<float>(c - '0');
      if (scale == 0) {
        value = value * 10 + digit;
      } else {
        scale /= 10;
        value += digit * scale;
      }
      digits = true;
    } else if ((c == '.' || c == ',') && scale == 0) {
      scale = 1;
    } else {
      return std::nullopt;
    }
  }
  if (!digits || !std::isfinite(value)) {
    return std::nullopt;
  }
  return value;
}

std::string format(float value) {
  if (value == std::floor(value) && std::fabs(value) < 1e9F) {
    return std::to_string(static_cast<long long>(value));
  }
  return std::to_string(value);
}

// What both panels share: OK and Cancel at the bottom right, reporting
// once, also when closed.
class PrintPanel : public Window {
 public:
  PrintPanel(std::string_view title, PrintSettings settings,
             details::PrintPanelDone done)
      : Window({100, 100, 460, 300}, title, WindowLook::titled,
               WindowFeel::modal_app,
               WindowFlags{WindowFlag::not_resizable} |
                   WindowFlag::auto_update_size_limits),
        settings_(std::move(settings)),
        done_(std::move(done)) {}

  void message_received(Message* message) override {
    switch (message->what) {
      case accept:
        report(accepted());
        quit();
        break;
      case cancel_panel:
        report(std::nullopt);
        quit();
        break;
      default:
        Window::message_received(message);
        break;
    }
  }

  bool quit_requested() override {
    report(std::nullopt);
    return true;
  }

 protected:
  // The settings as the panel shows them.
  virtual PrintSettings accepted() = 0;

  static std::unique_ptr<widgets::Button> make_button(std::string_view name,
                                                      std::string_view label,
                                                      std::uint32_t what) {
    return std::make_unique<widgets::Button>(name, label,
                                             std::make_unique<Message>(what));
  }

  PrintSettings settings_;

 private:
  void report(std::optional<PrintSettings> settings) {
    if (done_ == nullptr) {
      return;
    }
    const details::PrintPanelDone done = std::move(done_);
    done_ = nullptr;
    done(std::move(settings));
  }

  details::PrintPanelDone done_;
};

class PageSetupPanel final : public PrintPanel {
 public:
  PageSetupPanel(const PrintSettings& settings, details::PrintPanelDone done)
      : PrintPanel("Page setup", settings, std::move(done)),
        papers_(Paper::standard()) {
    auto menu = std::make_unique<widgets::PopUpMenu>("paper");
    bool known = false;
    for (const Paper& paper : papers_) {
      known = known || paper == settings_.paper;
    }
    if (!known) {
      papers_.push_back(settings_.paper);
    }
    for (const Paper& paper : papers_) {
      auto item = std::make_unique<widgets::MenuItem>(paper.name, nullptr);
      item->set_marked(paper == settings_.paper);
      menu->add_item(std::move(item));
    }
    auto paper = std::make_unique<widgets::MenuField>(
        "paper", "Paper:", std::move(menu));
    paper_ = paper.get();
    auto portrait =
        std::make_unique<widgets::RadioButton>("portrait", "Portrait", nullptr);
    auto landscape = std::make_unique<widgets::RadioButton>(
        "landscape", "Landscape", nullptr);
    landscape_ = landscape.get();
    (settings_.orientation == PrintOrientation::landscape ? landscape
                                                          : portrait)
        ->set_value(widgets::control_on);
    auto scale = std::make_unique<widgets::TextField>(
        "scale", "Scale (%):", format(settings_.scale), nullptr);
    scale_ = scale.get();
    auto ok = make_button("ok", "OK", accept);
    ok->make_default(true);

    layout::builder::Group<>(this, layout::Orientation::vertical)
        .set_insets(layout::use_window_insets)
        .add_grid()
        .add_menu_field(std::move(paper), 0, 0)
        .add(std::make_unique<widgets::Label>("orientation", "Orientation:"), 0,
             1)
        .add(std::move(portrait), 1, 1)
        .add(std::move(landscape), 1, 2)
        .add_text_control(std::move(scale), 0, 3)
        .end()
        .add_group(layout::Orientation::horizontal)
        .add_glue()
        .add(make_button("cancel", "Cancel", cancel_panel))
        .add(std::move(ok))
        .end();
  }

 protected:
  PrintSettings accepted() override {
    PrintSettings settings = settings_;
    const std::int32_t index = paper_->menu()->find_marked_index();
    if (index >= 0 && static_cast<std::size_t>(index) < papers_.size()) {
      settings.paper = papers_[static_cast<std::size_t>(index)];
    }
    settings.orientation = landscape_->value() == widgets::control_on
                               ? PrintOrientation::landscape
                               : PrintOrientation::portrait;
    const std::optional<float> scale = decimal(scale_->text());
    if (scale.has_value() && std::isfinite(*scale) && *scale > 0) {
      settings.scale = *scale;
    }
    return settings;
  }

 private:
  std::vector<Paper> papers_;
  widgets::MenuField* paper_ = nullptr;
  widgets::RadioButton* landscape_ = nullptr;
  widgets::TextField* scale_ = nullptr;
};

class PrintJobPanel final : public PrintPanel {
 public:
  PrintJobPanel(const PrintSettings& settings,
                std::vector<PrinterInfo> printers, details::PrintPanelDone done)
      : PrintPanel("Print", settings, std::move(done)),
        printers_(std::move(printers)) {
    auto menu = std::make_unique<widgets::PopUpMenu>("printer");
    for (std::size_t i = 0; i < printers_.size(); i++) {
      const PrinterInfo& info = printers_[i];
      auto message = std::make_unique<Message>(printer_chosen);
      (void)message->add_int32("index", static_cast<std::int32_t>(i));
      auto item =
          std::make_unique<widgets::MenuItem>(info.name, std::move(message));
      item->set_marked(settings_.printer.empty()
                           ? info.is_default
                           : info.name == settings_.printer);
      menu->add_item(std::move(item));
    }
    auto printer = std::make_unique<widgets::MenuField>(
        "printer", "Printer:", std::move(menu));
    printer_ = printer.get();
    auto file = std::make_unique<widgets::TextField>(
        "file", "File:", settings_.file, nullptr);
    file_ = file.get();
    auto copies = std::make_unique<widgets::TextField>(
        "copies", "Copies:", std::to_string(settings_.copies), nullptr);
    copies_ = copies.get();
    const bool everything =
        settings_.first_page <= 1 && settings_.last_page == 0x7fffffff;
    auto all = std::make_unique<widgets::RadioButton>(
        "all", "All pages", std::make_unique<Message>(range_chosen));
    auto range = std::make_unique<widgets::RadioButton>(
        "range", "Pages", std::make_unique<Message>(range_chosen));
    range_ = range.get();
    (everything ? all : range)->set_value(widgets::control_on);
    auto from = std::make_unique<widgets::TextField>(
        "from", "From:", std::to_string(std::max(settings_.first_page, 1)),
        nullptr);
    from_ = from.get();
    auto to = std::make_unique<widgets::TextField>(
        "to",
        "To:", everything ? std::string() : std::to_string(settings_.last_page),
        nullptr);
    to_ = to.get();
    auto print = make_button("print", "Print", accept);
    print->make_default(true);

    layout::builder::Group<>(this, layout::Orientation::vertical)
        .set_insets(layout::use_window_insets)
        .add_grid()
        .add_menu_field(std::move(printer), 0, 0)
        .add_text_control(std::move(file), 0, 1)
        .add_text_control(std::move(copies), 0, 2)
        .add(std::make_unique<widgets::Label>("pages", "Pages:"), 0, 3)
        .add(std::move(all), 1, 3)
        .add(std::move(range), 1, 4)
        .add_text_control(std::move(from), 0, 5)
        .add_text_control(std::move(to), 0, 6)
        .end()
        .add_group(layout::Orientation::horizontal)
        .add_glue()
        .add(make_button("cancel", "Cancel", cancel_panel))
        .add(std::move(print))
        .end();
    update();
  }

  void message_received(Message* message) override {
    if (message->what == printer_chosen || message->what == range_chosen) {
      update();
      return;
    }
    PrintPanel::message_received(message);
  }

 protected:
  PrintSettings accepted() override {
    PrintSettings settings = settings_;
    const PrinterInfo* printer = chosen();
    if (printer != nullptr) {
      settings.printer = printer->name;
    }
    // the file only for a printer that writes one: a paper printer's
    // job would go into it (GDI's DOCINFO::lpszOutput)
    settings.file = printer != nullptr && printer->writes_file
                        ? std::string(trimmed(file_->text()))
                        : std::string();
    settings.copies = std::clamp(integer(copies_->text()).value_or(1), 1,
                                 details::max_copies);
    settings.first_page = 1;
    settings.last_page = 0x7fffffff;
    if (range_->value() == widgets::control_on) {
      settings.first_page = std::max(integer(from_->text()).value_or(1), 1);
      settings.last_page = std::max(integer(to_->text()).value_or(0x7fffffff),
                                    settings.first_page);
    }
    return settings;
  }

 private:
  const PrinterInfo* chosen() const {
    const std::int32_t index = printer_->menu()->find_marked_index();
    if (index < 0 || static_cast<std::size_t>(index) >= printers_.size()) {
      return nullptr;
    }
    return &printers_[static_cast<std::size_t>(index)];
  }

  // The file only for a printer that writes one, the range only if chosen.
  void update() {
    const PrinterInfo* printer = chosen();
    file_->set_enabled(printer != nullptr && printer->writes_file);
    const bool range = range_->value() == widgets::control_on;
    from_->set_enabled(range);
    to_->set_enabled(range);
  }

  std::vector<PrinterInfo> printers_;
  widgets::MenuField* printer_ = nullptr;
  widgets::TextField* file_ = nullptr;
  widgets::TextField* copies_ = nullptr;
  widgets::RadioButton* range_ = nullptr;
  widgets::TextField* from_ = nullptr;
  widgets::TextField* to_ = nullptr;
};

}  // namespace

std::unique_ptr<Window> details::make_page_setup_panel(
    const PrintSettings& settings, details::PrintPanelDone done) {
  return std::make_unique<PageSetupPanel>(settings, std::move(done));
}

std::unique_ptr<Window> details::make_print_panel(
    const PrintSettings& settings, std::vector<PrinterInfo> printers,
    details::PrintPanelDone done) {
  return std::make_unique<PrintJobPanel>(settings, std::move(printers),
                                         std::move(done));
}

}  // namespace ngui::print
