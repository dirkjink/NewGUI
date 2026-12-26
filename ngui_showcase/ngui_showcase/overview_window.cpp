// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The overview: what NewGUI is, a button per topic, and the look and colors
// the application shows now. Closing it quits the showcase.

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/application.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

// The name of \a scheme, as the menu "Colors" has it.
const char* scheme_text(ColorScheme scheme) {
  switch (scheme) {
    case ColorScheme::light:
      return LIBNGUI_TRANSLATE("light");
    case ColorScheme::dark:
      return LIBNGUI_TRANSLATE("dark");
    case ColorScheme::system:
      return LIBNGUI_TRANSLATE("as the system");
  }
  return "";
}

// The application's accent color, as the overview names it.
std::string accent_text() {
  switch (Application::accent_color()) {
    case AccentColor::system:
      return LIBNGUI_TRANSLATE("the system's");
    case AccentColor::look:
      return LIBNGUI_TRANSLATE("the look's");
    case AccentColor::custom:
      break;
  }
  const std::int32_t fixed = current_fixed_accent();
  if (fixed < 0) {
    return LIBNGUI_TRANSLATE("own");
  }
  return LIBNGUI_TRANSLATE_NOCOLLECT(
      fixed_accents.at(static_cast<std::size_t>(fixed)).name);
}

// The name of \a topic's button in overview_window.ngui.
std::string_view button_name(Topic topic) {
  switch (topic) {
    case Topic::overview:
      return "overview_button";
    case Topic::controls:
      return "controls_button";
    case Topic::text:
      return "text_button";
    case Topic::lists:
      return "lists_button";
    case Topic::layout:
      return "layout_button";
    case Topic::looks:
      return "looks_button";
    case Topic::messaging:
      return "messaging_button";
    case Topic::drawing:
      return "drawing_button";
    case Topic::drag_drop:
      return "drag_drop_button";
  }
  return {};
}

// The content is OverviewContent of overview_window.ngui, built here by hand
// with the same names; its unnamed views have empty names (ADR-146, S4).
class OverviewWindow : public ShowcaseWindow {
 public:
  explicit OverviewWindow(gfx::Rect frame)
      : ShowcaseWindow(Topic::overview, frame, true) {
    // a button per topic, with what it shows beside it
    auto topics = std::make_unique<layout::GridView>("topics");
    layout::builder::Grid<> grid(topics.get());
    std::int32_t row = 0;
    for (const Topic topic : all_topics) {
      if (topic == Topic::overview) {
        continue;
      }
      auto message = std::make_unique<Message>(msg_open_topic);
      (void)message->add_int32("topic", static_cast<std::int32_t>(topic));
      auto button = std::make_unique<widgets::Button>(
          button_name(topic), topic_title(topic), std::move(message));
      button->set_explicit_max_size(
          {layout::size_unlimited, layout::size_unset});
      grid.add(std::move(button), 0, row);
      grid.add(std::make_unique<widgets::Label>("", topic_summary(topic)), 1,
               row);
      row++;
    }

    // what the application shows now
    auto appearance = std::make_unique<widgets::Label>("appearance", "");
    appearance_ = appearance.get();
    auto plugin_hint = std::make_unique<widgets::Label>(
        "plugin_hint",
        LIBNGUI_TRANSLATE("Look \u25b8 Load look plugin\u2026 loads a look "
                          "from a shared library made with\n"
                          "LIBNGUI_LOOK_PLUGIN() and built like this "
                          "program."));
    auto now =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(now.get())
        .set_insets(layout::use_item_insets)
        .add(std::move(appearance))
        .add(std::move(plugin_hint));
    auto now_box = std::make_unique<widgets::GroupBox>("appearance_box");
    now_box->set_label(LIBNGUI_TRANSLATE("Appearance"));
    now_box->add_child(std::move(now));

    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(content.get())
        .add(std::move(topics))
        .add(std::move(now_box))
        .add_glue();
    set_content(
        LIBNGUI_TRANSLATE(
            "NewGUI is a UI toolkit in C++23 after Haiku's Interface Kit: a\n"
            "looper per window, messages, a tree of views with constraint\n"
            "layout and interchangeable looks. Each window of this showcase\n"
            "shows one topic; beside it, the messages the window receives.\n"
            "Closing this window quits the showcase."),
        std::move(content));
    show_appearance();
  }

 protected:
  void appearance_changed() override { show_appearance(); }

 private:
  // The application's look and colors in the label.
  void show_appearance() {
    const auto look = look::LookRegistry::get_default().current();
    const std::string look_name =
        look != nullptr ? std::string(look->info().display_name) + " (" +
                              std::string(look->info().id) + ")"
                        : std::string("-");
    // inverted dark colors are named where they can show: not for light ones
    std::string colors = scheme_text(Application::color_scheme());
    if (Application::color_scheme() != ColorScheme::light &&
        Application::dark_colors() == DarkColors::inverted) {
      colors += LIBNGUI_TRANSLATE(", inverted");
    }
    appearance_->set_text(LIBNGUI_TRANSLATE("Look: ") + look_name + "   " +
                          LIBNGUI_TRANSLATE("Colors: ") + colors + "   " +
                          LIBNGUI_TRANSLATE("Accent: ") + accent_text());
  }

  widgets::Label* appearance_ = nullptr;
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_overview_window(gfx::Rect frame) {
  return std::make_unique<OverviewWindow>(frame);
}

}  // namespace ngui_showcase_app
